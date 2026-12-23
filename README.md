# Pack Diagnostic Music

Un seul installateur Windows pour les dix effets de Diagnostic Music (Khus).

`pack.json` donne la version de chaque effet. Sur GitHub, chaque installateur publié est téléchargé, vérifié et installé ; ses fichiers sont réunis dans le pack, qui est ensuite installé par-dessus, testé (tous les effets ensemble, en 32 et 64 bits), réinstallé puis désinstallé avant d'être publié.

Pour une nouvelle version : changer les numéros dans `pack.json` et `RELEASE_NOTES.md`, lancer `python tools/guide.py`, envoyer.
