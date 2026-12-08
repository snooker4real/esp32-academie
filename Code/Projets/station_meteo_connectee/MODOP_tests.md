# Station météo : remonter et tester les capteurs un par un

Le principe : on part de la carte seule, on ajoute un seul élément à la fois, et on teste après chaque ajout. Le premier test qui échoue désigne le dernier élément ajouté.

**Règle d'or : USB débranché à chaque fois que tu touches un fil.**

## Repères sur la breadboard

Montage resserré : aucun fil volant. Les broches de l'ESP32 sont en rangée h (côté haut) et c (côté bas). Il reste deux trous libres par colonne : i et j en haut, a et b en bas. Un trou est relié à la broche de l'ESP32 de sa colonne.

Le programme alimente le BH1750 (GPIO 5) et le module de pluie (GPIO 33) : aucun fil vers les rails.

## Comment lire un test

1. Branche l'USB.
2. Dans Arduino IDE, ouvre Outils > Moniteur série, à 115200 bauds.
3. Appuie sur le bouton EN (RST) de l'ESP32.
4. Lis les premières lignes.

Les deux lignes qui comptent :

```
Lignes I2C : SDA=? SCL=?             1 = un module tient la ligne au 3,3V
Avec rappel au 3,3V : SDA=? SCL=?    0 = la ligne touche une masse (erreur)
```

## Étape 0 : la carte seule

- USB débranché, retire tous les capteurs et tous les fils.
- Garde seulement l'ESP32 sur sa carte d'extension.

**Attendu :**

```
Lignes I2C : SDA=0 SCL=0
Avec rappel au 3,3V : SDA=1 SCL=1
BH1750 : absent
BME280 : absent
```

Si une ligne « Avec rappel » affiche 0, quelque chose touche encore la colonne 8 (SDA) ou 9 (SCL).

## Étape 1 : le BME280 seul

Lis les noms imprimés sur le module, sans te fier aux couleurs du câble.

| Fil du BME280 | Trou |
|---|---|
| GND (noir) | i7 |
| SDA (bleu) | i8 |
| SCL (jaune) | i9 |
| VCC (rouge) | b16 |
| ADDR (orange) | b17 |
| CS (vert) | b18, obligatoire |

CS laissé en l'air capte le bruit du Wi-Fi : le capteur passe en SPI et ne répond plus jusqu'à ce qu'on coupe son alimentation.

**Attendu :**

```
Lignes I2C : SDA=1 SCL=1
Avec rappel au 3,3V : SDA=1 SCL=1
I2C : 0x77
BME280 : OK
```

Sur le tableau de bord (adresse affichée par le moniteur série), la température, l'humidité et la pression s'affichent. Laisse le BME280 en place.

## Étape 2 : le capteur de lumière (BH1750)

Plante-le retourné, pattes en rangée j, patte 5 à gauche. Suis les numéros imprimés sur le module.

| Patte du BH1750 | Trou | Broche ESP32 |
|---|---|---|
| 5 ADDR | j6 | GPIO 21, mis à 0 V (adresse 0x23) |
| 4 GND | j7 | GND |
| 3 DAT (SDA) | j8 | GPIO 19 |
| 2 SCL | j9 | GPIO 18 |
| 1 VCC | j10 | GPIO 5, mis à 3,3 V |

**Attendu :**

```
I2C : 0x23 0x77
BH1750 : OK
BME280 : OK
```

Sur la page, la lumière en lux s'affiche. Elle monte avec la lampe du téléphone.

## Étape 3 : le capteur de pluie

Plante-le retourné, pattes en rangée b.

| Broche du module pluie | Trou | Broche ESP32 |
|---|---|---|
| AO | b5 | GPIO 34 |
| DO | b6 | GPIO 35 |
| GND | b7 | GPIO 32, mis à 0 V |
| VCC | b8 | GPIO 33, mis à 3,3 V pendant la mesure |

Ses LED ne clignotent qu'un instant toutes les 3 secondes : c'est normal, le module n'est allumé que pendant la mesure.

**Attendu :** sur la page, la valeur brute de la pluie baisse quand tu poses un doigt mouillé sur la plaque.

## Étape 4 : l'anémomètre (à la livraison)

Ses deux fils en i1 (GND) et i2 (GPIO 23).

## Mettre à jour la station sans la débrancher

1. Dans `secrets.h`, `OTA_PASSWORD` contient ton mot de passe de mise à jour.
2. Dans Arduino IDE : Outils > Partition Scheme > « Minimal SPIFFS (1.9MB APP with OTA) ».
3. À la maison, choisis le port réseau « station-meteo » puis Téléverser. Le mot de passe est demandé.
4. Sans le port réseau : Croquis > Exporter les binaires compilés, puis envoie le fichier `.ino.bin` sur la page `/update` de la station (utilisateur `admin`).

La première installation se fait par USB. Un programme qui plante au démarrage ou coupe le Wi-Fi oblige à repasser par l'USB.

## Si un test échoue

| Ce que tu lis | Cause probable | À faire |
|---|---|---|
| « Avec rappel » : SDA=0 ou SCL=0 | la ligne touche une masse | un module mal orienté : vérifie les numéros imprimés |
| « Lignes I2C » : 0 et 0, mais « Avec rappel » 1 et 1 | aucun module alimenté sur le bus | vérifie VCC et GND du dernier module |
| Lignes à 1, mais « I2C : » vide | SDA et SCL inversés | échange les fils en i8 et i9 |
| La carte redémarre en boucle (« invalid header ») | un fil touche une broche de démarrage | rien sur les colonnes 14 à 16 côté haut ; débranche le dernier module |
| « BME280 : OK » au démarrage, puis T=nan | CS du BME280 en l'air | CS en b18, puis débranche et rebranche l'USB |
| La carte disparaît du Mac | court-circuit 3,3V vers GND | débranche l'USB tout de suite, vérifie le dernier module |

## À la fin

- La station envoie ses mesures à Home Assistant toutes les 30 s (vue Météo).
- Refais la calibration depuis la page de la station : la nouvelle carte a perdu celle de l'ancienne.
