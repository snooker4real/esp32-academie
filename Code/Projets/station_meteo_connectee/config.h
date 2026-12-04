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
