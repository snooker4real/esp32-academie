#!/usr/bin/env python3
"""Auth, sessions, CSRF, rate-limit, import/export : python3 test_auth.py
Utilise le store JSON dans un dossier temporaire (aucun Postgres requis) ;
les migrations Postgres sont vérifiées comme texte, et testées en vrai si
ESP32_TEST_DATABASE_URL est défini."""
import sys
sys.dont_write_bytecode = True

import http.client
import json
import os
import tempfile
import threading
from datetime import timedelta
from http.server import ThreadingHTTPServer
from pathlib import Path

import server

INITIAL_PASSWORD = "mot-de-passe-initial-test"
EXPECTED_COUNTS = {"progress": 36, "notes": 5, "dates": 9, "parts": 15, "bonus": 10,
                   "quiz": 12, "projects": 5, "activity": 15, "daily": 7, "play": 2,
                   "earned": 39, "cards": 8, "predict": 3, "cart": 9}


def fixture_state():
    """État aux mêmes comptes que la progression live du 23/12/2026."""
    progress = {str(n): ("done" if n % 3 else "todo") for n in range(1, 37)}
    extra = {
        "notes": {str(n): "note" for n in range(1, 6)},
        "dates": {str(n): "2026-12-01" for n in range(1, 10)},
        "parts": {str(n): {"LED": True} for n in range(1, 16)},
        "bonus": {str(n): True for n in range(1, 11)},
        "quiz": {str(n): {"score": 2, "total": 2, "tries": 1, "date": "2026-12-01"} for n in range(1, 13)},
        "projects": {f"p{n}": "done" for n in range(5)},
        "activity": [f"2026-12-{d:02d}" for d in range(1, 16)],
        "daily": {f"2026-12-{d:02d}": {"note": 1} for d in range(1, 8)},
        "play": {"boss": {}, "survival": 3},
        "earned": {f"k{n}": "2026-12-01" for n in range(39)},
        "cards": {f"c{n}": {"due": "2026-12-24", "ivl": 1, "ease": 2.5, "reps": 1, "first": "2026-12-01"} for n in range(8)},
        "predict": {str(n): {"pred": 1.0} for n in range(1, 4)},
        "cart": {f"B{n:09d}": True for n in range(9)},
    }
    return progress, extra


class TempStore:
    """Bascule server sur un store JSON temporaire, restaure ensuite."""

    def __enter__(self):
        self.dir = tempfile.TemporaryDirectory()
        d = Path(self.dir.name)
        self.saved = (server.PROGRESS_FILE, server.EXTRA_FILE, server.AUTH_FILE,
                      server.STORE, server.AUTH_REQUIRED, server.VAULT_NOTE)
        server.PROGRESS_FILE, server.EXTRA_FILE = d / "progress.json", d / "extra.json"
        server.AUTH_FILE, server.VAULT_NOTE = d / "auth.json", d / "vault.md"
        server.STORE = server.JsonStore()
        server.AUTH_REQUIRED = True
        server.LOGIN_LIMITER.failures.clear()
        self.saved_env = os.environ.get("ESP32_ADMIN_PASSWORD")
        os.environ["ESP32_ADMIN_PASSWORD"] = INITIAL_PASSWORD
        return d

    def __exit__(self, *exc):
        (server.PROGRESS_FILE, server.EXTRA_FILE, server.AUTH_FILE,
         server.STORE, server.AUTH_REQUIRED, server.VAULT_NOTE) = self.saved
        if self.saved_env is None:
            os.environ.pop("ESP32_ADMIN_PASSWORD", None)
        else:
            os.environ["ESP32_ADMIN_PASSWORD"] = self.saved_env
        self.dir.cleanup()


def serve():
    httpd = ThreadingHTTPServer(("127.0.0.1", 0), server.Handler)
    threading.Thread(target=httpd.serve_forever, daemon=True).start()
    return httpd, httpd.server_address[1]


def call(port, method, path, body=None, headers=None):
    c = http.client.HTTPConnection("127.0.0.1", port, timeout=5)
    h = {"Content-Type": "application/json", **(headers or {})}
    c.request(method, path, json.dumps(body) if isinstance(body, dict) else body, h)
    r = c.getresponse()
    raw = r.read()
    c.close()
    try:
        data = json.loads(raw)
    except ValueError:
        data = {}
    return r.status, data, dict(r.getheaders())


def test_password_hash_is_scrypt_and_verifies():
    stored = server.hash_password("mot-de-passe-long")
    assert stored.startswith("scrypt$") and "mot-de-passe-long" not in stored
    assert server.verify_password("mot-de-passe-long", stored)
    assert not server.verify_password("autre", stored)
    assert not server.verify_password("mot-de-passe-long", "nimporte-quoi")
    assert server.hash_password("mot-de-passe-long") != stored  # sel aléatoire


def test_rate_limiter_blocks_after_five_failures():
    limiter = server.RateLimiter(max_failures=5, window_seconds=300)
    key = ("127.0.0.1", "admin")
    for i in range(5):
        assert not limiter.blocked(key, now=1000 + i)
        limiter.record_failure(key, now=1000 + i)
    assert limiter.blocked(key, now=1010)
    assert not limiter.blocked(key, now=1000 + 301)  # fenêtre écoulée
    limiter.clear(key)
    assert not limiter.blocked(key, now=1010)


def test_admin_creation_requires_env_password():
    with TempStore():
        for bad in (None, "", "court", "admin"):
            if bad is None:
                os.environ.pop("ESP32_ADMIN_PASSWORD", None)
            else:
                os.environ["ESP32_ADMIN_PASSWORD"] = bad
            try:
                server.ensure_admin()
            except ValueError as e:
                assert "ESP32_ADMIN_PASSWORD" in str(e)
            else:
                raise AssertionError(f"mot de passe initial accepté à tort : {bad!r}")
            assert server.get_store().count_users() == 0


def test_auth_disabled_fresh_store_needs_no_admin_password():
    with TempStore():
        server.AUTH_REQUIRED = False
        os.environ.pop("ESP32_ADMIN_PASSWORD", None)
        server.ensure_admin()  # base fraîche + auth coupée : ne lève pas
        assert server.get_store().count_users() == 0


def test_admin_seeded_once_with_must_change():
    with TempStore():
        server.ensure_admin()
        server.ensure_admin()  # idempotent : jamais de second compte
        store = server.get_store()
        assert store.count_users() == 1
        admin = store.get_user("admin")
        assert admin["must_change_password"] is True
        assert server.verify_password(INITIAL_PASSWORD, admin["password_hash"])
        assert not server.verify_password("admin", admin["password_hash"])
        assert INITIAL_PASSWORD not in admin["password_hash"]


def test_import_export_counts_match_live_backup():
    progress, extra = fixture_state()
    assert server.state_counts(progress, extra) == EXPECTED_COUNTS
    with TempStore() as d:
        (d / "progress.json").write_text(json.dumps(progress), encoding="utf-8")
        (d / "extra.json").write_text(json.dumps(extra), encoding="utf-8")
        assert server.import_json_files(d) == EXPECTED_COUNTS
        out = d / "export"
        assert server.export_json_files(out) == EXPECTED_COUNTS
        assert json.loads((out / "progress.json").read_text()) == progress
        assert json.loads((out / "extra.json").read_text())["earned"] == extra["earned"]


def test_login_flow_must_change_csrf_and_logout():
    with TempStore():
        httpd, port = serve()
        try:
            # Public : health + login. Protégé : tout le reste.
            assert call(port, "GET", "/healthz")[0] == 200
            assert call(port, "GET", "/login")[0] == 200
            assert call(port, "GET", "/api/state")[0] == 401
            assert call(port, "GET", "/")[0] == 302
            assert call(port, "GET", "/main.js")[0] == 401

            # Mauvais mot de passe, puis le mot de passe initial env.
            assert call(port, "POST", "/api/login",
                        {"username": "admin", "password": "faux"})[0] == 401
            status, data, headers = call(port, "POST", "/api/login",
                                         {"username": "admin", "password": INITIAL_PASSWORD})
            assert status == 200 and data["must_change_password"] is True
            cookie = headers["Set-Cookie"]
            assert "HttpOnly" in cookie and "SameSite=Lax" in cookie and "Max-Age=" in cookie
            auth = {"Cookie": cookie.split(";")[0]}
            csrf = data["csrf_token"]

            # Mot de passe initial : app bloquée, me/change/logout ouverts.
            assert call(port, "GET", "/api/state", headers=auth)[0] == 403
            assert call(port, "GET", "/", headers=auth)[0] == 302
            assert call(port, "GET", "/api/me", headers=auth)[1]["must_change_password"] is True

            # CSRF obligatoire sur les POST, même connecté.
            assert call(port, "POST", "/api/change-password",
                        {"current_password": INITIAL_PASSWORD, "new_password": "nouveau-mot-de-passe"},
                        auth)[0] == 403
            # Trop court refusé, puis changement accepté.
            assert call(port, "POST", "/api/change-password",
                        {"current_password": INITIAL_PASSWORD, "new_password": "court"},
                        {**auth, "X-CSRF-Token": csrf})[0] == 400
            status, data, _ = call(port, "POST", "/api/change-password",
                                   {"current_password": INITIAL_PASSWORD,
                                    "new_password": "nouveau-mot-de-passe"},
                                   {**auth, "X-CSRF-Token": csrf})
            assert status == 200 and data["must_change_password"] is False
            csrf = data["csrf_token"]  # rotation

            # App ouverte, écriture protégée par CSRF, origine étrangère refusée.
            assert call(port, "GET", "/api/state", headers=auth)[0] == 200
            assert call(port, "GET", "/", headers=auth)[0] == 200
            assert call(port, "POST", "/api/progress",
                        {"chapter": 1, "status": "done"}, auth)[0] == 403
            assert call(port, "POST", "/api/progress",
                        {"chapter": 1, "status": "done"},
                        {**auth, "X-CSRF-Token": csrf, "Origin": "https://evil.example"})[0] == 403
            assert call(port, "POST", "/api/progress",
                        {"chapter": 1, "status": "done"},
                        {**auth, "X-CSRF-Token": csrf})[0] == 200

            # Ancien mot de passe mort, nouveau vivant ; logout tue la session.
            assert call(port, "POST", "/api/login",
                        {"username": "admin", "password": INITIAL_PASSWORD})[0] == 401
            assert call(port, "POST", "/api/logout", {},
                        {**auth, "X-CSRF-Token": csrf})[0] == 200
            assert call(port, "GET", "/api/state", headers=auth)[0] == 401
        finally:
            httpd.shutdown()


def test_login_rate_limit_over_http():
    with TempStore():
        httpd, port = serve()
        try:
            for _ in range(5):
                assert call(port, "POST", "/api/login",
                            {"username": "admin", "password": "faux"})[0] == 401
            assert call(port, "POST", "/api/login",
                        {"username": "admin", "password": INITIAL_PASSWORD})[0] == 429
        finally:
            httpd.shutdown()


def test_expired_session_is_refused_and_deleted():
    with TempStore():
        server.ensure_admin()
        store = server.get_store()
        admin = store.get_user("admin")
        import hashlib
        token_hash = hashlib.sha256(b"jeton-expire").hexdigest()
        store.create_session(token_hash, admin["id"], "csrf",
                             server._now() - timedelta(days=1))
        httpd, port = serve()
        try:
            status, _, _ = call(port, "GET", "/api/state",
                                headers={"Cookie": f"{server.SESSION_COOKIE}=jeton-expire"})
            assert status == 401
            assert store.get_session(token_hash) is None
        finally:
            httpd.shutdown()


def test_migrations_are_idempotent_and_complete():
    sql = "\n".join(server.MIGRATIONS)
    for table in ("users", "sessions", "app_state"):
        assert f"CREATE TABLE IF NOT EXISTS {table}" in sql
    assert "JSONB" in sql and "must_change_password" in sql
    assert "DROP" not in sql.upper()


def test_compose_keeps_db_private_and_app_on_8744():
    compose = (server.BASE_DIR / "docker-compose.yml").read_text(encoding="utf-8")
    assert "postgres:17.7-alpine" in compose
    assert "esp32-academie-db" in compose and "internal: true" in compose
    assert "${ESP32_PORT:-8744}:8743" in compose
    assert "POSTGRES_PASSWORD:?" in compose  # placeholder Dokploy, aucun secret en clair
    assert "${ESP32_ADMIN_PASSWORD:-}" in compose  # aucun défaut, exigé base vide
    assert "ESP32_ADMIN_PASSWORD:-admin" not in compose
    db_block = compose.split("esp32-academie-db:")[1]
    assert "ports:" not in db_block.split("volumes:")[0]


def test_postgres_roundtrip_if_configured():
    url = os.environ.get("ESP32_TEST_DATABASE_URL")
    if not url:
        return  # pas de Postgres de test : migrations vérifiées en texte ci-dessus
    store = server.PostgresStore(url)
    store.migrate()  # rejouable
    progress, extra = fixture_state()
    store.set_state("progress", progress)
    store.set_state("extra", extra)
    assert server.state_counts(store.get_state("progress"), store.get_state("extra")) == EXPECTED_COUNTS
    assert store.ping()


if __name__ == "__main__":
    tests = [f for name, f in sorted(globals().items()) if name.startswith("test_")]
    for t in tests:
        t()
        print("ok", t.__name__)
    print(f"{len(tests)} vérifications auth passées")
