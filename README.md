# Diagnostic Musique EQ

**Égaliseur paramétrique gratuit et open source.** *Made By Diagnostic Music (Khus).* 8 bandes assorties à
l'analogique, bandes dynamiques, Mid/Side, analyseur et courbe interactive. Plugin **VST3 / AU** pour Cubase (de
Cubase 5 aux versions récentes), FL Studio, Studio One, Ableton Live, Reaper, Logic...

> Le code de ce plugin est sur la branche `diagnostic-musique-eq` du dépôt KoraVox. Ses versions sont publiées dans
> les [Releases du dépôt](https://github.com/abdoulhamadywone-dot/kora-music/releases) sous le nom
> **Diagnostic Musique EQ x.y.z** (étiquette `eq-vx.y.z`).

![Diagnostic Musique EQ](docs/screenshot.png)

## Ce qu'il fait
- **8 bandes** : cloche, plateaux grave et aigu, coupe-bas et coupe-haut (6 à 48 dB/oct), coupure (notch).
- **Courbe interactive** : glisser = fréquence et gain, molette = largeur, double-clic = ajouter, clic droit = options.
- **Filtres assortis à l'analogique** (Vicanek 2016) : pas de déformation près de 20 kHz, **0 latence**.
- **Bandes dynamiques** (seuil + plage) : sifflantes, résonances, seulement quand elles dépassent.
- **Stéréo / Mid / Side / Gauche / Droite** par bande.
- **Écouter la bande** (Alt + clic) pour trouver une résonance.
- **Gain auto** pour comparer à volume égal, **analyseur** avant/après.
- **Aucun clic** : réglages lissés, fondus aux changements de type. Environ 0,5 % d'un cœur pour 8 bandes.

Mode d'emploi : [docs/GUIDE.md](docs/GUIDE.md).

## Installation
Téléchargez dans les [Releases](https://github.com/abdoulhamadywone-dot/kora-music/releases) la version
**Diagnostic Musique EQ x.y.z** :

| Système | Fichier | Emplacement du plugin |
|---|---|---|
| Windows 10/11 | `Diagnostic-Musique-EQ-x.y.z-Windows-Setup.exe` | `C:\Program Files\Common Files\VST3` (64 bits) et `C:\Program Files (x86)\Common Files\VST3` (32 bits) |
| macOS | `Diagnostic-Musique-EQ-x.y.z-macOS.pkg` | `/Library/Audio/Plug-Ins/VST3` et `Components` |
| Linux | `Diagnostic-Musique-EQ-x.y.z-Linux.tar.gz` | `~/.vst3` |

## Compiler soi-même
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target DiagnosticEQ_VST3 DiagnosticEQ_Standalone eq_tests
```
Tests : `eq_tests` (précision des filtres, transparence, absence de clic, dynamique, M/S, stabilité, CPU) ;
`eq_hosttest` charge le VST3 comme un DAW ; [pluginval](https://github.com/Tracktion/pluginval) à chaque compilation.

Pour publier une version : changez `VERSION` dans `CMakeLists.txt`, décrivez-la dans `RELEASE_NOTES.md` et poussez
sur la branche `diagnostic-musique-eq` : la compilation publie `eq-vX.Y.Z` avec les installeurs, sans la marquer comme
dernière version du dépôt (celle de KoraVox).

## Licence
Gratuit, licence **GNU AGPLv3** (voir [LICENSE](LICENSE)), comme le framework [JUCE](https://juce.com) 8. VST est une
marque déposée de Steinberg Media Technologies GmbH. Le plugin n'est pas affilié à Steinberg.
