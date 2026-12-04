// Test sur l'ordinateur, sans carte :
//   c++ -std=c++17 test/test_logique.cpp -o /tmp/test_logique && /tmp/test_logique
#include <cassert>
#include <cmath>
#include <cstdio>
#include "../logique.h"

static bool proche(float a, float b, float tol = 0.01f) { return std::fabs(a - b) < tol; }

int main() {
  assert(proche(roulisAccel(0, 1), 0));
  assert(proche(roulisAccel(1, 0), 90));
  assert(proche(roulisAccel(1, 1), 45));
  assert(proche(tangageAccel(0, 0, 1), 0));
  assert(proche(tangageAccel(-1, 0, 0), 90));

  float angle = 0;
  for (int i = 0; i < 500; i++) angle = filtreComplementaire(angle, 0, 20, 0.01f);
  assert(proche(angle, 20, 0.1f));
  angle = filtreComplementaire(0, 100, 0, 0.01f);
  assert(proche(angle, 0.98f));

  assert(versAxe(0, 3, 35) == 0);
  assert(versAxe(3, 3, 35) == 0);
  assert(versAxe(-2.9f, 3, 35) == 0);
  assert(versAxe(35, 3, 35) == 127);
  assert(versAxe(90, 3, 35) == 127);
  assert(versAxe(-90, 3, 35) == -127);
  assert(versAxe(19, 3, 35) == 64);
  assert(versAxe(-19, 3, 35) == -64);
  assert(versAxe(NAN, 3, 35) == 0);
  assert(versAxe(10, 3, 3) == 0);

  std::puts("logique : ok");
}
