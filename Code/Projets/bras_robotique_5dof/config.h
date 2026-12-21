#pragma once

// ESP32-WROOM du kit Freenove de Jonathan (sans PSRAM).
// Ne pas utiliser GPIO16/17 ici : la fiche du site les réserve au WROVER,
// et ce projet n'en a pas besoin.
#define PIN_I2C_SDA 21
#define PIN_I2C_SCL 22
#define PIN_PCA_OE 27
#define PIN_STEP 26
#define PIN_DIR 25
#define PIN_STEPPER_EN 33
#define PIN_ESTOP_SENSE 32
#define PIN_HOME_BASE 13

// PCA9685 : adresse par défaut, 50 Hz pour les servos.
#define PCA9685_ADDRESS 0x40
#define SERVO_FREQUENCY_HZ 50

// Canaux PCA9685. Vérifier l'ordre réel avant de fermer la base.
#define CHANNEL_SHOULDER 0
#define CHANNEL_ELBOW 1
#define CHANNEL_WRIST 2
#define CHANNEL_GRIPPER 3

// Impulsions de départ volontairement prudentes, à calibrer servo par servo,
// corne démontée ou bras soutenu. Ne pas élargir sans observer la butée.
#define RDS3225_MIN_US 650
#define RDS3225_CENTER_US 1500
#define RDS3225_MAX_US 2350
#define SG90_MIN_US 600
#define SG90_CENTER_US 1500
#define SG90_MAX_US 2400

// Limites logicielles initiales (degrés relatifs au centre mécanique choisi).
// Elles ne remplacent ni les butées du modèle ni une calibration réelle.
#define SHOULDER_MIN_DEG -55
#define SHOULDER_MAX_DEG 55
#define ELBOW_MIN_DEG -70
#define ELBOW_MAX_DEG 70
#define WRIST_MIN_DEG -80
#define WRIST_MAX_DEG 80
#define GRIPPER_MIN_DEG -45
#define GRIPPER_MAX_DEG 45

// Base NEMA17 + DRV8825 en 1/16 : M0=GND, M1=GND, M2=3V3.
// 200 pas entiers/tour x 16 = 3200 impulsions/tour avant tout réducteur.
#define STEPPER_MICROSTEPS_PER_REV 3200
#define BASE_MIN_DEG -120
#define BASE_MAX_DEG 120
#define BASE_MAX_MICROSTEPS_PER_SECOND 900
#define BASE_ACCEL_MICROSTEPS_PER_SECOND2 1800

// Vitesse maximale des servos, en degrés par seconde.
#define SERVO_MAX_DEG_PER_SECOND 35.0f
