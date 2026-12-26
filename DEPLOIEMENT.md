# Déployer avec Dokploy (Postgres + login)

Architecture : l'app (`esp32`) + Postgres (`esp32-academie-db`, image épinglée
`postgres:17.7-alpine`, **aucun port publié**, réseau Docker interne seulement).
L'app n'est publiée que sur l'IP Tailscale, sans domaine ni Traefik, et tout est
derrière un login (seuls `/healthz`, `/login` et les icônes du login sont publics).
La progression vit en Postgres (`app_state` JSONB : `progress` + `extra`),
les comptes et sessions dans les tables `users` / `sessions`.

## Ordre des opérations

1. **Merger la PR** (rien ne change en production : le systemd actuel sert toujours
   l'ancien code sur 8743 tant qu'on ne le redémarre pas sur le nouveau).
2. **Dokploy** : nouveau service Compose, dépôt `snooker4real/esp32-academie`,
   branche `main`, fichier `docker-compose.yml`. Définir la variable
   `POSTGRES_PASSWORD` (long, généré, jamais dans le dépôt) et
   `ESP32_ADMIN_PASSWORD` (10 caractères minimum, exigé à la première
   création du compte admin, aucun mot de passe par défaut ; retirable
   une fois le compte créé). Laisser `ESP32_PORT`
   absent : le défaut **8744** déploie en parallèle du systemd 8743.
3. **Déployer**, puis vérifier `http://100.89.207.20:8744/healthz` → `{"ok": true, "store": "postgres"}`.
4. **Importer la progression live** (backup du 23/12/2026, ou les fichiers courants
   du systemd — prendre les plus récents, site systemd au repos pendant l'import) :
   ```bash
   APP=$(docker ps -qf name=esp32)   # vérifier le nom exact avec docker ps
   docker cp ~/apps/esp32/site/progress.json $APP:/data/
   docker cp ~/apps/esp32/site/extra.json    $APP:/data/
   docker exec -u 0 $APP chown -R 1000 /data
   docker exec $APP python site/server.py import-json --force
   docker exec $APP python site/server.py counts
   ```
   `--force` est nécessaire si l'app a déjà écrit un état (premier login, etc.) ;
   sans état existant, l'import initial se fait aussi tout seul au démarrage si
   les deux fichiers sont dans `/data`. Comptes attendus au 23/12/2026 :
   `progress 36, notes 5, dates 9, parts 15, bonus 10, quiz 12, projects 5,
   activity 15, daily 7, play 2, earned 39, cards 8, predict 3, cart 9`
   (ils auront bougé si la progression a avancé depuis — comparer à la source).
5. **Premier login** sur `http://100.89.207.20:8744/` : `admin` (ou
   `ESP32_ADMIN_USERNAME`) avec le `ESP32_ADMIN_PASSWORD` défini dans Dokploy,
   changement de mot de passe obligatoire (10 caractères minimum) avant tout accès.
   Vérifier la progression affichée, un chapitre, les projets (34, fiche 34 incluse),
   la station météo (schéma « deux plaques »), puis se déconnecter/reconnecter.
6. **Bascule 8743** quand le 8744 est validé :
   `systemctl --user disable --now esp32-site`, puis dans Dokploy passer
   `ESP32_PORT=8743` et redéployer. Vérifier `http://100.89.207.20:8743/healthz`.
7. **Webhook GitHub** Dokploy : activer seulement après la bascule validée,
   sinon chaque merge redéploie sans contrôle.

## Sauvegarde / export

```bash
docker exec $APP python site/server.py export-json --dir /data
docker cp $APP:/data/progress.json ~/apps/esp32/backup-$(date +%F)-progress.json
docker cp $APP:/data/extra.json    ~/apps/esp32/backup-$(date +%F)-extra.json
```

Le volume Postgres `esp32-academie-db-data` contient comptes, sessions et
progression : ne jamais le supprimer. `esp32-data` garde les JSON d'import/export.

## Retour arrière

Arrêter le service dans Dokploy (ou remettre `ESP32_PORT=8744`), puis
`systemctl --user enable --now esp32-site` : le systemd repart sur ses fichiers
JSON. Attention : toute progression faite dans Postgres après la bascule n'est
pas dans ces JSON — exporter avant (ci-dessus) et recopier dans
`~/apps/esp32/site/` si on revient durablement au systemd.

## Dev local sans Postgres

`python3 site/server.py` sans `DATABASE_URL` : progression en JSON
(`site/progress.json`, `site/extra.json`), comptes/sessions dans `site/auth.json`
(hash scrypt, jamais de mot de passe en clair, fichier ignoré par git).
Le login reste actif : au premier lancement, définir
`ESP32_ADMIN_PASSWORD='…' python3 site/server.py` (10 caractères minimum,
aucun défaut, changement forcé à la première connexion).
`ESP32_AUTH_DISABLED=1` coupe l'auth pour du dev/tests uniquement — jamais en
production, le compose ne le définit pas. Avec Postgres local :
`export ESP32_ADMIN_PASSWORD='<mot-de-passe-10-caracteres-minimum>'` avant la commande Postgres ci-dessous : l'affectation en préfixe de la commande JSON
ci-dessus ne vaut que pour cette commande-là.
`pip install -r requirements.txt` puis `DATABASE_URL=postgresql://… python3 site/server.py`.

Variables utiles : `ESP32_SESSION_DAYS` (défaut 7), `ESP32_COOKIE_SECURE=1`
si servi en HTTPS (le cookie de session est HttpOnly + SameSite=Lax, Secure
automatique derrière un `X-Forwarded-Proto: https`).

Ne jamais supprimer `~/apps/esp32/Freenove_Ultimate_Starter_Kit_for_ESP32-master` : le conteneur le lit en lecture seule.
La synchro vers le vault Obsidian ne fonctionne pas en conteneur (elle est ignorée sans erreur).
