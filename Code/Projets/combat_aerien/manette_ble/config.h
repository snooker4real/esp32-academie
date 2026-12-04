#pragma once

// Broches (les mêmes que le tableau de câblage de la fiche du projet)
#define PIN_SDA 13
#define PIN_SCL 14
#define PIN_BOUTON_A 23
#define PIN_BOUTON_B 22
#define PIN_BOUTON_C 21
#define PIN_BOUTON_D 19
#define PIN_LED 18
// Bouton BOOT de la carte, déjà soudé : il compte comme le bouton A. Rien à câbler.
#define BOUTON_BOOT 0

// Nom affiché dans les réglages Bluetooth de l'ordinateur ou du téléphone.
#define NOM_BLUETOOTH "Manette ESP32"

// Inclinaison (en degrés) qui met l'axe à fond, et zone morte autour du neutre.
#define ANGLE_MAX 35.0f
#define ZONE_MORTE_ANGLE 3.0f

// Si l'avion part du mauvais côté : mets -1. Si gauche-droite et avant-arrière
// sont échangés (module MPU6050 tourné d'un quart de tour) : mets 1.
#define SENS_X -1
#define SENS_Y 1
#define ECHANGER_AXES 0

// Bouton D tenu ce temps-là : la position actuelle devient le neutre.
#define APPUI_LONG_MS 1000
// Un rapport toutes les 10 ms au plus (100 par seconde).
#define PERIODE_MS 10
