#!/usr/bin/env python3
"""Vérifications du site : python3 test_site.py (ne touche ni progress.json ni extra.json ni le vault)."""
import sys
sys.dont_write_bytecode = True

import http.client
import json
import re
import tempfile
import threading
from datetime import date, timedelta
from http.server import ThreadingHTTPServer
from pathlib import Path

import server

SITE_JS = ("game.js", "core.js", "home.js", "chapters.js", "shop.js", "reference.js", "cards.js", "dialog.js", "previews.js", "courses.js", "main.js")
CONTENT = server.load_content()
CHAPTERS = {str(c["num"]) for c in server.CHAPTERS}


def no_auth():
    """Les tests HTTP historiques testent les routes, pas le login (voir test_auth.py)."""
    saved, server.AUTH_REQUIRED = server.AUTH_REQUIRED, False
    return saved


def new_extra():
    return {"notes": {}, "dates": {}, "parts": {}, "bonus": {}, "quiz": {}, "projects": {}, "activity": [],
            "daily": {}, "play": {"boss": {}, "survival": 0}, "earned": {}, "cards": {}, "predict": {}, "cart": {}}


def days_ago(n):
    return (date.today() - timedelta(days=n)).isoformat()


def test_streak_counts_consecutive_days():
    extra = {"activity": [days_ago(2), days_ago(1), days_ago(0)], "dates": {}}
    assert server.rhythm({}, extra)["streak"] == 3


def test_streak_survives_until_end_of_today():
    extra = {"activity": [days_ago(2), days_ago(1)], "dates": {}}
    assert server.rhythm({}, extra)["streak"] == 2
    assert server.rhythm({}, {"activity": [days_ago(3)], "dates": {}})["streak"] == 0


def test_rate_counts_idle_days():
    progress = {str(n): "done" for n in (1, 2, 3)}
    dates = {"1": days_ago(60), "2": days_ago(59), "3": days_ago(58)}
    r = server.rhythm(progress, {"activity": [], "dates": dates})
    assert r["per_week"] < 1, r  # 3 chapitres en 61 jours, pas 3 par semaine


def test_apply_extra_rejects_bad_values():
    extra = new_extra()
    assert not server.apply_extra(extra, "quiz", "1", {"score": 3, "total": 2})
    assert not server.apply_extra(extra, "quiz", "1", {"score": -1, "total": 2})
    assert not server.apply_extra(extra, "quiz", "999", {"score": 1, "total": 2})
    assert not server.apply_extra(extra, "projects", "inconnu", "done")
    assert not server.apply_extra(extra, "bonus", "1", "oui")
    assert server.apply_extra(extra, "quiz", "1", {"score": 2, "total": 2})
    assert extra["quiz"]["1"]["score"] == 2


def test_cart_keeps_only_known_purchases():
    extra = new_extra()
    asin = next(b["asin"] for p in server.read_json(server.CONTENT_DIR / "projects.json", []) for b in p.get("buy") or [])
    assert not server.apply_extra(extra, "cart", "INCONNU", True)
    assert not server.apply_extra(extra, "cart", asin, "oui")
    assert server.apply_extra(extra, "cart", asin, True)
    assert extra["cart"] == {asin: True}
    assert server.apply_extra(extra, "cart", asin, False)
    assert extra["cart"] == {}


def test_card_schedule_spaces_reviews_out():
    today = date(2026, 11, 11)
    c = server.schedule(None, 2, today)
    assert (c["ivl"], c["due"], c["reps"], c["first"]) == (1, "2026-11-12", 1, "2026-11-11")
    c = server.schedule(c, 2, today)
    assert c["ivl"] == 3
    c = server.schedule(c, 2, today)
    assert c["ivl"] == round(3 * 2.5) and c["reps"] == 3
    hard = server.schedule(c, 1, today)
    assert hard["ivl"] < server.schedule(c, 2, today)["ivl"] < server.schedule(c, 3, today)["ivl"]
    again = server.schedule(c, 0, today)
    assert (again["ivl"], again["due"], again["reps"]) == (0, "2026-11-11", 0) and again["ease"] < c["ease"]
    assert server.schedule(None, 3, today)["ivl"] == 4
    worst = None
    for _ in range(30):
        worst = server.schedule(worst, 0, today)
    assert worst["ease"] == 1.3
    best = None
    for _ in range(30):
        best = server.schedule(best, 3, today)
    assert best["ivl"] == 365


def test_cards_are_validated_and_saved():
    extra = new_extra()
    card = CONTENT["cards"][0]["cards"][0]["id"]
    assert not server.apply_extra(extra, "cards", "inconnue", 2)
    assert not server.apply_extra(extra, "cards", card, 4)
    assert not server.apply_extra(extra, "cards", card, True)
    assert not server.apply_extra(extra, "cards", card, "2")
    assert server.apply_extra(extra, "cards", card, 2)
    assert extra["cards"][card]["due"] == (date.today() + timedelta(days=1)).isoformat()
    assert date.today().isoformat() in extra["activity"]


def test_predict_then_measure():
    extra = new_extra()
    assert not server.apply_extra(extra, "predict", "2", {"pred": 1})  # pas de défi au chapitre 2
    assert not server.apply_extra(extra, "predict", "1", {"meas": 5.8})  # mesure avant prédiction
    assert not server.apply_extra(extra, "predict", "1", {"pred": float("nan")})
    assert not server.apply_extra(extra, "predict", "1", {"pred": True})
    assert not server.apply_extra(extra, "predict", "1", {"pred": 1, "meas": 2})
    assert server.apply_extra(extra, "predict", "1", {"pred": 5.9})
    assert server.apply_extra(extra, "predict", "1", {"meas": 6.4})
    assert extra["predict"]["1"]["pred"] == 5.9 and extra["predict"]["1"]["meas"] == 6.4
    assert not server.apply_extra(extra, "predict", "1", {"pred": 6.4})  # on ne réécrit pas la prédiction après coup
    assert "predict:1" in extra["earned"]
    assert server.apply_extra(extra, "predict", "1", None)
    assert "1" not in extra["predict"] and "predict:1" not in extra["earned"]


def test_cards_and_predictions_are_well_formed():
    ids = [c["id"] for d in CONTENT["cards"] for c in d["cards"]]
    assert len(ids) >= 80 and len(ids) == len(set(ids))
    assert len({d["id"] for d in CONTENT["cards"]}) == len(CONTENT["cards"])
    for d in CONTENT["cards"]:
        assert d["title"] and d["sub"] and d["cards"], d["id"]
        for c in d["cards"]:
            assert c["id"].startswith(d["id"] + "-") and c["q"].strip() and c["a"].strip(), c["id"]
            assert "ch" not in c or str(c["ch"]) in CHAPTERS, c["id"]
    preds = {n: c["predict"] for n, c in CONTENT["chapters"].items() if "predict" in c}
    assert len(preds) >= 6
    assert all(set(p) == {"ask", "unit", "hint", "measure", "answer"} and all(p.values()) for p in preds.values())


def test_corrupt_file_is_not_treated_as_empty():
    with tempfile.TemporaryDirectory() as d:
        p = Path(d) / "x.json"
        assert server.read_json(p, {"vide": True}) == {"vide": True}
        p.write_text("{", encoding="utf-8")
        try:
            server.read_json(p, {})
        except json.JSONDecodeError:
            return
        raise AssertionError("un JSON abîmé doit lever une erreur")


def test_atomic_write_replaces_file():
    with tempfile.TemporaryDirectory() as d:
        p = Path(d) / "x.json"
        server.write_text_atomic(p, "a")
        server.write_text_atomic(p, "b")
        assert p.read_text() == "b" and not list(Path(d).glob("*.tmp"))


def test_wifi_literals_are_masked():
    with tempfile.TemporaryDirectory() as d:
        (Path(d) / "wifi.ino").write_text('const char* WIFI_SSID = "ReseauFictif";\nWiFi.softAP("Point","fictif1234");\nint led = 2;\n', encoding="utf-8")
        text = server.read_sources(Path(d))[0]["text"]
    assert "ReseauFictif" not in text and "fictif1234" not in text
    assert "int led = 2;" in text  # seules les lignes sensibles sont masquées


def test_content_links_are_valid():
    for p in CONTENT["projects"]:
        assert all(str(n) in CHAPTERS for n in p["requires"]), p["id"]
        assert p["solder"] in ("non", "oui") and p["print3d"] in ("non", "oui"), p["id"]
        image, version = p["image"].split("?v=")
        assert (server.SITE_DIR / image).is_file() and version == str(int((server.SITE_DIR / image).stat().st_mtime)), p["id"]
        assert all(b["name"] and b["qty"] > 0 and b["url"].startswith("https://www.amazon.fr/dp/") for b in p.get("buy", [])), p["id"]
        assert all(re.fullmatch(r"\d+,\d{2} €", b["price"]) for b in p.get("buy", [])), p["id"]  # lu par shop.js
        if "video" in p:
            assert len(p["video"]["id"]) == 11 and (server.SITE_DIR / p["real"].split("?v=")[0]).is_file(), p["id"]
            assert p["board"] and p["wiring"]["rows"], p["id"]
            assert all(kind in ("pwr", "gnd", "data", "i2c", "clk") for _, _, kind in p["wiring"]["rows"]), p["id"]
            assert all(s["url"].startswith("https://") for s in p["software"]), p["id"]
        assert all((server.SCHEMAS_DIR / f).is_file() for f in p.get("schemas", [])), p["id"]
        local = [l["url"].lstrip("/") for l in p.get("links", []) if l["url"].startswith("/")]
        assert all(u in server.STATIC_FILES or (u.startswith("combat/") and (server.COMBAT_DIR / "web" / u[7:]).is_file()) for u in local), p["id"]
        assert "code" not in p or server.read_sources(server.CODE_DIR / p["code"]), p["id"]
        assert all(s["title"] and s["items"] for s in p.get("spec", [])), p["id"]
    for n, pins in CONTENT["pins"].items():
        assert n in CHAPTERS, n
        assert all(str(e["gpio"]) in CONTENT["board"] for e in pins), n
    for n, c in CONTENT["chapters"].items():
        for i, q in enumerate(c.get("quiz", [])):
            assert 0 <= q["answer"] < len(q["choices"]), (n, i)


def test_quiz_keeps_best_score_and_counts_tries():
    extra = new_extra()
    assert server.apply_extra(extra, "quiz", "1", {"score": 4, "total": 4})
    assert server.apply_extra(extra, "quiz", "1", {"score": 1, "total": 4})
    q = extra["quiz"]["1"]
    assert (q["score"], q["total"], q["tries"]) == (4, 4, 2)
    assert server.apply_extra(extra, "quiz", "2", {"score": 2, "total": 2})
    assert server.apply_extra(extra, "quiz", "2", {"score": 4, "total": 4})  # même proportion, plus de questions
    assert extra["quiz"]["2"]["total"] == 4
    assert server.apply_extra(extra, "quiz", "3", {"score": 3, "total": 4})
    assert server.apply_extra(extra, "quiz", "3", {"score": 1, "total": 2})  # 50 % < 75 %
    assert extra["quiz"]["3"]["score"] == 3


def test_play_modes_validate_and_count():
    extra = new_extra()
    today = date.today().isoformat()
    assert server.apply_extra(extra, "play", "review", {"score": 4, "total": 5})
    assert server.apply_extra(extra, "play", "daily", {"score": 3, "total": 3})
    assert server.apply_extra(extra, "play", "survival", {"run": 12})
    assert server.apply_extra(extra, "play", "survival", {"run": 5})
    assert extra["play"]["survival"] == 12
    assert server.apply_extra(extra, "play", "boss", {"world": 1, "score": 7, "total": 9, "won": True})
    assert server.apply_extra(extra, "play", "boss", {"world": 2, "score": 2, "total": 5, "won": False})
    assert list(extra["play"]["boss"]) == ["1"]
    day = extra["daily"][today]
    assert day["review"] == 1 and day["daily"] == 1 and day["survival"] == 2 and day["boss"] == 2
    assert day["correct"] == 4 + 3 + 12 + 5 + 7 + 2
    for bad in ({"world": 9, "score": 1, "total": 2, "won": True}, {"world": 1, "score": 5, "total": 2}, "x"):
        assert not server.apply_extra(extra, "play", "boss", bad)
    assert not server.apply_extra(extra, "play", "survival", {"run": -1})
    assert not server.apply_extra(extra, "play", "inconnu", {"score": 1, "total": 1})


def test_daily_counters_follow_actions():
    extra = new_extra()
    today = date.today().isoformat()
    server.apply_extra(extra, "notes", "1", "bonjour")
    server.apply_extra(extra, "notes", "1", "bonjour")  # inchangée : ne recompte pas
    server.apply_extra(extra, "bonus", "1", True)
    server.apply_extra(extra, "bonus", "1", True)
    server.apply_extra(extra, "parts", "1", {"LED": True, "Câble USB": True})
    assert extra["daily"][today] == {"note": 1, "bonus": 1, "parts": 2}


def test_undoing_an_action_removes_its_quest_points():
    today = date.today().isoformat()
    extra = new_extra()
    server.apply_extra(extra, "bonus", "1", True)
    server.apply_extra(extra, "bonus", "1", False)
    server.apply_extra(extra, "bonus", "1", True)
    server.apply_extra(extra, "parts", "1", {"LED": True})
    server.apply_extra(extra, "parts", "1", {})
    server.apply_extra(extra, "notes", "1", "a")
    server.apply_extra(extra, "notes", "1", "")
    assert extra["daily"] == {today: {"bonus": 1}}, extra["daily"]
    server.apply_extra(extra, "bonus", "1", False)
    assert extra["daily"] == {} and extra["earned"] == {}


def test_chapter_points_follow_real_status():
    today = date.today().isoformat()
    extra = new_extra()
    progress = {"3": "done"}
    extra["dates"]["3"] = today
    extra["daily"][today] = {"chapter": 3}  # anciens points gonflés par des allers-retours
    server.recount_chapters(extra, progress)
    assert extra["daily"][today]["chapter"] == 1
    progress["3"] = "doing"
    extra["dates"].pop("3")
    server.recount_chapters(extra, progress)
    assert extra["daily"] == {}


def test_every_boss_world_is_valid():
    worlds = CONTENT["worlds"]
    assert sorted(c for w in worlds for c in w["chapters"]) == sorted(int(n) for n in CHAPTERS)
    for w in worlds:
        assert len(w["chapters"]) * 2 <= sum(len(CONTENT["chapters"][str(n)]["quiz"]) for n in w["chapters"])
        assert (server.SITE_DIR / "badges" / f"boss-{w['id']}.webp").is_file(), w["id"]


def test_every_badge_has_an_image():
    ids = re.findall(r'^  \{ id: "(\w+)", title: "[^"]*", hint', (server.SITE_DIR / "game.js").read_text(encoding="utf-8"), re.M)
    assert len(ids) == 23, ids
    missing = [i for i in ids if not (server.SITE_DIR / "badges" / f"{i}.webp").is_file()]
    assert not missing, missing


def test_products_are_described_once():
    raw = json.loads((server.CONTENT_DIR / "projects.json").read_text(encoding="utf-8"))
    products = json.loads((server.CONTENT_DIR / "products.json").read_text(encoding="utf-8"))
    used = {b["asin"] for p in raw for b in p.get("buy", [])}
    assert used <= set(products), used - set(products)
    assert set(products) <= used, set(products) - used
    assert all(set(b) <= {"asin", "qty", "optional", "note"} for p in raw for b in p.get("buy", []))  # rien d'autre à recopier par projet


def test_scripts_are_served_in_page_order():
    page = (server.SITE_DIR / "index.html").read_text(encoding="utf-8")
    assert re.findall(r'<script src="([\w.]+\.js)">', page) == list(SITE_JS)
    assert all(f in server.STATIC_FILES for f in SITE_JS)
    assert not (server.SITE_DIR / "app.js").exists()  # sinon une copie périmée traînerait


def test_app_icon_and_manifest_are_wired():
    page = (server.SITE_DIR / "index.html").read_text(encoding="utf-8")
    manifest = json.loads((server.SITE_DIR / "manifest.webmanifest").read_text(encoding="utf-8"))
    assert "manifest.webmanifest" in server.STATIC_FILES
    for href in ('rel="icon"', 'rel="apple-touch-icon"', 'rel="manifest"'):
        assert href in page, href
    for icon in manifest["icons"]:
        assert (server.SITE_DIR / icon["src"].lstrip("/")).is_file(), icon["src"]
    assert manifest["display"] == "standalone" and manifest["start_url"] == "/"


def test_every_art_icon_exists():
    # art("nom") et art: "nom" dans les fichiers .js du site doivent pointer vers icons/<nom>.webp
    names = set()
    for f in SITE_JS:
        text = (server.SITE_DIR / f).read_text(encoding="utf-8")
        names |= set(re.findall(r'\bart\("(\w+)"', text)) | set(re.findall(r'\bart: "(\w+)"', text)) | set(re.findall(r'\bimg: "(\w+)"', text))
        names |= {"sun", "moon", "niveau-1", "niveau-2", "niveau-3"}  # choisis par art(dark ? "sun" : "moon") et art(`niveau-${level}`)
    assert len(names) >= 15, names
    missing = [n for n in sorted(names) if not (server.SITE_DIR / "icons" / f"{n}.webp").is_file()]
    assert not missing, missing
    assert all((server.SITE_DIR / "icons" / f).is_file() for f in ("icon-64.png", "apple-touch-icon.png", "icon-192.png", "icon-512.png"))


COURSE_BAD_PINS = {"1", "3", "6", "7", "8", "9", "10", "11", "12", "15", "16", "17"}  # UART0, flash, PSRAM du WROVER, démarrage
COURSE_INPUT_ONLY = {"34", "35", "36", "39"}
COURSE_INPUT_ROLES = {"AO", "DO", "SD"}


def course_lessons(board):
    data = server.load_courses(board)
    assert data and data["board"] == board
    return data, [l for ls in data["lessons"].values() for l in ls]


def course_strings(o):
    if isinstance(o, str):
        yield o
    elif isinstance(o, list):
        for x in o:
            yield from course_strings(x)
    elif isinstance(o, dict):
        for v in o.values():
            yield from course_strings(v)


def test_courses_exist_for_both_boards_and_cover_every_lesson():
    counts = {}
    for board in server.COURSE_BOARDS:
        data, lessons = course_lessons(board)
        counts[board] = len(lessons)
        assert data["label"] == {"wroom": "ESP32-WROOM", "wrover": "ESP32-WROVER"}[board]
        assert {l["track"] for l in lessons} == {"intro", "display", "wifi", "rfid", "ble", "sound"}
        ids = [l["id"] for l in lessons]
        assert len(ids) == len(set(ids)) == 34, ids
        for l in lessons:
            if l["kind"] == "planned":
                continue
            assert l["title"] and (l.get("steps") or l.get("variants")), l["id"]
            assert all(r["where"] in ("kit", "buy") for r in l["requires"]), l["id"]
    assert len(set(counts.values())) == 1


def test_course_pins_are_valid_for_each_board():
    for board in server.COURSE_BOARDS:
        data, lessons = course_lessons(board)
        for l in lessons:
            if l["kind"] == "planned":
                continue
            for body in [l, *l.get("variants", [])]:
                used = [p["pin"] for p in body.get("pins", []) if p["pin"].isdigit()]
                assert not set(used) & COURSE_BAD_PINS, (board, l["id"], used)
                assert len(used) == len(set(used)), (board, l["id"], used)  # une broche ne sert qu'à un rôle
                for p in body.get("pins", []):
                    if p["pin"] in COURSE_INPUT_ONLY:
                        assert p["role"] in COURSE_INPUT_ROLES, (board, l["id"], p)  # 34-39 : entrées seules
            for text in course_strings({k: v for k, v in l.items() if k != "adapt"}):  # les notes « sur ta carte » citent les broches interdites pour les expliquer
                for m in re.finditer(r"(?:GPIO\s?|broche\s)(\d+)(?![\dV.])", text):
                    assert m.group(1) not in COURSE_BAD_PINS, (board, l["id"], text[:120])


def test_course_text_has_no_s3_leftovers_and_no_simulators():
    for board in server.COURSE_BOARDS:
        data, lessons = course_lessons(board)
        for l in lessons:
            for text in course_strings(l):
                assert "ESP32-S3" not in text.replace("sur le S3", ""), (board, l["id"], text[:100])
                assert "usbmodem" not in text, (board, l["id"])
            for body in [l, *l.get("variants", [])]:
                assert "preview" not in body and "usb" not in body, (board, l["id"])
                assert all("widget" not in p for p in body.get("panels", [])), (board, l["id"])
    wroom = json.dumps(course_lessons("wroom")[1], ensure_ascii=False)
    wrover = json.dumps(course_lessons("wrover")[1], ensure_ascii=False)
    assert "le WROOM n'en a pas" in wroom and "PSRAM <b>8 MB</b>" in wrover  # mémoire différente selon la carte


def test_course_files_match_their_generator():
    import importlib, sys as _sys
    _sys.path.insert(0, str(server.BASE_DIR / "tools"))
    build = importlib.import_module("build_courses")
    src = server.CONTENT_DIR / "courses-src.json"
    if not src.is_file():
        return
    for board in server.COURSE_BOARDS:
        out, _ = build.build(board, json.loads(src.read_text(encoding="utf-8")))
        assert json.loads(json.dumps(out)) == server.load_courses(board), f"relance python3 tools/build_courses.py ({board})"


def test_courses_endpoint_checks_the_board():
    saved_auth = no_auth()
    httpd = ThreadingHTTPServer(("127.0.0.1", 0), server.Handler)
    threading.Thread(target=httpd.serve_forever, daemon=True).start()
    try:
        def status(path):
            c = http.client.HTTPConnection("127.0.0.1", httpd.server_address[1], timeout=5)
            c.request("GET", path)
            r = c.getresponse()
            body = r.read()
            c.close()
            return r.status, body
        assert status("/api/courses?board=wrover")[0] == 200
        assert json.loads(status("/api/courses?board=wroom")[1])["board"] == "wroom"
        assert status("/api/courses?board=s3")[0] == 400
        assert status("/api/courses")[0] == 400
        assert status("/courses.js")[0] == 200
    finally:
        httpd.shutdown()
        server.AUTH_REQUIRED = saved_auth


def test_undoing_does_not_count_as_activity():
    extra = new_extra()
    server.apply_extra(extra, "bonus", "1", False)
    server.apply_extra(extra, "notes", "1", "")
    server.apply_extra(extra, "parts", "1", {})
    server.apply_extra(extra, "projects", CONTENT["projects"][0]["id"], "todo")
    assert extra["activity"] == []
    server.apply_extra(extra, "bonus", "1", True)
    assert extra["activity"] == [date.today().isoformat()]


def test_state_gives_the_server_day():
    assert server.state_payload()["extra"]["today"] == date.today().isoformat()


def test_camera_page_header_is_up_to_date():
    import gzip
    folder = server.CODE_DIR / "34_Camera" / "Sketch_34.1_CameraWebServer"
    header = (folder / "camera_ui.h").read_text(encoding="utf-8")
    blob = bytes(int(h, 16) for h in re.findall(r"0x([0-9A-F]{2})", header))
    assert gzip.decompress(blob) == (folder / "ui.html").read_bytes(), "relance : python3 build_ui.py"
    assert f"camera_ui_html_gz_len {len(blob)}" in header


def test_http_layer_refuses_bad_requests():
    saved_auth = no_auth()
    saved = (server.PROGRESS_FILE, server.EXTRA_FILE, server.VAULT_NOTE)
    with tempfile.TemporaryDirectory() as d:
        server.PROGRESS_FILE, server.EXTRA_FILE, server.VAULT_NOTE = (Path(d) / n for n in ("p.json", "e.json", "v.md"))
        httpd = ThreadingHTTPServer(("127.0.0.1", 0), server.Handler)
        threading.Thread(target=httpd.serve_forever, daemon=True).start()
        port = httpd.server_address[1]

        def call(method, path, body=None, headers=None):
            c = http.client.HTTPConnection("127.0.0.1", port, timeout=5)
            h = {"Content-Type": "application/json", **(headers or {})}
            c.request(method, path, body, h)
            r = c.getresponse()
            r.read()
            c.close()
            return r.status

        try:
            assert call("GET", "/api/state") == 200
            assert call("GET", "/api/state", headers={"Host": "evil.example:8743"}) == 403  # DNS rebinding
            assert call("GET", "/schemas/..%2fserver.py") == 404
            assert call("GET", "/freenove/..%2fsite%2fserver.py") == 404
            assert call("GET", "/freenove/C/Sketches/Sketch_01.1_Blink/Sketch_01.1_Blink.ino") == 404  # sources : seulement via /api/code
            if server.FREENOVE_ROOT.is_dir():  # le kit Freenove n'est pas dans le dépôt GitHub
                assert call("GET", "/freenove/ESP32_Pinout_V3.0.png") == 200
            assert call("POST", "/api/progress", '{"chapter": 1, "status": "done"}', {"Content-Type": "text/plain"}) == 415
            assert call("POST", "/api/progress", '{"chapter": 1, "status": []}') == 400
            assert call("POST", "/api/extra", '{"section": "projects", "key": "x", "value": {}}') == 400
            assert call("POST", "/api/progress", b"\xff\xfe") == 400
            assert call("POST", "/api/progress", "{" + " " * (server.MAX_BODY + 1)) == 400
            assert call("POST", "/api/open", '{"kind": "freenove", "chapter": "\\u00b2"}') == 200  # 127.0.0.1 : pas de plantage
            assert call("POST", "/api/progress", '{"chapter": 1, "status": "done"}') == 200
            assert json.loads(server.PROGRESS_FILE.read_text())["1"] == "done"
        finally:
            httpd.shutdown()
            server.AUTH_REQUIRED = saved_auth
            server.PROGRESS_FILE, server.EXTRA_FILE, server.VAULT_NOTE = saved


def test_game_logic_in_node():
    import shutil, subprocess
    if not shutil.which("node"):
        return
    r = subprocess.run(["node", str(server.SITE_DIR / "test_game.js")], capture_output=True, text=True)
    assert r.returncode == 0, r.stdout + r.stderr


def test_project_code_is_served():
    saved_auth = no_auth()
    httpd = ThreadingHTTPServer(("127.0.0.1", 0), server.Handler)
    threading.Thread(target=httpd.serve_forever, daemon=True).start()

    def get(query):
        c = http.client.HTTPConnection("127.0.0.1", httpd.server_address[1], timeout=5)
        c.request("GET", f"/api/code?{query}")
        data = json.loads(c.getresponse().read())
        c.close()
        return data

    try:
        assert "centrale_alarme.ino" in [f["name"] for f in get("project=centrale-alarme")["perso"]]
        lampe = get("project=lampe-3d-home-assistant")["perso"]
        assert {"README.md", "lampe-esphome.yaml", "automations-home-assistant.yaml", "secrets.exemple.yaml"} <= {f["name"] for f in lampe}
        assert all(f["text"].strip() for f in lampe)
        bras = get("project=bras-robotique-5dof")["perso"]
        assert {"README.md", "bras_robotique_5dof.ino", "config.h"} <= {f["name"] for f in bras}
        assert all(f["text"].strip() for f in bras)
        assert get("project=inconnu") == {"perso": [], "freenove": []}
        if server.FREENOVE_ROOT.is_dir():  # le kit Freenove n'est pas dans le dépôt GitHub
            assert get("chapter=7")["freenove"]
    finally:
        httpd.shutdown()
        server.AUTH_REQUIRED = saved_auth


def test_combat_game_is_served_and_its_logic_passes():
    saved_auth = no_auth()
    import shutil, subprocess
    httpd = ThreadingHTTPServer(("127.0.0.1", 0), server.Handler)
    threading.Thread(target=httpd.serve_forever, daemon=True).start()

    def status(path):
        c = http.client.HTTPConnection("127.0.0.1", httpd.server_address[1], timeout=5)
        c.request("GET", path)
        code = c.getresponse().status
        c.close()
        return code

    try:
        for name in ("combat.html", "jeu.js", "fond.webp", "joueur.webp", "ennemi.webp", "boum.webp"):
            assert status(f"/combat/{name}") == 200, name
        assert status("/combat/../config.h") == 404
        assert status("/combat/config.h") == 404
        c = http.client.HTTPConnection("127.0.0.1", httpd.server_address[1], timeout=5)
        c.request("GET", "/schemas/projet_manette_inclinaison_plan.svg")
        assert c.getresponse().getheader("Content-Type") == "image/svg+xml"
        c.close()
    finally:
        httpd.shutdown()
        server.AUTH_REQUIRED = saved_auth
    if shutil.which("node"):
        r = subprocess.run(["node", str(server.COMBAT_DIR / "web" / "test_jeu.js")], capture_output=True, text=True)
        assert r.returncode == 0, r.stdout + r.stderr


def test_project_wiring_matches_its_sketch():
    """Le tableau de câblage de la fiche et les broches du sketch ne peuvent pas diverger."""
    for p in CONTENT["projects"]:
        if "code" not in p or "wiring" not in p:
            continue
        configs = sorted((server.CODE_DIR / p["code"]).rglob("config.h"))
        defined = set()
        if configs:
            for f in configs:
                pins = re.findall(r"^#define PIN_\w+\s+(\d+)", f.read_text(encoding="utf-8"), re.M)
                assert pins and len(set(pins)) == len(pins), f"{p['id']} : une broche sert deux fois dans {f.name}"
                defined |= set(pins)
        else:  # projet ESPHome : les broches vivent dans le YAML servi par le lecteur de code
            text = "\n".join(f["text"] for f in server.read_sources(server.CODE_DIR / p["code"]))
            defined = set(re.findall(r"GPIO(\d+)", text))
        wired = [m.group(1) for pin, _, _ in p["wiring"]["rows"] if (m := re.fullmatch(r"GPIO ?(\d+)", pin))]
        assert sorted(wired) == sorted(defined), f"{p['id']} : câblage {sorted(set(wired) ^ defined)} absent d'un côté"
        assert all(CONTENT["board"][g]["level"] != "bad" for g in defined), p["id"]
        assert all(kind in ("pwr", "gnd", "data", "i2c", "clk") for _, _, kind in p["wiring"]["rows"]), p["id"]


def test_tailscale_access_retries_until_the_address_is_ready():
    saved_auth = no_auth()
    ips = iter(["192.0.2.1", None, "127.0.0.1"])  # 192.0.2.1 : adresse de test, jamais attribuée à la machine
    real, server.tailscale_ip = server.tailscale_ip, lambda: next(ips)
    with ThreadingHTTPServer(("127.0.0.1", 0), None) as probe:
        port = probe.server_address[1]
    try:
        threading.Thread(target=server.serve_tailscale, args=(port, 0.05), daemon=True).start()
        for _ in range(100):
            try:
                c = http.client.HTTPConnection("127.0.0.1", port, timeout=1)
                c.request("GET", "/")
                assert c.getresponse().status == 200
                return
            except ConnectionRefusedError:
                threading.Event().wait(0.05)
        raise AssertionError("le serveur Tailscale n'a jamais démarré")
    finally:
        server.tailscale_ip = real
        server.AUTH_REQUIRED = saved_auth


if __name__ == "__main__":
    tests = [f for name, f in sorted(globals().items()) if name.startswith("test_")]
    for t in tests:
        t()
        print("ok", t.__name__)
    print(f"{len(tests)} vérifications passées")
