// Station météo : DHT11, BH1750, capteur de pluie, anémomètre.
// Tableau de bord web sur le Wi-Fi, calibration gardée en mémoire, API JSON.
#include <WiFi.h>
#include <WebServer.h>
#include <Wire.h>
#include <Preferences.h>
#include <HTTPClient.h>
#include <ESPmDNS.h>
#include "DHTesp.h"
#include "config.h"
#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.exemple.h"
#endif
#include "pages.h"

WebServer serveur(80);
DHTesp dht;
Preferences prefs;

volatile uint32_t impulsions = 0;
volatile uint32_t derniereImpulsion = 0;

struct Mesures {
  float temperature = NAN, humidite = NAN, lux = NAN, ventKmh = 0;
  int pluieBrute = -1;
  bool pluieDO = false;
} m;

// Pluie : valeur brute plaque sèche et plaque mouillée. Lumière : lux pour 0 % et 100 %.
struct Calibration {
  uint16_t sec = 4095, mouille = 1200;
  float luxMin = 0, luxMax = 20000;
} cal;

uint8_t adresseBH = 0;  // 0 = BH1750 absent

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

int lirePluie() {
  long somme = 0;
  for (int i = 0; i < 16; i++) somme += analogRead(PIN_PLUIE_AO);
  return somme / 16;
}

float pourcent(float v, float zero, float cent) {
  if (isnan(v) || zero == cent) return NAN;
  return constrain(100.0f * (v - zero) / (cent - zero), 0.0f, 100.0f);
}

void mesurer(uint32_t duree) {
  TempAndHumidity th = dht.getTempAndHumidity();
  if (dht.getStatus() == DHTesp::ERROR_NONE) {  // sinon on garde la dernière bonne valeur
    m.temperature = th.temperature;
    m.humidite = th.humidity;
  }
  if (!adresseBH) demarrerBH1750();
  m.lux = lireLux();
  if (isnan(m.lux)) adresseBH = 0;
  m.pluieBrute = lirePluie();
  m.pluieDO = digitalRead(PIN_PLUIE_DO) == LOW;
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
  j += ",\"vent_kmh\":" + nombre(m.ventKmh);
  j += ",\"bh1750\":" + String(adresseBH ? "true" : "false");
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
  if (WiFi.status() != WL_CONNECTED) return;
  HTTPClient http;
  http.setConnectTimeout(1000);  // Home Assistant éteint : ne pas figer la page plus d'une seconde
  http.setTimeout(2000);
  if (!http.begin(HA_WEBHOOK_URL)) return;
  http.addHeader("Content-Type", "application/json");
  int code = http.POST(mesuresJson());
  http.end();
  if (code != 200) Serial.printf("Home Assistant : réponse %d\n", code);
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

void demarrerWiFi() {
  if (strcmp(WIFI_SSID, "ton-reseau") != 0) {
    WiFi.mode(WIFI_STA);
    WiFi.setHostname(NOM_RESEAU);
    WiFi.setAutoReconnect(true);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    Serial.print("Wi-Fi");
    for (int i = 0; i < 30 && WiFi.status() != WL_CONNECTED; i++) {
      delay(500);
      Serial.print('.');
    }
    Serial.println();
    if (WiFi.status() == WL_CONNECTED) {
      MDNS.begin(NOM_RESEAU);
      MDNS.addService("http", "tcp", 80);
      Serial.println("Tableau de bord : http://" + WiFi.localIP().toString() + "  ou  http://" NOM_RESEAU ".local");
      return;
    }
  }
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASSWORD);
  Serial.println("Point d'accès " AP_SSID ", tableau de bord : http://" + WiFi.softAPIP().toString());
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\nStation météo");

  Wire.begin(PIN_SDA, PIN_SCL);
  Serial.print("I2C :");
  for (uint8_t a = 1; a < 127; a++)
    if (presentI2C(a)) Serial.printf(" 0x%02X", a);
  Serial.println("  (BH1750 = 0x23 ou 0x5C, BME280 = 0x76 ou 0x77)");
  demarrerBH1750();
  Serial.println(adresseBH ? "BH1750 : OK" : "BH1750 : absent, vérifie SDA 21, SCL 22, VCC et GND");

  dht.setup(PIN_DHT, DHTesp::DHT11);
  pinMode(PIN_PLUIE_DO, INPUT);
  pinMode(PIN_VENT, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(PIN_VENT), compterVent, FALLING);

  prefs.begin("meteo");
  if (prefs.getBytesLength("cal") == sizeof(cal)) prefs.getBytes("cal", &cal, sizeof(cal));

  demarrerWiFi();
  serveur.on("/", [] { serveur.send_P(200, "text/html; charset=utf-8", PAGE_TABLEAU); });
  serveur.on("/api/mesures", envoyerMesures);
  serveur.on("/api/calibration", HTTP_GET, envoyerCalibration);
  serveur.on("/api/calibration", HTTP_POST, recevoirCalibration);
  serveur.onNotFound([] { serveur.send(404, "text/plain", "introuvable"); });
  serveur.begin();
}

void loop() {
  static uint32_t dernier = 0, dernierEnvoi = 0;
  serveur.handleClient();
  if (millis() - dernierEnvoi >= ENVOI_HA_MS) {
    dernierEnvoi = millis();
    envoyerHomeAssistant();
  }
  uint32_t duree = millis() - dernier;
  if (duree >= PERIODE_MS) {
    dernier = millis();
    mesurer(duree);
    Serial.printf("T=%.1f C  H=%.0f %%  L=%.0f lux  pluie=%d (%d)  vent=%.1f km/h\n",
                  m.temperature, m.humidite, m.lux, m.pluieDO, m.pluieBrute, m.ventKmh);
  }
}
