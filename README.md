# KoraVox Harmonizer

**Harmoniseur vocal gratuit et open source** : chœur de 6 voix, doublage, autotune, changeur de voix et chaîne de
mixage complète, dans un seul plugin **VST3 / AU** pour Cubase, FL Studio, Studio One, Ableton Live, Reaper, Logic...

![KoraVox](docs/screenshot.png)

## Fonctions

- **6 voix d'harmonie** générées à partir d'une seule voix lead, chacune avec intervalle, niveau, pan, formant,
  désaccord et retard.
- **4 modes d'harmonie** :
  - *Gamme* : tonalité (Do, Ré, Mi, Fa, Sol, La, Si et altérations) + 13 gammes (majeur, mineurs, modes, pentatoniques,
    blues, chromatique). Les tierces et les sixtes s'adaptent à la gamme, comme le ferait un vrai choriste.
  - *Accord* : les voix prennent les notes d'un accord (Majeur, Mineur, 7, maj7, m7, sus2, sus4, dim, aug, 6, m6, add9, 9, m9).
  - *Intervalle fixe* en demi-tons.
  - *Clavier MIDI* : jouez les notes du chœur au clavier.
- **Doublage** stéréo (ADT) serré ou large.
- **Autotune** (quantité et vitesse, du naturel à l'effet robot) et **changeur de voix** (hauteur et formant).
- **Chaîne de mixage** : coupe-bas, EQ 4 bandes, de-esseur, compresseur, écho synchronisé au tempo, reverb, limiteur.
- **27 presets d'usine** (harmonies, doublages, autotune, voix, mixage, espace) et presets utilisateur.
- Interface en français, redimensionnable.

## Qualité audio : pas d'artefacts
- Transposition **spectrale haute qualité** (bibliothèque [Signalsmith Stretch](https://github.com/Signalsmith-Audio/signalsmith-stretch))
  avec **préservation des formants** : les harmonies gardent le timbre naturel, sans effet « chipmunk » ni bruit métallique.
- Détection de hauteur (YIN) **synchronisée à l'échantillon près** avec l'audio traité : les harmonies changent de note
  exactement au bon moment.
- Voie sèche alignée sur la latence : la voix lead n'est pas touchée quand l'autotune est à 0 %, ce qui évite tout effet de phase.
- Anti-sifflantes sur les harmonies, variations « humaines » entre les voix, rampes de gain partout (aucun clic).
- Tests automatiques ([tests/EngineTest.cpp](tests/EngineTest.cpp)) : justesse des harmonies, absence de clics,
  indépendance vis-à-vis de la taille de buffer, alignement de la latence, absence de NaN, budget CPU.
- Le plugin est validé avec [pluginval](https://github.com/Tracktion/pluginval) à chaque compilation.

## Installation
Téléchargez l'installeur dans l'onglet **Releases** (ou dans les *Artifacts* de la dernière compilation, onglet **Actions**) :

| Système | Fichier | Emplacement du plugin |
|---|---|---|
| Windows 10/11 | `KoraVox-Harmonizer-x.y.z-Windows-Setup.exe` | `C:\Program Files\Common Files\VST3` (64 bits) et `C:\Program Files (x86)\Common Files\VST3` (32 bits) |
| macOS | `KoraVox-Harmonizer-x.y.z-macOS.pkg` | `/Library/Audio/Plug-Ins/VST3` et `Components` |
| Linux | `KoraVox-Harmonizer-x.y.z-Linux.tar.gz` | `~/.vst3` |

Compatible avec **toutes les versions de Cubase, de Cubase 5 aux plus récentes**, en 32 et en 64 bits : l'installeur
Windows installe les deux versions du plugin au format VST3 « fichier unique » (`KoraVox.vst3`), reconnu par les
anciens hôtes comme par les récents. Windows 10 ou 11 est nécessaire.

Dans Cubase, KoraVox est un effet d'insert : catégorie **Pitch Shift**, fabricant *KoraVox Audio* (ou tapez « Kora »
dans la recherche des Cubase récents).
Mode d'emploi complet : [docs/GUIDE.md](docs/GUIDE.md).

## Mises à jour
À partir de la version 1.1.0, KoraVox vérifie lui-même s'il existe une nouvelle version quand vous ouvrez la fenêtre
du plugin (connexion Internet nécessaire, au plus une fois par heure). Si une mise à jour existe, une fenêtre la
présente et le bouton en haut à droite devient doré : **Télécharger et installer** récupère l'installeur, vérifie
son intégrité (SHA-256 publié par GitHub) puis le lance. Le bouton donne aussi accès à *Vérifier maintenant* et
permet de désactiver la vérification automatique. Seule la page publique des versions GitHub est consultée :
aucune donnée personnelle n'est envoyée.

## Compiler soi-même
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target KoraVox_VST3 KoraVox_Standalone koravox_tests
```
JUCE est téléchargé automatiquement (CMake FetchContent). Sous Windows, l'installeur se construit avec
[Inno Setup](https://jrsoftware.org/isinfo.php) : `iscc installer\windows\KoraVox.iss`.

Pour publier une version : changez `VERSION` dans `CMakeLists.txt`, décrivez les nouveautés dans
[RELEASE_NOTES.md](RELEASE_NOTES.md) et poussez sur `main`. GitHub Actions compile les trois systèmes, crée la
*Release* `vX.Y.Z` avec les installeurs, et les plugins déjà installés proposent alors la mise à jour.

## Licence
KoraVox est distribué sous licence **GNU AGPLv3** (voir [LICENSE](LICENSE)), comme le framework [JUCE](https://juce.com) 8 qu'il utilise.
Il intègre [Signalsmith Stretch](https://github.com/Signalsmith-Audio/signalsmith-stretch) et
[Signalsmith Linear](https://github.com/Signalsmith-Audio/linear) (licence MIT, voir `thirdparty/`).
VST est une marque déposée de Steinberg Media Technologies GmbH. KoraVox n'est affilié ni à Waves, ni à Steinberg.
