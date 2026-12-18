Koddé e Kossam — guide d'utilisation
=====================================

Diagnostic Music (Khus)

1. Mettre le plugin sur la voix
-------------------------------
Dans Cubase : sur la piste de voix, ouvrez un insert et choisissez "Kodde e Kossam"
(catégorie Pitch Shift, fabricant Diagnostic Music). Choisissez un preset avec les
flèches ‹ › ou dans la liste.

2. Le haut de la fenêtre : la voix pliée
----------------------------------------
HAUTEUR   monte ou descend la voix (-12 à +12 demi-tons) sans changer sa durée.
FORMANT   change le timbre : vers le bas une voix plus grosse, vers le haut une
          voix plus petite, sans changer la note.
LIER      Hauteur et Formant bougent ensemble.
FIN       les deux boutons au cent près (sinon par demi-tons).
FLATTEN   toute la voix sur une seule note (NOTE) : l'effet robot.
AUTOTUNE  coupé (par défaut) : rien n'est corrigé, chaque voix garde la justesse
          naturelle du chanteur. Laissez-le coupé si vous utilisez déjà votre
          autotune (KoraVox, YO WELL...) : placez-le AVANT Koddé e Kossam dans
          les inserts. Allumé : la voix et tous les effets se calent sur les
          notes de la tonalité.
MIX       0 % = voix d'origine, 100 % = voix transformée.
Voix / Niveau voix   coupez la voix transformée pour n'entendre que le vocodeur
          ou la foule.
Sortie, Limiteur     le niveau final, protégé contre la saturation.
L'écran CHANTÉ · ENTENDU montre la note chantée, la note qui sort, et la
tonalité utilisée ("(auto)" = trouvée en écoutant la voix).
Astuce : pour changer l'apparence de la voix sans sortir de la tonalité du
morceau, gardez HAUTEUR à 0 ou à ±12 (l'octave) et jouez avec FORMANT.
Double-clic sur un bouton : valeur par défaut.

3. Les onglets
--------------
M1, M2    modulateurs : une forme (sinus, triangle, carré, rampes, aléatoire)
          ou une SÉQUENCE de 16 pas que l'on dessine à la souris. "Sur le
          tempo" cale la vitesse sur le morceau (VALEUR : 1/4, 1/8...).
          CIBLE : ce qui bouge (Hauteur, Formant, Mix, Foule, Vocodeur).
          PROFONDEUR : de combien (sur la hauteur, 100 % = 12 demi-tons ;
          une valeur négative inverse le mouvement).
          Exemples : sinus lent sur la hauteur = vibrato ; séquence sur la
          hauteur avec Flatten = robot qui chante une mélodie ; carré 1/16 sur
          le mix = hachoir.
AM        suit le niveau de la voix (par exemple la bouche s'ouvre quand on
          chante fort : cible Formant).
PT        suit la note chantée autour d'une NOTE CENTRALE.
VOCODEUR  le talkbox de "California Love" (Talkbox) ou le vocodeur robot
          (Vocodeur à bandes). NOTES :
            Clavier MIDI : créez une piste MIDI dont la sortie est
              "Kodde e Kossam" ; jouez la mélodie au clavier, chantez ou
              parlez les paroles sur la piste de voix.
            Suit la voix : le synthé joue exactement ce que vous chantez
              (glissés, vibrato).
            Accord sur la voix : un accord de la tonalité sur la note chantée.
          TIMBRE (dents de scie → carré), DÉSACCORD, GLISSE (legato),
          CONSONNES (garde les s, ch, t pour que les paroles restent claires).
FOULE     la voix devient un doublage, une chorale ou une foule. Chaque
          chanteur est une voix à part (son timbre, sa justesse, son
          vibrato, son départ, sa place) et chante VOTRE mélodie.
          CHANTEURS : 2 à 4 = doublage, au-delà = chorale puis foule.
          ACCORD : Unisson (tous votre mélodie), Unisson hommes + femmes
          (une partie à l'octave), Selon la gamme (tierce et quinte de la
          tonalité : reste juste avec la musique), Octaves, Quinte...
          (Majeur, Mineur, Sus4, 7e sont en parallèle : pour l'effet).
          TIMBRES : à quel point les voix sont différentes.
          LARGEUR, HUMAIN (justesse, vibrato, timing), DISTANCE (de la
          chorale proche au stade).
TONALITÉ  Auto (par défaut) : trouvée en écoutant la voix (environ 2 s de
          chant). Si la musique est dans une autre tonalité que celle
          trouvée, choisissez-la à la main.

4. Presets
----------
Enregistrer : garde vos réglages dans Documents/Kodde e Kossam/Presets
(fichier .kkpreset). Ouvrir : charge un preset. Vos presets apparaissent
dans la liste sous "Mes presets".

5. Taille de la fenêtre
-----------------------
Tirez le coin en bas à droite (50 à 160 %). La taille est gardée avec le
projet et pour les prochaines ouvertures.

6. Mises à jour
---------------
Le bouton à droite de l'en-tête indique la version. Quand une nouvelle
version existe, il devient doré : cliquez pour la télécharger et l'installer
(enregistrez votre projet avant). Sans Internet, le plugin fonctionne
normalement.

7. Latence
----------
Le plugin a une latence fixe d'environ 56 ms, que Cubase compense
automatiquement : la voix reste calée sur la musique.
