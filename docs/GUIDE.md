# Diagnostic Musique Denoise — Guide d'utilisation

Diagnostic Musique Denoise est un plugin gratuit qui **nettoie les voix enregistrées** : il écoute la piste, dit ce
qu'il y a en plus de la voix, et enlève ce que vous cochez :

- le **souffle**, l'air, le bruit de fond (préampli, ventilateur, climatisation) ;
- la **ronflette électrique** (50 ou 60 Hz et ses harmoniques) ;
- le **grondement grave** (pas, table, vent, manipulations du pied de micro) ;
- la **repisse du casque** : l'instrumental qui fuit du casque dans le micro ;
- les **voix et bruits autour** : personnes qui parlent, bruits de la pièce entre les phrases.

Le but : ne garder que la voix lead, **sans artefacts** (pas de « bruit musical », pas de voix métallique ou
« sous l'eau ») et **sans alourdir** votre projet (environ 2 % d'un cœur de processeur, tout activé).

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
   **Restoration** (fabricant *KoraVox Audio*). Dans les Cubase récents, vous pouvez aussi taper « Denoise » dans le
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
5. Le panneau **2 · CE QUI A ÉTÉ TROUVÉ** affiche le résultat et **coche lui-même** ce qu'il a trouvé.
   Décochez ce que vous voulez garder.
6. Cliquez sur **Écouter ce qui est enlevé** pour vérifier : on doit n'y entendre que le bruit, **jamais la voix**.
   Si la voix s'y entend, baissez la *Réduction* de la ligne concernée. Recliquez pour revenir au son nettoyé.

Le diagnostic, les cases et les réglages sont **enregistrés avec le projet**.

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
3. En haut à droite du plugin, l'indication devient **Instrumental reçu sur le side-chain ●** pendant la lecture.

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
- L'indication **Side-chain branché (instrumental silencieux)** veut dire que le side-chain est actif mais que rien
  n'y arrive : vérifiez l'envoi.

---

## 4. Les cinq lignes du diagnostic

Chaque ligne a une case, une **pastille** et une phrase de mesure :

- **DÉTECTÉ** (doré) : le problème est présent ; la case a été cochée.
- **SOUPÇONNÉ** (terre cuite) : quelque chose ressemble au problème, mais le plugin ne peut pas l'enlever tel quel
  (par exemple de la musique entre les phrases sans side-chain).
- **absent** (vert) : rien à enlever.
- **écoute…** : analyse en cours.

### Souffle, air, bruit de fond
Le fond constant est mesuré entre les phrases (« Fond constant à -60 dBFS, 44 dB sous la voix »), puis réduit bande
par bande, aussi pendant le chant.
- **Réduction** (0 à 30 dB, 12 dB par défaut) : jusqu'où le bruit constant est baissé. **12 dB sonne naturel** ;
  au-delà, écoutez. La réduction ne descend jamais sous cette limite : c'est ce qui évite le « bruit musical » et la
  voix « sous l'eau ».

### Ronflette électrique (50/60 Hz)
Bourdonnement du secteur et de ses harmoniques (câble, masse, éclairage).
- **Fréquence** : *Auto (diagnostic)* utilise la fréquence trouvée (50 Hz en Afrique, en Europe et dans la plupart
  des pays ; 60 Hz en Amérique du Nord), ou choisissez 50 Hz / 60 Hz vous-même.
- Les filtres sont très étroits et **s'effacent quand votre voix chante sur la même note qu'une harmonique** :
  la voix n'est pas creusée.

### Grondement grave (sous 60 Hz)
Sons graves parasites : pas, chocs sur le pied de micro, vent, camion qui passe.
- **Coupure** (30 à 150 Hz, 70 Hz par défaut) : tout ce qui est sous cette fréquence est retiré. 70 Hz convient à la
  plupart des voix ; montez vers 100–120 Hz pour une voix aiguë, descendez pour une voix très grave.

### Repisse du casque (instrumental)
Voir la partie 3. La phrase indique le niveau de l'instrumental dans le micro (« Instrumental à -49 dBFS dans le
micro »).
- **Réduction** (0 à 30 dB, 12 dB par défaut) : ce qui reste de repisse après la soustraction est baissé d'autant
  au maximum.

### Voix et bruits autour (entre les phrases)
Personnes qui parlent, bruits de la pièce, chaise, papier… entre les phrases. Le plugin les baisse **seulement entre
les phrases** et anticipe le début de chaque phrase : aucune attaque n'est coupée. Les **respirations sont
conservées** (« Silences calmes (les respirations sont conservées) » quand il n'y a rien à enlever).
- **Réduction** (0 à 40 dB, 18 dB par défaut) : de combien les sons entre les phrases sont baissés.
- **Seuil** (-12 à +12 dB) : *+* = seuls les sons plus forts comptent comme la voix (la porte se ferme plus
  facilement) ; *-* = protège les fins de phrases très douces. Sous le bouton *Écouter*, l'indication
  « Voix : porte ouverte » montre quand le plugin entend la voix.

---

## 5. Panneau d'écoute

- **Spectre** : *Entrée* (gris), *Sortie* (doré) et *Fond mesuré* (vert) par le diagnostic.
- **Écouter ce qui est enlevé** : fait entendre uniquement ce que le plugin retire.
- **Sortie** (-12 à +12 dB) : volume de sortie.

## 6. Recommencer un diagnostic

- Cliquez de nouveau sur **ANALYSER** pour refaire le diagnostic (par exemple sur une autre prise).
- **Oublier le diagnostic** efface le profil de bruit appris, la fréquence de ronflette et le seuil mesurés. Les
  cases restent comme elles sont.
- Sans diagnostic, toutes les cases sont décochées et le son passe sans changement. Vous pouvez quand même cocher
  vous-même une ligne : le plugin suit alors le fond en continu pendant la lecture.

## 7. Conseils pour un résultat propre

- Mettez le plugin **en premier** sur la piste, avant la compression : un compresseur remonte le bruit entre les
  phrases et rend le diagnostic plus difficile.
- Faites l'analyse sur un passage qui contient **du chant et des silences** (couplet + refrain par exemple).
- Commencez avec les réductions par défaut. Mieux vaut un peu de bruit qu'une voix abîmée.
- La latence (environ 40 ms) est constante et **compensée automatiquement** par Cubase : les pistes restent calées.

## 8. Mises à jour

Le plugin vérifie lui-même s'il existe une nouvelle version quand vous ouvrez sa fenêtre (au plus une fois par
heure). Si une mise à jour existe, le bouton de version en haut à droite devient doré : cliquez sur
**Télécharger et installer**. Fermez Cubase quand l'installeur le demande. Le même bouton donne accès à
*Vérifier les mises à jour maintenant* et permet de désactiver la vérification automatique. Aucune donnée
personnelle n'est envoyée.

## 9. Problèmes fréquents

- **« Analyse en cours : en attente du son »** : lancez la lecture de la piste dans Cubase ; le plugin n'analyse que
  ce qu'il entend.
- **« Pas assez de voix entendue »** : relancez l'analyse pendant un passage chanté d'au moins 10 secondes.
- **La repisse n'est pas enlevée** : vérifiez que l'indication en haut à droite dit « Instrumental reçu sur le
  side-chain » pendant la lecture, et que la case *Repisse du casque* est cochée.
- **On entend la voix dans « Écouter ce qui est enlevé »** : baissez la *Réduction* de la ligne en cause, ou
  remontez le *Seuil* négatif de « Voix et bruits autour » vers 0.
