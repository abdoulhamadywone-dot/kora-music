# Koddé e Kossam

**Diagnostic Music (Khus)** — un mélange logique que l'on déguste sans hésiter.

Un seul plugin **VST3 / AU** pour plier la voix (hauteur, formant, Flatten, modulateurs), la faire parler à travers un
**talkbox / vocodeur** comme dans *California Love*, et la transformer en **foule qui chante en accord**.
Fonctionne dans Cubase (de Cubase 5 32 bits aux versions récentes), Nuendo, FL Studio, Studio One, Ableton Live,
Reaper, Logic...

![Koddé e Kossam](docs/screenshot.png)

## Fonctions

### Le cœur : Hauteur, Formant, Flatten, Mix
- **Hauteur** : -12 à +12 demi-tons, la durée ne change pas. Avec **FIN**, au cent près (-1200 à +1200 cents).
- **Formant** : le timbre (la taille de la bouche) de -12 à +12, sans changer la note. Vers le bas, voix plus grosse ;
  vers le haut, voix plus petite.
- **LIER** : Hauteur et Formant bougent ensemble (en gardant leur écart).
- **Flatten** : toute la voix sur une seule note (effet robot) ; la hauteur et les modulateurs s'ajoutent à cette note.
- **AUTOTUNE** (coupé par défaut) : coupé, rien n'est corrigé et chaque voix garde la justesse du chanteur (pour
  utiliser votre propre autotune avant Koddé e Kossam) ; allumé, tout se cale sur les notes de la tonalité.
- **Tonalité Auto** : trouvée en écoutant la voix, affichée sous les notes ; ou choisie à la main.
- **Mix** de la voix d'origine à la voix transformée, **Niveau voix**, **Sortie** et **Limiteur**.
- Écran **Chanté → Entendu** : la note chantée et la note entendue, en direct.

### Les modulateurs : M1, M2, AM, PT
- **M1 et M2** : LFO (sinus, triangle, carré, rampes, aléatoire) libre ou calé sur le tempo (de 4 mesures à 1/32,
  pointé et triolet), phase, lissage, déformation, ou **séquence de 16 pas** dessinée à la souris (chaque pas tombe
  sur un demi-ton).
- **AM** : suit le niveau de la voix (plus fort = la cible bouge plus).
- **PT** : suit la note chantée autour d'une note centrale.
- Chaque modulateur a sa **cible** (Hauteur, Formant, Mix, Foule, Vocodeur) et sa **profondeur** (positive ou négative).
  Un point doré montre en direct la valeur modulée sur les boutons Hauteur, Formant et Mix.

### Vocodeur / Talkbox
- **Talkbox** (le son de *California Love*) : un synthé passe par la « bouche » de la voix (analyse LPC d'ordre 28).
- **Vocodeur à bandes** (28 bandes) pour le son robot classique.
- Notes : **clavier MIDI** (piste MIDI vers le plugin), **suit la voix** (exactement : glissés, vibrato) ou **accord
  sur la voix** (accord de la tonalité).
- Accord, octave, timbre (dents de scie → carré), désaccord, glisse (legato), consonnes (garde les s, ch, t).

### Foule et doublage
- De **2 à 32 chanteurs** : 2 à 4 pour un **doublage**, puis chorale, puis foule de stade.
- **Chaque chanteur est une voix à part** : son timbre (petite ou grande personne, voix claire ou sombre), sa justesse,
  son vibrato, son départ un peu décalé, sa place dans la stéréo. Tous chantent votre mélodie, avec vos glissés.
- Accords : unisson, **unisson hommes + femmes**, octaves, quinte, **selon la gamme** (tierce et quinte de la
  tonalité), majeur, mineur, sus4, 7e (ces derniers en parallèle, pour l'effet).
- **Timbres** (voix plus ou moins différentes), **Largeur**, **Humain** (justesse, vibrato, timing), **Distance**
  (de la chorale proche au stade). L'écran montre les chanteurs et les notes chantées.

### Le reste
- Presets d'usine (Voix, Doublage, Robot, Mouvement, Vocodeur, Foule) + vos presets (`.kkpreset`, dans
  *Documents/Kodde e Kossam/Presets*).
- Fenêtre redimensionnable (50 à 160 %), taille gardée avec le projet.
- Latence fixe d'environ 56 ms, compensée par le logiciel.
- Hors ligne : Internet sert seulement à signaler une nouvelle version (désactivable).

## Installation (Windows)
Téléchargez `Kodde-e-Kossam-<version>-Windows-Setup.exe` dans les
[versions](https://github.com/abdoulhamadywone-dot/kora-music/releases) (versions `kossam-v...`).
L'installeur copie le VST3 en 64 bits et en 32 bits, au format reconnu par Cubase 5.
Guide complet : [docs/GUIDE.md](docs/GUIDE.md).

## Compilation
```
cmake -S . -B build -DKOSSAM_BUILD_HOSTTEST=ON
cmake --build build --config Release --target KoddeEKossam_VST3 kossam_tests kossam_hosttest kossam_flowtest
build/kossam_tests build [voix.wav]
```
JUCE 8.0.4 est téléchargé automatiquement (corrigé au passage, voir `cmake/PatchJuce.cmake`).

## Tests
- `kossam_tests` : hauteur et formant justes (au cent près), Flatten, modulateurs, talkbox et vocodeur sur la bonne
  note, foule large et sans saturation, mêmes résultats quelle que soit la taille des blocs, CPU — sur un chanteur de
  synthèse et sur un vrai enregistrement si on le donne.
- `kossam_hosttest` : charge le VST3 comme un logiciel (32 et 64 bits), joue chaque preset avec des notes MIDI.
- `kossam_flowtest` : utilise l'interface comme une personne (onglets, Lier, Fin, séquence, presets, MIDI, taille).
