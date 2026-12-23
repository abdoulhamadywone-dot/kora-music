# Diagnostic Musique Denoise

**Nettoyage de voix gratuit et open source, sans artefacts.** *Made By Diagnostic Music (Khus).*
Le plugin écoute votre enregistrement vocal, fait un **diagnostic** de ce qui gêne, **reconnaît les sons autour de la
voix** (animaux de la cour, motos, klaxons, groupe électrogène, pilon, voix d'à côté...) et vous cochez ce que vous
voulez enlever pour ne garder que la voix la plus proche du micro.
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
| **Voix et bruits autour** (personnes qui parlent, bruits de la pièce) | **Priorité à la voix proche** : tout ce qui est plus faible que la voix du chanteur est atténué entre les phrases, avec anticipation des attaques ; les **respirations sont conservées**. |
| **Ambiance sous la voix** (radio, rue, groupe électrogène qui continue pendant le chant) | Le fond est appris entre les phrases et retiré doucement de la voix elle-même, avec une limite (0 à 20 dB) pour garder le timbre. |
| **Écho de la pièce** | Le temps de réverbération est mesuré sur la prise ; la traîne après chaque mot est baissée (méthode de Lebart et Habets), jamais le début des mots. |

Chaque problème a une pastille **DÉTECTÉ** / **SOUPÇONNÉ** / **absent** et une phrase qui donne la mesure
(par exemple « Fond constant à -60 dBFS, 44 dB sous la voix » ou « La pièce résonne : 0,45 s »).

## Les sons autour : reconnus et listés, vous cochez
Pendant la lecture, un réseau de reconnaissance des sons ([YAMNet](https://github.com/tensorflow/models/tree/master/research/audioset/yamnet),
521 sons d'AudioSet) écoute la piste toutes les 0,12 s. Les sons trouvés apparaissent dans le panneau
**3 · SONS AUTOUR** avec leur durée et un voyant qui s'allume quand on les entend. **Coché = enlevé**, même quand le
son est aussi fort que la voix ; décoché = gardé.

31 familles, choisies pour un studio maison en Afrique de l'Ouest :

| Personnes | Animaux | Rue et maison |
|---|---|---|
| Voix autour, enfants, bébé qui pleure, gémissements, rires, toux et éternuements, respirations fortes (décochées par défaut), foule et applaudissements | Moutons et chèvres, vaches et bœufs, coqs, poules et pintades, chiens, chats, ânes et chevaux, autres animaux, oiseaux, insectes et grenouilles | Voitures et camions, motos (jakarta), klaxons, sirènes et alarmes, moteurs et groupe électrogène, avions, musique, radio et télé, coups, chocs et pilon, pas, cuisine et feu, eau, pluie, vent et orage, téléphones et sonneries, outils de chantier |

- **Sans internet** : le modèle (3,8 Mo) est intégré au plugin. Rien n'est envoyé nulle part, et la reconnaissance
  fonctionne aussi pendant l'**export hors ligne** de Cubase (« Traitement direct hors ligne », mixage final) avec
  exactement le même résultat qu'en lecture.
- **La voix est protégée** : un instant où le réseau entend de la parole ou du chant n'est jamais traité comme un
  bruit, et un son reconnu ne fait baisser que ce qui dépasse le niveau de la voix proche.
- **Direct, sans retard** (par défaut depuis la 1.2) : environ 40 ms de latence, la lecture et la pause répondent
  tout de suite dans Cubase. Les sons autour sont listés et les silences nettoyés. **Anticipation 1,2 s** : le
  plugin regarde 1,2 s en avance, ce qui permet d'enlever aussi le chien ou le klaxon dès sa première seconde (Cubase
  compense ce délai, mais la lecture démarre plus lentement) ; à garder pour l'export final.
- Les sons cochés et la liste des sons entendus sont enregistrés avec le projet.

## Pas d'artefacts, pas de lourdeur
- Le plugin ne coche que ce qu'il a réellement trouvé, et chaque réduction a une limite : la voix garde son timbre.
- Testé sur une vraie prise chantée avec bruit et ambiance : le niveau de la voix ne bouge pas (−0,02 dB en
  médiane) pendant que les bruits entre les phrases baissent de 20 dB. Dans une scène de test (voix réelle +
  bruits enregistrés), chiens, klaxons, coups et poules sont baissés de 24 dB, sans qu'aucun instant de la voix ne
  perde plus de 0,05 dB.
- Bouton **Écouter ce qui est enlevé** : on n'y entend que le bruit, jamais la voix.
- **La voix n'est pas étouffée** : pendant le chant, les réductions ne vont qu'en partie (le bruit est caché par la
  voix) ; entre les phrases, elles agissent pleinement.
- **Léger** : en mode Direct, la reconnaissance écoute toutes les 0,48 s (4 fois moins de calcul) ; tout activé,
  environ 4 % d'un cœur de processeur (contre 8 % en mode Anticipation).
- Aucun clic : chaque traitement s'active et se désactive en fondu.
- Tests automatiques ([tests/DenoiseTest.cpp](tests/DenoiseTest.cpp)) : réduction de chaque type de bruit, voix
  intacte, absence de fausse détection, reconnaissance des sons, latence, CPU, NaN. Le plugin est chargé comme dans
  un DAW, l'interface est testée (analyse → cases cochées → voix nettoyée → projet rouvert) et il est validé avec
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

Dans Cubase, le plugin est un effet d'insert : catégorie **Restoration**, fabricant *Diagnostic Music* (ou tapez
« Denoise » dans la recherche des Cubase récents). Mode d'emploi complet : [docs/GUIDE.md](docs/GUIDE.md).

## Mises à jour
Le plugin vérifie lui-même s'il existe une nouvelle version quand vous ouvrez sa fenêtre (connexion Internet
nécessaire, au plus une fois par heure ; sans internet, tout le reste fonctionne). Si une mise à jour existe, le
bouton en haut à droite change de couleur : **Télécharger et installer** récupère l'installeur, vérifie son intégrité
(SHA-256 publié par GitHub) puis le lance. Seule la liste publique des versions GitHub est consultée, et seules les
versions `denoise-v…` sont prises en compte (jamais celles de KoraVox) : aucune donnée personnelle n'est envoyée.

## Compiler soi-même
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target DiagnosticDenoise_VST3 DiagnosticDenoise_Standalone dmd_tests
```
JUCE est téléchargé automatiquement (CMake FetchContent). Le modèle de reconnaissance
(`resources/yamnet-int8.bin`) est intégré au plugin à la compilation ; il a été produit à partir des poids publiés
de YAMNet par [tools/pack_yamnet.py](tools/pack_yamnet.py). Sous Windows, l'installeur se construit avec
[Inno Setup](https://jrsoftware.org/isinfo.php) : `iscc installer\windows\DiagnosticDenoise.iss`.

Outils en ligne de commande :
- `dmd_render voix.wav sortie.wav` fait le diagnostic d'un fichier WAV, liste les sons reconnus et le nettoie
  comme l'export hors ligne. Options : `noise=12 hum=50 rumble=70 gate=18 amb=10 reverb=6 side=instru.wav bleed=12`
  pour choisir soi-même les traitements, `mode=1` pour le mode Direct, `keep=sheep,poultry` pour garder des sons,
  `removed=1` pour écrire seulement ce qui est enlevé.
- `dmd_classify resources/yamnet-int8.bin voix.wav` affiche, toutes les 0,12 s, les sons reconnus.

Pour publier une version : changez `VERSION` dans `CMakeLists.txt`, décrivez les nouveautés dans
`RELEASE_NOTES.md` et poussez sur la branche `diagnostic-musique-denoise` : la compilation publie la version
`denoise-vX.Y.Z` avec les installeurs, sans la marquer comme dernière version du dépôt (celle-ci reste celle de
KoraVox), et les plugins déjà installés proposent alors la mise à jour.

## Licence
Diagnostic Musique Denoise est gratuit et distribué sous licence **GNU AGPLv3** (voir [LICENSE](LICENSE)), comme le
framework [JUCE](https://juce.com) 8 qu'il utilise.

La reconnaissance des sons utilise une version modifiée (poids convertis en 8 bits, réécriture en C++) du modèle
**YAMNet** © 2019 The TensorFlow Authors, distribué sous licence **Apache 2.0** : voir
[resources/YAMNET-LICENSE](resources/YAMNET-LICENSE), copié aussi dans le dossier d'installation.

VST est une marque déposée de Steinberg Media Technologies GmbH. Le plugin n'est pas affilié à Steinberg.
