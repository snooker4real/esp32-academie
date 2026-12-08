#pragma once

// Broches (les mêmes que le tableau de câblage de la fiche du projet)
// Montage resserré : les modules se plantent dans les colonnes de l'ESP32, sans fil volant.
#define PIN_SDA 19
#define PIN_SCL 18
#define PIN_BH_VCC 5     // BH1750 alimenté par un GPIO (0,2 mA)
#define PIN_BH_ADDR 21   // à 0 V : adresse 0x23
#define PIN_PLUIE_AO 34
#define PIN_PLUIE_DO 35
#define PIN_PLUIE_GND 32
#define PIN_PLUIE_VCC 33 // allumé seulement pendant la mesure : la plaque s'use moins
#define PIN_VENT 23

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
#ifndef HA_WEBHOOK_URL
#define HA_WEBHOOK_URL "http://192.168.1.31:8123/api/webhook/VOTRE_WEBHOOK_ID"
#endif
#define ENVOI_HA_MS 30000
