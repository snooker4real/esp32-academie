// Bras robotique 6 axes MakerWorld 1134925 - ESP32 + PCA9685, 7 servos.
// Securite : sorties coupees au boot (OE haut), ARM explicite, rampes, limites.
#include <Wire.h>
#include <Adafruit_PWMServoDriver.h>
#include "config.h"

Adafruit_PWMServoDriver pwm = Adafruit_PWMServoDriver(0x40);
bool armed = false;
int currentUs[SERVO_COUNT];
int targetUs[SERVO_COUNT];

int angleToUs(int ch, int angle) {
  angle = constrain(angle, ANGLE_MIN[ch], ANGLE_MAX[ch]);
  return map(angle, 0, 180, SERVO_MIN_US, SERVO_MAX_US);
}
void outputsOff() { digitalWrite(PIN_OE, HIGH); armed = false; }
void outputsOn() { digitalWrite(PIN_OE, LOW); armed = true; }

void setup() {
  pinMode(PIN_OE, OUTPUT);
  outputsOff();
  Serial.begin(115200);
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  pwm.begin();
  pwm.setPWMFreq(50);
  for (int i = 0; i < SERVO_COUNT; i++) {
    currentUs[i] = targetUs[i] = SERVO_CENTER_US;
    pwm.writeMicroseconds(i, SERVO_CENTER_US);
  }
  Serial.println("Bras 6 axes pret. Sorties coupees. ARM puis CENTER ou SERVO <0-6> <angle>. STOP coupe.");
}

void loop() {
  if (Serial.available()) {
    String line = Serial.readStringUntil('\n');
    line.trim(); line.toUpperCase();
    if (line == "ARM") { outputsOn(); Serial.println("ARM: sorties actives, aucun mouvement sans consigne."); }
    else if (line == "STOP") { outputsOff(); Serial.println("STOP: sorties coupees."); }
    else if (line == "CENTER" && armed) {
      for (int i = 0; i < SERVO_COUNT; i++) targetUs[i] = SERVO_CENTER_US;
      Serial.println("CENTER demande (rampe douce).");
    } else if (line.startsWith("SERVO ") && armed) {
      int ch, angle;
      if (sscanf(line.c_str(), "SERVO %d %d", &ch, &angle) == 2 && ch >= 0 && ch < SERVO_COUNT) {
        targetUs[ch] = angleToUs(ch, angle);
        Serial.printf("SERVO %d -> %d deg limite [%d..%d]\n", ch, angle, ANGLE_MIN[ch], ANGLE_MAX[ch]);
      } else Serial.println("Usage: SERVO <0-6> <angle>");
    } else if (line == "HELP") Serial.println("ARM | STOP | CENTER | SERVO <0-6> <angle>");
    else if (line.length()) Serial.println(armed ? "Commande inconnue. HELP" : "Sorties coupees: ARM d'abord.");
  }
  if (armed) {
    bool moved = false;
    for (int i = 0; i < SERVO_COUNT; i++) {
      if (currentUs[i] < targetUs[i]) { currentUs[i] = min(currentUs[i] + STEP_US, targetUs[i]); moved = true; }
      else if (currentUs[i] > targetUs[i]) { currentUs[i] = max(currentUs[i] - STEP_US, targetUs[i]); moved = true; }
      if (moved) pwm.writeMicroseconds(i, currentUs[i]);
    }
    if (moved) delay(STEP_DELAY_MS);
  }
}
