# KoraVox Harmonizer

**Harmoniseur vocal gratuit et open source** : chœur de 6 voix, doublage, autotune, changeur de voix, lissage de la
voix et chaîne de mixage complète, dans un seul plugin **VST3 / AU** pour Cubase, FL Studio, Studio One, Ableton Live,
Reaper, Logic...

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
- **Autotune** inspiré d'Auto-Tune 8 : quantité, vitesse (du naturel à l'effet robot), **Naturel** (correction plus
  douce sur les notes tenues), **Flex-Tune** (laisse libres les glissés et ornements) et **Vibrato** (0 à 200 %).
  Affichage en direct de la note chantée et de la note corrigée.
- **Détection automatique de la tonalité** : chantez quelques phrases, KoraVox trouve la tonalité et la gamme
  (majeur / mineur) et les règle pour vous.
- **Changeur de voix** (hauteur et formant).
- **Lissage de la voix** (nouveau en 1.4) : **Lissage** adoucit les résonances dures entre 1 et 8 kHz seulement quand
  elles dépassent (principe des suppresseurs de résonances de studio), **Finesse** règle la largeur des corrections,
  **Niveleur** égalise le niveau des phrases sans écraser les attaques, **Velours** ajoute une chaleur douce. Écran
  des résonances lissées en direct.
- **Chaîne de mixage** : coupe-bas, EQ 4 bandes, de-esseur, compresseur, écho synchronisé au tempo, reverb, limiteur.
- **Interface modulaire** (nouveau en 1.4) : chaque section est un module que l'on peut **déplacer** (glisser son titre
  sur un autre module pour échanger leur place), **détacher** (il flotte où vous voulez), **masquer** (la fenêtre se
  réduit aux modules gardés) ou **couper** (interrupteur *Actif*). Les cartes des 6 voix se réorganisent aussi par
  glisser-déposer. La disposition est enregistrée avec le projet.
- **32 presets d'usine** (harmonies, doublages, autotune, voix, lissage, mixage, espace) et presets utilisateur.
- Interface en français, au rendu réaliste (métal brossé, potentiomètres crantés, motifs), redimensionnable.

## Qualité audio : pas d'artefacts
- Moteur de transposition **PSOLA synchrone à la hauteur** (depuis la version 1.3) : la voix est découpée période par
  période, chaque grain étant centré sur une impulsion de la glotte, puis recomposée à la nouvelle hauteur. Les
  **formants sont préservés** (pas d'effet « chipmunk »), et il n'y a ni bruit métallique ni grondement grave.
- **Latence divisée par deux** (56 ms au lieu de 121 ms) et **charge CPU 5 fois plus faible**, sans pics : un chœur
  de 6 voix avec toute la chaîne de mixage utilise environ 4 % d'un cœur. Les pics de calcul causaient les
  craquements de la version 1.2.
- Détection de hauteur (YIN + corrélation période par période) **synchronisée à l'échantillon près** avec l'audio
  traité : les harmonies changent de note exactement au bon moment.
- Voie sèche alignée sur la latence : la voix lead n'est pas touchée quand l'autotune est à 0 %, ce qui évite tout effet de phase.
- Anti-sifflantes sur les harmonies, variations « humaines » entre les voix, rampes de gain partout (aucun clic).
- Lissage sans artefacts : détecteurs passe-bande d'ordre 4, corrections dynamiques douces (6 ms / 60 ms), aucun effet
  sur une voix déjà équilibrée ; Velours sans repliement (harmoniques générées sous 5 kHz puis filtrées) ; couper ou
  rallumer une section se fait par fondu, sans clic. Les trois effets ensemble utilisent environ 2 % d'un cœur.
- Tests automatiques ([tests/EngineTest.cpp](tests/EngineTest.cpp)) : justesse des harmonies et de l'autotune,
  absence de clics, de fuite de la voix d'origine et de grondement grave, détection de tonalité, lissage (résonance
  adoucie, voix équilibrée intacte), niveleur, velours (repliement, niveau), coupure des sections sans clic,
  indépendance vis-à-vis de la taille de buffer, alignement de la latence, absence de NaN, budget CPU et pics de calcul.
- Test de l'interface ([tests/PluginFlowTest.cpp](tests/PluginFlowTest.cpp)) : ouvre la vraie fenêtre du plugin et
  l'utilise comme un musicien (glisser un module sur un autre, détacher, déplacer, masquer, couper une section,
  échanger des cartes de voix, rouvrir le projet) pour vérifier que tout reste à sa place.
- Outil de rendu hors ligne ([tests/RenderFile.cpp](tests/RenderFile.cpp)) : `koravox_render voix.wav sortie.wav key=11 corr=1 retune=40 v1=2`
  passe un fichier WAV dans le moteur et affiche les statistiques de temps de calcul.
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
# tests de l'interface et de chargement dans un hôte : ajoutez -DKORAVOX_BUILD_HOSTTEST=ON à la configuration
# puis les cibles koravox_hosttest koravox_flowtest
```
JUCE est téléchargé automatiquement (CMake FetchContent). Sous Windows, l'installeur se construit avec
[Inno Setup](https://jrsoftware.org/isinfo.php) : `iscc installer\windows\KoraVox.iss`.

Pour publier une version : changez `VERSION` dans `CMakeLists.txt`, décrivez les nouveautés dans
[RELEASE_NOTES.md](RELEASE_NOTES.md) et poussez sur `main`. GitHub Actions compile les trois systèmes, crée la
*Release* `vX.Y.Z` avec les installeurs, et les plugins déjà installés proposent alors la mise à jour.

## Licence
KoraVox est distribué sous licence **GNU AGPLv3** (voir [LICENSE](LICENSE)), comme le framework [JUCE](https://juce.com) 8 qu'il utilise.
VST est une marque déposée de Steinberg Media Technologies GmbH. KoraVox n'est affilié ni à Waves, ni à Steinberg.
