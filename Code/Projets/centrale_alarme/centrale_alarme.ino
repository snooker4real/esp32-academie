/*
  Centrale d'alarme connectée — Freenove Ultimate Starter Kit (ESP32-WROVER)

  Désarmée -> code à la télécommande -> armement (le temps de sortir) -> armée.
  Un mouvement, une présence proche ou un choc -> alerte (le temps de taper le code) -> alarme.
  Le code désarme à tout moment.

  Tout se règle dans config.h. Le moniteur série (115200 bauds) dit au démarrage
  quelles pièces répondent : câble un bloc, téléverse, vérifie sa ligne.
*/
#include <WiFi.h>
#include <WebServer.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <MPU6050_tockn.h>
#include <ESP32Servo.h>
#include "DHTesp.h"
#include "Freenove_WS2812_Lib_for_ESP32.h"
#include "Freenove_IR_Lib_for_ESP32.h"
#include "config.h"
#include "logique.h"
#include "page.h"

// Le servo prend le canal PWM 0 ; le buzzer change de fréquence, il lui faut un autre minuteur.
#define CANAL_BUZZER 6
#define BLOCAGE_MS (BLOCAGE_S * 1000UL)

const char *NOMS[] = {"desarme", "armement", "arme", "alerte", "alarme"};

LiquidCrystal_I2C lcd(0x27, 16, 2);
MPU6050 mpu(Wire);
DHTesp dht;
Servo servo;
Freenove_ESP32_WS2812 anneau(8, PIN_ANNEAU, 0, TYPE_GRB);
WebServer serveur(80);
QueueHandle_t touches;

Etat etat = DESARME;
unsigned long debutEtat = 0;
const char *cause = "";
Verrou verrouCode, verrouWeb;  // la page web a son propre compteur : un faux code venu du réseau ne bloque pas la télécommande
char saisie[sizeof(CODE_ALARME)] = "";
unsigned long derniereTouche = 0;

bool lcdPresent = false, mpuPresent = false, serveurLance = false;
bool mouvement = false;
float distance = NAN, choc = 0, temperature = NAN, humidite = NAN;
int lumiere = 0;

unsigned long bipDebut = 0, bipDuree = 0;
unsigned long servoDepuis = 0;

bool chaque(unsigned long &dernier, unsigned long periode) {
  if (millis() - dernier < periode) return false;
  dernier = millis();
  return true;
}

unsigned long delaiMs() {
  return (etat == ARMEMENT ? DELAI_SORTIE_S : etat == ALERTE ? DELAI_ENTREE_S : 0) * 1000UL;
}

unsigned long restantMs() {
  unsigned long ecoule = millis() - debutEtat;
  return ecoule < delaiMs() ? delaiMs() - ecoule : 0;
}

/* ---------- actionneurs ---------- */

void bip(int frequence, int duree) {
  ledcWriteTone(PIN_BUZZER, frequence);
  bipDebut = millis();
  bipDuree = duree;
}

void sons() {
  static unsigned long tSirene;
  if (etat == ALARME) {
    if (chaque(tSirene, 10)) ledcWriteTone(PIN_BUZZER, 2000 + 500 * sin(millis() / 160.0));
  } else if (bipDuree && millis() - bipDebut >= bipDuree) {
    ledcWriteTone(PIN_BUZZER, 0);
    bipDuree = 0;
  }
}

void bougerVerrou(bool ferme) {
  static int position = -1;
  int angle = ferme ? ANGLE_FERME : ANGLE_OUVERT;
  if (angle == position) return;
  position = angle;
  servo.attach(PIN_SERVO, 500, 2500);
  servo.write(angle);
  servoDepuis = millis();
}

void relacherServo() {
  // Un servo laissé sous tension grésille et tire du courant sur l'USB.
  if (servo.attached() && millis() - servoDepuis > 600) servo.detach();
}

void changerEtat(Etat nouveau) {
  if (nouveau == etat) return;
  etat = nouveau;
  debutEtat = millis();
  saisie[0] = 0;
  digitalWrite(PIN_RELAIS, etat == ALARME);
  bougerVerrou(etat == ARME || etat == ALERTE || etat == ALARME);
  bip(etat == DESARME ? 2500 : 1000, 150);
  Serial.printf("Etat : %s %s\n", NOMS[etat], etat == ALERTE ? cause : "");
}

void evenement(Evenement e) {
  changerEtat(etatSuivant(etat, e));
}

/* ---------- capteurs ---------- */

float lireDistance() {
  digitalWrite(PIN_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_TRIG, LOW);
  unsigned long duree = pulseIn(PIN_ECHO, HIGH, DISTANCE_MAX_CM * 60);
  return duree ? duree * 0.017 : NAN;
}

float lireChoc() {
  static float ax, ay, az;
  static bool premiere = true;
  if (!mpuPresent) return 0;
  mpu.update();
  float x = mpu.getAccX(), y = mpu.getAccY(), z = mpu.getAccZ();
  float ecart = fabs(x - ax) + fabs(y - ay) + fabs(z - az);
  ax = x; ay = y; az = z;
  if (premiere) {
    premiere = false;
    return 0;
  }
  return ecart;
}

void declencher(const char *raison) {
  cause = raison;
  evenement(INTRUSION);
}

void surveiller() {
  static int proches = 0;
  bool avant = mouvement;
  mouvement = digitalRead(PIN_PIR);
  distance = lireDistance();
  proches = distance < SEUIL_DISTANCE_CM ? proches + 1 : 0;
  choc = lireChoc();

  // Le servo qui ferme le verrou secoue la plaque : on laisse passer ce choc-là.
  if (etat != ARME || millis() - debutEtat < 1500) return;
  // Le PIR reste à 1 quelques secondes après un passage : seul un nouveau front compte,
  // sinon ta propre sortie déclencherait l'alarme.
  if (mouvement && !avant) declencher("mouvement");
  else if (proches >= 2) declencher("proximite");
  else if (choc > SEUIL_CHOC_G) declencher("choc");
}

void lireAmbiance() {
  TempAndHumidity mesure = dht.getTempAndHumidity();
  bool valide = dht.getStatus() == DHTesp::ERROR_NONE;
  temperature = valide ? mesure.temperature : NAN;
  humidite = valide ? mesure.humidity : NAN;
  lumiere = analogRead(PIN_LUMIERE) * 100 / 4095;
}

/* ---------- code secret ---------- */

bool essayerCode(const char *code, Verrou &verrou) {
  if (!verifierCode(verrou, code, CODE_ALARME, millis(), ESSAIS_MAX, BLOCAGE_MS)) {
    bip(200, 400);
    return false;
  }
  evenement(CODE_VALIDE);
  return true;
}

void touche(uint32_t code) {
  Serial.printf("Touche infrarouge : 0x%lX\n", (unsigned long)code);
  for (int chiffre = 0; chiffre < 10; chiffre++) {
    if (CODES_IR[chiffre] != code) continue;
    if (estBloque(verrouCode, millis(), BLOCAGE_MS)) {
      bip(200, 400);
      return;
    }
    size_t n = strlen(saisie);
    saisie[n] = '0' + chiffre;
    saisie[n + 1] = 0;
    derniereTouche = millis();
    bip(1500, 40);
    if (n + 1 == strlen(CODE_ALARME)) {
      essayerCode(saisie, verrouCode);
      saisie[0] = 0;
    }
  }
}

// La bibliothèque infrarouge attend une trame sans rendre la main : elle a sa propre tâche.
// Cœur 1 et priorité 0 : sur le cœur 0, cette attente active affamerait le chien de garde du Wi-Fi.
void tacheIR(void *inutilise) {
  static Freenove_ESP32_IR_Recv ir(PIN_IR);
  for (;;) {
    ir.task();
    if (ir.nec_available()) {
      uint32_t code = ir.data();
      xQueueSend(touches, &code, 0);
    }
  }
}

/* ---------- affichage ---------- */

void ecrire(int ligne, String texte) {
  static String affiche[2];
  if (!lcdPresent) return;
  while (texte.length() < 16) texte += ' ';
  texte = texte.substring(0, 16);
  if (texte == affiche[ligne]) return;
  affiche[ligne] = texte;
  lcd.setCursor(0, ligne);
  lcd.print(texte);
}

void afficherLCD() {
  static const char *TITRES[] = {"Desarme", "Armement", "Arme", "Code ?", "ALARME"};
  String haut = TITRES[etat];
  if (delaiMs()) haut += "  " + String(restantMs() / 1000 + 1) + " s";
  if (etat == ALARME) haut += String(" ") + cause;
  ecrire(0, haut);

  String bas;
  if (estBloque(verrouCode, millis(), BLOCAGE_MS)) {
    bas = "Trop d'essais";
  } else if (saisie[0]) {
    bas = "Code : ";
    for (size_t i = 0; i < strlen(saisie); i++) bas += '*';
  } else if (etat == ALERTE || etat == ALARME) {
    bas = "Tapez le code";
  } else {
    switch ((millis() / 3000) % 3) {
      case 0: bas = isnan(temperature) ? String("DHT11 absent") : String(temperature, 0) + " C   " + String(humidite, 0) + " %"; break;
      case 1: bas = "Lumiere " + String(lumiere) + " %"; break;
      case 2: bas = serveurLance ? WiFi.localIP().toString() : String("Wi-Fi : aucun"); break;
    }
  }
  ecrire(1, bas);
}

void afficherAnneau() {
  static int dernier = -1;
  bool cligno = (millis() / 250) % 2;
  int point = (millis() / 400) % 8;
  int motif = etat * 16 + (etat == ARME ? point : etat == ALERTE || etat == ALARME ? cligno : 0);
  if (motif == dernier) return;
  dernier = motif;
  anneau.setAllLedsColorData(0, 0, 0);
  switch (etat) {
    case DESARME:  anneau.setAllLedsColorData(0, 255, 0); break;
    case ARMEMENT: anneau.setAllLedsColorData(255, 120, 0); break;
    case ARME:     anneau.setLedColorData(point, 255, 0, 0); break;
    case ALERTE:   if (cligno) anneau.setAllLedsColorData(255, 120, 0); break;
    case ALARME:   if (cligno) anneau.setAllLedsColorData(255, 0, 0); break;
  }
  anneau.show();
}

void afficherBarre() {
  static int dernier = -1;
  int leds = 0;
  if (etat == DESARME) leds = ledsBarre(DISTANCE_MAX_CM - distance, DISTANCE_MAX_CM);
  else if (delaiMs()) leds = ledsBarre(restantMs(), delaiMs());
  else if (etat == ALARME) leds = (millis() / 250) % 2 ? 8 : 0;
  if (leds == dernier) return;
  dernier = leds;
  digitalWrite(PIN_595_LATCH, LOW);
  shiftOut(PIN_595_DATA, PIN_595_CLOCK, LSBFIRST, (1 << leds) - 1);
  digitalWrite(PIN_595_LATCH, HIGH);
}

/* ---------- page web ---------- */

String nombre(float valeur) {
  return isnan(valeur) ? String("null") : String(valeur, 0);
}

void envoyerEtat() {
  String json = "{\"etat\":\"" + String(NOMS[etat]) + "\",\"cause\":\"" + cause + "\"";
  json += ",\"restant\":" + String((restantMs() + 999) / 1000);
  json += ",\"bloque\":" + String(estBloque(verrouWeb, millis(), BLOCAGE_MS) ? "true" : "false");
  json += ",\"temperature\":" + nombre(temperature) + ",\"humidite\":" + nombre(humidite);
  json += ",\"lumiere\":" + String(lumiere) + ",\"distance\":" + nombre(distance);
  json += ",\"mouvement\":" + String(mouvement ? "true" : "false") + "}";
  serveur.send(200, "application/json", json);
}

void demarrerWeb() {
  serveur.on("/", []() {
    serveur.send_P(200, "text/html; charset=utf-8", PAGE);
  });
  serveur.on("/etat", envoyerEtat);
  serveur.on("/armer", HTTP_POST, []() {
    if (etat == DESARME) evenement(CODE_VALIDE);
    envoyerEtat();
  });
  serveur.on("/desarmer", HTTP_POST, []() {
    if (etat != DESARME && !essayerCode(serveur.arg("code").c_str(), verrouWeb)) {
      serveur.send(403, "text/plain", "Code refuse");
      return;
    }
    envoyerEtat();
  });
  serveur.begin();
  serveurLance = true;
  Serial.print("Page web : http://");
  Serial.println(WiFi.localIP());
}

/* ---------- démarrage ---------- */

bool i2cRepond(uint8_t adresse) {
  Wire.beginTransmission(adresse);
  return Wire.endTransmission() == 0;
}

void diagnostic() {
  lireAmbiance();
  surveiller();
  Serial.println("\n--- Centrale d'alarme : pieces trouvees ---");
  Serial.printf("LCD1602        : %s\n", lcdPresent ? "oui" : "ABSENT (SDA 13, SCL 14, 5V)");
  Serial.printf("MPU6050        : %s\n", mpuPresent ? "oui" : "ABSENT (SDA 13, SCL 14, 3V3)");
  if (isnan(temperature)) Serial.println("DHT11          : ABSENT (GPIO 18, resistance 10 k vers 3V3)");
  else Serial.printf("DHT11          : %.0f C, %.0f %%\n", temperature, humidite);
  if (isnan(distance)) Serial.println("Ultrason       : rien a moins de 2 m, ou ABSENT (Trig 32, Echo 33, 5V)");
  else Serial.printf("Ultrason       : %.0f cm\n", distance);
  Serial.printf("Photoresistance: %d %% (cache-la : la valeur doit baisser)\n", lumiere);
  Serial.printf("PIR            : %s\n", mouvement ? "mouvement" : "calme");
  Serial.println("Telecommande   : appuie sur une touche, son code s'affiche ici");
  Serial.printf("Wi-Fi          : %s\n", strcmp(WIFI_SSID, "VOTRE_WIFI") ? "connexion en cours" : "non regle (voir config.h)");
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_PIR, INPUT_PULLDOWN);
  pinMode(PIN_ECHO, INPUT_PULLDOWN);
  pinMode(PIN_TRIG, OUTPUT);
  pinMode(PIN_RELAIS, OUTPUT);
  pinMode(PIN_595_DATA, OUTPUT);
  pinMode(PIN_595_LATCH, OUTPUT);
  pinMode(PIN_595_CLOCK, OUTPUT);

  Wire.begin(PIN_SDA, PIN_SCL);
  if (!i2cRepond(0x27) && i2cRepond(0x3F)) lcd = LiquidCrystal_I2C(0x3F, 16, 2);
  lcdPresent = i2cRepond(0x27) || i2cRepond(0x3F);
  if (lcdPresent) {
    lcd.init();
    lcd.backlight();
    ecrire(0, "Demarrage...");
  }
  mpuPresent = i2cRepond(0x68);
  if (mpuPresent) mpu.begin();

  dht.setup(PIN_DHT, DHTesp::DHT11);
  anneau.begin();
  anneau.setBrightness(LUMINOSITE_ANNEAU);
  ledcAttachChannel(PIN_BUZZER, 2000, 10, CANAL_BUZZER);
  ledcWriteTone(PIN_BUZZER, 0);
  servo.setPeriodHertz(50);
  bougerVerrou(false);

  touches = xQueueCreate(8, sizeof(uint32_t));
  xTaskCreatePinnedToCore(tacheIR, "ir", 4096, NULL, 0, NULL, 1);

  if (strcmp(WIFI_SSID, "VOTRE_WIFI")) {
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  }

  delay(1500);  // le DHT11 ne répond pas pendant sa première seconde
  diagnostic();
}

void loop() {
  static unsigned long tCapteurs, tAmbiance, tTic, tAffichage, tTrace;

  uint32_t code;
  while (xQueueReceive(touches, &code, 0)) touche(code);
  if (saisie[0] && millis() - derniereTouche > 5000) saisie[0] = 0;

  if (chaque(tCapteurs, 100)) surveiller();
  if (chaque(tAmbiance, 2500)) lireAmbiance();

  if (delaiMs() && restantMs() == 0) evenement(DELAI_ECOULE);
  if (delaiMs() && chaque(tTic, 1000)) bip(etat == ALERTE ? 2000 : 800, 60);

  if (chaque(tAffichage, 100)) {
    afficherLCD();
    afficherAnneau();
    afficherBarre();
  }
  sons();
  relacherServo();

  if (!serveurLance && WiFi.status() == WL_CONNECTED) demarrerWeb();
  if (serveurLance) serveur.handleClient();

  if (chaque(tTrace, 2000)) {
    Serial.printf("%-8s | PIR %d | %3.0f cm | choc %.2f g | %.0f C %.0f %% | lumiere %d %%\n",
                  NOMS[etat], mouvement, distance, choc, temperature, humidite, lumiere);
  }
  delay(5);  // laisse tourner la tâche infrarouge
}
