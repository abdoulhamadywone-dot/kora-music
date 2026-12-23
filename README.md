# Diagnostic Musique Compresseur

**Diagnostic Music (Khus)** — un compresseur pour la voix et le mix, avec un adoucisseur intégré.

![Compresseur](docs/screenshot.png)

- **Compression** : un seul bouton ; l'aiguille montre la réduction. Ratios 2:1, 4:1, 8:1, 20:1.
- **Attaque**, **Relâche** (ralentit d'elle-même quand la compression dure : pas de pompage), **Mix** (parallèle), **Sortie**.
- **Gain auto** : rend le volume perdu. La sortie ne dépasse jamais 0 dB.
- **Adoucisseur** : après la compression, adoucit les sifflantes et les aigus durs seulement quand ils ressortent, et
  redonne un peu de corps à 200 Hz. **Écoute** fait entendre ce qui est retiré.
- 10 préréglages : voix, chœurs, batterie, basse, morceau entier, adoucisseur seul...
- Latence 4 ms. VST3 32 et 64 bits (Cubase 5 compris). Fonctionne hors ligne.

Versions : https://github.com/abdoulhamadywone-dot/kora-music/releases (`compresseur-v...`). Guide : [docs/GUIDE.md](docs/GUIDE.md).

```
cmake -S . -B build -DCOMPR_BUILD_HOSTTEST=ON
cmake --build build --config Release
build/compresseur_tests build [voix.wav]
```
