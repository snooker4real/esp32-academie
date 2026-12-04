/*
 * Manette à inclinaison Bluetooth (projet libre, ESP32 Académie)
 *
 * L'ESP32 se présente comme une manette de jeu Bluetooth (BLE HID), comme une manette du commerce.
 * - Incliner la plaque à gauche ou à droite, en avant ou en arrière : axes X et Y (stick gauche).
 * - Bouton BOOT de la carte, ou bouton A câblé : bouton 1 (le tir). Boutons B, C, D câblés : boutons 2 à 4.
 * - LED : clignote en attendant l'appairage, fixe une fois connectée.
 *
 * Au démarrage, tiens la manette immobile dans ta position de jeu pendant 2 s (LED rapide) :
 * cette position devient le neutre. Bouton D tenu 1 s : nouveau neutre.
 *
 * Carte : ESP32 Wrover Module. Aucune bibliothèque à installer : BLE et Wire sont dans le cœur esp32.
 */
#include <Arduino.h>
#include <Wire.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEHIDDevice.h>
#include <BLESecurity.h>
#include "config.h"
#include "logique.h"

// Descripteur HID : ce que la manette annonce à l'ordinateur. 4 axes de -127 à 127 puis 8 boutons.
const uint8_t descripteurHID[] = {
  0x05, 0x01,  // Usage Page (Generic Desktop)
  0x09, 0x05,  // Usage (Gamepad)
  0xA1, 0x01,  // Collection (Application)
  0x85, 0x01,  //   Report ID (1)
  0x09, 0x01,  //   Usage (Pointer)
  0xA1, 0x00,  //   Collection (Physical)
  0x09, 0x30,  //     Usage (X)
  0x09, 0x31,  //     Usage (Y)
  0x09, 0x32,  //     Usage (Z)
  0x09, 0x35,  //     Usage (Rz)
  0x15, 0x81,  //     Logical Minimum (-127)
  0x25, 0x7F,  //     Logical Maximum (127)
  0x75, 0x08,  //     Report Size (8)
  0x95, 0x04,  //     Report Count (4)
  0x81, 0x02,  //     Input (Data, Variable, Absolute)
  0xC0,        //   End Collection
  0x05, 0x09,  //   Usage Page (Button)
  0x19, 0x01,  //   Usage Minimum (1)
  0x29, 0x08,  //   Usage Maximum (8)
  0x15, 0x00,  //   Logical Minimum (0)
  0x25, 0x01,  //   Logical Maximum (1)
  0x75, 0x01,  //   Report Size (1)
  0x95, 0x08,  //   Report Count (8)
  0x81, 0x02,  //   Input (Data, Variable, Absolute)
  0xC0         // End Collection
};

struct Rapport {
  uint8_t id;
  int8_t x, y, z, rz;
  uint8_t boutons;
} __attribute__((packed));

const uint8_t BROCHES_BOUTONS[] = { PIN_BOUTON_A, PIN_BOUTON_B, PIN_BOUTON_C, PIN_BOUTON_D };
const uint8_t ADRESSE_MPU = 0x68;
const float LSB_PAR_DEG_S = 131.0f;  // gyroscope réglé sur ±250 °/s

BLECharacteristic *entree;
volatile bool connecte = false;

bool mpuPresent = false;
float derive[3];                    // vitesse lue par le gyroscope à l'arrêt, en LSB
float roulis = 0, tangage = 0;      // angles filtrés, en degrés
float neutreRoulis = 0, neutreTangage = 0;

class Connexion : public BLEServerCallbacks {
  void onConnect(BLEServer *) override {
    connecte = true;
    Serial.println("Connectée");
  }
  void onDisconnect(BLEServer *) override {
    connecte = false;
    Serial.println("Déconnectée, en attente d'appairage");
    BLEDevice::startAdvertising();
  }
};

// Appairage « Just Works » sans code, comme une manette du commerce.
class Securite : public BLESecurityCallbacks {
  bool onSecurityRequest() override { return true; }
#if defined(CONFIG_BLUEDROID_ENABLED)
  void onAuthenticationComplete(esp_ble_auth_cmpl_t r) override {
    Serial.println(r.success ? "Appairage réussi" : "Appairage refusé");
  }
#elif defined(CONFIG_NIMBLE_ENABLED)
  void onAuthenticationComplete(ble_gap_conn_desc *d) override {
    Serial.println(d->sec_state.encrypted ? "Appairage réussi" : "Appairage refusé");
  }
#endif
  uint32_t onPassKeyRequest() override { return 0; }
  void onPassKeyNotify(uint32_t) override {}
  bool onConfirmPIN(uint32_t) override { return true; }
};

bool mpuEcrire(uint8_t registre, uint8_t valeur) {
  Wire.beginTransmission(ADRESSE_MPU);
  Wire.write(registre);
  Wire.write(valeur);
  return Wire.endTransmission() == 0;
}

// a[0..2] : accélération, g[0..2] : vitesse de rotation, en unités brutes du capteur.
bool mpuLire(float a[3], float g[3]) {
  Wire.beginTransmission(ADRESSE_MPU);
  Wire.write(0x3B);
  if (Wire.endTransmission(false) != 0 || Wire.requestFrom(ADRESSE_MPU, (uint8_t)14) != 14) return false;
  int16_t v[7];
  for (int i = 0; i < 7; i++) {
    uint8_t fort = Wire.read();
    uint8_t faible = Wire.read();
    v[i] = (int16_t)((fort << 8) | faible);
  }
  for (int i = 0; i < 3; i++) {
    a[i] = v[i];
    g[i] = v[4 + i];
  }
  return true;
}

void ledClignote(unsigned long periodeMs) {
  digitalWrite(PIN_LED, (millis() / (periodeMs / 2)) % 2);
}

// Moyenne sur 2 s, manette immobile : dérive du gyroscope et angles de départ.
void calibrer() {
  const int n = 200;
  float somme[3] = { 0, 0, 0 }, a[3], g[3], ax = 0, ay = 0, az = 0;
  int lus = 0;
  for (int i = 0; i < n; i++) {
    ledClignote(100);
    if (mpuPresent && mpuLire(a, g)) {
      for (int k = 0; k < 3; k++) somme[k] += g[k];
      ax += a[0], ay += a[1], az += a[2];
      lus++;
    }
    delay(10);
  }
  if (lus) {
    for (int k = 0; k < 3; k++) derive[k] = somme[k] / lus;
    roulis = neutreRoulis = roulisAccel(ay, az);
    tangage = neutreTangage = tangageAccel(ax, ay, az);
  }
  Serial.printf("Neutre : roulis %.1f°, tangage %.1f°\n", neutreRoulis, neutreTangage);
}

void demarrerBluetooth() {
  BLEDevice::init(NOM_BLUETOOTH);
  BLESecurity *securite = new BLESecurity();
  securite->setCapability(ESP_IO_CAP_NONE);
  securite->setAuthenticationMode(true, false, true);
  BLEDevice::setSecurityCallbacks(new Securite());

  BLEServer *serveur = BLEDevice::createServer();
  serveur->setCallbacks(new Connexion());
  BLEHIDDevice *hid = new BLEHIDDevice(serveur);
  hid->manufacturer()->setValue("ESP32 Academie");
  hid->pnp(0x02, 0x303A, 0x4001, 0x0100);
  hid->hidInfo(0x00, 0x01);
  hid->reportMap((uint8_t *)descripteurHID, sizeof(descripteurHID));
  entree = hid->inputReport(1);
  hid->setBatteryLevel(100);
  hid->startServices();

  BLEAdvertising *annonce = BLEDevice::getAdvertising();
  annonce->setAppearance(0x03C4);  // apparence « manette de jeu »
  annonce->addServiceUUID(hid->hidService()->getUUID());
  annonce->setScanResponse(true);
  annonce->setMinPreferred(0x06);
  annonce->setMaxPreferred(0x12);
  BLEDevice::startAdvertising();
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_LED, OUTPUT);
  for (uint8_t b : BROCHES_BOUTONS) pinMode(b, INPUT_PULLUP);
  pinMode(BOUTON_BOOT, INPUT_PULLUP);

  Wire.begin(PIN_SDA, PIN_SCL, 400000);
  mpuPresent = mpuEcrire(0x6B, 0x01)    // réveil, horloge sur le gyroscope X
               && mpuEcrire(0x1A, 0x03)  // filtre passe-bas interne à 44 Hz
               && mpuEcrire(0x1B, 0x00)  // gyroscope ±250 °/s
               && mpuEcrire(0x1C, 0x00); // accéléromètre ±2 g
  Serial.printf("MPU6050 : %s\n", mpuPresent ? "oui" : "ABSENT (SDA 13, SCL 14, 3V3, GND)");

  Serial.println("Calibrage : ne bouge pas la manette pendant 2 s");
  calibrer();
  demarrerBluetooth();
  Serial.printf("Prête. Appaire « %s » dans les réglages Bluetooth.\n", NOM_BLUETOOTH);
}

void loop() {
  static unsigned long dernier = 0, dernierEnvoi = 0, dernierAffichage = 0, debutD = 0;
  static bool neutrePris = false;
  static Rapport precedent = {};
  unsigned long maintenant = millis();
  if (maintenant - dernier < PERIODE_MS) return;
  float dt = min((maintenant - dernier) / 1000.0f, 0.05f);  // le premier tour arrive après le calibrage
  dernier = maintenant;

  float a[3], g[3];
  if (mpuPresent && mpuLire(a, g)) {
    roulis = filtreComplementaire(roulis, (g[0] - derive[0]) / LSB_PAR_DEG_S, roulisAccel(a[1], a[2]), dt);
    tangage = filtreComplementaire(tangage, (g[1] - derive[1]) / LSB_PAR_DEG_S, tangageAccel(a[0], a[1], a[2]), dt);
  }

  Rapport r = { 1, 0, 0, 0, 0, 0 };
  int8_t axeRoulis = versAxe(roulis - neutreRoulis, ZONE_MORTE_ANGLE, ANGLE_MAX);
  int8_t axeTangage = versAxe(tangage - neutreTangage, ZONE_MORTE_ANGLE, ANGLE_MAX);
  r.x = SENS_X * (ECHANGER_AXES ? axeTangage : axeRoulis);
  r.y = SENS_Y * (ECHANGER_AXES ? axeRoulis : axeTangage);
  for (int i = 0; i < 4; i++)
    if (digitalRead(BROCHES_BOUTONS[i]) == LOW) r.boutons |= 1 << i;
  if (digitalRead(BOUTON_BOOT) == LOW) r.boutons |= 1;

  bool neutreDemande = digitalRead(PIN_BOUTON_D) == LOW;
  if (!neutreDemande) {
    debutD = maintenant;
    neutrePris = false;
  } else if (!neutrePris && maintenant - debutD >= APPUI_LONG_MS) {
    neutreRoulis = roulis;
    neutreTangage = tangage;
    neutrePris = true;
    Serial.println("Nouveau neutre");
  }

  if (connecte) digitalWrite(PIN_LED, HIGH);
  else ledClignote(1000);

  // N'envoie que les changements, plus un rappel toutes les 100 ms.
  if (connecte && (memcmp(&r, &precedent, sizeof r) != 0 || maintenant - dernierEnvoi >= 100)) {
    entree->setValue((uint8_t *)&r, sizeof r);
    entree->notify();
    precedent = r;
    dernierEnvoi = maintenant;
  }

  if (maintenant - dernierAffichage >= 200) {
    dernierAffichage = maintenant;
    Serial.printf("roulis %6.1f°  tangage %6.1f°  |  X %4d  Y %4d  |  boutons %d%d%d%d  |  %s\n",
                  roulis, tangage, r.x, r.y,
                  r.boutons & 1, (r.boutons >> 1) & 1, (r.boutons >> 2) & 1, (r.boutons >> 3) & 1,
                  connecte ? "connectée" : "en attente");
  }
}
