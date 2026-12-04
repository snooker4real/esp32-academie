#pragma once
#include <string.h>

enum Etat { DESARME, ARMEMENT, ARME, ALERTE, ALARME };
enum Evenement { CODE_VALIDE, INTRUSION, DELAI_ECOULE };

inline Etat etatSuivant(Etat etat, Evenement evenement) {
  switch (evenement) {
    case CODE_VALIDE:  return etat == DESARME ? ARMEMENT : DESARME;
    case INTRUSION:    return etat == ARME ? ALERTE : etat;
    case DELAI_ECOULE: return etat == ARMEMENT ? ARME : etat == ALERTE ? ALARME : etat;
  }
  return etat;
}

struct Verrou {
  int erreurs = 0;
  bool bloque = false;
  unsigned long debut = 0;
};

inline bool estBloque(Verrou &v, unsigned long maintenant, unsigned long blocageMs) {
  if (v.bloque && maintenant - v.debut >= blocageMs) v = Verrou();
  return v.bloque;
}

inline bool verifierCode(Verrou &v, const char *saisi, const char *attendu,
                         unsigned long maintenant, int essaisMax, unsigned long blocageMs) {
  if (estBloque(v, maintenant, blocageMs)) return false;
  if (strcmp(saisi, attendu) == 0) {
    v = Verrou();
    return true;
  }
  if (++v.erreurs >= essaisMax) {
    v.bloque = true;
    v.debut = maintenant;
  }
  return false;
}

inline int ledsBarre(float valeur, float maximum) {
  if (!(valeur > 0)) return 0;
  int n = (int)(valeur * 8 / maximum + 0.999f);
  return n > 8 ? 8 : n;
}
