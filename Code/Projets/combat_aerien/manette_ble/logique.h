#pragma once
#include <math.h>
#include <stdint.h>

const float DEGRES_PAR_RADIAN = 57.29578f;

// Angles donnés par la gravité seule : justes au repos, bruités dès que la main bouge.
inline float roulisAccel(float ay, float az) { return atan2f(ay, az) * DEGRES_PAR_RADIAN; }
inline float tangageAccel(float ax, float ay, float az) { return atan2f(-ax, sqrtf(ay * ay + az * az)) * DEGRES_PAR_RADIAN; }

// Filtre complémentaire : le gyroscope suit les mouvements rapides,
// l'accéléromètre corrige lentement la dérive du gyroscope.
inline float filtreComplementaire(float angle, float vitesseDegS, float angleAccel, float dt, float alpha = 0.98f) {
  return alpha * (angle + vitesseDegS * dt) + (1 - alpha) * angleAccel;
}

// Écart au neutre -> commande de -1 à 1, nulle dans la zone morte, saturée au-delà de pleineEchelle.
inline float versCommande(float ecart, float zoneMorte, float pleineEchelle) {
  float a = fabsf(ecart);
  if (!(a > zoneMorte) || !(pleineEchelle > zoneMorte)) return 0;
  float t = (a - zoneMorte) / (pleineEchelle - zoneMorte);
  if (t > 1) t = 1;
  return ecart < 0 ? -t : t;
}

// Même commande en axe de manette, de -127 à 127.
inline int8_t versAxe(float ecart, float zoneMorte, float pleineEchelle) {
  return (int8_t)lroundf(127 * versCommande(ecart, zoneMorte, pleineEchelle));
}
