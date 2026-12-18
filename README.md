# Diagnostic Musique Tempo

**Diagnostic Music (Khus)** — le tempo et la tonalité d'un instrumental, directement dans Cubase.

Un petit plugin à mettre sur la piste de l'instrumental : on lance la lecture et, en 5 à 10 secondes, il affiche le
**tempo (BPM)** et la **tonalité**, avec un bouton **Copier** pour les coller dans Cubase. On peut aussi **ouvrir un
fichier** (ou le glisser sur la fenêtre) : l'analyse se fait sans jouer. Le son passe sans aucun changement.
Cubase 5 (32 bits) et récents, FL Studio, Studio One, Ableton Live, Reaper, Logic...

![Tempo](docs/screenshot.png)

## Comment il trouve
- **Tempo** : les attaques de la musique (kick, caisse claire, accords...) sont repérées environ 190 fois par
  seconde ; leur retour régulier donne la pulsation. Chaque tempo entre 60 et 200 BPM est vérifié sur 1 à 48
  temps : précision au centième de BPM (87,5 BPM est bien lu 87,5). Les tempos doubles ou moitiés sont proposés
  (**×2**, **÷2**), par exemple 70 / 140 en trap.
- **Tonalité** : les notes jouées (de la basse aux aigus, la basse comptant davantage) sont additionnées sur tout
  l'instrumental et comparées aux 24 tonalités majeures et mineures. La tonalité relative (mêmes notes) est
  indiquée : Ré mineur = mêmes notes que Fa majeur.
- Trois voyants indiquent la confiance. Le tempo du projet Cubase est rappelé pour comparer.
- Formats de fichiers : wav, mp3, aiff, flac, ogg.

## Installation (Windows)
Téléchargez `Diagnostic-Musique-Tempo-<version>-Windows-Setup.exe` dans les
[versions](https://github.com/abdoulhamadywone-dot/kora-music/releases) (versions `tempo-v...`).
Guide : [docs/GUIDE.md](docs/GUIDE.md).

## Compilation et tests
```
cmake -S . -B build -DTEMPO_BUILD_HOSTTEST=ON
cmake --build build --config Release --target DiagnosticTempo_VST3 tempo_tests tempo_hosttest tempo_flowtest
build/tempo_tests build
```
- `tempo_tests` : 9 instrumentaux programmés (pop, rap, house, ballade, 87,5 BPM, trap en demi-temps, afro...) :
  tempo au dixième près et tonalité justes, réponse en lecture, 44,1 / 48 / 96 kHz, silence et bruit.
- `tempo_hosttest` : charge le VST3 comme un logiciel (32 et 64 bits), vérifie que le son passe intact.
- `tempo_flowtest` : joue un instrumental dans la fenêtre, Copier, ×2 / ÷2, fichier, Recommencer.
