# Potal

**Diagnostic Music (Khus)** — compresseur stéréo pour la voix et le mix.

![Potal](docs/screenshot.png)

- **LAMPE** : compression optique, relâche en deux temps qui dépend de la durée. **TRANSISTOR** : très rapide, ratios
  4 / 8 / 12 / 20 / ALL, révisions Noir et Bleu. **MODERNE** : propre, temps en millisecondes.
- **MICRO** : neuf sons de micros de chant et de studio. Le micro de l'utilisateur est analysé tout seul et corrigé
  (trop aigu, dur, étouffé, trop de graves) avant de prendre le son choisi. Dosage et proximité.
- **ADOUCISSEUR** : sifflantes et aigus durs calmés seulement quand ils ressortent.
- **CALER** : mesure la voix et adapte les préréglages à son niveau. 38 préréglages par catégorie, et les vôtres.
- Aiguille GR / IN / OUT, stéréo liée ou séparée, Mix, Gain auto, Analogique 50 / 60 Hz.
- Latence 4 ms, pas de repliement audible, sortie sous 0 dB. VST3 32 et 64 bits (Cubase 5 compris). Hors ligne.

Les caractères de micro et les modèles s'inspirent du comportement publié de familles d'appareils ; ce ne sont pas des
copies d'un produit précis.

Versions : https://github.com/abdoulhamadywone-dot/kora-music/releases (`compresseur-v...`). Guide : [docs/GUIDE.md](docs/GUIDE.md).

```
cmake -S . -B build -DCOMPR_BUILD_HOSTTEST=ON
cmake --build build --config Release
build/compresseur_tests build [voix.wav]
```
