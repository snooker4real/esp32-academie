#!/usr/bin/env python3
"""Adapte les cours esp-labs (ESP32-S3, FR) aux cartes ESP32-WROOM et ESP32-WROVER.

Entrée  : site/content/courses-src.json   (tools/extract-courses/run.sh)
Sortie  : site/content/courses-wroom.json, courses-wrover.json
Ordre   : 1) remappage des GPIO  2) réécritures de phrases propres au S3  3) hors-ligne des simulateurs
"""
import json, re, sys
from pathlib import Path

CONTENT = Path(__file__).resolve().parent.parent / "site" / "content"

# S3 -> ESP32 classique. Valable pour WROOM et WROVER : aucune broche 6-11 (flash), 16/17 (PSRAM du WROVER),
# 12 ni 15 (démarrage). 34-39 : entrées seules. Une piste ne mélange jamais RFID et son : les valeurs peuvent se répéter d'une piste à l'autre.
PINMAP = {
    "0": "0", "4": "4", "5": "32", "48": "2",
    "7": "33", "8": "25", "9": "26", "10": "27", "11": "23", "12": "18",       # écran ST7789
    "15": "22", "16": "14", "17": "13", "18": "19", "14": "21", "13": "4",    # RC522 (SS, SCK, MOSI, MISO, RST, IRQ)
    "40": "14", "41": "13", "42": "34",                                       # micro INMP441 (SCK, WS, SD)
    "39": "22", "38": "21", "47": "19",                                       # ampli MAX98357A (BCLK, LRC, DIN)
    "6": "36", "21": "35",                                                    # KY-037 (AO sur ADC1, DO)
    "1": "4", "2": "13",                                                      # fils tactiles (pads T0 et T4 de l'ESP32 classique)
}
INPUT_ONLY = {"34", "35", "36", "39"}
BOARDS = {
    "wroom": {"label": "ESP32-WROOM", "psram": False, "invalid": {"1", "3", "6", "7", "8", "9", "10", "11", "12", "15", "16", "17", "20", "24", "28", "29", "30", "31"}},
    "wrover": {"label": "ESP32-WROVER", "psram": True, "invalid": {"1", "3", "6", "7", "8", "9", "10", "11", "12", "15", "16", "17", "20", "24", "28", "29", "30", "31"}},
}
# Les deux cartes interdisent 16/17 dans ce cours (le WROOM aussi : même mapping pour les deux, plus simple à câbler).

HW = {
    "screen":  ("Écran ST7789 1,9″ (170×320, SPI)", "buy"),
    "rc522":   ("Lecteur RFID RC522 + cartes", "buy"),
    "ky037":   ("Micro analogique KY-037", "buy"),
    "inmp441": ("Micro numérique INMP441 (I2S)", "buy"),
    "amp":     ("Ampli MAX98357A + haut-parleur 4 Ω", "buy"),
    "led":     ("LED + résistance 220 Ω", "kit"),
    "button":  ("Bouton poussoir", "kit"),
}
REQUIRES = {
    "00": [], "01": [], "02": [("led", 0)], "03": [("screen", 0)], "03b": [("screen", 0), ("button", 1)],
    **{k: [("screen", 1), ("button", 1)] for k in ("W1", "W2", "W3")},
    **{f"R{i}": [("screen", 0), ("rc522", 0)] for i in range(1, 9)},
    **{f"B{i}": [("screen", 1)] for i in range(1, 9)},
    **{f"S{i}": [("screen", 1), ("ky037", 0)] for i in range(1, 7)},
    "S7": [("screen", 1), ("amp", 0), ("inmp441", 1)], "S8": [("screen", 1), ("amp", 0), ("inmp441", 1)],
}

# Réécritures PRÉALABLES (numéros du S3, avant le remappage) : listes de broches que le remappage ne sait pas suivre.
PRE = [
    ("GPIO 1, 2, 6, 13, 14", "GPIO 4, 13, 14"),
    ("cinq fils tactiles", "trois fils tactiles"),
    ("Cinq fils de liaison sur", "Trois fils de liaison sur"),
    ("cinq fils de liaison dans", "trois fils de liaison dans"),
    ("touch on: 5 keys", "touch on: 3 keys"),
]
# Réécritures. Appliquées APRÈS le remappage des GPIO, donc écrites avec les numéros de l'ESP32.
# Valeur : str (identique) ou (wroom, wrover).
PHRASES = [
    # --- installation / USB ---
    ("sur le port marqué <code>COM</code> (ou <code>UART</code>).", "sur le port USB de la carte : il passe par le convertisseur USB-série (CH340 ou CP2102)."),
    ("port COM vs USB natif", "convertisseur USB-série (CH340 / CP2102)"),
    ("Un nouveau <code>/dev/cu.usbmodem…</code> ou <code>/dev/cu.wchusbserial…</code> doit apparaître.",
     "Un nouveau <code>/dev/cu.wchusbserial…</code> (CH340) ou <code>/dev/cu.SLAB_USBtoUART</code> (CP2102) doit apparaître. Rien ? Installe le pilote du dossier CH340 du kit."),
    ("dis-lui si ta carte a un ou deux ports USB.", "dis-lui si ta carte utilise un CH340 ou un CP2102."),
    ("Maintiens BOOT, appuie sur RST, relâche BOOT", "Maintiens BOOT, appuie sur EN (reset), relâche BOOT"),
    # --- 01 : LED intégrée, mémoire ---
    ("fait défiler les couleurs de l'arc-en-ciel sur la LED RGB de la carte.", "fait clignoter la LED bleue de la carte (GPIO 2)."),
    ("LED RGB WS2812", "LED sur une broche (GPIO 2)"),
    ("la flash doit indiquer <b>16 MB</b>, la PSRAM environ <b>8 MB</b>.",
     ("la flash doit indiquer <b>4 MB</b> et la PSRAM <b>0</b> : le WROOM n'en a pas.", "la flash doit indiquer <b>4 MB</b> et la PSRAM <b>8 MB</b> (4 MB utilisables).")),
    ("Regarde la LED RGB près de la puce passer par toutes les couleurs.", "Regarde la LED bleue de la carte clignoter."),
    ("Pas de couleur sur la LED ? Certaines cartes la relient à GPIO 21. Change PIN_RGB dans kit/include/pins.h.",
     "Pas de clignotement ? Sur certaines cartes la LED est sur un autre GPIO. Change PIN_LED dans kit/include/pins.h."),
    # --- 03 : mémoire d'image ---
    ("Dessine chaque image dans la PSRAM, puis envoie-la d'un coup pour éviter tout scintillement.",
     ("Dessine chaque image par bandes dans la RAM interne (sans PSRAM, une image entière de 106 Ko est trop risquée avec le Wi-Fi), puis envoie chaque bande.",
      "Dessine chaque image dans la PSRAM, puis envoie-la d'un coup pour éviter tout scintillement.")),
    ("ce que le S3 sait dessiner", "ce que ta carte sait dessiner"),
    ("Sur une carte d'extension, c'est la prise marquée 32, deux après le fil BLK de l'écran sur 7.",
     "Sur la carte d'extension Freenove, c'est la prise marquée 32 (vérifie l'étiquette), juste à côté du fil BLK de l'écran sur 33."),
    ("carte d'extension : la prise marquée 32 (4 et 5 sont côte à côte, vérifie l'étiquette).", "carte d'extension : la prise marquée 32 (vérifie l'étiquette)."),
    # --- Wi-Fi / BLE : radio ---
    ("la radio du S3 est uniquement en 2,4 GHz", "la radio de l'ESP32 est uniquement en 2,4 GHz"),
    ("L'ESP32-S3 n'a que le Bluetooth LE : le Bluetooth Classic (la plupart du streaming audio, les anciens claviers) lui est invisible.",
     "Ta carte a le Bluetooth LE <i>et</i> le Bluetooth Classic, mais ce labo n'écoute que le BLE : les appareils Classic (la plupart du streaming audio, les anciens claviers) n'apparaissent pas dans cette liste."),
    ("cette carte ESP32-S3 consomme elle-même environ 80 mA écran allumé", "cette carte {B} consomme elle-même de l'ordre de 80 à 240 mA radio active"),
    ("L'ESP32-S3 a une seule radio : B3 n'utilise pas le Wi-Fi, donc pas de coexistence à craindre.",
     "{B} a une seule radio 2,4 GHz, partagée entre Wi-Fi et Bluetooth : B3 n'utilise pas le Wi-Fi, donc pas de coexistence à craindre."),
    ("L'ESP32-S3 n'a que le Bluetooth LE : il ne peut pas envoyer de flux audio à une enceinte ou un casque (c'est du Bluetooth Classic, A2DP), donc la carte contrôle le téléphone et le téléphone joue sur ta JBL.",
     "Ta carte a aussi le Bluetooth Classic, donc elle pourrait envoyer de l'audio A2DP à ta JBL (chapitres 28 et 29 du kit) ; ce cours reste en BLE : la carte contrôle le téléphone et le téléphone joue sur ta JBL."),
    ("L'ESP32-S3 n'a que le Bluetooth LE, donc il ne peut pas lui envoyer de flux, mais il peut être la télécommande du téléphone qui le fait.",
     "Ta carte sait faire du Bluetooth Classic (A2DP, chapitres 28-29 du kit), mais pas avec la pile BLE de ce cours : ici elle reste la télécommande du téléphone qui joue la musique."),
    ("Pourquoi la carte ne peut pas jouer sur ton enceinte", "Pourquoi ce cours ne joue pas sur ton enceinte"),
    ("jamais par BLE sur cette enceinte, et cette puce n'a pas de Bluetooth Classic.", "jamais par BLE sur cette enceinte, et ce labo n'utilise que le BLE (le Classic existe sur ta puce, pas ici)."),
    # --- RFID ---
    ("sur le second bus SPI du S3, donc il ne le partage jamais avec l'écran", "sur son propre bus SPI (le second contrôleur, HSPI, broches choisies par la matrice GPIO), donc il ne le partage jamais avec l'écran"),
    ("La LED RGB de la carte te dit ce que voit le lecteur : un éclair vert vif à chaque lecture de carte, vert fixe tant qu'une carte est posée sur le lecteur, rouge si la puce du lecteur cesse de répondre (un fil), éteinte sinon.",
     "La LED bleue de la carte (GPIO 2) te dit ce que voit le lecteur : un éclair à chaque lecture de carte, allumée fixe tant qu'une carte est posée sur le lecteur, clignotement rapide si la puce du lecteur cesse de répondre (un fil), éteinte sinon."),
    # --- son : ADC, I2S, PSRAM ---
    ("GPIO 36 est le canal 5 de l'ADC1", "GPIO 36 est le canal 0 de l'ADC1 (ADC1_CH0)"),
    ("avec le DMA de l'ADC (pas de <code>analogRead()</code> dans une boucle)", "avec l'ADC1 en mode continu (DMA via l'I2S0 de ton ESP32 : pas de <code>analogRead()</code> dans une boucle)"),
    ("attenuation 12 dB (0-3.1 V)", "attenuation 11 dB (0-3.1 V)"),
    ("enregistre dans la PSRAM, en commençant", ("enregistre dans la RAM interne, en commençant", "enregistre dans la PSRAM, en commençant")),
    ("Jusqu'à 12 clips, 6 MB, perdus au reset.", ("Un seul clip de 3 s au plus (96 Ko), perdu au reset.", "Jusqu'à 12 clips, 3 MB, perdus au reset.")),
    ("stockage de clips en PSRAM", ("stockage de clips en RAM", "stockage de clips en PSRAM")),
    ("sont d'abord rendus dans la PSRAM (jusqu'à 30 s), puis joués.", ("sont d'abord rendus dans la RAM interne (jusqu'à 4 s), puis joués.", "sont d'abord rendus dans la PSRAM (jusqu'à 30 s), puis joués.")),
    ("(30 s en PSRAM)", ("(4 s en RAM)", "(30 s en PSRAM)")),
    ("GPIO 4 et 14 sont les fils du RC522 du parcours RFID : débranche le lecteur, ou utilise les trois premières touches.",
     "GPIO 4, 13 et 14 sont partagés avec le RC522 du parcours RFID : débranche le lecteur avant d'utiliser ces trois touches."),
    ("deviennent des touches de la gamme pentatonique", "deviennent les trois premières touches de la gamme pentatonique"),
]
LEARN_FIX = {  # listes `learn` exactes
    ("03", "learn"): ("PSRAM", ("RAM interne par bandes", "PSRAM")),
    ("03b", "learn"): ("RAM interne vs PSRAM", ("RAM interne seule (sans PSRAM)", "RAM interne vs PSRAM")),
}

# Textes ajoutés : { id: { board|"both": [html,...] } } . « À savoir sur ta carte ».
ADAPT_ALL = [
    ("Pas de USB natif", "Ta carte n'a pas d'USB natif : le port USB passe par un convertisseur série (CH340 ou CP2102) et la console série reste branchée en permanence. Ce que le cours appelle « port COM » est ton seul port."),
]
ADAPT = {
    "01": ["La LED intégrée est une simple LED sur le <b>GPIO 2</b> (bleue) : <code>digitalWrite(2, HIGH)</code> l'allume. Il n'y a pas de LED RGB WS2812 comme sur le S3 : pour les couleurs, câble la LED RGB du kit (chapitre 5)."],
    "03": {"wroom": ["<b>WROOM : pas de PSRAM.</b> Dessine l'écran par bandes (ex. 10 bandes de 32 lignes, 11 Ko chacune) dans la RAM interne plutôt que dans une image complète de 106 Ko : avec le Wi-Fi allumé, la RAM disponible tombe vers 150 Ko."],
           "wrover": ["<b>WROVER : PSRAM disponible.</b> Active-la avec <code>BOARD_HAS_PSRAM</code> et demande le tampon avec <code>ps_malloc()</code>. Les GPIO 16 et 17 sont pris par la PSRAM : ce cours ne les utilise jamais."]},
    "03b": {"wroom": ["<b>WROOM :</b> les scènes de particules et la 3D sont à plafonner (≈ 300 particules, tampon par bandes). Les mesures du tableau de bord (heap libre, fps) seront plus basses que sur le S3."],
            "wrover": ["<b>WROVER :</b> tu peux garder une image complète en PSRAM, mais l'accès est plus lent que la RAM interne : vise ≈ 30 fps plutôt que les 60 du S3."]},
    "B5": ["<b>Capteur tactile :</b> sur l'ESP32 classique, <code>touchRead(4)</code> (GPIO 4 = pad T0) <i>baisse</i> au toucher (environ 70 → 10), à l'inverse du S3 où la valeur monte : inverse la comparaison si tu relis le code."],
    "B7": ["<b>Touches tactiles :</b> trois fils (GPIO 4, 13, 14) au lieu de cinq, car les pads tactiles de l'ESP32 classique sont en grande partie pris par l'écran ; la valeur de <code>touchRead()</code> baisse au toucher."],
    "R*": ["<b>Broches RC522 choisies pour ta carte :</b> aucune sur 6 à 11 (flash), 12 (démarrage) ni 16/17 (PSRAM du WROVER). IRQ est sur GPIO 4, qui a une résistance de rappel interne, car 34 à 39 n'en ont pas."],
    "S*": ["<b>I2S et ADC :</b> l'ESP32 classique n'a que 2 contrôleurs I2S, et l'ADC en mode continu occupe l'I2S0. Mets l'INMP441 sur l'I2S1 ; l'ampli joue sur l'I2S0 quand l'ADC est arrêté. La vue « mics » compare donc les deux micros à tour de rôle, pas en même temps.",
           "<b>Entrées seules :</b> GPIO 34 à 39 ne sont qu'en entrée et n'ont aucune résistance interne. Ici SD (GPIO 34), DO (35) et AO (36) sont des entrées : pour que SD « se lise comme des zéros » micro absent, ajoute une résistance de 10 kΩ de GPIO 34 vers GND.",
           "<b>ADC moins linéaire :</b> l'ADC de l'ESP32 classique s'écarte de la droite en dessous de 0,1 V et au-dessus de 3,1 V ; l'atténuation 11 dB couvre ≈ 0–3,1 V. Reste dans la plage grisée du scope."],
    "S4": {"wroom": ["<b>WROOM :</b> sans PSRAM, un clip tient dans 96 Ko de RAM interne (3 s à 16 kHz en 16 bits), pas dans 6 MB. La limite de 12 clips n'existe plus."],
           "wrover": ["<b>WROVER :</b> la PSRAM est vue sur 4 MB, soit 3 MB de clips au lieu des 6 MB du S3."]},
    "S7": {"wroom": ["<b>WROOM :</b> le tampon de synthèse tient en RAM interne : 4 s au maximum au lieu de 30 s."], "wrover": []},
}
RGB_NOTE = "La carte n'a pas de LED RGB intégrée : câble la LED RGB du kit (chapitre 5) sur trois broches libres, ou ignore les lignes qui parlent de la couleur de la LED RGB."
NO_WIDGET_NOTE = "Les simulateurs interactifs du site d'origine ne sont pas repris ici ; les explications sont conservées."

def to_pin(m):
    return m.group(1) + PINMAP.get(m.group(2), m.group(2))

def remap_text(s):
    s = re.sub(r"(GPIO\s?)(\d+)", to_pin, s)
    s = re.sub(r"(broche\s)(\d+)", to_pin, s)
    s = re.sub(r"(prise marquée\s)(\d+)", to_pin, s)
    return s

def adapt_text(s, board, used):
    cfg = BOARDS[board]
    for old, new in PRE:
        s = s.replace(old, new)
    s = re.sub(r'<span class="snd-parts">(?:<span class="(?:need|opt)">.*?</span>)*</span>', "", s)  # liste du matériel : reprise dans « requires »
    s = remap_text(s)
    for old, new in PHRASES:
        if new is None:
            continue
        pick = new if isinstance(new, str) else new[0 if board == "wroom" else 1]
        if old in s:
            used.add(old)
            s = s.replace(old, pick)
    s = s.replace("{B}", cfg["label"])
    s = s.replace("ESP32-S3", cfg["label"])
    return s

def walk(o, fn):
    if isinstance(o, str): return fn(o)
    if isinstance(o, list): return [walk(x, fn) for x in o]
    if isinstance(o, dict): return {k: walk(v, fn) for k, v in o.items()}
    return o

def clean(lesson, board, used):
    cfg = BOARDS[board]
    L = json.loads(json.dumps(lesson))  # copie
    lid = L["id"]
    # pins structurés : numéro remappé, rôle RGB -> LED
    def fix_pins(pins):
        out = []
        for p in pins:
            q = dict(p)
            q["pin"] = PINMAP.get(q["pin"], q["pin"])
            if q.get("role") == "RGB": q["role"] = "LED"
            out.append(q)
        return out
    def fix_body(b):
        if "pins" in b: b["pins"] = fix_pins(b["pins"])
        if "panels" in b:  # simulateurs React retirés : on garde titre + explication
            b["panels"] = [{"title": p["title"], **({"intro": p["intro"]} if p.get("intro") else {})} for p in b["panels"]]
        for k in ("usb", "boot"): b.pop(k, None)
        return b
    if L.get("kind") == "planned":
        return {"id": lid, "track": L["track"], "title": adapt_text(L["title"], board, used), "kind": "planned"}
    fix_body(L)
    for v in L.get("variants", []): fix_body(v)
    L.pop("preview", None); L.pop("status", None)
    for v in L.get("variants", []): v.pop("previewMode", None)
    # learn spéciaux avant le passage général
    def learn_fix(body):
        key = (lid, "learn")
        if key in LEARN_FIX and "learn" in body:
            old, new = LEARN_FIX[key]
            body["learn"] = [(new[0 if board == "wroom" else 1] if x == old or x == "RAM interne vs PSRAM" and lid == "03b" else x) for x in body["learn"]]
    learn_fix(L)
    for v in L.get("variants", []): learn_fix(v)
    L = walk(L, lambda s: adapt_text(s, board, used))
    # matériel
    L["requires"] = [{"id": h, "label": HW[h][0], "where": HW[h][1], "optional": bool(opt)} for h, opt in REQUIRES.get(lid, [])]
    # À savoir
    notes = []
    if lid == "00": notes += [ADAPT_ALL[0][1]]
    for key in (lid, lid[0] + "*"):
        v = ADAPT.get(key)
        if v is None: continue
        notes += v[board] if isinstance(v, dict) else v
    if "RGB" in json.dumps(L, ensure_ascii=False) and lid != "01":
        notes.append(RGB_NOTE)
    L["adapt"] = notes
    return L

def build(board, src):
    used = set()
    cfg = BOARDS[board]
    tracks = [t for t in src["tracks"] if t["id"] != "sensors"]
    out = {"board": board, "label": cfg["label"], "tracks": tracks, "lessons": {}}
    for tid, lessons in src["lessons"].items():
        out["lessons"][tid] = [clean(l, board, used) for l in lessons]
    out["pinmap"] = PINMAP
    out["noWidgetNote"] = NO_WIDGET_NOTE
    return out, used

def main():
    src = json.loads((CONTENT / "courses-src.json").read_text(encoding="utf-8"))
    all_used = set()
    for board in BOARDS:
        out, used = build(board, src)
        (CONTENT / f"courses-{board}.json").write_text(json.dumps(out, ensure_ascii=False, indent=1), encoding="utf-8")
        all_used |= used
    unused = [p[0] for p in PHRASES if p[1] is not None and p[0] not in all_used]
    if unused:
        print("Réécritures jamais appliquées :")
        for u in unused: print("  -", u[:90])
    print("ok")

if __name__ == "__main__":
    main()
