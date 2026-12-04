// Test sur l'ordinateur, sans carte :
//   c++ -std=c++17 test/test_logique.cpp -o /tmp/test_logique && /tmp/test_logique
#include <cassert>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include "../logique.h"

int main() {
  assert(etatSuivant(DESARME, CODE_VALIDE) == ARMEMENT);
  assert(etatSuivant(ARMEMENT, DELAI_ECOULE) == ARME);
  assert(etatSuivant(ARME, INTRUSION) == ALERTE);
  assert(etatSuivant(ALERTE, DELAI_ECOULE) == ALARME);
  for (Etat e : {ARMEMENT, ARME, ALERTE, ALARME}) assert(etatSuivant(e, CODE_VALIDE) == DESARME);
  for (Etat e : {DESARME, ARMEMENT, ALERTE, ALARME}) assert(etatSuivant(e, INTRUSION) == e);
  for (Etat e : {DESARME, ARME, ALARME}) assert(etatSuivant(e, DELAI_ECOULE) == e);

  Verrou v;
  assert(verifierCode(v, "1234", "1234", 0, 3, 1000));
  assert(!verifierCode(v, "123", "1234", 0, 3, 1000));
  assert(!verifierCode(v, "12345", "1234", 0, 3, 1000));
  assert(!verifierCode(v, "", "1234", 0, 3, 1000));
  assert(estBloque(v, 10, 1000));
  assert(!verifierCode(v, "1234", "1234", 999, 3, 1000));
  assert(verifierCode(v, "1234", "1234", 1000, 3, 1000));
  assert(!verifierCode(v, "0000", "1234", 2000, 3, 1000));
  assert(verifierCode(v, "1234", "1234", 2000, 3, 1000));
  assert(v.erreurs == 0);

  Verrou w;
  for (int i = 0; i < 3; i++) verifierCode(w, "0", "1", 0xFFFFFF00UL, 3, 1000);
  assert(estBloque(w, 0xFFFFFFF0UL, 1000));
  assert(!estBloque(w, 0x000002F0UL, 1000));

  assert(ledsBarre(10, 10) == 8 && ledsBarre(0.1f, 10) == 1 && ledsBarre(5, 10) == 4);
  assert(ledsBarre(0, 10) == 0 && ledsBarre(-3, 10) == 0 && ledsBarre(99, 10) == 8);
  assert(ledsBarre(NAN, 10) == 0);

  puts("logique.h : tout passe");
}
