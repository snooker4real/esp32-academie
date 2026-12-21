# Bras robotique 5 DOF — adaptation ESP32-WROOM

Adaptation du modèle MakerWorld **2911009 « Fully Functional 5-DOF Robot Arm »** :
l'Arduino UNO d'origine est remplacé par l'ESP32-WROOM du kit Freenove de
Jonathan. La mécanique et les actionneurs restent ceux du modèle : trois
RDS3225 double axe, un SG90 de pince et un NEMA17 de base piloté par DRV8825.
Les quatre servos passent par un PCA9685.

> Ce dossier est une adaptation électrique et logicielle, pas une validation du
> montage physique. Les dimensions, entraxes, longueurs de vis, références de
> roulements et courses réelles doivent être confirmés dans les fichiers du
> modèle avant impression et avant mise sous tension.

## Ce que Jonathan possède déjà

- ESP32-WROOM du kit Freenove FNK0047, câble USB, breadboard et mini plaques
- câbles Dupont, résistances 10 kΩ, boutons, joystick et potentiomètre du kit
- Bambu Lab A1 Mini, PLA blanc et vert
- un petit servomoteur du kit pour apprendre/calibrer, mais pas les RDS3225

Le moteur pas à pas et l'ULN2003 du kit ne remplacent pas le NEMA17 + DRV8825
du bras : couple, format et driver sont différents.

## Manquant pour le bras complet

- 3 servos RDS3225 double axe, version 180° à confirmer
- 1 servo SG90 180° (pas un modèle 360° à rotation continue)
- 1 NEMA17 bipolaire 4 fils, arbre et longueur de corps compatibles
- 1 PCA9685, 1 DRV8825 avec dissipateur
- alimentation principale 12 V dimensionnée pour les blocages simultanés
  (viser 10 A, pas 5 A), convertisseur fort courant réglé vers 5,8–6,0 V pour
  les servos et convertisseur 5 V séparé pour la logique/ESP32
- plateau tournant aluminium 6 pouces à 8 trous et roulements du modèle
- inserts laiton M3 (environ 30–35) et M2 (4), vis/écrous M2 à M5
- arrêt d'urgence à contact NF, fusibles par branche, borniers/connecteurs
  adaptés au courant, condensateurs 1000 µF côté servos et 100 µF côté DRV8825
- capteur de fin de course de base recommandé pour retrouver un zéro réel

Le récepteur RadioMaster visible sur la photo d'origine est optionnel. Ne pas
brancher une sortie récepteur 5 V directement sur un GPIO ESP32 : identifier le
protocole (PWM, SBUS, CRSF…) et adapter/inverser le niveau si nécessaire.

## Câblage ESP32

| ESP32-WROOM | Destination |
|---|---|
| GPIO21 | PCA9685 SDA |
| GPIO22 | PCA9685 SCL |
| 3V3 | PCA9685 VCC logique uniquement |
| GPIO27 | PCA9685 OE, avec pull-up 10 kΩ vers 3V3 |
| GPIO26 | DRV8825 STEP |
| GPIO25 | DRV8825 DIR |
| GPIO33 | DRV8825 ENABLE, avec pull-up 10 kΩ vers 3V3 |
| GPIO32 | contact auxiliaire NF d'arrêt d'urgence vers GND |
| GPIO13 | fin de course base NF vers GND, recommandé |
| GND | masse commune logique, PCA9685, DRV8825 et alimentations |

PCA9685 : canaux 0 épaule, 1 coude, 2 poignet, 3 pince. Son bornier `V+`
reçoit le rail servo 5,8–6,0 V ; `VCC` reçoit seulement le 3,3 V logique.
Ne jamais alimenter les servos depuis l'ESP32 et ne jamais mettre 12/18 V sur
le bornier V+ du PCA9685.

DRV8825 : `VMOT` sur le 12 V, condensateur 100 µF au plus près, `M0=GND`,
`M1=GND`, `M2=3V3` pour 1/16 de pas, `RESET` et `SLEEP` au niveau haut selon
le module. Régler la limite de courant/Vref avant de brancher le NEMA17, en
fonction des résistances de mesure du module et du courant nominal du moteur.
Ne jamais débrancher le moteur sous tension.

## Alimentation et sécurité

1. Régler chaque convertisseur au multimètre **avant** de brancher une carte :
   5,8–6,0 V pour les servos, 5,0 V pour l'ESP32 si son VIN est utilisé.
2. Ne pas brancher simultanément l'USB de programmation et un 5 V externe sur
   VIN sans protection adaptée.
3. Fusible principal et fusibles séparés servos/stepper/logique, fils et
   borniers dimensionnés pour le courant de blocage, masse commune en étoile.
4. L'arrêt d'urgence matériel coupe les rails moteurs. Le contact lu par
   GPIO32 ne fait que signaler l'état au firmware.
5. OE et ENABLE sont tirés haut au repos : sorties coupées au boot, pendant un
   reset et après `STOP`.
6. Soutenir le bras avant `CENTER`, calibrer un servo à la fois, cornes
   démontées ou charge retirée, puis seulement élargir les limites.
7. Le NEMA17 n'a pas de retour de position : sans fin de course, `ZERO_BASE`
   ne mémorise qu'une position supposée. Les limites logicielles ne protègent
   pas contre un zéro faux.

## Code

Installer la bibliothèque **Adafruit PWM Servo Driver Library**, ouvrir
`bras_robotique_5dof.ino`, choisir la carte ESP32-WROOM/DevKit correspondante,
puis téléverser avec les rails moteurs coupés.

Moniteur série à 115200 bauds :

```text
HELP
ARM
CENTER
SERVO 0 20
BASE -45
STOP
STATUS
```

Les angles servo sont relatifs au centre mécanique choisi. Les impulsions et
limites de `config.h` sont des valeurs de départ prudentes à calibrer sur le
bras réel, pas des constantes universelles des RDS3225/SG90.

## Ordre de mise en service

1. Vérifier continuité, polarités et absence de court-circuit hors tension.
2. Alimenter seulement la logique, scanner l'I2C et confirmer le PCA9685.
3. Tester `STOP`, l'arrêt d'urgence et les pull-ups OE/ENABLE.
4. Régler le courant du DRV8825, puis faire tourner le NEMA17 seul à vide.
5. Brancher un servo à la fois, trouver centre et butées sans forcer.
6. Monter les cornes, soutenir le bras, tester `CENTER` puis de petits angles.
7. Ajouter la charge progressivement en surveillant tension, température des
   servos/drivers/convertisseurs et chutes de tension.

## Version Bambu Lab A1 Mini (découpée, sans changement d'échelle)

Modèle d'origine : MakerWorld 2911009 « Fully Functional 5-DOF Robot Arm »
par **Zalan** (métadonnées du 3MF : licence BY). Cette section ne redistribue
aucun fichier du modèle ni fichier adapté : seulement les paramètres de coupe
reproductibles, à appliquer sur les fichiers téléchargés depuis MakerWorld.

Le profil MakerWorld vise la A1 (pas la Mini), 5 plaques, 29,1 h, 831 g.
Mesuré sur les maillages placés : `BottomPlate` 216×146×42,5 mm,
`BaseCover` 216×146×65 mm et `LowerArm` 182,8 mm de haut dépassent le volume
180×180×180 mm de la A1 Mini. Réduire l'échelle est interdit : les entraxes
servos RDS3225/SG90, la fixation NEMA17 et le plateau tournant 6 pouces
doivent rester exacts.

Adaptation appliquée (coordonnées des pièces placées, origine coin bas-gauche) :

- `BottomPlate` coupée à x=112 mm, entre les trous de capot Ø6 (x≈74 et 144)
  et hors de la tour centrale : tenon central y=60–86 mm prolongé jusqu'à
  x=124 mm, mortaise avec 0,3 mm de jeu latéral et en bout, plus 2 éclisses
  extérieures 80×3×5 mm collées sur les bords avant/arrière.
- `BaseCover` coupée à x=108 mm, à mi-distance des trous de vis Ø4,1
  (x≈73 et 143) : éclisses extérieures arrière 80×3×40 mm, avant basse
  80×3×10 mm sous les passages de câbles (z≈15–34), dessus 60×16×3 mm.
  Rien ne dépasse dans la cavité de la base rotative.
- `LowerArm` coupé horizontalement à z=90 mm (hauteurs 90 et 92,8 mm) :
  manchon d'alignement interne Ø39/Ø32×56 mm, collé 28 mm dans chaque moitié
  (passage interne d'origine Ø39,6 mm, jeu radial ≈0,3 mm), passage de
  câbles de 32 mm conservé.
- `SwivelBase` (139×139×66), `UpperArm` (142,8 mm de haut), `Wrist` et la
  pince tiennent tels quels, orientations d'origine conservées.

Tranchage PLA monocolore 0,20 mm, 3 parois, 15 % gyroid, supports
arborescents sur plateau uniquement, plateau PEI texturé, bordure auto 5 mm :
8 plaques, de 1 h 45 à 5 h 41, total estimé **30 h 16 et 853 g de PLA**
(prévoir une bobine pleine dédiée). Les 8 fichiers
`bras-robotique-plaque-1…8-*.gcode.3mf` sont dans le cache de la A1 Mini de
Jonathan, vérifiés par re-téléchargement SHA-256, **impression non lancée**.

Assemblage : présentation à sec, ponçage léger des faces de coupe, collage
BottomPlate (tenon/mortaise puis éclisses, face inférieure plane), BaseCover
(bord à bord puis éclisses extérieures), manchon LowerArm aligné sur les axes ;
polymérisation à plat avant inserts, plateau 6 pouces et NEMA17. Retirer les
supports des cavités servos et passages de câbles. Les composants manquants
(servos, NEMA17, PCA9685, DRV8825, alimentations, plateau, roulements,
inserts/vis, arrêt NF) restent ceux listés plus haut : imprimer ne suffit pas
à faire fonctionner le bras.
