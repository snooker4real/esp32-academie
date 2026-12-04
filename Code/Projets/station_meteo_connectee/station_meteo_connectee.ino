// Station météo : BH1750, DHT11, capteur de pluie, anémomètre. Page web sur le Wi-Fi.
#include <WiFi.h>
#include <WebServer.h>
#include <Wire.h>
#include "DHTesp.h"
#include "config.h"
#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.exemple.h"
#endif

WebServer serveur(80);
DHTesp dht;
volatile uint32_t impulsions = 0;
volatile uint32_t derniereImpulsion = 0;

float temperature = NAN, humidite = NAN, lux = NAN, ventKmh = 0;
int pluieBrute = 4095;
bool pluie = false;

void IRAM_ATTR compterVent() {
  uint32_t t = micros();
  if (t - derniereImpulsion > 5000) {  // anti-rebond du contact
    impulsions = impulsions + 1;
    derniereImpulsion = t;
  }
}

// BH1750 sans librairie : adresse 0x23 (broche ADDR à la masse ou libre)
float lireLux() {
  if (Wire.requestFrom(0x23, 2) != 2) return NAN;
  uint16_t brut = Wire.read() << 8;
  brut |= Wire.read();
  return brut / 1.2f;
}

void demarrerBH1750() {
  Wire.beginTransmission(0x23);
  Wire.write(0x10);  // mesure continue, haute résolution
  Wire.endTransmission();
}

void mesurer(uint32_t duree) {
  TempAndHumidity m = dht.getTempAndHumidity();
  if (dht.getStatus() == DHTesp::ERROR_NONE) {  // sinon on garde la dernière bonne valeur
    temperature = m.temperature;
    humidite = m.humidity;
  }
  lux = lireLux();
  if (isnan(lux)) demarrerBH1750();
  pluieBrute = analogRead(PIN_PLUIE_AO);
  pluie = digitalRead(PIN_PLUIE_DO) == LOW;
  noInterrupts();
  uint32_t n = impulsions;
  impulsions = 0;
  interrupts();
  ventKmh = n * 1000.0f / duree * KMH_PAR_HZ;
}

String nombre(float v) { return isnan(v) ? String("--") : String(v, 1); }

void page() {
  String h = F("<!doctype html><html lang=fr><meta charset=utf-8><meta name=viewport content='width=device-width'>"
               "<meta http-equiv=refresh content=5><title>Station meteo</title>"
               "<body style='font-family:sans-serif;background:#0f172a;color:#e2e8f0;padding:24px'><h1>Station m&eacute;t&eacute;o</h1>");
  h += "<p>Temp&eacute;rature : " + nombre(temperature) + " &deg;C</p>";
  h += "<p>Humidit&eacute; : " + nombre(humidite) + " %</p>";
  h += "<p>Luminosit&eacute; : " + nombre(lux) + " lux</p>";
  h += "<p>Pluie : " + String(pluie ? "oui" : "non") + " (brut " + String(pluieBrute) + ")</p>";
  h += "<p>Vent : " + nombre(ventKmh) + " km/h</p>";
  serveur.send(200, "text/html", h);
}

void setup() {
  Serial.begin(115200);
  Wire.begin(PIN_SDA, PIN_SCL);
  demarrerBH1750();
  dht.setup(PIN_DHT, DHTesp::DHT11);
  pinMode(PIN_PLUIE_DO, INPUT);
  pinMode(PIN_VENT, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(PIN_VENT), compterVent, FALLING);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);  // la station mesure même sans Wi-Fi
  serveur.on("/", page);
  serveur.begin();
}

void loop() {
  static uint32_t dernier = 0;
  static bool annonce = false;
  serveur.handleClient();
  if (!annonce && WiFi.status() == WL_CONNECTED) {
    Serial.println("Page : http://" + WiFi.localIP().toString());
    annonce = true;
  }
  uint32_t duree = millis() - dernier;
  if (duree >= PERIODE_MS) {
    dernier = millis();
    mesurer(duree);
    Serial.printf("T=%.1f C  H=%.0f %%  L=%.0f lux  pluie=%d (%d)  vent=%.1f km/h\n",
                  temperature, humidite, lux, pluie, pluieBrute, ventKmh);
  }
}
