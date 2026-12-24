#!/usr/bin/env python3
"""Site local de suivi ESP32 : sert les pages, stocke l'avancement, et le
synchronise dans le vault Obsidian Jarvis (wiki/plan/esp32-progression.md).
Lancer avec: python3 server.py (puis ouvrir http://127.0.0.1:8743/)
"""
import base64
import hashlib
import hmac
import json
import math
import mimetypes
import os
import re
import secrets
import subprocess
import sys
import threading
import time
from datetime import date, datetime, timedelta, timezone
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, unquote, urlparse, urlsplit

BASE_DIR = Path(__file__).resolve().parent.parent
SITE_DIR = BASE_DIR / "site"
SCHEMAS_DIR = BASE_DIR / "schemas"
CODE_DIR = BASE_DIR / "Code"
COMBAT_DIR = CODE_DIR / "Projets" / "combat_aerien"
FREENOVE_ROOT = BASE_DIR / "Freenove_Ultimate_Starter_Kit_for_ESP32-master"
SKETCHES_DIR = FREENOVE_ROOT / "C" / "Sketches"
TUTORIAL_PDF = FREENOVE_ROOT / "C" / "C_Tutorial.pdf"
CODE_DIRS = {"Sketches", "Libraries", "Processing", "Python_Codes", "Python_Libraries"}
DOC_EXTS = {".pdf", ".jpg", ".jpeg", ".png"}
DRIVER_EXTS = {".zip", ".exe"}
CHAPTERS_FILE = SITE_DIR / "chapters.json"
DATA_DIR = Path(os.environ.get("ESP32_DATA_DIR") or SITE_DIR)  # en conteneur : un volume, hors de l'image
PROGRESS_FILE = DATA_DIR / "progress.json"
EXTRA_FILE = DATA_DIR / "extra.json"
CONTENT_DIR = SITE_DIR / "content"
VAULT_NOTE = Path(
    "/Users/jo/Library/Mobile Documents/iCloud~md~obsidian/Documents/Jarvis Vault/wiki/plan/esp32-progression.md"
)

STATUS_LABELS = {"todo": "À faire", "doing": "En cours", "done": "Fait"}
CHAPTERS = json.loads(CHAPTERS_FILE.read_text(encoding="utf-8"))
CHAPTER_NUMS = {str(c["num"]) for c in CHAPTERS}
SECRET_LINE = re.compile(r"(ssid|passw|psk|token|api_?key|softap|wifi\.begin)", re.I)
CODE_SUFFIXES = {".ino", ".h", ".cpp", ".c", ".py", ".html", ".js", ".yaml", ".yml", ".md"}
STATIC_FILES = {
    "index.html": "text/html; charset=utf-8",
    "game.js": "application/javascript; charset=utf-8",
    "core.js": "application/javascript; charset=utf-8",
    "home.js": "application/javascript; charset=utf-8",
    "chapters.js": "application/javascript; charset=utf-8",
    "shop.js": "application/javascript; charset=utf-8",
    "reference.js": "application/javascript; charset=utf-8",
    "cards.js": "application/javascript; charset=utf-8",
    "dialog.js": "application/javascript; charset=utf-8",
    "courses.js": "application/javascript; charset=utf-8",
    "previews.js": "application/javascript; charset=utf-8",
    "main.js": "application/javascript; charset=utf-8",
    "style.css": "text/css; charset=utf-8",
    "manifest.webmanifest": "application/manifest+json; charset=utf-8",
    "traces.svg": "image/svg+xml",
}
MAX_BODY = 64_000
ALLOWED_HOSTS = {"127.0.0.1", "localhost", "::1"}  # main() y ajoute l'IP Tailscale
LOCK = threading.Lock()  # un seul « lire, modifier, écrire » à la fois


def read_json(path: Path, default):
    # Un fichier absent donne la valeur par défaut ; un fichier abîmé lève une erreur
    # plutôt que d'être pris pour un fichier vide et écrasé au prochain enregistrement.
    try:
        return json.loads(path.read_text(encoding="utf-8"))
    except FileNotFoundError:
        return default


def write_text_atomic(path: Path, text: str) -> None:
    tmp = path.with_name(path.name + ".tmp")
    tmp.write_text(text, encoding="utf-8")
    os.replace(tmp, path)


# ---------------------------------------------------------------------------
# Stockage (Postgres en production Dokploy, JSON en dev local) et authentification
#
# DATABASE_URL présent  -> Postgres (tables users / sessions / app_state JSONB)
# DATABASE_URL absent   -> fichiers JSON dans DATA_DIR (progress.json, extra.json,
#                          auth.json) : dev local uniquement, aucune donnée perdue,
#                          l'authentification reste active dans les deux cas.
# ESP32_AUTH_DISABLED=1 -> pas d'auth (dev/tests seulement, jamais en production)
# ---------------------------------------------------------------------------

AUTH_REQUIRED = os.environ.get("ESP32_AUTH_DISABLED", "").lower() not in ("1", "true", "yes")
SESSION_COOKIE = "esp32_session"
AUTH_FILE = DATA_DIR / "auth.json"
STORE = None
STORE_LOCK = threading.Lock()


def _env_bool(name: str) -> bool:
    return os.environ.get(name, "").lower() in ("1", "true", "yes")


def _now() -> datetime:
    return datetime.now(timezone.utc)


def _session_days() -> int:
    try:
        return max(1, int(os.environ.get("ESP32_SESSION_DAYS", "7")))
    except ValueError:
        return 7


def hash_password(password: str) -> str:
    """scrypt (stdlib) : format scrypt$n$r$p$sel_b64$hash_b64, jamais de clair."""
    salt = secrets.token_bytes(16)
    derived = hashlib.scrypt(password.encode("utf-8"), salt=salt, n=16384, r=8, p=1, dklen=32)
    return "scrypt$16384$8$1${}${}".format(
        base64.b64encode(salt).decode(), base64.b64encode(derived).decode())


def verify_password(password: str, stored: str) -> bool:
    try:
        scheme, n, r, p, salt_b64, hash_b64 = stored.split("$")
        if scheme != "scrypt":
            return False
        expected = base64.b64decode(hash_b64)
        derived = hashlib.scrypt(password.encode("utf-8"), salt=base64.b64decode(salt_b64),
                                 n=int(n), r=int(r), p=int(p), dklen=len(expected))
    except (ValueError, TypeError):
        return False
    return hmac.compare_digest(derived, expected)


_DUMMY_HASH = None


def _dummy_hash() -> str:
    """Hash factice : un utilisateur inconnu coûte le même temps qu'un mauvais mot de passe."""
    global _DUMMY_HASH
    if _DUMMY_HASH is None:
        _DUMMY_HASH = hash_password(secrets.token_urlsafe(24))
    return _DUMMY_HASH


class RateLimiter:
    """Échecs de login par (IP, utilisateur) : 5 échecs / 5 minutes -> 429."""

    def __init__(self, max_failures: int = 5, window_seconds: int = 300):
        self.max_failures = max_failures
        self.window = window_seconds
        self.failures: dict[tuple, list[float]] = {}
        self.lock = threading.Lock()

    def _recent(self, key, now: float) -> list[float]:
        return [t for t in self.failures.get(key, []) if now - t < self.window]

    def blocked(self, key, now: float | None = None) -> bool:
        now = time.monotonic() if now is None else now
        with self.lock:
            return len(self._recent(key, now)) >= self.max_failures

    def record_failure(self, key, now: float | None = None) -> None:
        now = time.monotonic() if now is None else now
        with self.lock:
            self.failures[key] = self._recent(key, now) + [now]

    def clear(self, key) -> None:
        with self.lock:
            self.failures.pop(key, None)


LOGIN_LIMITER = RateLimiter()


def state_counts(progress: dict, extra: dict) -> dict:
    """Comptes de vérification import/export (mêmes clés que le backup du 23/12)."""
    counts = {"progress": len(progress)}
    for key in ("notes", "dates", "parts", "bonus", "quiz", "projects", "activity",
                "daily", "play", "earned", "cards", "predict", "cart"):
        value = extra.get(key, {})
        counts[key] = len(value) if hasattr(value, "__len__") else 0
    return counts


class JsonStore:
    """Dev local sans DATABASE_URL : mêmes données, mêmes comptes, fichiers JSON."""

    kind = "json"

    def __init__(self):
        self.lock = threading.RLock()

    # -- état (progress / extra) : chemins relus à chaque fois (tests, DATA_DIR)
    def get_state(self, name: str):
        path = PROGRESS_FILE if name == "progress" else EXTRA_FILE
        return read_json(path, None)

    def set_state(self, name: str, data: dict) -> None:
        path = PROGRESS_FILE if name == "progress" else EXTRA_FILE
        path.parent.mkdir(parents=True, exist_ok=True)
        write_text_atomic(path, json.dumps(data, ensure_ascii=False, indent=2))

    def has_state(self) -> bool:
        return PROGRESS_FILE.is_file() or EXTRA_FILE.is_file()

    def ping(self) -> bool:
        return True

    # -- comptes et sessions
    def _auth(self) -> dict:
        data = read_json(AUTH_FILE, {"users": [], "sessions": []})
        data.setdefault("users", [])
        data.setdefault("sessions", [])
        return data

    def _save_auth(self, data: dict) -> None:
        AUTH_FILE.parent.mkdir(parents=True, exist_ok=True)
        write_text_atomic(AUTH_FILE, json.dumps(data, ensure_ascii=False, indent=2))
        try:
            os.chmod(AUTH_FILE, 0o600)
        except OSError:
            pass

    def count_users(self) -> int:
        return len(self._auth()["users"])

    def create_user(self, username: str, password_hash: str, must_change: bool) -> dict:
        with self.lock:
            data = self._auth()
            user = {"id": max((u["id"] for u in data["users"]), default=0) + 1,
                    "username": username, "password_hash": password_hash,
                    "must_change_password": bool(must_change)}
            data["users"].append(user)
            self._save_auth(data)
            return dict(user)

    def get_user(self, username: str):
        return next((dict(u) for u in self._auth()["users"] if u["username"] == username), None)

    def get_user_by_id(self, user_id: int):
        return next((dict(u) for u in self._auth()["users"] if u["id"] == user_id), None)

    def update_password(self, user_id: int, password_hash: str) -> None:
        with self.lock:
            data = self._auth()
            for u in data["users"]:
                if u["id"] == user_id:
                    u["password_hash"] = password_hash
                    u["must_change_password"] = False
            self._save_auth(data)

    def create_session(self, token_hash: str, user_id: int, csrf: str, expires_at: datetime) -> None:
        with self.lock:
            data = self._auth()
            data["sessions"] = [s for s in data["sessions"]
                                if datetime.fromisoformat(s["expires_at"]) > _now()]
            data["sessions"].append({"token_hash": token_hash, "user_id": user_id,
                                     "csrf_token": csrf, "expires_at": expires_at.isoformat()})
            self._save_auth(data)

    def get_session(self, token_hash: str):
        s = next((dict(s) for s in self._auth()["sessions"] if s["token_hash"] == token_hash), None)
        if s:
            s["expires_at"] = datetime.fromisoformat(s["expires_at"])
        return s

    def update_session_csrf(self, token_hash: str, csrf: str) -> None:
        with self.lock:
            data = self._auth()
            for s in data["sessions"]:
                if s["token_hash"] == token_hash:
                    s["csrf_token"] = csrf
            self._save_auth(data)

    def delete_session(self, token_hash: str) -> None:
        with self.lock:
            data = self._auth()
            data["sessions"] = [s for s in data["sessions"] if s["token_hash"] != token_hash]
            self._save_auth(data)

    def delete_other_sessions(self, user_id: int, keep_token_hash: str) -> None:
        with self.lock:
            data = self._auth()
            data["sessions"] = [s for s in data["sessions"]
                                if s["user_id"] != user_id or s["token_hash"] == keep_token_hash]
            self._save_auth(data)


MIGRATIONS = [
    """CREATE TABLE IF NOT EXISTS users (
         id SERIAL PRIMARY KEY,
         username TEXT NOT NULL UNIQUE,
         password_hash TEXT NOT NULL,
         must_change_password BOOLEAN NOT NULL DEFAULT TRUE,
         created_at TIMESTAMPTZ NOT NULL DEFAULT now())""",
    """CREATE TABLE IF NOT EXISTS sessions (
         token_hash TEXT PRIMARY KEY,
         user_id INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,
         csrf_token TEXT NOT NULL,
         expires_at TIMESTAMPTZ NOT NULL,
         created_at TIMESTAMPTZ NOT NULL DEFAULT now())""",
    "CREATE INDEX IF NOT EXISTS sessions_user_idx ON sessions(user_id)",
    "CREATE INDEX IF NOT EXISTS sessions_expiry_idx ON sessions(expires_at)",
    """CREATE TABLE IF NOT EXISTS app_state (
         key TEXT PRIMARY KEY CHECK (key IN ('progress', 'extra')),
         value JSONB NOT NULL,
         updated_at TIMESTAMPTZ NOT NULL DEFAULT now())""",
]


class PostgresStore:
    """Production : progression en JSONB, comptes et sessions en tables."""

    kind = "postgres"

    def __init__(self, url: str):
        try:
            import psycopg
            from psycopg.types.json import Jsonb
        except ImportError as e:  # message clair plutôt qu'un crash opaque
            raise RuntimeError("DATABASE_URL est défini mais psycopg n'est pas installé "
                               "(pip install -r requirements.txt)") from e
        self._psycopg = psycopg
        self._Jsonb = Jsonb
        self.url = url
        self.migrate()
        self._auto_import()

    def _connect(self):
        return self._psycopg.connect(self.url, connect_timeout=5)

    def migrate(self) -> None:
        """Idempotent : rejouable à chaque démarrage, ne détruit rien."""
        with self._connect() as conn:
            for sql in MIGRATIONS:
                conn.execute(sql)
            conn.commit()

    def _auto_import(self) -> None:
        """Premier démarrage : si la base est vide et que progress/extra.json sont
        dans DATA_DIR (volume), les importer une fois. Jamais d'écrasement ensuite."""
        if self.has_state():
            return
        progress = read_json(PROGRESS_FILE, None)
        extra = read_json(EXTRA_FILE, None)
        if progress is None and extra is None:
            return
        if progress is not None:
            self.set_state("progress", progress)
        if extra is not None:
            self.set_state("extra", extra)
        print(f"Import initial depuis {DATA_DIR} : "
              f"{state_counts(progress or {}, extra or {})}", flush=True)

    def ping(self) -> bool:
        try:
            with self._connect() as conn:
                conn.execute("SELECT 1")
            return True
        except Exception:
            return False

    def get_state(self, name: str):
        with self._connect() as conn:
            row = conn.execute("SELECT value FROM app_state WHERE key = %s", (name,)).fetchone()
        return row[0] if row else None

    def set_state(self, name: str, data: dict) -> None:
        with self._connect() as conn:
            conn.execute(
                "INSERT INTO app_state (key, value) VALUES (%s, %s) "
                "ON CONFLICT (key) DO UPDATE SET value = EXCLUDED.value, updated_at = now()",
                (name, self._Jsonb(data)))
            conn.commit()

    def has_state(self) -> bool:
        with self._connect() as conn:
            return conn.execute("SELECT count(*) FROM app_state").fetchone()[0] > 0

    @staticmethod
    def _user(row):
        return None if row is None else {"id": row[0], "username": row[1],
                                         "password_hash": row[2], "must_change_password": row[3]}

    def count_users(self) -> int:
        with self._connect() as conn:
            return conn.execute("SELECT count(*) FROM users").fetchone()[0]

    def create_user(self, username: str, password_hash: str, must_change: bool) -> dict:
        with self._connect() as conn:
            row = conn.execute(
                "INSERT INTO users (username, password_hash, must_change_password) "
                "VALUES (%s, %s, %s) RETURNING id, username, password_hash, must_change_password",
                (username, password_hash, must_change)).fetchone()
            conn.commit()
        return self._user(row)

    def get_user(self, username: str):
        with self._connect() as conn:
            row = conn.execute("SELECT id, username, password_hash, must_change_password "
                               "FROM users WHERE username = %s", (username,)).fetchone()
        return self._user(row)

    def get_user_by_id(self, user_id: int):
        with self._connect() as conn:
            row = conn.execute("SELECT id, username, password_hash, must_change_password "
                               "FROM users WHERE id = %s", (user_id,)).fetchone()
        return self._user(row)

    def update_password(self, user_id: int, password_hash: str) -> None:
        with self._connect() as conn:
            conn.execute("UPDATE users SET password_hash = %s, must_change_password = FALSE "
                         "WHERE id = %s", (password_hash, user_id))
            conn.commit()

    def create_session(self, token_hash: str, user_id: int, csrf: str, expires_at: datetime) -> None:
        with self._connect() as conn:
            conn.execute("DELETE FROM sessions WHERE expires_at <= now()")
            conn.execute("INSERT INTO sessions (token_hash, user_id, csrf_token, expires_at) "
                         "VALUES (%s, %s, %s, %s)", (token_hash, user_id, csrf, expires_at))
            conn.commit()

    def get_session(self, token_hash: str):
        with self._connect() as conn:
            row = conn.execute("SELECT token_hash, user_id, csrf_token, expires_at "
                               "FROM sessions WHERE token_hash = %s", (token_hash,)).fetchone()
        if row is None:
            return None
        return {"token_hash": row[0], "user_id": row[1], "csrf_token": row[2], "expires_at": row[3]}

    def update_session_csrf(self, token_hash: str, csrf: str) -> None:
        with self._connect() as conn:
            conn.execute("UPDATE sessions SET csrf_token = %s WHERE token_hash = %s", (csrf, token_hash))
            conn.commit()

    def delete_session(self, token_hash: str) -> None:
        with self._connect() as conn:
            conn.execute("DELETE FROM sessions WHERE token_hash = %s", (token_hash,))
            conn.commit()

    def delete_other_sessions(self, user_id: int, keep_token_hash: str) -> None:
        with self._connect() as conn:
            conn.execute("DELETE FROM sessions WHERE user_id = %s AND token_hash <> %s",
                         (user_id, keep_token_hash))
            conn.commit()


def get_store():
    global STORE
    if STORE is None:
        with STORE_LOCK:
            if STORE is None:
                url = os.environ.get("DATABASE_URL", "").strip()
                STORE = PostgresStore(url) if url else JsonStore()
    return STORE


def ensure_admin(store=None) -> None:
    """Première création seulement : ESP32_ADMIN_PASSWORD est exigé (aucun
    mot de passe par défaut), changement obligatoire. Ne recrée jamais un
    compte existant, donc la variable peut ensuite être retirée."""
    store = store or get_store()
    if not AUTH_REQUIRED:
        return  # auth coupée (dev/tests) : store initialisé, aucun compte à créer
    if store.count_users() > 0:
        return
    username = os.environ.get("ESP32_ADMIN_USERNAME", "admin").strip() or "admin"
    password = os.environ.get("ESP32_ADMIN_PASSWORD", "")
    if len(password) < 10 or password.lower() == username.lower():
        raise ValueError(
            "première création du compte admin : définir ESP32_ADMIN_PASSWORD "
            "(10 caractères minimum, différent de l'identifiant) dans "
            "l'environnement/Dokploy, aucun mot de passe par défaut")
    store.create_user(username, hash_password(password), True)
    print(f"Compte initial créé : {username} (changement de mot de passe "
          "obligatoire)", flush=True)


def import_json_files(directory: Path = DATA_DIR, force: bool = False) -> dict:
    """Importe progress.json + extra.json dans le store courant. Refuse d'écraser
    un état existant sans --force. Retourne les comptes importés."""
    progress = read_json(directory / "progress.json", None)
    extra = read_json(directory / "extra.json", None)
    if progress is None or extra is None:
        raise ValueError(f"progress.json et extra.json introuvables dans {directory}")
    if not isinstance(progress, dict) or not isinstance(extra, dict):
        raise ValueError("progress.json / extra.json : objets JSON attendus")
    store = get_store()
    if store.has_state() and store.kind == "postgres" and not force:
        raise ValueError("La base contient déjà une progression : relancer avec --force "
                         "pour écraser (après un export de sauvegarde)")
    store.set_state("progress", progress)
    store.set_state("extra", extra)
    return state_counts(progress, extra)


def export_json_files(directory: Path = DATA_DIR) -> dict:
    """Exporte la progression courante en progress.json + extra.json (backup)."""
    directory.mkdir(parents=True, exist_ok=True)
    progress, extra = load_progress(), load_extra()
    write_text_atomic(directory / "progress.json",
                      json.dumps(progress, ensure_ascii=False, indent=2))
    write_text_atomic(directory / "extra.json",
                      json.dumps(extra, ensure_ascii=False, indent=2))
    return state_counts(progress, extra)


def load_progress() -> dict:
    data = get_store().get_state("progress") or {}
    for ch in CHAPTERS:
        data.setdefault(str(ch["num"]), "todo")
    return data


def save_progress(progress: dict) -> None:
    get_store().set_state("progress", progress)


def load_extra() -> dict:
    extra = get_store().get_state("extra") or {}
    for key, empty in (("notes", {}), ("dates", {}), ("parts", {}), ("bonus", {}), ("quiz", {}), ("projects", {}),
                       ("activity", []), ("daily", {}), ("play", {}), ("earned", {}), ("cards", {}), ("predict", {}), ("cart", {})):
        extra.setdefault(key, empty)
    extra["play"].setdefault("boss", {})
    extra["play"].setdefault("survival", 0)
    return extra


def save_extra(extra: dict) -> None:
    get_store().set_state("extra", extra)


def load_content() -> dict:
    out = {"chapters": {}, "projects": [], "pins": {}, "board": {}, "worlds": []}
    for f in sorted(CONTENT_DIR.glob("ch*.json")):
        out["chapters"].update(read_json(f, {}))
    out["projects"] = read_json(CONTENT_DIR / "projects.json", [])
    # Un produit est décrit une seule fois (products.json) ; chaque projet n'y renvoie que par son ASIN.
    products = read_json(CONTENT_DIR / "products.json", {})
    for p in out["projects"]:
        for i, b in enumerate(p.get("buy", [])):
            p["buy"][i] = {**products[b["asin"]], **b, "url": f"https://www.amazon.fr/dp/{b['asin']}"}
        # Les images sont gardées 24 h par le navigateur : l'URL change avec le fichier pour qu'une nouvelle image s'affiche.
        for k in ("image", "real"):
            if k in p and (f := SITE_DIR / p[k]).is_file():
                p[k] += f"?v={int(f.stat().st_mtime)}"
    out["pins"] = read_json(CONTENT_DIR / "pins.json", {})
    out["board"] = read_json(CONTENT_DIR / "board.json", {})
    out["worlds"] = read_json(CONTENT_DIR / "worlds.json", [])
    out["cards"] = read_json(CONTENT_DIR / "cards.json", [])
    return out


COURSE_BOARDS = ("wroom", "wrover")


def load_courses(board: str) -> dict | None:
    """Cours esp-labs adaptés à une carte (générés par tools/build_courses.py)."""
    if board not in COURSE_BOARDS:
        return None
    return read_json(CONTENT_DIR / f"courses-{board}.json", None)


def rhythm(progress: dict, extra: dict) -> dict:
    today = date.today()
    days = {date.fromisoformat(d) for d in extra["activity"]}
    cursor = today if today in days else today - timedelta(days=1)
    streak = 0
    while cursor in days:
        streak += 1
        cursor -= timedelta(days=1)

    done_dates = sorted(date.fromisoformat(d) for n, d in extra["dates"].items() if progress.get(n) == "done")
    per_week = eta = None
    if len(done_dates) >= 2:
        weeks = max(((today - done_dates[0]).days + 1) / 7, 1)  # jusqu'à aujourd'hui : les pauses comptent
        per_week = round(len(done_dates) / weeks, 1)
        remaining = sum(1 for v in progress.values() if v != "done")
        eta = (today + timedelta(weeks=remaining / per_week)).isoformat() if remaining and per_week else None
    return {"streak": streak, "dated": len(done_dates), "per_week": per_week, "eta": eta}


def touch(extra: dict) -> None:
    today = date.today().isoformat()
    if today not in extra["activity"]:
        extra["activity"].append(today)


def is_int(v) -> bool:
    return type(v) is int


def bump(extra: dict, kind: str, n: int = 1) -> None:
    """Compteurs du jour : ils servent aux quêtes quotidiennes et hebdomadaires du site."""
    if n > 0:
        touch(extra)
        day = extra["daily"].setdefault(date.today().isoformat(), {})
        day[kind] = day.get(kind, 0) + n


def unbump(extra: dict, kind: str, day: str, n: int = 1) -> None:
    """Retire un point de quête gagné le jour `day` (action annulée)."""
    counts = extra["daily"].get(day)
    if counts and counts.get(kind, 0) > 0:
        counts[kind] = max(counts[kind] - n, 0)
        if not counts[kind]:
            del counts[kind]
        if not counts:
            del extra["daily"][day]


def earn(extra: dict, kind: str, key: str) -> None:
    """Compte un point une seule fois et note le jour : `unearn` le retire si l'action est annulée."""
    if key not in extra["earned"]:
        extra["earned"][key] = date.today().isoformat()
        bump(extra, kind)


def unearn(extra: dict, kind: str, key: str) -> None:
    day = extra["earned"].pop(key, None)
    if day:
        unbump(extra, kind, day)


def recount_chapters(extra: dict, progress: dict) -> None:
    """Quêtes « chapitre » = chapitres réellement terminés, par jour : décocher un chapitre retire ses points."""
    per_day: dict[str, int] = {}
    for num, day in extra["dates"].items():
        if progress.get(num) == "done":
            per_day[day] = per_day.get(day, 0) + 1
    for day in set(per_day) | set(extra["daily"]):
        counts = extra["daily"].setdefault(day, {})
        if per_day.get(day):
            counts["chapter"] = per_day[day]
        else:
            counts.pop("chapter", None)
        if not counts:
            del extra["daily"][day]


def better_quiz(old: dict | None, score: int, total: int) -> bool:
    """Le meilleur score reste : refaire un quiz plus mal ne fait jamais perdre d'XP."""
    if not old:
        return True
    gain = score * old["total"] - old["score"] * total  # compare les proportions sans division
    return gain > 0 or (gain == 0 and total > old["total"])


def apply_play(extra: dict, mode: str, value) -> bool:
    if not isinstance(value, dict):
        return False
    score, total = value.get("score"), value.get("total")
    if mode == "survival":
        run = value.get("run")
        if not (is_int(run) and 0 <= run <= 500):
            return False
        extra["play"]["survival"] = max(extra["play"]["survival"], run)
        bump(extra, "survival")
        bump(extra, "correct", min(run, 30))
        return True
    if not (is_int(score) and is_int(total) and 0 <= score <= total <= 30 and total > 0):
        return False
    if mode == "review" or mode == "daily":
        bump(extra, mode)
        bump(extra, "correct", score)
        return True
    if mode == "boss":
        world = str(value.get("world"))
        if world not in {str(w["id"]) for w in read_json(CONTENT_DIR / "worlds.json", [])}:
            return False
        bump(extra, "boss")
        bump(extra, "correct", score)
        if value.get("won") is True and world not in extra["play"]["boss"]:
            extra["play"]["boss"][world] = {"score": score, "total": total, "date": date.today().isoformat()}
        return True
    return False


def schedule(card: dict | None, grade: int, today: date) -> dict:
    """Répétition espacée façon Anki (SM-2 simplifié). grade : 0 encore, 1 difficile, 2 bien, 3 facile."""
    c = card or {"ivl": 0, "ease": 2.5, "reps": 0, "first": today.isoformat()}
    ivl, ease, reps = c["ivl"], c["ease"], c["reps"]
    if grade == 0:
        ivl, reps, ease = 0, 0, ease - 0.2
    else:
        if grade == 1:
            ivl, ease = max(1, round(ivl * 1.2)), ease - 0.15
        elif grade == 3:
            ivl, ease = (4 if reps == 0 else max(ivl + 1, round(ivl * ease * 1.3))), ease + 0.15
        else:
            ivl = 1 if reps == 0 else 3 if reps == 1 else max(ivl + 1, round(ivl * ease))
        reps += 1
    ivl = min(ivl, 365)
    return {"due": (today + timedelta(days=ivl)).isoformat(), "ivl": ivl, "ease": round(max(ease, 1.3), 2),
            "reps": reps, "first": c["first"]}


def is_num(v) -> bool:
    return type(v) in (int, float) and math.isfinite(v) and abs(v) < 1e7


def has_prediction(key: str) -> bool:
    return any("predict" in read_json(f, {}).get(key, {}) for f in CONTENT_DIR.glob("ch*.json"))


def apply_extra(extra: dict, section: str, key: str, value) -> bool:
    if section == "play":
        return apply_play(extra, key, value)

    if section == "cards":
        ids = {c["id"] for d in read_json(CONTENT_DIR / "cards.json", []) for c in d["cards"]}
        if key not in ids or not is_int(value) or not 0 <= value <= 3:
            return False
        extra["cards"][key] = schedule(extra["cards"].get(key), value, date.today())
        earn(extra, "card", f"card:{key}")
        touch(extra)
        return True

    if section == "projects":
        ids = {p.get("id") for p in read_json(CONTENT_DIR / "projects.json", [])}
        if key not in ids or not isinstance(value, str) or value not in STATUS_LABELS:
            return False
        if value == "todo":
            extra["projects"].pop(key, None)
        else:
            extra["projects"][key] = value
            touch(extra)
        return True

    if section == "cart":
        asins = {b.get("asin") for p in read_json(CONTENT_DIR / "projects.json", []) for b in p.get("buy") or []}
        if key not in asins or not isinstance(value, bool):
            return False
        if value:
            extra["cart"][key] = True
        else:
            extra["cart"].pop(key, None)
        return True

    if key not in CHAPTER_NUMS:
        return False
    if section == "notes" and isinstance(value, str):
        text = value.strip()[:4000]
        if text:
            extra["notes"][key] = text
            touch(extra)
            earn(extra, "note", f"note:{key}")
        else:
            extra["notes"].pop(key, None)
            unearn(extra, "note", f"note:{key}")
    elif section == "parts" and isinstance(value, dict) and len(value) <= 40:
        old = set(extra["parts"].get(key, {}))
        extra["parts"][key] = {str(k)[:80]: True for k, v in value.items() if v is True}
        new = set(extra["parts"][key])
        for name in new - old:
            touch(extra)
            earn(extra, "parts", f"parts:{key}:{name}")
        for name in old - new:
            unearn(extra, "parts", f"parts:{key}:{name}")
    elif section == "bonus" and isinstance(value, bool):
        if value:
            extra["bonus"][key] = True
            touch(extra)
            earn(extra, "bonus", f"bonus:{key}")
        else:
            extra["bonus"].pop(key, None)
            unearn(extra, "bonus", f"bonus:{key}")
    elif section == "predict" and has_prediction(key):
        old = extra["predict"].get(key)
        if value is None:
            extra["predict"].pop(key, None)
            unearn(extra, "predict", f"predict:{key}")
        elif isinstance(value, dict) and set(value) == {"pred"} and is_num(value["pred"]) and not (old and "meas" in old):
            extra["predict"][key] = {"pred": value["pred"]}
            touch(extra)
        elif isinstance(value, dict) and set(value) == {"meas"} and is_num(value["meas"]) and old:
            extra["predict"][key] = {**old, "meas": value["meas"], "date": date.today().isoformat()}
            earn(extra, "predict", f"predict:{key}")
        else:
            return False
    elif section == "quiz" and isinstance(value, dict):
        score, total = value.get("score"), value.get("total")
        if not (is_int(score) and is_int(total) and 0 <= score <= total <= 30 and total > 0):
            return False
        old = extra["quiz"].get(key)
        bump(extra, "quiz")
        bump(extra, "correct", score)
        extra["quiz"][key] = {
            **({"score": score, "total": total} if better_quiz(old, score, total) else {"score": old["score"], "total": old["total"]}),
            "tries": (old or {}).get("tries", 0) + 1,
            "date": date.today().isoformat(),
        }
    else:
        return False
    return True


def state_payload() -> dict:
    progress, extra = load_progress(), load_extra()
    # « today » : le navigateur compte les jours comme le serveur, même dans un autre fuseau horaire
    return {"progress": progress, "extra": {**extra, "rhythm": rhythm(progress, extra), "today": date.today().isoformat()}}


def sync_obsidian() -> str:
    progress, extra = load_progress(), load_extra()
    counts = {"todo": 0, "doing": 0, "done": 0}
    for v in progress.values():
        counts[v] = counts.get(v, 0) + 1
    total = len(CHAPTERS)
    pct = round(100 * counts["done"] / total) if total else 0
    now = datetime.now().strftime("%Y-%m-%d %H:%M")
    rh = rhythm(progress, extra)
    content = load_content()

    lines = [
        "---",
        "tags: [esp32, suivi, auto]",
        "---",
        "",
        "# ESP32 — plan & progression (auto)",
        "",
        "> Généré automatiquement par le site de suivi local (`site/server.py`) à chaque modification. "
        "Ne pas éditer à la main : ce fichier sera écrasé. Le récit détaillé reste dans [[esp32]].",
        "",
        f"Dernière synchro : {now}",
        "",
        f"**Avancement : {counts['done']} / {total} chapitres terminés ({pct}%)**",
        "",
        "```chart",
        json.dumps(
            {
                "type": "bar",
                "title": "Avancement ESP32",
                "labels": ["Fait", "En cours", "À faire"],
                "values": [counts["done"], counts["doing"], counts["todo"]],
            },
            ensure_ascii=False,
        ),
        "```",
        "",
        "## Rythme",
        "",
        f"- Série : {rh['streak']} jour(s) d'activité d'affilée",
    ]
    if rh["per_week"]:
        lines.append(f"- Rythme : {rh['per_week']} chapitre(s) par semaine (sur {rh['dated']} chapitres datés)")
        if rh["eta"]:
            lines.append(f"- Fin estimée du parcours : {rh['eta']}")
    else:
        lines.append("- Rythme : pas encore assez de chapitres datés (il en faut 2 terminés depuis la mise en place du suivi)")

    lines += ["", "## Chapitres", ""]
    for ch in CHAPTERS:
        n = str(ch["num"])
        status = progress.get(n, "todo")
        box = "x" if status == "done" else " "
        bits = []
        if status == "doing":
            bits.append("en cours")
        if n in extra["dates"] and status == "done":
            bits.append(f"fait le {extra['dates'][n]}")
        q = extra["quiz"].get(n)
        if q:
            bits.append(f"quiz {q['score']}/{q['total']}")
        if extra["bonus"].get(n):
            bits.append("défi réussi")
        suffix = f" *({', '.join(bits)})*" if bits else ""
        lines.append(f"- [{box}] Ch{ch['num']:02d} — {ch['title']}{suffix}")

    if content["projects"]:
        lines += ["", "## Projets libres", ""]
        for p in content["projects"]:
            st = extra["projects"].get(p["id"], "todo")
            box = "x" if st == "done" else " "
            suffix = " *(en cours)*" if st == "doing" else ""
            lines.append(f"- [{box}] {p['title']} (niveau {p['level']}, ~{p['hours']} h){suffix}")

    if extra["notes"]:
        lines += ["", "## Notes de chapitre", ""]
        for ch in CHAPTERS:
            text = extra["notes"].get(str(ch["num"]))
            if text:
                lines.append(f"### Ch{ch['num']:02d} — {ch['title']}")
                lines += [f"> {row}" if row.strip() else ">" for row in text.splitlines()]
                lines.append("")

    lines += ["", "Retour : [[esp32]]", ""]
    write_text_atomic(VAULT_NOTE, "\n".join(lines))
    return now


def try_sync() -> str | None:
    """Les données sont déjà enregistrées : un vault absent ne doit pas faire échouer la requête."""
    try:
        return sync_obsidian()
    except OSError:
        return None


def categorize(rel: str) -> str:
    low = rel.lower()
    if low.startswith("ch340/"):
        return "drivers"
    if "part list" in low:
        return "parts"
    if "pinout" in low:
        return "pinouts"
    if low.startswith("datasheet/"):
        return "datasheets"
    return "manuals"


def scan_docs() -> list[dict]:
    docs = []
    for p in sorted(FREENOVE_ROOT.rglob("*")):
        rel = p.relative_to(FREENOVE_ROOT)
        if not p.is_file() or p.name.startswith(".") or CODE_DIRS & set(rel.parts[:-1]):
            continue
        ext = p.suffix.lower()
        if ext not in DOC_EXTS | DRIVER_EXTS:
            continue
        # les sous-dossiers de CH340/ (driver Mac déjà dézippé) ne sont pas des docs
        if ext in DRIVER_EXTS and not str(rel).lower().startswith("ch340/"):
            continue
        docs.append({
            "category": categorize(str(rel)),
            "path": str(rel),
            "title": p.stem.replace("_", " "),
            "group": rel.parts[-2] if len(rel.parts) > 2 and rel.parts[0] == "Datasheet" else None,
            "image": ext in {".jpg", ".jpeg", ".png"},
        })
    return docs


def read_sources(folder: Path) -> list[dict]:
    files = []
    for p in sorted(folder.rglob("*")):
        if p.suffix not in CODE_SUFFIXES or not p.is_file() or p.name == "camera_pins.h" or p.stat().st_size > 60_000:
            continue
        text = p.read_text(encoding="utf-8", errors="replace")
        # le sketch web perso contient des identifiants Wi-Fi : on masque les littéraux de ces lignes
        text = "\n".join(
            re.sub(r'"[^"]*"', '"…"', row) if SECRET_LINE.search(row) else row for row in text.splitlines()
        )
        files.append({"name": str(p.relative_to(folder)), "text": text})
    return files


def code_for(num: int) -> dict:
    ch = next((c for c in CHAPTERS if c["num"] == num), None)
    perso = read_sources(CODE_DIR / ch["code"]) if ch and ch.get("code") else []
    freenove = []
    for folder in sorted(SKETCHES_DIR.glob(f"Sketch_{num:02d}.*")):
        freenove += [{**f, "name": f"{folder.name}/{f['name']}"} for f in read_sources(folder)]
    return {"perso": perso, "freenove": freenove}


def safe_open(paths: list[Path]) -> None:
    for p in paths:
        resolved = p.resolve()
        if not resolved.is_relative_to(BASE_DIR.resolve()):
            continue
        if resolved.exists():
            subprocess.run(["open", str(resolved)], check=False)


class Handler(BaseHTTPRequestHandler):
    timeout = 10  # un client qui n'envoie plus rien ne garde pas son thread

    def _send_json(self, payload, status: int = 200, headers: dict | None = None) -> None:
        body = json.dumps(payload, ensure_ascii=False).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        for name, value in (headers or {}).items():
            self.send_header(name, value)
        self.end_headers()
        self.wfile.write(body)

    def _redirect(self, location: str) -> None:
        self.send_response(302)
        self.send_header("Location", location)
        self.send_header("Content-Length", "0")
        self.send_header("Cache-Control", "no-store")
        self.end_headers()

    # -- authentification -------------------------------------------------
    def _session_cookie(self, token: str, max_age: int) -> str:
        secure = _env_bool("ESP32_COOKIE_SECURE") or \
            self.headers.get("X-Forwarded-Proto", "").lower() == "https"
        parts = [f"{SESSION_COOKIE}={token}", "Path=/", "HttpOnly", "SameSite=Lax",
                 f"Max-Age={max_age}"]
        if secure:
            parts.append("Secure")
        return "; ".join(parts)

    def _current_auth(self):
        """(user, session) ou (None, None). Session expirée = supprimée."""
        if not AUTH_REQUIRED:
            return {"id": 0, "username": "dev", "must_change_password": False}, {"csrf_token": ""}
        cookie = self.headers.get("Cookie", "")
        token = next((part.strip().split("=", 1)[1] for part in cookie.split(";")
                      if part.strip().startswith(SESSION_COOKIE + "=")), "")
        if not token:
            return None, None
        token_hash = hashlib.sha256(token.encode()).hexdigest()
        store = get_store()
        session = store.get_session(token_hash)
        if not session:
            return None, None
        expires = session["expires_at"]
        if expires.tzinfo is None:
            expires = expires.replace(tzinfo=timezone.utc)
        if expires <= _now():
            store.delete_session(token_hash)
            return None, None
        user = store.get_user_by_id(session["user_id"])
        return (user, session) if user else (None, None)

    def _require_auth(self, path: str):
        """None si l'accès continue ; sinon la réponse est déjà envoyée.
        Page HTML sans session -> /login ; API sans session -> 401 JSON ;
        mot de passe initial non changé -> tout est bloqué sauf login/me/change/logout."""
        user, session = self._current_auth()
        if user is None:
            if path.startswith("/api/"):
                self._send_json({"error": "authentification requise"}, 401)
            elif path in ("/", "/index.html"):
                self._redirect("/login")
            else:
                self._send_json({"error": "authentification requise"}, 401)
            return None
        if user.get("must_change_password") and path not in (
                "/api/me", "/api/change-password", "/api/logout", "/login"):
            if path.startswith("/api/"):
                self._send_json({"error": "changement de mot de passe obligatoire",
                                 "must_change_password": True}, 403)
            else:
                self._redirect("/login")
            return None
        return user, session

    def _csrf_ok(self, session) -> bool:
        if not AUTH_REQUIRED:
            return True
        sent = self.headers.get("X-CSRF-Token", "")
        return bool(sent) and hmac.compare_digest(sent, session.get("csrf_token", ""))

    def _origin_ok(self) -> bool:
        """POST cross-site refusé même avec un cookie (défense en plus du CSRF)."""
        origin = self.headers.get("Origin")
        if not origin:
            return True
        try:
            return urlsplit(origin).hostname in ALLOWED_HOSTS
        except ValueError:
            return False

    def _host_ok(self) -> bool:
        """Refuse un en-tête Host étranger : sinon une page piégée (DNS rebinding) parlerait au serveur comme à son propre site."""
        try:
            host = urlsplit("//" + self.headers.get("Host", "")).hostname
        except ValueError:
            host = None
        if host in ALLOWED_HOSTS:
            return True
        self._send_json({"error": "hôte refusé"}, 403)
        return False

    def _send_file(self, path: Path, content_type: str, cache: bool = False) -> None:
        data = path.read_bytes()
        self.send_response(200)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(data)))
        if cache:  # PDF, pinouts, schémas : ils ne changent pas
            self.send_header("Cache-Control", "max-age=86400")
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, fmt, *args):  # quieter console
        pass

    def do_GET(self):
        if not self._host_ok():
            return
        parsed = urlparse(self.path)
        path = unquote(parsed.path)
        if path == "/":
            path = "/index.html"

        # Public : santé (healthcheck Docker), page de login, icônes du login.
        if path == "/healthz":
            ok = get_store().ping()
            self._send_json({"ok": ok, "store": get_store().kind}, 200 if ok else 503)
            return
        if path in ("/login", "/login.html"):
            self._send_file(SITE_DIR / "login.html", "text/html; charset=utf-8")
            return
        if path == "/api/me":
            user, session = self._current_auth()
            if user is None:
                self._send_json({"error": "authentification requise"}, 401)
            else:
                self._send_json({"username": user["username"],
                                 "must_change_password": bool(user.get("must_change_password")),
                                 "csrf_token": session.get("csrf_token", "")})
            return
        if path in ("/icons/icon-64.png", "/icons/apple-touch-icon.png"):
            self._send_file(SITE_DIR / path.lstrip("/"), "image/png", cache=True)
            return
        if self._require_auth(path) is None:
            return

        if path == "/api/state":
            self._send_json(state_payload())
            return

        if path == "/api/content":
            self._send_json(load_content())
            return

        if path == "/api/code":
            query = parse_qs(parsed.query)
            if "project" in query:
                p = next((p for p in read_json(CONTENT_DIR / "projects.json", []) if p.get("id") == query["project"][0] and p.get("code")), None)
                self._send_json({"perso": read_sources(CODE_DIR / p["code"]) if p else [], "freenove": []})
                return
            try:
                num = int(query.get("chapter", [""])[0])
            except ValueError:
                self._send_json({"error": "chapitre invalide"}, 400)
                return
            self._send_json(code_for(num))
            return

        if path == "/api/courses":
            data = load_courses(parse_qs(parsed.query).get("board", [""])[0])
            if data is None:
                self._send_json({"error": "carte inconnue (wroom ou wrover)"}, 400)
            else:
                self._send_json(data)
            return

        if path == "/api/chapters":
            self._send_json(CHAPTERS)
            return

        if path == "/api/docs":
            self._send_json(scan_docs())
            return

        if path.startswith("/freenove/"):
            f = (FREENOVE_ROOT / path[len("/freenove/"):]).resolve()
            # mêmes types que la liste des docs : les sketches (identifiants Wi-Fi) ne sortent que masqués par /api/code
            if f.is_file() and f.suffix.lower() in DOC_EXTS | DRIVER_EXTS and f.is_relative_to(FREENOVE_ROOT.resolve()):
                self._send_file(f, mimetypes.guess_type(f.name)[0] or "application/octet-stream", cache=True)
                return
            self.send_error(404)
            return

        image_mimes = {".webp": "image/webp", ".png": "image/png"}
        for prefix, exts in (("/badges/", {".webp"}), ("/projets/", {".webp"}), ("/icons/", {".webp", ".png"})):
            if path.startswith(prefix):
                folder = SITE_DIR / prefix.strip("/")
                f = folder / path[len(prefix):]
                if f.suffix in exts and f.is_file() and f.resolve().parent == folder.resolve():
                    self._send_file(f, image_mimes[f.suffix], cache=True)
                    return
                self.send_error(404)
                return

        if path.startswith("/combat/"):
            # le jeu de combat vit dans Code/ (page et logique dans web/, images dans assets/) : on ne sert que ces fichiers
            name = path[len("/combat/"):]
            mimes = {".html": "text/html; charset=utf-8", ".js": "application/javascript; charset=utf-8", ".webp": "image/webp"}
            for folder in (COMBAT_DIR / "web", COMBAT_DIR / "assets"):
                f = folder / name
                if f.suffix in mimes and f.is_file() and f.resolve().parent == folder.resolve():
                    self._send_file(f, mimes[f.suffix])
                    return
            self.send_error(404)
            return

        if path.startswith("/schemas/"):
            f = SCHEMAS_DIR / path[len("/schemas/"):]
            if f.suffix in {".png", ".svg"} and f.is_file() and f.resolve().parent == SCHEMAS_DIR.resolve():
                self._send_file(f, mimetypes.guess_type(f.name)[0])  # pas de cache : les schémas peuvent être refaits
                return
            self.send_error(404)
            return

        if path.lstrip("/") in STATIC_FILES:
            self._send_file(SITE_DIR / path.lstrip("/"), STATIC_FILES[path.lstrip("/")])
            return

        self.send_error(404)

    def _login(self, body: dict) -> None:
        username = str(body.get("username", "")).strip()
        password = str(body.get("password", ""))
        key = (self.client_address[0], username.lower())
        if LOGIN_LIMITER.blocked(key):
            self._send_json({"error": "trop de tentatives, réessaie dans quelques minutes"}, 429)
            return
        try:
            ensure_admin()
        except ValueError as e:
            self._send_json({"error": str(e)}, 503)
            return
        user = get_store().get_user(username)
        # Vérification factice si l'utilisateur n'existe pas : pas d'énumération par le temps.
        ok = verify_password(password, user["password_hash"] if user else _dummy_hash())
        if not user or not ok:
            LOGIN_LIMITER.record_failure(key)
            self._send_json({"error": "identifiant ou mot de passe incorrect"}, 401)
            return
        LOGIN_LIMITER.clear(key)
        token = secrets.token_urlsafe(32)
        csrf = secrets.token_urlsafe(32)
        max_age = _session_days() * 86400
        get_store().create_session(hashlib.sha256(token.encode()).hexdigest(),
                                   user["id"], csrf, _now() + timedelta(seconds=max_age))
        self._send_json({"username": user["username"],
                         "must_change_password": bool(user.get("must_change_password")),
                         "csrf_token": csrf},
                        headers={"Set-Cookie": self._session_cookie(token, max_age)})

    def _change_password(self, user: dict, session: dict, body: dict) -> None:
        current = str(body.get("current_password", ""))
        new = str(body.get("new_password", ""))
        fresh = get_store().get_user_by_id(user["id"]) if AUTH_REQUIRED else user
        if AUTH_REQUIRED and not verify_password(current, fresh["password_hash"]):
            self._send_json({"error": "mot de passe actuel incorrect"}, 401)
            return
        if len(new) < 10 or new == current or new.lower() == user["username"].lower():
            self._send_json({"error": "nouveau mot de passe : 10 caractères minimum, "
                                      "différent de l'actuel et de l'identifiant"}, 400)
            return
        store = get_store()
        store.update_password(user["id"], hash_password(new))
        store.delete_other_sessions(user["id"], session["token_hash"])
        csrf = secrets.token_urlsafe(32)  # rotation du jeton CSRF après changement
        store.update_session_csrf(session["token_hash"], csrf)
        self._send_json({"ok": True, "must_change_password": False, "csrf_token": csrf})

    def do_POST(self):
        if not self._host_ok():
            return
        path = unquote(urlparse(self.path).path)
        # JSON exigé : un formulaire ou un fetch venu d'un autre site ne peut pas l'envoyer sans autorisation préalable.
        if not self.headers.get("Content-Type", "").startswith("application/json"):
            self._send_json({"error": "JSON attendu"}, 415)
            return
        try:
            length = int(self.headers.get("Content-Length", 0))
        except ValueError:
            length = -1
        if not 0 <= length <= MAX_BODY:
            self._send_json({"error": "taille invalide"}, 400)
            return
        try:
            body = json.loads(self.rfile.read(length) or b"{}")
        except ValueError:  # JSON abîmé ou octets non UTF-8
            body = None
        if not isinstance(body, dict):
            self._send_json({"error": "JSON invalide"}, 400)
            return
        if not self._origin_ok():
            self._send_json({"error": "origine refusée"}, 403)
            return

        if path == "/api/login":
            self._login(body)
            return

        auth = self._require_auth(path)
        if auth is None:
            return
        user, session = auth
        if not self._csrf_ok(session):
            self._send_json({"error": "jeton CSRF manquant ou invalide"}, 403)
            return

        if path == "/api/logout":
            if AUTH_REQUIRED:
                get_store().delete_session(session["token_hash"])
            self._send_json({"ok": True},
                            headers={"Set-Cookie": self._session_cookie("", 0)})
            return

        if path == "/api/change-password":
            self._change_password(user, session, body)
            return

        if path == "/api/progress":
            num = str(body.get("chapter"))
            status = body.get("status")
            if not isinstance(status, str) or status not in STATUS_LABELS or num not in CHAPTER_NUMS:
                self._send_json({"error": "statut ou chapitre invalide"}, 400)
                return
            with LOCK:
                progress, extra = load_progress(), load_extra()
                progress[num] = status
                if status == "done":
                    extra["dates"].setdefault(num, date.today().isoformat())
                else:
                    extra["dates"].pop(num, None)
                recount_chapters(extra, progress)
                if status != "todo":
                    touch(extra)
                save_progress(progress)
                save_extra(extra)
                payload = {**state_payload(), "synced_at": try_sync()}
            self._send_json(payload)
            return

        if path == "/api/extra":
            with LOCK:
                extra = load_extra()
                if not apply_extra(extra, str(body.get("section")), str(body.get("key")), body.get("value")):
                    self._send_json({"error": "valeur invalide"}, 400)
                    return
                save_extra(extra)
                payload = {**state_payload(), "synced_at": try_sync()}
            self._send_json(payload)
            return

        if path == "/api/open":
            if self.client_address[0] not in ("127.0.0.1", "::1"):
                self._send_json({"error": "ouverture réservée au Mac"}, 403)
                return
            kind = body.get("kind")
            num = body.get("chapter")
            if kind == "pdf":
                safe_open([TUTORIAL_PDF])
            elif kind == "code" and num is not None:
                ch = next((c for c in CHAPTERS if c["num"] == num), None)
                if ch and ch.get("code"):
                    safe_open([CODE_DIR / ch["code"]])
            elif kind == "freenove" and is_int(num):
                matches = sorted(SKETCHES_DIR.glob(f"Sketch_{num:02d}.*"))
                safe_open(matches)
            self._send_json({"ok": True})
            return

        self.send_error(404)


def tailscale_ip():
    for cmd in ("tailscale", "/Applications/Tailscale.app/Contents/MacOS/Tailscale"):
        try:
            out = subprocess.run([cmd, "ip", "-4"], capture_output=True, text=True, timeout=5).stdout.split()
            if out:
                return out[0]
        except (OSError, subprocess.SubprocessError):
            pass
    return None


def serve_tailscale(port, wait=10):
    # Au démarrage du Mac, Tailscale donne son IP avant que l'interface accepte un bind : on réessaie au lieu d'abandonner.
    warned = False
    while True:
        ts = tailscale_ip()
        try:
            if not ts:
                raise OSError("Tailscale introuvable")
            remote = ThreadingHTTPServer((ts, port), Handler)
        except OSError as e:
            if not warned:
                print(f"Accès téléphone en attente ({e}). Nouvel essai toutes les {wait} s.", flush=True)
                warned = True
            time.sleep(wait)
            continue
        ALLOWED_HOSTS.add(ts)
        print(f"Tailscale : http://{ts}:{port}/", flush=True)
        remote.serve_forever()
        return


def cli(argv: list[str]) -> int:
    """python3 site/server.py counts | import-json [--force] [--dir DIR] | export-json [--dir DIR]"""
    cmd = argv[0] if argv else ""
    directory = DATA_DIR
    if "--dir" in argv:
        directory = Path(argv[argv.index("--dir") + 1])
    try:
        if cmd == "counts":
            print(json.dumps(state_counts(load_progress(), load_extra()), ensure_ascii=False))
        elif cmd == "import-json":
            counts = import_json_files(directory, force="--force" in argv)
            print(f"Importé depuis {directory} : {json.dumps(counts, ensure_ascii=False)}")
        elif cmd == "export-json":
            counts = export_json_files(directory)
            print(f"Exporté vers {directory} : {json.dumps(counts, ensure_ascii=False)}")
        else:
            print(__doc__ and "Usage : server.py [counts|import-json [--force] [--dir DIR]|"
                             "export-json [--dir DIR]]", file=sys.stderr)
            return 2
    except (ValueError, OSError) as e:
        print(f"Erreur : {e}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    if len(sys.argv) > 1:
        raise SystemExit(cli(sys.argv[1:]))
    # Migrations + compte initial au démarrage ; la base peut mettre quelques
    # secondes à accepter les connexions malgré le healthcheck compose.
    for attempt in range(30):
        try:
            ensure_admin(get_store())
            break
        except ValueError:
            raise  # configuration manquante : réessayer ne changera rien
        except Exception as e:
            if attempt == 29:
                raise
            print(f"Base pas encore prête ({e}), nouvel essai dans 2 s…", flush=True)
            time.sleep(2)
    port = int(os.environ.get("ESP32_PORT_INTERNAL", "8743"))
    ALLOWED_HOSTS.update(h for h in os.environ.get("ESP32_ALLOWED_HOSTS", "").replace(" ", "").split(",") if h)
    # ESP32_BIND est pour le conteneur : l'exposition se règle alors par le port publié (IP Tailscale).
    bind = os.environ.get("ESP32_BIND")
    server = ThreadingHTTPServer((bind or "127.0.0.1", port), Handler)
    print(f"ESP32 — site de suivi sur http://127.0.0.1:{port}/")
    # Tailscale seulement (jamais 0.0.0.0) : le Wi-Fi local ne voit pas le site.
    if not bind:
        threading.Thread(target=serve_tailscale, args=(port,), daemon=True).start()
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
