#pragma once
// Limites prudentes a calibrer axe par axe, bras soutenu.
static const int SERVO_COUNT = 7;
static const int SERVO_MIN_US = 600;
static const int SERVO_MAX_US = 2400;
static const int SERVO_CENTER_US = 1500;
static const int ANGLE_MIN[SERVO_COUNT] = {20, 30, 30, 30, 20, 20, 20};
static const int ANGLE_MAX[SERVO_COUNT] = {160, 150, 150, 150, 160, 160, 160};
static const int STEP_US = 8;          // rampe douce
static const int STEP_DELAY_MS = 12;
#define PIN_I2C_SDA 21
#define PIN_I2C_SCL 22
#define PIN_OE 27  // PCA9685 OE, actif bas, pull-up 10k vers 3V3
