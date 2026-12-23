## Nouveautés de la version 2.0.3

- **Un seul fabricant** : l'effet se range maintenant sous « Diagnostic Music » dans votre logiciel, avec tous les autres. Vos projets s'ouvrent comme avant.
- **Cubase ne se bloque plus quand on enlève l'effet** : l'effet n'attend plus la réponse d'Internet (recherche de mise à jour) pour partir, et plus rien n'est arrêté de force.
- La fenêtre n'utilise plus la carte graphique, et l'effet reste en mémoire jusqu'à la fermeture de Cubase : rien ne peut plus manquer à Cubase au moment du retrait.
- L'installateur repère un Cubase resté bloqué en arrière-plan et propose de le terminer : plus besoin de redémarrer l'ordinateur.
- Le son et les réglages ne changent pas.

### Version 2.0.1
- **Réglage des voix plus clair** : une voix éteinte est grisée et affiche « Cliquer pour activer ». Toucher un bouton
  d'une voix éteinte (intervalle, niveau, pan...) **l'allume aussitôt**, ainsi que le chœur s'il était coupé :
  chaque réglage s'entend tout de suite. Un clic sur le titre d'une carte allume ou coupe la voix.
- Quand le chœur est coupé, les 6 voix sont affichées en gris.

## Nouveautés de la version 2.0.0
- **Nouvelle interface**, dans l'esprit d'Auto-Tune Pro : ardoise sombre, boutons ronds à **anneau bleu lumineux**,
  fenêtre de la taille d'Auto-Tune 8 (**1000 × 640**), qui s'agrandit ou se réduit par le coin (50 à 160 %).
- **Trois pages** au lieu des modules déplaçables : **AUTOTUNE**, **HARMONIE** et **MIXAGE**. Tonalité, gamme,
  harmonie, accord, détection de tonalité, presets et vumètres restent toujours visibles en haut.
- **Écran de justesse en direct** (page Autotune) : note chantée avec son écart en cents, note corrigée, barre de
  correction, **courbe de la voix** (gris : chantée, bleu : corrigée) et clavier des notes de la gamme.
- Cinq **grands boutons** pour l'autotune : Autotune, Vitesse, Naturel, Flex-Tune, Vibrato.
- Les 6 voix du chœur côte à côte, avec la note jouée par chaque voix.
- La page affichée et la taille de la fenêtre sont enregistrées avec le projet.
- **Installeur avec ses visuels** : icône KoraVox sur le fichier téléchargé et images pendant l'installation.
- **Plus solide** : correction d'un plantage de JUCE 8.0.4 lors de l'affichage de textes en arabe mêlés à des chiffres
  (noms de presets ou de fichiers), le même que celui corrigé dans MBAAWKA 1.1.2.
- Le son, les presets et vos projets ne changent pas (les projets enregistrés avec 1.x s'ouvrent sur la page Autotune).

## Nouveautés de la version 1.5.0
- **Nouveaux potentiomètres 3D** en relief, usinés et crantés, avec un anneau ambré lumineux qui suit la valeur :
  les mêmes que sur les autres plugins Diagnostic Music (Khus) — CELLAL, MBAAWKA et YO WELL.
- Toujours signé **Made By Diagnostic Music (Khus)** sous le logo.
- Le plugin fonctionne entièrement **hors ligne** ; seule la recherche de mise à jour utilise Internet, et
  l'installeur téléchargé est vérifié (SHA-256) avant d'être lancé.
- Le son, les presets et vos projets ne changent pas.

## Nouveautés de la version 1.4.0
- **Nouvelle interface au rendu réaliste** : métal brossé, potentiomètres crantés avec anneau doré, interrupteurs
  métalliques, vis, et une bande de motifs géométriques sous l'en-tête.
- **Modules déplaçables** : attrapez un module par son titre et lâchez-le sur un autre pour **échanger leur place**.
  Le bouton à deux carrés **détache** un module, qui flotte où vous voulez dans la fenêtre (le même bouton le
  rattache). La croix **masque** un module et la fenêtre **se réduit** aux modules gardés : affichez seulement le
  chœur, ou seulement l'égaliseur. La barre **Modules** affiche ou masque chaque module d'un clic, **Disposition
  d'origine** remet tout en place. Les cartes des voix 1 à 6 s'échangent aussi par glisser-déposer. La disposition
  est enregistrée avec le projet.
- **Interrupteur « Actif » sur chaque section** (lead, doublage, chœur, lissage, égaliseur, compresseur, espace) :
  coupez ce que vous n'utilisez pas, les réglages sont gardés. Le passage se fait par fondu, sans clic.
- **Nouveau module « Lissage de la voix »**, pour une voix plus lisse et plus douce :
  - **Lissage** adoucit les résonances dures (1 à 8 kHz) uniquement quand elles dépassent ; une voix équilibrée
    n'est pas modifiée. **Finesse** règle la largeur des corrections.
  - **Niveleur** rapproche les phrases faibles et fortes, lentement, sans écraser les attaques ni remonter les silences.
  - **Velours** ajoute une chaleur douce et adoucit l'extrême aigu.
  - Écran des résonances lissées en direct. Tous les réglages sont à 0 par défaut : rien ne change dans vos projets.
- 4 nouveaux presets dans la catégorie **Lissage** (Voix lisse, Voix lisse + autotune naturel, Voix soyeuse,
  Voix chaude et régulière).
- Vos projets et presets existants s'ouvrent sans changement.

## Installation
- Windows 10 / 11 (Cubase 5 et plus récents, FL Studio, Studio One...) : téléchargez KoraVox-Harmonizer-…-Windows-Setup.exe et lancez-le, ou utilisez le bouton de mise à jour dans le plugin. Le plugin est installé dans C:\Program Files\Common Files\VST3 (64 bits) et C:\Program Files (x86)\Common Files\VST3 (32 bits). Dans Cubase, il se trouve dans la catégorie « Pitch Shift » des effets d'insert.
- macOS : téléchargez le .pkg (clic droit > Ouvrir si macOS bloque l'ouverture).
- Linux : décompressez le .tar.gz dans ~/.vst3.
