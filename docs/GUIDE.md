# LAAƁAL — guide

« Laaɓal » : la propreté, la clarté, en pulaar. Dans votre logiciel, il s'appelle **Laabal**.

*Made By Diagnostic Music (Khus).* Égaliseur paramétrique à 8 bandes pour Cubase (Cubase 5 et suivants), FL Studio,
Studio One, Ableton Live, Reaper, Logic...

## 1. Installation
Lancez `Diagnostic-Musique-EQ-x.y.z-Windows-Setup.exe` (Windows : VST3 32 et 64 bits) ou le `.pkg` (macOS :
VST3 et AU). Dans Cubase : insert, catégorie **EQ**, fabricant *Diagnostic Music*, ou tapez « Laabal » dans la recherche.

## Préréglages
Le nom en haut, ou < et > : 26 points de départ (voix, rap, chœurs, instrumental, batterie, basse, instruments,
morceau). Un « * » après le nom : vous l'avez modifié.

## 2. La courbe
- **Les 8 points colorés** sont les bandes. Un point creux est une bande éteinte : cliquez dessus pour l'allumer.
- **Glisser un point** : gauche/droite = fréquence, haut/bas = gain.
- **Molette** sur un point : largeur (Q). Plus le Q est grand, plus la bande est étroite.
- **Double-clic** sur le fond : ajoute une bande à cet endroit (cloche ; coupe-bas tout à gauche, coupe-haut tout
  à droite). Double-clic sur un point : l'éteint.
- **Clic droit** sur un point : type, placement (Stéréo, Mid, Side, Gauche, Droite), pente, écouter, remettre à zéro.
- **Alt + clic** sur un point (maintenu) : on n'entend que la zone de cette bande, pour trouver une résonance.
- La ligne claire est la courbe totale, les zones de couleur sont les bandes. Derrière : l'analyseur (gris = avant,
  doré = après).

## 3. Panneau « BANDE n »
- **Type** : Cloche, Plateau grave, Plateau aigu, Coupe-bas, Coupe-haut, Coupure (notch).
- **Pente** (coupes) : 6 à 48 dB/oct.
- **Placement** : *Stéréo* (les deux canaux), *Mid* (le centre : voix lead, basse, grosse caisse), *Side* (les côtés :
  largeur, réverbe), *Gauche*, *Droite*.
- **Fréquence**, **Gain**, **Largeur (Q)** : double-clic sur un bouton pour revenir à sa valeur de départ.
- **Dynamique** et **Seuil** : à 0, la bande est fixe. À −6 dB par exemple, la bande baisse jusqu'à 6 dB **seulement
  quand** ce qui passe dans sa zone dépasse le seuil : idéal pour les sifflantes (5 à 8 kHz) ou une résonance qui
  n'apparaît que sur certaines notes. Positif, elle monte. Sur la courbe, un trait montre de combien la bande bouge
  à l'instant.
- **Écouter la bande** : comme Alt + clic, mais reste actif jusqu'au clic suivant.

## 4. Sortie
- **Sortie** : volume final (−24 à +24 dB).
- **Gain auto** : compense le volume quand vous montez ou baissez des bandes. Vous jugez le changement de couleur
  du son, pas le changement de volume.
- **Analyseur** : avant + après, après seulement, ou arrêté. **Échelle** : ±6, ±12 ou ±24 dB.
- **Aiguille** : le niveau de sortie (0 VU = -18 dBFS). Le voyant rouge s'allume quand ça sature.

## 5. Conseils
- Coupez avant de monter : un coupe-bas à 70–100 Hz sur une voix enlève les bruits de pied et de manipulation.
- Cherchez une résonance avec une cloche étroite (Q 6 à 10) que vous écoutez seule (Alt + clic), puis baissez-la de
  3 à 6 dB.
- Sifflantes : cloche à 6–7 kHz, Q 2 à 4, Dynamique −6 dB, réglez le Seuil pour qu'elle n'agisse que sur les « s ».
- Mastering : utilisez *Mid* pour la voix et la basse, *Side* pour ouvrir les aigus des côtés (plateau aigu +1 dB).

## 6. Qualité
- Les filtres sont **assortis à l'analogique** (M. Vicanek, *Matched Second Order Digital Filters*, 2016) : la forme
  de chaque bande est la même qu'en analogique jusqu'à 20 kHz. Pas de latence, pas de suréchantillonnage.
- Tous les réglages glissent en douceur : pas de clic, même en automation ; un changement de type se fait en fondu.
- Toutes les bandes éteintes : le son ressort identique, à l'octet près.

## 7. Mises à jour
Le plugin vérifie s'il existe une nouvelle version quand vous ouvrez sa fenêtre (au plus une fois par heure ; sans
internet, tout le reste fonctionne). Le bouton en haut à droite change alors de couleur : **Télécharger et
installer**. Seules les versions `eq-v…` du dépôt sont prises en compte ; aucune donnée personnelle n'est envoyée.

## 8. Crédits
LAAƁAL, gratuit, licence GNU AGPLv3. Filtres : M. Vicanek (2016). Framework JUCE 8.
