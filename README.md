# Diagnostic Musique Denoise

**Nettoyage de voix gratuit et open source, sans artefacts.** Le plugin écoute votre enregistrement vocal, fait un
**diagnostic** de ce qui gêne, puis vous cochez ce que vous voulez enlever pour ne garder que la voix lead.
Plugin **VST3 / AU** pour Cubase (de Cubase 5 aux versions récentes), FL Studio, Studio One, Ableton Live, Reaper,
Logic...

> Le code de ce plugin est sur la branche `diagnostic-musique-denoise` du dépôt KoraVox, et ses versions sont
> publiées dans les [Releases du dépôt](https://github.com/abdoulhamadywone-dot/kora-music/releases) sous le nom
> **Diagnostic Musique Denoise x.y.z** (étiquette `denoise-vx.y.z`).

![Diagnostic Musique Denoise](docs/screenshot.png)

## Ce que le plugin détecte et enlève

| Problème | Comment il est enlevé |
|---|---|
| **Souffle, air, bruit de fond** (préampli, ventilateur, climatisation) | Le fond constant est mesuré entre les phrases, puis réduit bande par bande (filtre de Wiener) avec une réduction maximale que vous choisissez : jamais de « bruit musical » ni de voix « sous l'eau ». |
| **Ronflette électrique** (50 ou 60 Hz et ses harmoniques) | Filtres très étroits (4 Hz) sur chaque harmonique. Leur profondeur s'adapte en continu : quand votre voix chante sur la même note qu'une harmonique, le filtre s'efface pour ne pas creuser la voix. |
| **Grondement grave** (pas, table, vent, manipulations du micro) | Coupe-bas à phase nulle, réglable de 30 à 150 Hz. |
| **Repisse du casque** (l'instrumental qui fuit du casque dans le micro) | Avec la piste instrumentale envoyée sur le side-chain, un annuleur d'écho adaptatif soustrait exactement ce qui a fui du casque, sans toucher à la voix. |
| **Voix et bruits autour** (personnes qui parlent, bruits de la pièce entre les phrases) | Atténuation douce entre les phrases seulement, qui anticipe le début des phrases et **conserve les respirations**. |

Chaque problème a une pastille **DÉTECTÉ** / **SOUPÇONNÉ** / **absent** et une phrase qui donne la mesure
(par exemple « Fond constant à -60 dBFS, 44 dB sous la voix »).

## Pas d'artefacts, pas de lourdeur
- Le plugin ne coche que ce qu'il a réellement trouvé, et chaque réduction a une limite : la voix garde son timbre.
- Testé sur une vraie voix chantée : dans les bandes de la voix (100 Hz à 12,8 kHz), l'écart avec la prise d'origine
  reste sous 0,3 dB, le niveau de la voix ne bouge pas (0,01 dB), et pendant l'intro instrumentale, ce qui fuyait
  du casque (avec le souffle et la ronflette) baisse de 20 dB.
- Bouton **Écouter ce qui est enlevé** : on n'y entend que le bruit, jamais la voix.
- **Léger** : tout activé, en stéréo avec side-chain, environ 2 % d'un cœur de processeur.
- Latence constante d'environ 40 ms, compensée automatiquement par Cubase.
- Aucun clic : chaque traitement s'active et se désactive en fondu.
- Tests automatiques ([tests/DenoiseTest.cpp](tests/DenoiseTest.cpp)) : réduction de chaque type de bruit, voix
  intacte, absence de fausse détection, latence, CPU, NaN. Le plugin est chargé comme dans un DAW, l'interface est
  testée (analyse → cases cochées → voix nettoyée) et il est validé avec
  [pluginval](https://github.com/Tracktion/pluginval) à chaque compilation.

## Installation
Téléchargez l'installeur dans les [Releases](https://github.com/abdoulhamadywone-dot/kora-music/releases), version
**Diagnostic Musique Denoise x.y.z** (les autres versions de cette page sont celles de KoraVox) :

| Système | Fichier | Emplacement du plugin |
|---|---|---|
| Windows 10/11 | `Diagnostic-Musique-Denoise-x.y.z-Windows-Setup.exe` | `C:\Program Files\Common Files\VST3` (64 bits) et `C:\Program Files (x86)\Common Files\VST3` (32 bits) |
| macOS | `Diagnostic-Musique-Denoise-x.y.z-macOS.pkg` | `/Library/Audio/Plug-Ins/VST3` et `Components` |
| Linux | `Diagnostic-Musique-Denoise-x.y.z-Linux.tar.gz` | `~/.vst3` |

Comme KoraVox, l'installeur Windows installe le plugin en 32 **et** 64 bits au format VST3 « fichier unique »
(`DiagnosticDenoise.vst3`), reconnu par toutes les versions de Cubase, Cubase 5 compris.

Dans Cubase, le plugin est un effet d'insert : catégorie **Restoration**, fabricant *KoraVox Audio* (ou tapez
« Denoise » dans la recherche des Cubase récents). Mode d'emploi complet : [docs/GUIDE.md](docs/GUIDE.md).

## Mises à jour
Le plugin vérifie lui-même s'il existe une nouvelle version quand vous ouvrez sa fenêtre (connexion Internet
nécessaire, au plus une fois par heure). Si une mise à jour existe, le bouton en haut à droite devient doré :
**Télécharger et installer** récupère l'installeur, vérifie son intégrité (SHA-256 publié par GitHub) puis le lance.
Seule la liste publique des versions GitHub est consultée, et seules les versions `denoise-v…` sont prises en
compte (jamais celles de KoraVox) : aucune donnée personnelle n'est envoyée.

## Compiler soi-même
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target DiagnosticDenoise_VST3 DiagnosticDenoise_Standalone dmd_tests
```
JUCE est téléchargé automatiquement (CMake FetchContent). Sous Windows, l'installeur se construit avec
[Inno Setup](https://jrsoftware.org/isinfo.php) : `iscc installer\windows\DiagnosticDenoise.iss`.

Outil de rendu hors ligne : `dmd_render voix.wav sortie.wav` fait le diagnostic d'un fichier WAV et le nettoie ;
avec des options (`noise=12 hum=50 rumble=70 gate=18 side=instru.wav bleed=12`) on choisit soi-même les traitements.

Pour publier une version : changez `VERSION` dans `CMakeLists.txt`, décrivez les nouveautés dans
`RELEASE_NOTES.md` et poussez sur la branche `diagnostic-musique-denoise` : la compilation publie la version
`denoise-vX.Y.Z` avec les installeurs, sans la marquer comme dernière version du dépôt (celle-ci reste celle de
KoraVox), et les plugins déjà installés proposent alors la mise à jour.

## Licence
Diagnostic Musique Denoise est gratuit et distribué sous licence **GNU AGPLv3** (voir [LICENSE](LICENSE)), comme le
framework [JUCE](https://juce.com) 8 qu'il utilise. VST est une marque déposée de Steinberg Media Technologies GmbH.
Le plugin n'est pas affilié à Steinberg.
