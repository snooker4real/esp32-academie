/*
  Bras robotique 5 DOF MakerWorld 2911009, adaptation ESP32-WROOM.

  Sécurité : les sorties restent désactivées au démarrage. Il faut envoyer
  ARM, puis CENTER ou une consigne explicite. STOP désactive immédiatement
  le PCA9685 (OE haut) et le DRV8825 (ENABLE haut). L'arrêt d'urgence
  matériel doit aussi couper les rails moteurs : ce sketch ne le remplace pas.

  Bibliothèque requise : Adafruit PWM Servo Driver Library.
  Commandes série (115200 bauds) :
    HELP
    ARM
    STOP
    CENTER
    SERVO <0..3> <angle relatif en degrés>
    BASE <angle relatif en degrés>
    ZERO_BASE
    STATUS
*/

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_PWMServoDriver.h>
#include "config.h"

Adafruit_PWMServoDriver pwm(PCA9685_ADDRESS);

struct ServoAxis {
  uint8_t channel;
  const char *name;
  float minDeg;
  float maxDeg;
  uint16_t minUs;
  uint16_t centerUs;
  uint16_t maxUs;
  float currentDeg;
  float targetDeg;
  bool initialized;
};

ServoAxis servos[] = {
  {CHANNEL_SHOULDER, "epaule", SHOULDER_MIN_DEG, SHOULDER_MAX_DEG,
   RDS3225_MIN_US, RDS3225_CENTER_US, RDS3225_MAX_US, 0, 0, false},
  {CHANNEL_ELBOW, "coude", ELBOW_MIN_DEG, ELBOW_MAX_DEG,
   RDS3225_MIN_US, RDS3225_CENTER_US, RDS3225_MAX_US, 0, 0, false},
  {CHANNEL_WRIST, "poignet", WRIST_MIN_DEG, WRIST_MAX_DEG,
   RDS3225_MIN_US, RDS3225_CENTER_US, RDS3225_MAX_US, 0, 0, false},
  {CHANNEL_GRIPPER, "pince", GRIPPER_MIN_DEG, GRIPPER_MAX_DEG,
   SG90_MIN_US, SG90_CENTER_US, SG90_MAX_US, 0, 0, false},
};

bool armed = false;
bool estopLatched = true;
long baseCurrentMicrosteps = 0;
long baseTargetMicrosteps = 0;
float baseVelocity = 0.0f;
uint32_t lastUpdateMs = 0;
uint32_t lastStepUs = 0;

static float clampFloat(float value, float low, float high) {
  return value < low ? low : (value > high ? high : value);
}

static uint16_t angleToPulseUs(const ServoAxis &axis, float angleDeg) {
  // Le centre est explicite : la course n'est pas supposée parfaitement
  // symétrique autour de 1500 us après calibration.
  if (angleDeg < 0.0f) {
    float ratio = clampFloat(-angleDeg / 90.0f, 0.0f, 1.0f);
    return (uint16_t)lroundf(axis.centerUs - ratio * (axis.centerUs - axis.minUs));
  }
  float ratio = clampFloat(angleDeg / 90.0f, 0.0f, 1.0f);
  return (uint16_t)lroundf(axis.centerUs + ratio * (axis.maxUs - axis.centerUs));
}

static void writeServo(ServoAxis &axis) {
  pwm.writeMicroseconds(axis.channel, angleToPulseUs(axis, axis.currentDeg));
  axis.initialized = true;
}

static void outputsOff(const char *reason) {
  armed = false;
  digitalWrite(PIN_PCA_OE, HIGH);       // PCA9685 OE actif bas
  digitalWrite(PIN_STEPPER_EN, HIGH);   // DRV8825 ENABLE actif bas
  digitalWrite(PIN_STEP, LOW);
  baseVelocity = 0.0f;
  baseTargetMicrosteps = baseCurrentMicrosteps;
  for (auto &axis : servos) axis.targetDeg = axis.currentDeg;
  Serial.printf("STOP: %s. Sorties desactivees.\n", reason);
}

static bool estopIsOpen() {
  // Contact auxiliaire NF vers GND + pull-up interne :
  // LOW = circuit fermé, HIGH = arrêt demandé ou fil coupé.
  return digitalRead(PIN_ESTOP_SENSE) == HIGH;
}

static bool armOutputs() {
  if (estopIsOpen()) {
    estopLatched = true;
    outputsOff("arret d'urgence ouvert ou contact absent");
    return false;
  }
  estopLatched = false;
  armed = true;
  digitalWrite(PIN_STEPPER_EN, LOW);
  // OE ne passe bas qu'après une consigne servo explicite, pour éviter
  // un saut vers une ancienne impulsion du PCA9685.
  Serial.println("ARM: DRV8825 actif, PCA9685 encore coupe jusqu'a CENTER/SERVO.");
  return true;
}

static void enableServosAfterWritingTargets() {
  for (auto &axis : servos) {
    if (!axis.initialized) {
      axis.currentDeg = axis.targetDeg;
      writeServo(axis);
    }
  }
  digitalWrite(PIN_PCA_OE, LOW);
}

static void setServoTarget(size_t index, float angleDeg) {
  if (!armed) {
    Serial.println("Refuse: envoyer ARM d'abord.");
    return;
  }
  if (index >= sizeof(servos) / sizeof(servos[0])) {
    Serial.println("Refuse: servo 0..3 seulement.");
    return;
  }
  ServoAxis &axis = servos[index];
  axis.targetDeg = clampFloat(angleDeg, axis.minDeg, axis.maxDeg);
  if (!axis.initialized) axis.currentDeg = axis.targetDeg;
  writeServo(axis);
  enableServosAfterWritingTargets();
  Serial.printf("%s -> %.1f deg (limites %.1f..%.1f)\n",
                axis.name, axis.targetDeg, axis.minDeg, axis.maxDeg);
}

static long degreesToMicrosteps(float degrees) {
  return lroundf(degrees * STEPPER_MICROSTEPS_PER_REV / 360.0f);
}

static void setBaseTarget(float degrees) {
  if (!armed) {
    Serial.println("Refuse: envoyer ARM d'abord.");
    return;
  }
  float limited = clampFloat(degrees, BASE_MIN_DEG, BASE_MAX_DEG);
  baseTargetMicrosteps = degreesToMicrosteps(limited);
  Serial.printf("base -> %.1f deg (%ld micro-pas)\n", limited, baseTargetMicrosteps);
}

static void updateServos(float dtSeconds) {
  if (!armed || digitalRead(PIN_PCA_OE) == HIGH) return;
  float maxDelta = SERVO_MAX_DEG_PER_SECOND * dtSeconds;
  for (auto &axis : servos) {
    float delta = clampFloat(axis.targetDeg - axis.currentDeg, -maxDelta, maxDelta);
    if (fabsf(delta) > 0.001f) {
      axis.currentDeg += delta;
      writeServo(axis);
    }
  }
}

static void updateBase(float dtSeconds) {
  if (!armed) return;
  long remaining = baseTargetMicrosteps - baseCurrentMicrosteps;
  if (remaining == 0) {
    baseVelocity = 0.0f;
    return;
  }

  float direction = remaining > 0 ? 1.0f : -1.0f;
  float stoppingDistance = (baseVelocity * baseVelocity) /
                           (2.0f * BASE_ACCEL_MICROSTEPS_PER_SECOND2);
  if (fabsf((float)remaining) <= stoppingDistance + 1.0f) {
    baseVelocity -= direction * BASE_ACCEL_MICROSTEPS_PER_SECOND2 * dtSeconds;
    if ((direction > 0 && baseVelocity < 0) || (direction < 0 && baseVelocity > 0)) {
      baseVelocity = direction * 30.0f;
    }
  } else {
    baseVelocity += direction * BASE_ACCEL_MICROSTEPS_PER_SECOND2 * dtSeconds;
  }
  baseVelocity = clampFloat(baseVelocity,
                            -BASE_MAX_MICROSTEPS_PER_SECOND,
                            BASE_MAX_MICROSTEPS_PER_SECOND);
  if (fabsf(baseVelocity) < 30.0f) baseVelocity = direction * 30.0f;

  uint32_t nowUs = micros();
  uint32_t intervalUs = (uint32_t)(1000000.0f / fabsf(baseVelocity));
  if (nowUs - lastStepUs < intervalUs) return;
  lastStepUs = nowUs;

  digitalWrite(PIN_DIR, direction > 0 ? HIGH : LOW);
  delayMicroseconds(2);
  digitalWrite(PIN_STEP, HIGH);
  delayMicroseconds(3);  // > 1,9 us requis par le DRV8825
  digitalWrite(PIN_STEP, LOW);
  baseCurrentMicrosteps += direction > 0 ? 1 : -1;
}

static void printHelp() {
  Serial.println("HELP | ARM | STOP | CENTER | STATUS");
  Serial.println("SERVO <0 epaule|1 coude|2 poignet|3 pince> <degres relatifs>");
  Serial.println("BASE <degres relatifs> | ZERO_BASE");
  Serial.println("Soutenir le bras avant CENTER. STOP coupe OE et ENABLE.");
}

static void printStatus() {
  Serial.printf("armed=%s estop=%s home=%s base=%ld/%ld micro-pas\n",
                armed ? "oui" : "non",
                estopIsOpen() ? "ouvert" : "ferme",
                digitalRead(PIN_HOME_BASE) == LOW ? "actif" : "inactif",
                baseCurrentMicrosteps, baseTargetMicrosteps);
  for (auto &axis : servos) {
    Serial.printf("  %s: %.1f -> %.1f deg, %u us\n", axis.name,
                  axis.currentDeg, axis.targetDeg,
                  angleToPulseUs(axis, axis.currentDeg));
  }
}

static void handleCommand(String line) {
  line.trim();
  line.toUpperCase();
  if (line == "HELP") {
    printHelp();
  } else if (line == "ARM") {
    armOutputs();
  } else if (line == "STOP") {
    outputsOff("commande serie");
  } else if (line == "CENTER") {
    if (!armed) {
      Serial.println("Refuse: envoyer ARM d'abord.");
      return;
    }
    for (size_t i = 0; i < sizeof(servos) / sizeof(servos[0]); ++i) {
      setServoTarget(i, 0.0f);
    }
  } else if (line == "STATUS") {
    printStatus();
  } else if (line == "ZERO_BASE") {
    if (armed && baseVelocity != 0.0f) {
      Serial.println("Refuse: base en mouvement.");
      return;
    }
    baseCurrentMicrosteps = 0;
    baseTargetMicrosteps = 0;
    Serial.println("Zero base memorise a la position actuelle.");
  } else if (line.startsWith("SERVO ")) {
    int index = -1;
    float angle = 0;
    if (sscanf(line.c_str(), "SERVO %d %f", &index, &angle) == 2 && index >= 0) {
      setServoTarget((size_t)index, angle);
    } else {
      Serial.println("Usage: SERVO <0..3> <degres>");
    }
  } else if (line.startsWith("BASE ")) {
    float angle = 0;
    if (sscanf(line.c_str(), "BASE %f", &angle) == 1) setBaseTarget(angle);
    else Serial.println("Usage: BASE <degres>");
  } else if (line.length()) {
    Serial.println("Commande inconnue. HELP pour la liste.");
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_PCA_OE, OUTPUT);
  pinMode(PIN_STEPPER_EN, OUTPUT);
  pinMode(PIN_STEP, OUTPUT);
  pinMode(PIN_DIR, OUTPUT);
  pinMode(PIN_ESTOP_SENSE, INPUT_PULLUP);
  pinMode(PIN_HOME_BASE, INPUT_PULLUP);
  outputsOff("demarrage");

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  pwm.begin();
  pwm.setOscillatorFrequency(27000000);
  pwm.setPWMFreq(SERVO_FREQUENCY_HZ);
  delay(10);

  // Même après pwm.begin(), OE reste haut jusqu'à ARM + consigne explicite.
  digitalWrite(PIN_PCA_OE, HIGH);
  lastUpdateMs = millis();
  Serial.println("Bras 5 DOF ESP32 pret, sorties coupees.");
  printHelp();
}

void loop() {
  if (estopIsOpen()) {
    if (!estopLatched || armed) outputsOff("arret d'urgence");
    estopLatched = true;
  }

  while (Serial.available()) {
    String line = Serial.readStringUntil('\n');
    handleCommand(line);
  }

  uint32_t nowMs = millis();
  float dt = (nowMs - lastUpdateMs) / 1000.0f;
  if (dt >= 0.01f) {
    lastUpdateMs = nowMs;
    updateServos(dt);
  }
  updateBase(dt > 0 ? dt : 0.001f);
}
