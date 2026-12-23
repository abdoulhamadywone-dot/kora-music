# Diagnostic Musique Denoise 1.2.2

- **Un seul fabricant** : l'effet se range maintenant sous « Diagnostic Music » dans votre logiciel, avec tous les autres. Vos projets s'ouvrent comme avant.
- **Bulles d'aide** : la dernière ligne n'est plus coupée.

### Version 1.2.1

- **Cubase ne se bloque plus quand on enlève l'effet** : l'effet n'attend plus la réponse d'Internet (recherche de mise à jour) pour partir, et plus rien n'est arrêté de force.
- La fenêtre n'utilise plus la carte graphique, et l'effet reste en mémoire jusqu'à la fermeture de Cubase : rien ne peut plus manquer à Cubase au moment du retrait.
- L'installateur repère un Cubase resté bloqué en arrière-plan et propose de le terminer : plus besoin de redémarrer l'ordinateur.
- Le son et les réglages ne changent pas.

### Version 1.2.0

*Made By Diagnostic Music (Khus)*

- **Plus de retard à la lecture et à la pause** : le mode par défaut est maintenant **Direct, sans retard**
  (environ 40 ms de latence). Avec l'ancien mode par défaut, Cubase attendait 1,2 s à chaque lecture et à chaque
  pause. Le mode **Anticipation 1,2 s** reste disponible : il enlève aussi les sons reconnus (chien, klaxon…) dès
  leur premier instant, utile pour l'export final.
- **Plus léger** : en mode Direct, la reconnaissance des sons écoute toutes les 0,48 s au lieu de 0,12 s. Elle sert
  alors seulement à lister les sons entendus, et demande quatre fois moins de calcul.
- **La voix n'est plus étouffée** : pendant le chant, le bruit est caché par la voix, donc les réductions (souffle,
  ambiance sous la voix, écho de la pièce) ne vont plus qu'en partie : la voix garde sa présence et son air. Entre
  les phrases, elles agissent pleinement.
- **Nouvelle façade** de la même famille que MBAAWKA : aluminium brossé lavande, vis, motif sahélien, boutons 3D
  usinés en relief, anneaux et interrupteurs violets. Chaque plugin Diagnostic Music a sa couleur.
- **Installeur avec ses visuels** : icône Denoise sur le fichier téléchargé et images pendant l'installation.
- **Plus solide** : correction d'un plantage possible de JUCE 8.0.4 avec les textes en arabe mêlés de chiffres.
- Les projets enregistrés avec la 1.1 gardent leur mode (Anticipation) : choisissez **Direct, sans retard** en haut
  à droite pour ne plus avoir de retard.

## Version 1.1.0

Le plugin **reconnaît maintenant les sons autour de la voix** et vous laisse cocher ceux à enlever, avec une nouvelle
fenêtre au style KoraVox en gris anthracite.

- **Sons reconnus, cochés = enlevés** : 31 familles de sons pensées pour un home studio en Afrique de l'Ouest —
  moutons et chèvres, vaches, coqs, poules et pintades, chiens, ânes, oiseaux, motos (jakarta), voitures, klaxons,
  sirènes, groupe électrogène, pilon, radio et télé, téléphones, pluie, enfants, bébé, voix autour… Chaque son
  entendu apparaît dans la liste avec sa durée et un voyant quand il passe. Un son coché est enlevé **même s'il est
  aussi fort que la voix**, tant qu'il ne tombe pas en même temps qu'elle.
- **Fonctionne hors ligne** : la reconnaissance (réseau YAMNet, entraîné par Google sur AudioSet) est intégrée au
  plugin et tourne sur l'ordinateur, sans internet. À l'**export** de Cubase, le plugin attend chaque résultat :
  l'export est identique à ce que vous entendez.
- **Mode Mixage** (par défaut) : le plugin écoute 1,2 s en avance pour reconnaître chaque son avant qu'il passe ;
  Cubase compense ce délai. **Mode Direct** pour enregistrer avec une latence d'environ 40 ms.
- **Priorité à la voix la plus proche du micro** : le réglage *Voix proche* fait baisser les voix plus lointaines.
- **Ambiance sous la voix** (nouveau) : le fond qui reste pendant le chant (radio, rue, groupe électrogène) est
  appris entre les phrases et retiré doucement de la voix.
- **Écho de la pièce** (nouveau) : le temps de réverbération est mesuré sur la prise et la traîne après chaque mot
  est baissée, sans toucher au début des mots.
- **Nouvelle fenêtre** : même motif sahélien, mêmes boutons et interrupteurs métal que KoraVox, en gris foncé ;
  « Made By Diagnostic Music (Khus) » sous le titre.
- **Sans artefacts** : sur une vraie prise chantée avec bruit et ambiance, le niveau de la voix ne bouge pas
  (−0,02 dB en médiane) pendant que les bruits entre les phrases baissent de 20 dB. Dans une scène de test (voix
  réelle + bruits enregistrés), chiens, klaxons, coups et poules sont baissés de 24 dB, sans qu'aucun instant de la
  voix ne perde plus de 0,05 dB.
- **Léger** : environ 6 % d'un cœur de processeur, tout activé, reconnaissance comprise.
- Les projets 1.0 s'ouvrent tels quels ; les sons cochés et la liste des sons entendus sont enregistrés avec le
  projet.

Installation : téléchargez `Diagnostic-Musique-Denoise-1.2.2-Windows-Setup.exe` (Windows) ou
`Diagnostic-Musique-Denoise-1.1.0-macOS.pkg` (macOS) ci-dessous. Si la version 1.0 est installée, le plugin propose
lui-même la mise à jour. Guide complet :
https://github.com/abdoulhamadywone-dot/kora-music/blob/diagnostic-musique-denoise/docs/GUIDE.md
