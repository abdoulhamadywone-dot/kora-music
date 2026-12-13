# KoraVox Harmonizer — Guide d'utilisation

KoraVox est un plugin gratuit pour les voix : **harmoniseur 6 voix**, **doublage**, **autotune**, **changeur de voix**,
**lissage de la voix** et **chaîne de mixage complète** (EQ, de-esseur, compresseur, écho, reverb, limiteur), dans un
seul effet. L'interface est faite de **modules** que vous pouvez déplacer, détacher, masquer ou couper, pour ne garder
à l'écran que ce dont vous avez besoin.

Formats : VST3 (Windows / macOS / Linux), AU (macOS) et application autonome.

---

## 1. Installation

### Windows (10 ou 11)
1. Fermez Cubase, puis lancez `KoraVox-Harmonizer-x.y.z-Windows-Setup.exe`.
2. Le plugin est installé en **64 bits** dans `C:\Program Files\Common Files\VST3\` et en **32 bits** dans
   `C:\Program Files (x86)\Common Files\VST3\`. Cubase utilise automatiquement la bonne version, de Cubase 5
   (32 ou 64 bits) aux versions les plus récentes.
3. Ouvrez Cubase. Sur une piste audio, ouvrez un emplacement d'**insert** : KoraVox Harmonizer est dans la
   catégorie **Pitch Shift** (fabricant *KoraVox Audio*). Dans les Cubase récents, vous pouvez aussi taper « Kora »
   dans le champ de recherche.
4. Il n'apparaît pas ?
   - Cubase récent : **Studio > Gestionnaire de plug-ins**, cherchez « Kora » ; s'il est dans la *liste de blocage*,
     sélectionnez-le et cliquez sur *Réactiver*, puis relancez Cubase.
   - Cubase 5 : **Périphériques > Informations sur les plug-ins**, onglet *Plug-ins VST* : vérifiez que KoraVox est
     coché, puis relancez Cubase.

### macOS
1. Ouvrez `KoraVox-Harmonizer-x.y.z-macOS.pkg`. Le plugin n'est pas signé par Apple : si macOS bloque
   l'ouverture, faites **clic droit > Ouvrir**, ou autorisez-le dans **Réglages Système > Confidentialité et sécurité**.
2. Les plugins sont installés dans `/Library/Audio/Plug-Ins/VST3` et `/Library/Audio/Plug-Ins/Components`.

---

## 2. Démarrage rapide (Cubase)

1. Mettez KoraVox en **insert** sur la piste de voix (mono ou stéréo).
2. Choisissez un preset dans la liste en haut (par exemple *Harmonie > Tierce + Quinte (pop)*).
3. Réglez **Tonalité** et **Gamme** pour qu'elles correspondent au morceau (exemple : *La (A)* / *Mineur naturel*).
   Vous ne la connaissez pas ? Cliquez sur **Détecter la tonalité**, lancez la lecture (ou chantez) pendant 10 à
   20 secondes, puis cliquez sur **Appliquer la tonalité**.
4. Activez ou désactivez les voix 1 à 6 et réglez leurs **Intervalles** et leurs **Niveaux**.

> Le plugin a une latence d'environ 56 ms. Cubase la compense automatiquement pendant le mixage.
> Pour enregistrer en direct, désactivez KoraVox ou utilisez le bouton *Contraindre la compensation du délai*.

---

## 3. Les sections

### Tonalité & harmonie
| Réglage | Rôle |
|---|---|
| **Tonalité** | Note de base du morceau : Do, Ré, Mi, Fa, Sol, La, Si et leurs altérations |
| **Gamme** | Majeur, mineur (naturel, harmonique, mélodique), modes (dorien, phrygien, lydien, mixolydien, locrien), pentatoniques, blues, chromatique |
| **Mode d'harmonie** | *Gamme* : les voix suivent la gamme · *Accord* : les voix prennent les notes d'un accord · *Intervalle fixe* : décalage en demi-tons · *Clavier MIDI* : vous jouez les notes du chœur |
| **Accord / Type** | Accord utilisé en mode *Accord* (Majeur, Mineur, 7, maj7, m7, sus2, sus4, dim, aug, 6, m6, add9, 9, m9) |
| **Détecter la tonalité** | 1er clic : KoraVox écoute la voix et affiche la tonalité trouvée avec un indice de confiance (ex. *Si majeur · 82 %*). 2e clic (**Appliquer la tonalité**) : règle Tonalité et Gamme (majeur ou mineur naturel). Comptez 10 à 20 secondes de chant |
| **Note chantée** | Affiche en direct la note détectée et l'écart en cents |

**Intervalles en mode Gamme** : `+3ce` = tierce au-dessus, `-6te` = sixte en dessous, `+5te` = quinte, `+Octave`...
Les intervalles suivent la gamme : une tierce peut donc être majeure ou mineure selon la note, comme le ferait un vrai choriste.

**Mode Clavier MIDI** : créez une piste MIDI dont la sortie est routée vers KoraVox, puis jouez un accord :
la voix 1 prend la note la plus grave, la voix 2 la suivante, etc.

### Voix lead · Autotune & voix
L'autotune suit le principe d'Auto-Tune 8 : la voix est ramenée vers la note juste de la gamme choisie
(**Tonalité** + **Gamme**) à la vitesse réglée.

| Réglage | Rôle |
|---|---|
| **Autotune** | Quantité de correction vers la note juste de la gamme (0 % = voix naturelle, 100 % = correction complète) |
| **Vitesse** | Temps de correction : 0 ms = effet robot (hard tune), 10-25 ms = autotune moderne (RnB, afro, pop), 40-80 ms = correction naturelle, plus = très discrète |
| **Naturel** | Ralentit la correction sur les notes tenues uniquement : les notes courtes restent justes, les notes longues gardent leur vie (équivalent du *Humanize*) |
| **Flex-Tune** | Ne corrige que lorsque la voix approche de la note : les glissés, les attaques et les ornements restent libres. 0 % = correction partout |
| **Vibrato** | Garde (100 %), réduit (0 % = supprimé) ou amplifie (jusqu'à 200 %) le vibrato naturel |
| **Note corrigée** | Affiche la note de sortie de l'autotune et son écart en cents |
| **Hauteur** | Transpose la voix lead (en demi-tons) |
| **Formant** | Change le timbre (voix plus grave/sombre ou plus aiguë/claire) sans changer la note |
| **Niveau / Couper la voix lead** | Niveau de la voix lead. *Couper la voix lead* (en haut du panneau) ne garde que le chœur et les doublages, utile sur une piste de chœur séparée |

**Réglages conseillés** : *Correction naturelle* = Autotune 100 %, Vitesse 45 ms, Naturel 45 %, Flex-Tune 20 % ·
*Autotune moderne* = Vitesse 15 ms, Vibrato 70 % · *Effet robot* = Vitesse 0 ms, Vibrato 0 %. Ces trois réglages
existent en presets (catégorie *Autotune*), avec *Flex-Tune (garde les glissés)*.

### Doublage
Crée deux copies de la voix, à gauche et à droite, légèrement décalées et désaccordées, comme si le chanteur avait
enregistré sa voix deux fois. **Serré** = doublage précis, **Désaccord** = épaisseur.

### Chœur · 6 voix
- **Niveau chœur** : volume global des harmonies.
- **Glisse** : vitesse de passage d'une note à l'autre.
- **Justesse** : 0 % = les voix gardent les petites variations du chanteur, 100 % = harmonies parfaitement justes.
- **Humain** : petites variations de hauteur et de timing entre les voix, pour un chœur naturel qui ne sonne pas « robot ».
- **Anti-sss** : baisse les harmonies sur les « s », « ch » et respirations (sinon les sifflantes sont dédoublées).
- Pour chaque voix : **Intervalle**, **Niveau**, **Pan**, **Formant**, **Désaccord** (en cents), **Retard** (en ms).

### Lissage de la voix (nouveau en 1.4)
Rend la voix plus **lisse et plus douce**, sans la changer de caractère : c'est le même principe que les « suppresseurs de
résonances » utilisés en studio (de-esseur multibande dynamique). Les quatre réglages sont à 0 par défaut : la voix
n'est pas touchée tant que vous ne les montez pas.

| Réglage | Rôle |
|---|---|
| **Lissage** | Repère en continu les fréquences qui « sortent » de la voix entre 1 et 8 kHz (sons durs, nasillards ou perçants) et les adoucit **seulement au moment où elles dépassent**. Une voix déjà équilibrée n'est pas modifiée. 30-60 % = lissage naturel, 100 % = voix très douce |
| **Finesse** | Largeur des corrections : vers 0 % elles sont larges et douces, vers 100 % étroites et chirurgicales (seule la résonance est touchée) |
| **Niveleur** | Rapproche les passages faibles et les passages forts, lentement, à l'échelle des phrases (comme une main sur le fader) : la voix reste présente sans écraser les attaques comme un compresseur. Les silences et les bruits de pièce ne sont pas remontés |
| **Velours** | Ajoute un peu de chaleur (harmoniques douces, comme un préampli à lampe) et adoucit légèrement l'extrême aigu. Effet discret, sans distorsion audible |

L'écran **Résonances lissées** montre en direct, bande par bande, la quantité adoucie, et **Niveleur** la correction
de niveau en cours. Commencez par **Lissage 40 %**, **Niveleur 30 %**, **Velours 30 %** (ou le preset
*Lissage > Voix lisse (douce)*), puis ajustez à l'oreille. Pour les « s » très forts, gardez le **Dé-esseur** de la
section Égaliseur : les deux se complètent.

### Chaîne de mixage
- **Égaliseur** : entrée, coupe-bas, graves, boue (320 Hz), présence (3,2 kHz), air (11 kHz), de-esseur.
- **Compresseur** : seuil, ratio, attaque, relâche, gain (avec indicateur de réduction de gain).
- **Espace** : écho synchronisé sur le tempo du projet (ping-pong) et reverb (taille, amorti, pré-délai, largeur).
- **Sortie** : niveau, mix dry/wet, limiteur (empêche la saturation numérique).

---

## 4. Organiser l'interface : modules déplaçables
Chaque section est un **module** avec une barre de titre. Vous pouvez arranger KoraVox comme vous voulez :

- **Déplacer** : attrapez un module par son **titre** et lâchez-le sur un autre module : les deux **échangent leur
  place** (par exemple *Doublage* à la place de *Tonalité & harmonie*). Lâché sous la dernière rangée, il passe à la fin.
- **Détacher** : le bouton à deux carrés du titre détache le module. Il **flotte** au-dessus de l'interface et se
  pose où vous voulez dans la fenêtre. Le même bouton (flèche) le **rattache** à sa place.
- **Masquer** : la croix du titre masque le module. La fenêtre du plugin **se réduit** aux modules affichés : gardez
  par exemple seulement *Chœur* et *Réglage des voix*, ou seulement *Égaliseur*. Un module masqué **continue de
  fonctionner** : masquer n'est pas couper.
- **Barre « Modules »** (sous l'en-tête) : un clic sur un nom affiche ou masque le module. Sa petite lumière indique si
  la section est allumée ou coupée.
- **Couper une section** : l'interrupteur **Actif** du titre coupe le son de la section (lead, doublage, chœur,
  lissage, égaliseur, compresseur, espace). Le module devient gris, ses réglages sont gardés pour plus tard.
- **Cartes des voix** : dans *Réglage des voix*, attrapez une carte par son en-tête (Voix 1, Voix 2...) et lâchez-la
  sur une autre pour échanger leur place.
- **Clic droit** sur un titre : détacher / rattacher, masquer, couper ou allumer la section, tout afficher,
  **Disposition d'origine**.
- **Disposition d'origine** (bouton à droite de la barre « Modules ») remet tous les modules à leur place.

La disposition est **enregistrée avec le projet** Cubase, et la dernière utilisée sert de point de départ pour les
nouvelles instances de KoraVox. La fenêtre reste redimensionnable par son coin en bas à droite.

---

## 5. Presets
- Presets d'usine classés par catégorie : Harmonie, Doublage, Autotune, Voix, Lissage, Mixage, Espace.
- **Sauver** enregistre vos réglages dans `Documents/KoraVox/Presets` (fichiers `.kvpreset`). Ils apparaissent ensuite
  dans la liste sous *Mes presets*.
- Les presets VST3 de Cubase (`.vstpreset`) fonctionnent aussi.

---

## 6. Conseils pour une voix propre, sans artefacts
1. Donnez au plugin une voix **sèche** (sans reverb ni écho avant KoraVox).
2. Réglez la **bonne tonalité** (ou utilisez **Détecter la tonalité**) : c'est ce qui fait sonner juste les harmonies
   et l'autotune. Avec une mauvaise tonalité, l'autotune ramène la voix vers de mauvaises notes.
3. Gardez les **formants des voix** entre -2 et +2 pour un rendu naturel. Les valeurs extrêmes sont des effets spéciaux.
4. Montez **Humain** (30-60 %) et ajoutez un petit **Retard** différent sur chaque voix (5-20 ms) pour un chœur vivant.
5. Placez les harmonies **plus bas** que la voix lead (-6 à -12 dB) et répartissez-les en stéréo avec le **Pan**.
6. Pour des refrains très larges, combinez **Doublage** et 2 à 4 voix d'harmonie.
7. Pour une voix **lisse**, montez d'abord **Lissage** (30-60 %) avant de baisser les aigus à l'égaliseur : il ne
   corrige que les moments durs et garde la brillance du reste de la voix.

---

## 7. Mises à jour
- À chaque ouverture de la fenêtre du plugin, KoraVox regarde sur GitHub si une nouvelle version existe
  (il faut être connecté à Internet ; la vérification est faite au plus une fois par heure).
- Si c'est le cas, une fenêtre présente les nouveautés et le bouton en haut à droite devient **doré**
  (« Mise à jour vX.Y.Z »).
- **Télécharger et installer** : le plugin télécharge l'installeur, vérifie qu'il n'est pas corrompu et le lance.
  **Enregistrez votre projet** avant de continuer : sous Windows, l'installeur propose de fermer Cubase pour
  remplacer le plugin. Rouvrez ensuite Cubase : vos projets et réglages sont conservés.
- Le bouton (« À jour vX.Y.Z » quand tout va bien) ouvre un menu : *Vérifier les mises à jour maintenant*,
  *Vérifier automatiquement à l'ouverture* (pour désactiver la vérification), *Page des versions (GitHub)*.
- Aucune donnée personnelle n'est envoyée : seule la page publique des versions est consultée.
