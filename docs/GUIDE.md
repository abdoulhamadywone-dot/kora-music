# Diagnostic Musique Denoise — Guide d'utilisation

*Made By Diagnostic Music (Khus)*

Diagnostic Musique Denoise est un plugin gratuit qui **nettoie les voix enregistrées** : il écoute la piste, dit ce
qu'il y a en plus de la voix, **reconnaît les sons autour du chanteur** et enlève ce que vous cochez :

- le **souffle**, l'air, le bruit de fond (préampli, ventilateur, climatisation) ;
- la **ronflette électrique** (50 ou 60 Hz et ses harmoniques) ;
- le **grondement grave** (pas, table, vent, manipulations du pied de micro) ;
- la **repisse du casque** : l'instrumental qui fuit du casque dans le micro ;
- les **voix et bruits autour** : personnes qui parlent, bruits de la pièce, en donnant la priorité à la voix la plus
  proche du micro ;
- les **sons reconnus** : moutons, chèvres, vaches, coqs, chiens, ânes, oiseaux, motos, voitures, klaxons, groupe
  électrogène, pilon, radio, téléphones… (31 familles de sons, voir la partie 5) ;
- l'**ambiance sous la voix** : la radio, la rue, le groupe électrogène qu'on entend encore pendant le chant ;
- l'**écho de la pièce** : la réverbération qui traîne après chaque mot.

Le but : ne garder que la voix lead, **nette et claire, sans artefacts** (pas de « bruit musical », pas de voix
métallique ou « sous l'eau ») et **sans alourdir** votre projet (environ 6 % d'un cœur de processeur, tout activé,
reconnaissance des sons comprise).

**Tout fonctionne hors ligne** : la reconnaissance des sons est calculée sur votre ordinateur (le modèle est dans le
plugin), sans internet, et l'**export** de Cubase donne exactement ce que vous entendez (partie 6).

Formats : VST3 (Windows / macOS / Linux), AU (macOS) et application autonome.

---

## 1. Installation

Les installeurs sont dans les [Releases du dépôt KoraVox](https://github.com/abdoulhamadywone-dot/kora-music/releases) :
prenez la version nommée **Diagnostic Musique Denoise x.y.z**.

### Windows (10 ou 11)
1. Fermez Cubase, puis lancez `Diagnostic-Musique-Denoise-x.y.z-Windows-Setup.exe`.
2. Le plugin est installé en **64 bits** dans `C:\Program Files\Common Files\VST3\` et en **32 bits** dans
   `C:\Program Files (x86)\Common Files\VST3\` (fichier `DiagnosticDenoise.vst3`). Cubase utilise automatiquement la
   bonne version, de Cubase 5 (32 ou 64 bits) aux versions les plus récentes.
3. Ouvrez Cubase. Sur la piste de voix, ouvrez un emplacement d'**insert** : le plugin est dans la catégorie
   **Restoration** (fabricant *Diagnostic Music*). Dans les Cubase récents, vous pouvez aussi taper « Denoise » dans le
   champ de recherche.
4. Il n'apparaît pas ?
   - Cubase récent : **Studio > Gestionnaire de plug-ins**, cherchez « Denoise » ; s'il est dans la *liste de
     blocage*, sélectionnez-le et cliquez sur *Réactiver*, puis relancez Cubase.
   - Cubase 5 : **Périphériques > Informations sur les plug-ins**, onglet *Plug-ins VST* : vérifiez qu'il est coché,
     puis relancez Cubase.

### macOS
1. Ouvrez `Diagnostic-Musique-Denoise-x.y.z-macOS.pkg`. Le plugin n'est pas signé par Apple : si macOS bloque
   l'ouverture, faites **clic droit > Ouvrir**, ou autorisez-le dans **Réglages Système > Confidentialité et sécurité**.
2. Les plugins sont installés dans `/Library/Audio/Plug-Ins/VST3` et `/Library/Audio/Plug-Ins/Components`.

---

## 2. Démarrage rapide (Cubase)

1. Mettez **Diagnostic Musique Denoise** en **insert** sur la piste de voix (mono ou stéréo), de préférence en
   **premier** insert, avant l'EQ, le compresseur ou KoraVox.
2. Si un casque a fui dans le micro, branchez l'instrumental sur le side-chain (voir la partie 3). Sinon, passez
   directement à l'étape suivante.
3. Lancez la lecture (idéalement toute la chanson) et cliquez sur **ANALYSER**. Le bouton devient
   **TERMINER L'ANALYSE (n s)** et compte les secondes écoutées.
4. Laissez jouer **au moins 10 secondes de chant**, puis cliquez sur **TERMINER L'ANALYSE**. Vous pouvez aussi
   laisser jouer la chanson : l'analyse s'arrête seule au bout de 3 minutes.
5. Le panneau **2 · NETTOYAGE** affiche le résultat et **coche lui-même** ce qu'il a trouvé. Décochez ce que vous
   voulez garder.
6. Le panneau **3 · SONS AUTOUR** liste les sons reconnus pendant la lecture. **Cochés = enlevés**, décochés =
   gardés (partie 5).
7. Cliquez sur **Écouter ce qui est enlevé** pour vérifier : on doit n'y entendre que le bruit, **jamais la voix**.
   Si la voix s'y entend, baissez la *Réduction* de la ligne concernée. Recliquez pour revenir au son nettoyé.

Le diagnostic, les cases, la liste des sons entendus et les réglages sont **enregistrés avec le projet**.

---

## 3. Enlever la repisse du casque (side-chain)

Quand le chanteur enregistre avec un casque, un peu de l'instrumental passe dans le micro. Le plugin l'enlève
**exactement**, sans toucher à la voix, à condition de recevoir l'instrumental sur son **side-chain** : il apprend
le trajet « casque → micro » et soustrait ce qui a fui.

### Cubase récent (Cubase 7 et plus)
1. Ouvrez la fenêtre du plugin et cliquez sur le bouton **side-chain** en haut de la fenêtre (il s'allume).
2. Sur la piste **instrumentale** (ou la piste de groupe de la musique), ajoutez un **envoi** (*Send*) vers
   **Diagnostic Musique Denoise – Side-Chain**, réglé à 0 dB et en *post-fader* ou *pre-fader*, peu importe.
   Vous pouvez aussi utiliser la section *Routage side-chain* du plugin.
3. En haut du plugin, le voyant s'allume et indique **Instrumental reçu (side-chain)** pendant la lecture.

### Cubase 5 et 6
1. Dans la fenêtre du plugin, activez le **side-chain** (bouton en haut de la fenêtre du plugin).
2. Sur la piste instrumentale, ouvrez les **envois** et choisissez comme destination l'entrée side-chain du plugin
   (*Diagnostic Musique Denoise – Side-Chain*).

### Bon à savoir
- Envoyez **la même musique que celle que le chanteur entendait dans son casque** (le même mix, même calé).
  Le plugin compense lui-même le petit retard entre le casque et le micro.
- Le niveau de l'envoi n'a pas d'importance : le plugin s'adapte.
- Sans side-chain, la repisse est seulement **signalée** (*SOUPÇONNÉ*) : le plugin entend de la musique entre les
  phrases mais ne peut pas la soustraire sans savoir ce qu'est la musique.
- **Side-chain branché, silencieux** veut dire que le side-chain est actif mais que rien n'y arrive : vérifiez
  l'envoi.

---

## 4. Le panneau « 2 · NETTOYAGE »

Chaque ligne a un interrupteur, une **pastille** et une phrase de mesure :

- **DÉTECTÉ** (ambre) : le problème est présent ; l'interrupteur a été allumé.
- **SOUPÇONNÉ** : quelque chose ressemble au problème, mais le plugin ne peut pas l'enlever tel quel
  (par exemple de la musique entre les phrases sans side-chain).
- **absent** (vert) : rien à enlever.
- **écoute…** : analyse en cours.

### Souffle, air, bruit de fond
Le fond constant est mesuré entre les phrases (« Fond constant à -60 dBFS, 44 dB sous la voix »), puis réduit bande
par bande, aussi pendant le chant.
- **Réduction** (0 à 30 dB, 12 dB par défaut) : jusqu'où le bruit constant est baissé. **12 dB sonne naturel** ;
  au-delà, écoutez. La réduction ne descend jamais sous cette limite : c'est ce qui évite le « bruit musical » et la
  voix « sous l'eau ».

### Ronflette électrique
Bourdonnement du secteur et de ses harmoniques (câble, masse, éclairage).
- **Fréquence** : *Auto (diagnostic)* utilise la fréquence trouvée (50 Hz en Afrique, en Europe et dans la plupart
  des pays ; 60 Hz en Amérique du Nord), ou choisissez 50 Hz / 60 Hz vous-même.
- Les filtres sont très étroits et **s'effacent quand votre voix chante sur la même note qu'une harmonique** :
  la voix n'est pas creusée.

### Grondement grave
Sons graves parasites : pas, chocs sur le pied de micro, vent, camion qui passe.
- **Coupure** (30 à 150 Hz, 70 Hz par défaut) : tout ce qui est sous cette fréquence est retiré. 70 Hz convient à la
  plupart des voix ; montez vers 100–120 Hz pour une voix aiguë, descendez pour une voix très grave.

### Repisse du casque
Voir la partie 3. La phrase indique le niveau de l'instrumental dans le micro (« Instrumental à -49 dBFS dans le
micro »).
- **Réduction** (0 à 30 dB, 12 dB par défaut) : ce qui reste de repisse après la soustraction est baissé d'autant
  au maximum.

### Voix et bruits autour
Les autres voix et les bruits autour du chanteur. Le plugin :
- les baisse **entre les phrases**, en anticipant le début de chaque phrase : aucune attaque n'est coupée, et les
  **respirations sont conservées** ;
- enlève les **sons reconnus et cochés** dans le panneau 3, même quand ils sont aussi forts que la voix (partie 5).

Réglages :
- **Réduction** (0 à 40 dB, 18 dB par défaut) : de combien ces sons sont baissés.
- **Voix proche** (-12 à +12 dB) : la **priorité à la voix la plus proche du micro**. Vers *+*, seule la voix forte
  et proche compte comme la voix : les voix plus loin (quelqu'un qui parle dans la cour, un choriste éloigné) sont
  baissées. Vers *-*, le plugin protège les fins de phrases très douces. Sous le bouton *Écouter*, l'indication
  « Voix : porte ouverte » montre quand le plugin entend la voix lead.

### Ambiance sous la voix
Le fond qui reste **pendant le chant** : radio du voisin, rue, groupe électrogène, gens qui parlent plus loin.
Son spectre est appris entre les phrases, puis retiré doucement de la voix (« Fond 26 dB sous la voix, retiré aussi
pendant le chant »).
- **Réduction** (0 à 20 dB, 10 dB par défaut) : jusqu'où ce fond est retiré. 10 dB : naturel. Ce traitement ne
  descend jamais plus bas que la réduction choisie, pour que la voix garde son timbre.

### Écho de la pièce
La réverbération de la pièce qui traîne après chaque mot (pièce vide, murs nus, carrelage). Le plugin mesure le
**temps de réverbération** sur les fins de phrases (« La pièce résonne : 0,8 s de réverbération ») et la part
d'écho dans la voix, puis prédit la traîne et la baisse. Le début des mots n'est pas touché.
- **Réduction** (0 à 12 dB, 6 dB par défaut) : de combien la traîne est baissée. 6 dB : la voix devient plus sèche
  sans paraître étouffée.
- « Pièce mate » : la pièce résonne peu, rien à faire.

---

## 5. Le panneau « 3 · SONS AUTOUR » (reconnaissance des sons)

Pendant la lecture, le plugin **reconnaît les sons** autour de la voix avec un petit réseau de neurones intégré
(YAMNet, entraîné par Google sur plus de 2 millions d'extraits sonores). Il n'a **pas besoin d'internet**.

### La liste
- En haut, **ENTENDUS DANS LA PISTE** : les sons reconnus, avec leur **durée** cumulée.
- En dessous, **PAS ENTENDUS** : les autres familles, déjà cochées ou non pour le jour où elles arrivent.
- Le **voyant** d'une ligne s'allume quand ce son est entendu **en ce moment** : rouge s'il va être enlevé, vert
  s'il est gardé. Sous le bouton *Écouter*, « En ce moment : … » donne aussi le nom.
- **Effacer la liste** remet les durées à zéro (les cases restent comme elles sont).

### Cocher = enlever
- **Coché** : ce son est enlevé, même s'il est **aussi fort que la voix**, tant qu'il ne tombe pas **en même temps
  que la voix**. Cocher un son allume aussi la ligne *Voix et bruits autour* (c'est elle qui l'enlève).
- **Décoché** : ce son est gardé (il est au plus légèrement baissé, de 6 dB maximum, entre les phrases).
- Par défaut tout est coché sauf **Respirations fortes** (on garde les respirations du chanteur).

### Les 31 familles de sons

| Famille | Sons |
|---|---|
| **Personnes** | Voix autour, Enfants, Bébé qui pleure, Gémissements, Rires, Toux et éternuements, Respirations fortes, Foule et applaudissements |
| **Animaux** | Moutons et chèvres, Vaches et bœufs, Coqs, poules et pintades, Chiens, Chats, Ânes et chevaux, Autres animaux (porcs, rongeurs…), Oiseaux, Insectes et grenouilles |
| **Rue et moteurs** | Voitures et camions, Motos (jakarta), Klaxons, Sirènes et alarmes, Moteurs et groupe électrogène, Avions |
| **Maison et quartier** | Musique, radio, télé ; Coups, chocs, pilon ; Pas et frottements ; Cuisine et feu ; Eau ; Pluie, vent, orage ; Téléphones et sonneries ; Outils et chantier |

### Comment le plugin protège la voix
- Les sons humains (voix, enfants, rires…) et la musique ne sont reconnus **que quand le chanteur se tait** :
  la voix lead n'est jamais prise pour « une voix autour ».
- Un son n'est enlevé que si le réseau l'a entendu sur **plusieurs fenêtres d'analyse de suite** et qu'**aucune
  voix n'est entendue autour** de l'instant à enlever.
- Quand un son tombe **en même temps que la voix**, il n'est pas découpé de la voix (ce serait la source
  d'artefacts) : c'est alors le rôle de *Ambiance sous la voix* et de *Souffle* de le baisser doucement.
- Certains cris d'animaux ressemblent à une voix (un bêlement, un coq, un bébé) : dans le doute, le plugin
  **protège la voix** et peut les laisser passer. Ils restent alors baissés par la porte entre les phrases s'ils
  sont plus faibles que la voix.

---

## 6. Mode Mixage ou Direct, et l'export hors ligne

En haut de la fenêtre, **MODE** :

- **Mixage (anticipation 1,2 s)** — par défaut. Le plugin écoute **1,2 seconde en avance** : chaque son est
  reconnu **avant** qu'il passe, et enlevé dès son premier instant. Ce délai est annoncé à Cubase, qui le
  **compense automatiquement** : la voix reste calée avec la musique (en bas à droite : « Latence 1,24 s, compensée
  par Cubase »).
- **Direct (faible latence)** — pour **enregistrer** quand le chanteur s'écoute à travers le plugin (latence
  d'environ 40 ms). Les sons sont toujours listés, mais seuls les silences sont nettoyés par la porte classique :
  repassez en *Mixage* pour le mixage.

### Export (Fichier > Exporter > Mixage audio)
- L'export fonctionne **hors ligne** : Cubase calcule plus vite que le temps réel et le plugin **attend la
  reconnaissance de chaque son**. L'export est **identique** à ce que vous entendez, à chaque export.
- *Traitement direct hors ligne* (Cubase 9.5 et plus) et *Appliquer un effet* fonctionnent de la même façon.
- Aucune connexion internet n'est nécessaire, ni pendant la lecture ni pendant l'export.

---

## 7. Panneau « 4 · ÉCOUTE »

- **Spectre** : *Entrée* (gris), *Sortie* (argent) et *Fond mesuré* (vert).
- **Écouter ce qui est enlevé** : fait entendre uniquement ce que le plugin retire.
- **En ce moment** : le son reconnu à cet instant, et s'il est enlevé ou gardé.
- **Sortie** (-12 à +12 dB) : volume de sortie.

## 8. Recommencer un diagnostic

- Cliquez de nouveau sur **ANALYSER** pour refaire le diagnostic (par exemple sur une autre prise). La liste des
  sons repart de zéro.
- **Oublier le diagnostic** efface le profil de bruit appris, la fréquence de ronflette, le seuil et l'écho mesurés.
  Les cases restent comme elles sont.
- Sans diagnostic, les lignes du nettoyage sont éteintes et le son passe sans changement. Vous pouvez quand même
  allumer vous-même une ligne : le plugin suit alors le fond en continu pendant la lecture.

## 9. Conseils pour un résultat propre

- Mettez le plugin **en premier** sur la piste, avant la compression : un compresseur remonte le bruit entre les
  phrases et rend le diagnostic plus difficile.
- Faites l'analyse sur un passage qui contient **du chant et des silences** (couplet + refrain par exemple), et si
  possible les bruits que vous voulez enlever.
- Commencez avec les réductions par défaut. Mieux vaut un peu de bruit qu'une voix abîmée.
- Gardez le mode **Mixage** pour le mixage et l'export ; le mode **Direct** sert à l'enregistrement.

## 10. Mises à jour

Le plugin vérifie lui-même s'il existe une nouvelle version quand vous ouvrez sa fenêtre (au plus une fois par
heure, seule fonction qui utilise internet ; le traitement n'en a jamais besoin). Si une mise à jour existe, le
bouton de version en haut à droite s'allume : cliquez sur **Télécharger et installer**. Fermez Cubase quand
l'installeur le demande. Le même bouton donne accès à *Vérifier les mises à jour maintenant* et permet de désactiver
la vérification automatique. Aucune donnée personnelle n'est envoyée.

## 11. Problèmes fréquents

- **« Analyse en cours : en attente du son »** : lancez la lecture de la piste dans Cubase ; le plugin n'analyse que
  ce qu'il entend.
- **« Pas assez de voix entendue »** : relancez l'analyse pendant un passage chanté d'au moins 10 secondes.
- **La repisse n'est pas enlevée** : vérifiez que le voyant en haut indique « Instrumental reçu (side-chain) »
  pendant la lecture, et que la ligne *Repisse du casque* est allumée.
- **Un son coché n'est pas enlevé** : vérifiez que le mode est **Mixage** et que la ligne *Voix et bruits autour*
  est allumée. S'il tombe en même temps que la voix, il n'est que baissé (voir la partie 5).
- **On entend la voix dans « Écouter ce qui est enlevé »** : baissez la *Réduction* de la ligne en cause, ou
  ramenez *Voix proche* vers 0.
- **La voix est décalée** : la latence du mode Mixage doit être compensée par le logiciel. Dans Cubase c'est
  automatique ; dans d'autres logiciels, vérifiez que la compensation de latence des plugins est activée.

## 12. Crédits

- Reconnaissance des sons : modèle **YAMNet** (Copyright 2019 The TensorFlow Authors, licence Apache 2.0),
  entraîné sur AudioSet ; poids convertis en 8 bits et réseau réécrit en C++ pour tourner dans le plugin (voir
  `resources/YAMNET-LICENSE`).
- Écho de la pièce : prédiction de la réverbération tardive d'après K. Lebart, J.-M. Boucher et P. N. Denbigh,
  *A new method based on spectral subtraction for speech dereverberation* (Acta Acustica, 2001), avec la part
  d'écho dans la voix prise en compte comme dans E. Habets, S. Gannot et I. Cohen, *Late reverberant spectral
  variance estimation based on a statistical model* (IEEE Signal Processing Letters, 2009).
- Framework [JUCE](https://juce.com) 8.
