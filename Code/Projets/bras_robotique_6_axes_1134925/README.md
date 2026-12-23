# Bras robotique 6 axes — MakerWorld 1134925, version ESP32

Modèle d'origine : **Robotic Arm with Servo & Arduino**, Emre Kalem (@emrekalem),
https://makerworld.com/en/models/1134925-robotic-arm-with-servo-arduino
Pièces imprimées et vidéo d'assemblage sur MakerWorld (ne pas redistribuer les fichiers du modèle).

Adaptation ESP32-WROOM Freenove : 4× MG996R 180° (canaux PCA9685 0-3) + 3× MG90S 180°
(canaux 4-6), PCA9685 I2C GPIO21/22, OE GPIO27 tiré haut par 10 kΩ.
Rail servos séparé 5,0 V/10 A, interrupteur KCD1 + fusible 10 A en série, condensateur
4700 µF/10 V au bornier V+. Masse commune. Jamais les servos sur l'ESP32/USB.

Commandes série (115200 bauds) : `ARM`, `STOP`, `CENTER`, `SERVO <0-6> <angle>`, `HELP`.
Démarrage sorties coupées, aucun mouvement sans ARM puis consigne explicite.
Calibrer limites et impulsions dans `config.h`, un axe à la fois, bras soutenu.

Composants : voir RAPPORT-composants-et-fiche.md du dossier de préparation.
