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
MIX       0 % = voix d'origine, 100 % = voix transformée.
Voix / Niveau voix   coupez la voix transformée pour n'entendre que le vocodeur
          ou la foule.
Sortie, Limiteur     le niveau final, protégé contre la saturation.
L'écran CHANTÉ · ENTENDU montre la note chantée et la note qui sort.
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
            Suit la voix : le synthé joue la note chantée, calée sur la
              tonalité et la gamme.
            Accord sur la voix : un accord complet sur la note chantée.
          TIMBRE (dents de scie → carré), DÉSACCORD, GLISSE (legato),
          CONSONNES (garde les s, ch, t pour que les paroles restent claires).
FOULE     la voix devient une foule qui chante : CHANTEURS (4 à 32),
          ACCORD (unisson, octaves, quinte, majeur, mineur, selon la gamme,
          sus4, 7e), LARGEUR, HUMAIN, DISTANCE (de la chorale au stade).
          Pour un accord juste, réglez TONALITÉ et GAMME sur celles du morceau.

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
