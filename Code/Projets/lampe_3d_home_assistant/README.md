# Lampe 3D Home Assistant (ESP32 + WS2812B)

Contrôler l'abat-jour imprimé en 3D (lampe LED 001, PLA vert translucide)
depuis Home Assistant : couleurs, luminosité, effets et automatisations,
sans dépendre du port USB de la TV.

## Choix technique

**ESPHome** (recommandé ici) : intégration native Home Assistant, entité
`light.lampe_3d`, effets déclarés en YAML, OTA, aucun cloud.
Alternative : **WLED** si tu veux surtout des effets spectaculaires et
l'app mobile WLED ; Home Assistant le détecte aussi. Le câblage est
identique, seul le firmware change (GPIO données à déclarer dans WLED).

Le kit LED 001 d'origine (disque USB + télécommande) n'est pas pilotable
par l'ESP32 : on le remplace par un anneau ou un bout de ruban
**WS2812B 5 V** (24 LED suffisent dans la base), ou on le garde tel quel
avec une prise connectée si seul le on/off compte.

## Schéma de câblage

Voir `schema.svg`. Résumé :

```
Alimentation 5 V / 3 A (secteur, hors lampe)
  +5 V ── fusible 2 A ──┬── WS2812B +5 V
                        ├── ESP32 VIN/5V
                        ├── 74AHCT125 VCC (broche 14)
                        └── condensateur 1000 µF (+)
  GND ──────────────────┬── WS2812B GND
                        ├── ESP32 GND
                        ├── 74AHCT125 GND (broche 7, /OE broche 1 à GND)
                        └── condensateur 1000 µF (−)

ESP32 GPIO13 ── 74AHCT125 entrée 1A (broche 2)
74AHCT125 sortie 1Y (broche 3) ── résistance 330 Ω ── WS2812B DIN
ESP32 GPIO14 ── bouton poussoir ── GND (pull-up interne)
```

- **Niveau logique** : l'ESP32 sort 3,3 V, le WS2812B alimenté en 5 V
  attend ~3,5 V minimum sur DIN. Ça marche souvent en direct, mais le
  **74AHCT125** (alimenté en 5 V, famille AHCT = seuils TTL) rend le
  signal propre et fiable. Entrées inutilisées du 74AHCT125 à GND.
- **Résistance 330 Ω** en série sur DIN, au plus près de la première LED :
  protège contre les réflexions et les pics.
- **Condensateur 1000 µF / 10 V** (6,3 V minimum) entre +5 V et GND au
  plus près du ruban : absorbe l'appel de courant à l'allumage.
- **Fusible 2 A** (ou PTC réarmable 1,5–2 A) sur le +5 V, avant tout le
  reste : un court-circuit dans la base ne doit pas faire fondre le câble.
- **Masse commune obligatoire** entre alimentation, ESP32 et ruban.
- Au-delà de ~30 LED, alimenter le ruban **aux deux extrémités**
  (injection +5 V/GND des deux côtés) pour éviter la chute de tension
  qui jaunit le blanc en bout de ruban.

## Alimentation et sécurité

- Budget courant : 24 LED × 60 mA (blanc à fond) = **1,44 A** max théorique,
  + ~0,3 A pour l'ESP32. Une alimentation **5 V / 3 A** laisse de la marge.
  Dans ESPHome, `max_power` / la limite de luminosité gardent le courant
  réel bien en dessous.
- **Jamais deux alimentations en même temps** : quand le 5 V externe est
  branché sur VIN/5V, débrancher l'USB du Mac (et inversement pour flasher).
- Aucun 230 V dans la lampe : l'adaptateur secteur reste dehors, seul le
  5 V entre dans la base, avec un serre-câble ou un nœud anti-arrachement.
- Le PLA ramollit vers 55–60 °C : limiter la luminosité (≤ 80 %), laisser
  des ouïes d'aération dans la base, ne pas coller le ruban contre
  l'abat-jour. Tester 30 min à la luminosité visée et toucher la base :
  tiède = OK, chaud = baisser.
- Vérifier la polarité au multimètre avant le premier branchement du
  ruban ; un WS2812B branché à l'envers meurt en silence.

## Firmware ESPHome

1. Copier `lampe-esphome.yaml` dans ESPHome (add-on Home Assistant ou
   `esphome run lampe-esphome.yaml`), créer `secrets.yaml` à côté avec
   `wifi_ssid`, `wifi_password`, `api_key`, `ota_password`
   (voir `secrets.exemple.yaml`, ne jamais committer le vrai).
2. Premier flash en USB, ensuite OTA.
3. Home Assistant découvre l'appareil : entité `light.lampe_3d`
   (couleur, luminosité, effets Rainbow / Pulse / Flicker / Color Wipe).
4. Le bouton sur GPIO14 bascule la lampe en local, même sans Wi-Fi.

## Automatisations Home Assistant

Exemples prêts à adapter dans `automations-home-assistant.yaml` :
allumage au coucher du soleil, extinction quand tout le monde part,
ambiance dodo rouge tamisée, clignotement vert quand l'imprimante 3D
termine. Remplacer `light.lampe_3d` par l'entité réelle si besoin.

## Montage pas à pas

1. Hors tension : souder/câbler selon le schéma, ruban en anneau dans la
   base, ESP32 et 74AHCT125 sur mini plaque d'essai ou plaque perforée.
2. Multimètre : continuité GND partout, pas de court-circuit +5 V/GND,
   5 V mesurés au connecteur avant de brancher la carte.
3. Premier allumage à luminosité 20 %, couleur unie : vérifier qu'aucune
   LED ne chauffe anormalement et que la première LED répond (sinon :
   sens DIN/DOUT, GPIO, niveau logique).
4. Monter progressivement à 80 %, test thermique 30 min, puis fermer la
   base en gardant l'aération.
5. Ajouter la carte Lovelace dans Maison Beau et tester les automatisations.
