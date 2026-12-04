# Déployer avec Dokploy

1. Dokploy : nouveau service Compose, dépôt `snooker4real/esp32-academie`, branche `main`, fichier `docker-compose.yml`.
2. Arrêter l'ancien service, qui occupe le port 8743 : `systemctl --user disable --now esp32-site`.
3. Déployer.
4. Reprendre la progression (nom du conteneur donné par `docker ps`) :
   `docker cp ~/apps/esp32/site/progress.json <conteneur>:/data/` puis la même chose pour `extra.json`,
   puis `docker exec -u 0 <conteneur> chown -R 1000 /data` et `docker restart <conteneur>`.
5. Vérifier `http://100.89.207.20:8743/`, puis activer le webhook GitHub pour le déploiement automatique.

Retour arrière : arrêter le service dans Dokploy, puis `systemctl --user enable --now esp32-site`.

Ne jamais supprimer `~/apps/esp32/Freenove_Ultimate_Starter_Kit_for_ESP32-master` : le conteneur le lit.
Le synchro vers le vault Obsidian ne fonctionne pas en conteneur (elle est ignorée sans erreur).
