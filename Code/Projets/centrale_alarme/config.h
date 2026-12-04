#pragma once

// Broches (les mêmes que le tableau de câblage de la fiche du projet)
#define PIN_SDA 13
#define PIN_SCL 14
#define PIN_PIR 27
#define PIN_LUMIERE 34
#define PIN_TRIG 32
#define PIN_ECHO 33
#define PIN_IR 35
#define PIN_DHT 18
#define PIN_BUZZER 19
#define PIN_ANNEAU 23
#define PIN_RELAIS 25
#define PIN_SERVO 26
#define PIN_595_DATA 4
#define PIN_595_LATCH 21
#define PIN_595_CLOCK 22

#define DELAI_SORTIE_S 10
#define DELAI_ENTREE_S 10
#define ESSAIS_MAX 5
#define BLOCAGE_S 60

// Réglages de détection. Pour couper un détecteur : distance à 0, choc à 99.
#define SEUIL_DISTANCE_CM 50
#define DISTANCE_MAX_CM 200
#define SEUIL_CHOC_G 0.25

#define ANGLE_OUVERT 0
#define ANGLE_FERME 90
#define LUMINOSITE_ANNEAU 20

// Touches 0 à 9 de la télécommande du kit. Si une touche ne répond pas, lis son code
// dans le moniteur série ("Touche infrarouge : 0x...") et remplace-le ici.
const uint32_t CODES_IR[10] = {
  0xFF6897, 0xFF30CF, 0xFF18E7, 0xFF7A85, 0xFF10EF,
  0xFF38C7, 0xFF5AA5, 0xFF42BD, 0xFF4AB5, 0xFF52AD
};

// Pour ne jamais publier tes identifiants ni ton code : crée secrets.h à côté de ce fichier avec
// ces #define à tes valeurs (WIFI_SSID, WIFI_PASSWORD, CODE_ALARME). Sans Wi-Fi, l'alarme marche quand même.
#if __has_include("secrets.h")
#include "secrets.h"
#endif
#ifndef WIFI_SSID
#define WIFI_SSID "VOTRE_WIFI"
#define WIFI_PASSWORD "VOTRE_MOT_DE_PASSE"
#endif
#ifndef CODE_ALARME
#define CODE_ALARME "1234"
#endif
