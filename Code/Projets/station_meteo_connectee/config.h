#pragma once

// Broches (les mêmes que le tableau de câblage de la fiche du projet)
#define PIN_SDA 21
#define PIN_SCL 22
#define PIN_DHT 4
#define PIN_PLUIE_AO 34
#define PIN_PLUIE_DO 27
#define PIN_VENT 33

// 1 fermeture de contact par seconde = 2,4 km/h (anémomètre WH-SP-WS01)
#define KMH_PAR_HZ 2.4f
#define PERIODE_MS 3000

// Pluie annoncée au-delà de ce pourcentage de plaque mouillée (après calibration)
#define SEUIL_PLUIE_PCT 30
// Point d'accès ouvert par la station quand elle ne trouve pas ton Wi-Fi
#define AP_SSID "Station-Meteo"
// Nom sur le réseau : http://station-meteo.local
#define NOM_RESEAU "station-meteo"
// Home Assistant du homelab (Dell, 192.168.1.31) : mesures poussées toutes les 30 s
#define HA_WEBHOOK_URL "http://192.168.1.31:8123/api/webhook/station-meteo"
#define ENVOI_HA_MS 30000
