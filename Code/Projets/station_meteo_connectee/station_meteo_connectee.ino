// Station météo : BME280, BH1750, capteur de pluie, anémomètre.
// Tableau de bord web sur le Wi-Fi, calibration gardée en mémoire, API JSON.
#include <WiFi.h>
#include <WebServer.h>
#include <Wire.h>
#include <Preferences.h>
#include <HTTPClient.h>
#include <ESPmDNS.h>
#include <ArduinoOTA.h>
#include <Update.h>
#include "config.h"
#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.exemple.h"
#endif
#include "pages.h"
#ifndef OTA_PASSWORD
#define OTA_PASSWORD "change-moi"  // ancien secrets.h : mise à jour par Wi-Fi désactivée
#endif

WebServer serveur(80);
Preferences prefs;

volatile uint32_t impulsions = 0;
volatile uint32_t derniereImpulsion = 0;

struct Mesures {
  float temperature = NAN, humidite = NAN, lux = NAN, pression = NAN, ventKmh = 0;
  int pluieBrute = -1;
  bool pluieDO = false;
} m;

// Pluie : valeur brute plaque sèche et plaque mouillée. Lumière : lux pour 0 % et 100 %.
struct Calibration {
  uint16_t sec = 4095, mouille = 1200;
  float luxMin = 0, luxMax = 20000;
} cal;

uint8_t adresseBH = 0;  // 0 = BH1750 absent
uint8_t adresseBME = 0;  // 0 = BME280 absent
bool bmeHumidite = false;  // false = BMP280 : pas d'humidité
struct {
  uint16_t T1, P1;
  int16_t T2, T3, P2, P3, P4, P5, P6, P7, P8, P9, H2, H4, H5;
  uint8_t H1, H3;
  int8_t H6;
} bme;

void IRAM_ATTR compterVent() {
  uint32_t t = micros();
  if (t - derniereImpulsion > 5000) {  // anti-rebond du contact
    impulsions = impulsions + 1;
    derniereImpulsion = t;
  }
}

bool presentI2C(uint8_t adresse) {
  Wire.beginTransmission(adresse);
  return Wire.endTransmission() == 0;
}

// BH1750 sans librairie : 0x23 si ADDR est libre ou à la masse, 0x5C si ADDR est au 3,3V.
void demarrerBH1750() {
  adresseBH = 0;
  for (uint8_t a : {0x23, 0x5C}) {
    if (presentI2C(a)) {
      adresseBH = a;
      Wire.beginTransmission(a);
      Wire.write(0x10);  // mesure continue, haute résolution
      Wire.endTransmission();
      return;
    }
  }
}

float lireLux() {
  if (!adresseBH || Wire.requestFrom(adresseBH, (uint8_t)2) != 2) return NAN;
  uint16_t brut = Wire.read() << 8;
  brut |= Wire.read();
  return brut / 1.2f;
}

bool lireRegistres(uint8_t adresse, uint8_t registre, uint8_t *buf, uint8_t n) {
  Wire.beginTransmission(adresse);
  Wire.write(registre);
  if (Wire.endTransmission(false) != 0 || Wire.requestFrom(adresse, n) != n) return false;
  for (uint8_t i = 0; i < n; i++) buf[i] = Wire.read();
  return true;
}

// BME280 (ou BMP280) sans librairie : 0x76 si SDO à la masse, 0x77 sinon (défaut du module Waveshare).
void demarrerBME280() {
  adresseBME = 0;
  uint8_t id, c[24], h[7];
  for (uint8_t a : {0x76, 0x77}) {
    if (!lireRegistres(a, 0xD0, &id, 1) || (id != 0x60 && id != 0x58) || !lireRegistres(a, 0x88, c, 24)) continue;
    auto mot = [&](int i) { return (int16_t)(c[i] | c[i + 1] << 8); };
    bme.T1 = mot(0), bme.T2 = mot(2), bme.T3 = mot(4);
    bme.P1 = mot(6), bme.P2 = mot(8), bme.P3 = mot(10), bme.P4 = mot(12), bme.P5 = mot(14);
    bme.P6 = mot(16), bme.P7 = mot(18), bme.P8 = mot(20), bme.P9 = mot(22);
    bmeHumidite = id == 0x60 && lireRegistres(a, 0xA1, &bme.H1, 1) && lireRegistres(a, 0xE1, h, 7);
    if (bmeHumidite) {
      bme.H2 = (int16_t)(h[0] | h[1] << 8);
      bme.H3 = h[2];
      bme.H4 = (int16_t)((int8_t)h[3] * 16 | (h[4] & 0x0F));
      bme.H5 = (int16_t)((int8_t)h[5] * 16 | h[4] >> 4);
      bme.H6 = (int8_t)h[6];
    }
    // En écriture I2C, le BME280 attend des paires registre/valeur. Après un appui sur EN il reste
    // en mode continu, où une écriture de 0xF5 peut être ignorée : on le remet en veille d'abord.
    const uint8_t reglages[][2] = {
        {0xF4, 0x00},   // veille
        {0xF5, 0xA0},   // une mesure par seconde, sans filtre
        {0xF2, 0x01},   // humidité x1, prise en compte à l'écriture de 0xF4
        {0xF4, 0x27}};  // température et pression x1, mode continu
    for (auto &r : reglages) {
      Wire.beginTransmission(a);
      Wire.write(r[0]);
      Wire.write(r[1]);
      Wire.endTransmission();
    }
    adresseBME = a;
    return;
  }
}

// Formules de compensation de la fiche technique Bosch (version en virgule flottante).
// Remplit m.pression (hPa) ; renvoie false si le capteur ne répond pas.
bool lireBME280(float &temperature, float &humidite) {
  uint8_t d[8];
  if (!adresseBME || !lireRegistres(adresseBME, 0xF7, d, bmeHumidite ? 8 : 6)) return false;
  int32_t brutP = (int32_t)d[0] << 12 | d[1] << 4 | d[2] >> 4;
  int32_t brutT = (int32_t)d[3] << 12 | d[4] << 4 | d[5] >> 4;
  double v1 = (brutT / 16384.0 - bme.T1 / 1024.0) * bme.T2;
  double v2 = brutT / 131072.0 - bme.T1 / 8192.0;
  double tFine = v1 + v2 * v2 * bme.T3;
  temperature = tFine / 5120.0;

  v1 = tFine / 2.0 - 64000.0;
  v2 = v1 * v1 * bme.P6 / 32768.0 + v1 * bme.P5 * 2.0;
  v2 = v2 / 4.0 + bme.P4 * 65536.0;
  v1 = (bme.P3 * v1 * v1 / 524288.0 + bme.P2 * v1) / 524288.0;
  v1 = (1.0 + v1 / 32768.0) * bme.P1;
  if (v1 == 0) return false;
  double p = (1048576.0 - brutP - v2 / 4096.0) * 6250.0 / v1;
  p += (bme.P9 * p * p / 2147483648.0 + p * bme.P8 / 32768.0 + bme.P7) / 16.0;
  m.pression = p / 100.0;

  humidite = NAN;
  if (bmeHumidite) {
    double h = tFine - 76800.0;
    h = ((d[6] << 8 | d[7]) - (bme.H4 * 64.0 + bme.H5 / 16384.0 * h)) *
        (bme.H2 / 65536.0 * (1.0 + bme.H6 / 67108864.0 * h * (1.0 + bme.H3 / 67108864.0 * h)));
    h *= 1.0 - bme.H1 * h / 524288.0;
    humidite = constrain(h, 0.0, 100.0);
  }
  return true;
}

int lirePluie() {
  digitalWrite(PIN_PLUIE_VCC, HIGH);
  delay(20);
  long somme = 0;
  for (int i = 0; i < 16; i++) somme += analogRead(PIN_PLUIE_AO);
  m.pluieDO = digitalRead(PIN_PLUIE_DO) == LOW;
  digitalWrite(PIN_PLUIE_VCC, LOW);
  return somme / 16;
}

float pourcent(float v, float zero, float cent) {
  if (isnan(v) || zero == cent) return NAN;
  return constrain(100.0f * (v - zero) / (cent - zero), 0.0f, 100.0f);
}

void mesurer(uint32_t duree) {
  if (!adresseBME) demarrerBME280();
  float t = NAN, h = NAN;
  if (!lireBME280(t, h)) adresseBME = 0, m.pression = NAN;
  m.temperature = t;
  m.humidite = h;
  if (!adresseBH) demarrerBH1750();
  m.lux = lireLux();
  if (isnan(m.lux)) adresseBH = 0;
  m.pluieBrute = lirePluie();
  noInterrupts();
  uint32_t n = impulsions;
  impulsions = 0;
  interrupts();
  m.ventKmh = n * 1000.0f / duree * KMH_PAR_HZ;
}

String nombre(float v, int decimales = 1) { return isnan(v) ? String("null") : String(v, decimales); }

String mesuresJson() {
  float pluiePct = m.pluieBrute < 0 ? NAN : pourcent(m.pluieBrute, cal.sec, cal.mouille);
  String j = "{";
  j += "\"temperature\":" + nombre(m.temperature);
  j += ",\"humidite\":" + nombre(m.humidite, 0);
  j += ",\"lux\":" + nombre(m.lux, 0);
  j += ",\"lumiere_pct\":" + nombre(pourcent(m.lux, cal.luxMin, cal.luxMax), 0);
  j += ",\"pluie_brute\":" + String(m.pluieBrute);
  j += ",\"pluie_pct\":" + nombre(pluiePct, 0);
  j += ",\"pluie\":" + String(m.pluieDO || pluiePct >= SEUIL_PLUIE_PCT ? "true" : "false");
  j += ",\"pression\":" + nombre(m.pression);
  j += ",\"vent_kmh\":" + nombre(m.ventKmh);
  j += ",\"bh1750\":" + String(adresseBH ? "true" : "false");
  j += ",\"bme280\":" + String(adresseBME ? "true" : "false");
  j += ",\"depuis_s\":" + String(millis() / 1000);
  j += ",\"ip\":\"" + (WiFi.getMode() == WIFI_AP ? WiFi.softAPIP() : WiFi.localIP()).toString() + "\"";
  j += "}";
  return j;
}

void envoyerMesures() {
  serveur.sendHeader("Cache-Control", "no-store");
  serveur.send(200, "application/json", mesuresJson());
}

// Pousse les mesures vers le webhook Home Assistant du homelab (réseau local seulement).
void envoyerHomeAssistant() {
  static uint8_t echecs = 0;
  if (WiFi.status() != WL_CONNECTED) return;
  HTTPClient http;
  http.setConnectTimeout(1000);  // Home Assistant éteint : ne pas figer la page plus d'une seconde
  http.setTimeout(2000);
  if (!http.begin(HA_WEBHOOK_URL)) return;
  http.addHeader("Content-Type", "application/json");
  int code = http.POST(mesuresJson());
  http.end();
  if (code != 200) Serial.printf("Home Assistant : réponse %d\n", code);
  // Liaison annoncée connectée mais muette : code négatif = aucune réponse du réseau.
  echecs = code < 0 ? echecs + 1 : 0;
  if (echecs >= 10) {
    echecs = 0;
    WiFi.reconnect();
  }
}

void envoyerCalibration() {
  String j = "{\"sec\":" + String(cal.sec) + ",\"mouille\":" + String(cal.mouille) +
             ",\"lux_min\":" + nombre(cal.luxMin, 0) + ",\"lux_max\":" + nombre(cal.luxMax, 0) + "}";
  serveur.sendHeader("Cache-Control", "no-store");
  serveur.send(200, "application/json", j);
}

// POST /api/calibration : capture=sec|mouille|lux_min|lux_max prend la mesure du moment,
// ou sec=, mouille=, lux_min=, lux_max= fixent une valeur à la main.
void recevoirCalibration() {
  String c = serveur.arg("capture");
  if (c == "sec") cal.sec = lirePluie();
  else if (c == "mouille") cal.mouille = lirePluie();
  else if (c == "lux_min" && !isnan(m.lux)) cal.luxMin = m.lux;
  else if (c == "lux_max" && !isnan(m.lux)) cal.luxMax = m.lux;
  if (serveur.hasArg("sec")) cal.sec = constrain(serveur.arg("sec").toInt(), 0, 4095);
  if (serveur.hasArg("mouille")) cal.mouille = constrain(serveur.arg("mouille").toInt(), 0, 4095);
  if (serveur.hasArg("lux_min")) cal.luxMin = max(0.0f, serveur.arg("lux_min").toFloat());
  if (serveur.hasArg("lux_max")) cal.luxMax = max(0.0f, serveur.arg("lux_max").toFloat());
  prefs.putBytes("cal", &cal, sizeof(cal));
  envoyerCalibration();
}

bool majAutorisee() { return strcmp(OTA_PASSWORD, "change-moi") != 0; }

// L'origine doit être la station elle-même : une autre page web ne peut pas envoyer un firmware
// avec le mot de passe que le navigateur a gardé.
bool majIdentifiee() {
  String origine = serveur.header("Origin");
  if (origine.length() && origine != "http://" + serveur.hostHeader()) return false;
  return majAutorisee() && serveur.authenticate("admin", OTA_PASSWORD);
}

bool majReussie = false;

// Page /update : envoyer un .bin exporté par Arduino IDE (Croquis > Exporter les binaires compilés).
void installerPageMiseAJour() {
  serveur.on("/update", HTTP_GET, [] {
    if (!majIdentifiee()) return serveur.requestAuthentication();
    serveur.send_P(200, "text/html; charset=utf-8", PAGE_MAJ);
  });
  serveur.on(
      "/update", HTTP_POST,
      [] {
        if (!majIdentifiee()) return serveur.requestAuthentication();
        serveur.send(majReussie ? 200 : 500, "text/plain; charset=utf-8", majReussie ? "Mise à jour installée, la station redémarre." : "Échec de la mise à jour.");
        if (majReussie) {
          delay(500);
          ESP.restart();
        }
      },
      [] {
        static bool enCours = false;
        HTTPUpload &u = serveur.upload();
        if (u.status == UPLOAD_FILE_START) {
          majReussie = false;
          enCours = majIdentifiee() && Update.begin(UPDATE_SIZE_UNKNOWN);
        } else if (u.status == UPLOAD_FILE_WRITE && enCours) {
          Update.write(u.buf, u.currentSize);
        } else if (u.status == UPLOAD_FILE_END && enCours) {
          majReussie = Update.end(true);
          enCours = false;
        } else if (u.status == UPLOAD_FILE_ABORTED && enCours) {
          Update.abort();
          enCours = false;
        }
      });
  static const char *entetes[] = {"Origin"};
  serveur.collectHeaders(entetes, 1);
}

void demarrerWiFi() {
  if (strcmp(WIFI_SSID, "ton-reseau") != 0) {
    WiFi.mode(WIFI_STA);
    WiFi.setHostname(NOM_RESEAU);
    WiFi.setAutoReconnect(true);
    WiFi.setSleep(false);  // la veille radio fait perdre des paquets quand le signal est faible
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    Serial.print("Wi-Fi");
    for (int i = 0; i < 30 && WiFi.status() != WL_CONNECTED; i++) {
      delay(500);
      Serial.print('.');
    }
    Serial.println();
    if (WiFi.status() == WL_CONNECTED) {
      if (majAutorisee()) {
        ArduinoOTA.setHostname(NOM_RESEAU);  // démarre aussi le mDNS : port réseau visible dans Arduino IDE
        ArduinoOTA.setPassword(OTA_PASSWORD);
        ArduinoOTA.onStart([] { Serial.println("Mise à jour par Wi-Fi..."); });
        ArduinoOTA.begin();
      } else {
        MDNS.begin(NOM_RESEAU);
      }
      MDNS.addService("http", "tcp", 80);
      Serial.println("Tableau de bord : http://" + WiFi.localIP().toString() + "  ou  http://" NOM_RESEAU ".local");
      return;
    }
  }
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASSWORD);
  Serial.println("Point d'accès " AP_SSID ", tableau de bord : http://" + WiFi.softAPIP().toString());
}

// Sans Wi-Fi depuis 5 min (coupure, Livebox lente au retour du courant) : redémarrer pour réessayer,
// sauf si quelqu'un utilise le point d'accès de secours.
void surveillerWiFi() {
  static uint32_t dernierOk = 0, dernierEssai = 0;
  if (strcmp(WIFI_SSID, "ton-reseau") == 0) return;
  uint32_t t = millis();
  if (WiFi.status() == WL_CONNECTED || (WiFi.getMode() == WIFI_AP && WiFi.softAPgetStationNum() > 0)) {
    dernierOk = t;
    return;
  }
  if (t - dernierOk >= 300000) ESP.restart();
  if (WiFi.getMode() == WIFI_STA && t - dernierOk >= 30000 && t - dernierEssai >= 30000) {
    dernierEssai = t;
    WiFi.reconnect();
  }
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\nStation météo");

  pinMode(PIN_BH_ADDR, OUTPUT);
  digitalWrite(PIN_BH_ADDR, LOW);
  pinMode(PIN_BH_VCC, OUTPUT);
  digitalWrite(PIN_BH_VCC, HIGH);
  pinMode(PIN_PLUIE_GND, OUTPUT);
  digitalWrite(PIN_PLUIE_GND, LOW);
  pinMode(PIN_PLUIE_VCC, OUTPUT);
  digitalWrite(PIN_PLUIE_VCC, LOW);
  pinMode(PIN_PLUIE_DO, INPUT);
  delay(20);

  // Un module I2C branché tire SDA et SCL au 3,3V : une ligne à 0 ici = fil débranché ou mal placé.
  pinMode(PIN_SDA, INPUT_PULLDOWN);
  pinMode(PIN_SCL, INPUT_PULLDOWN);
  delay(5);
  Serial.printf("Lignes I2C : SDA=%d SCL=%d (1 = reliée à un module)\n", digitalRead(PIN_SDA), digitalRead(PIN_SCL));
  pinMode(PIN_SDA, INPUT_PULLUP);
  pinMode(PIN_SCL, INPUT_PULLUP);
  delay(5);
  Serial.printf("Avec rappel au 3,3V : SDA=%d SCL=%d (0 = touche une masse)\n", digitalRead(PIN_SDA), digitalRead(PIN_SCL));
  Wire.begin(PIN_SDA, PIN_SCL);
  Serial.print("I2C :");
  for (uint8_t a = 1; a < 127; a++)
    if (presentI2C(a)) Serial.printf(" 0x%02X", a);
  Serial.println("  (BH1750 = 0x23 ou 0x5C, BME280 = 0x76 ou 0x77)");
  demarrerBH1750();
  Serial.println(adresseBH ? "BH1750 : OK" : "BH1750 : absent, vérifie SDA 19, SCL 18, VCC et GND");
  demarrerBME280();
  Serial.println(!adresseBME ? "BME280 : absent, vérifie SDA 19, SCL 18, VCC et GND" : bmeHumidite ? "BME280 : OK" : "BMP280 : OK, mais sans humidité");

  pinMode(PIN_VENT, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(PIN_VENT), compterVent, FALLING);

  prefs.begin("meteo");
  if (prefs.getBytesLength("cal") == sizeof(cal)) prefs.getBytes("cal", &cal, sizeof(cal));

  demarrerWiFi();
  serveur.on("/", [] { serveur.send_P(200, "text/html; charset=utf-8", PAGE_TABLEAU); });
  installerPageMiseAJour();
  serveur.on("/api/mesures", envoyerMesures);
  serveur.on("/api/calibration", HTTP_GET, envoyerCalibration);
  serveur.on("/api/calibration", HTTP_POST, recevoirCalibration);
  serveur.onNotFound([] { serveur.send(404, "text/plain", "introuvable"); });
  serveur.begin();
}

void loop() {
  static uint32_t dernier = 0, dernierEnvoi = 0;
  serveur.handleClient();
  ArduinoOTA.handle();
  surveillerWiFi();
  if (millis() - dernierEnvoi >= ENVOI_HA_MS) {
    dernierEnvoi = millis();
    envoyerHomeAssistant();
  }
  uint32_t duree = millis() - dernier;
  if (duree >= PERIODE_MS) {
    dernier = millis();
    mesurer(duree);
    Serial.printf("T=%.1f C  H=%.0f %%  L=%.0f lux  P=%.1f hPa  pluie=%d (%d)  vent=%.1f km/h\n",
                  m.temperature, m.humidite, m.lux, m.pression, m.pluieDO, m.pluieBrute, m.ventKmh);
  }
}
