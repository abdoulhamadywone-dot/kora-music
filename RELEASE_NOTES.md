# Diagnostic Musique Denoise 1.1.0

*Made By Diagnostic Music (Khus)*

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

Installation : téléchargez `Diagnostic-Musique-Denoise-1.1.0-Windows-Setup.exe` (Windows) ou
`Diagnostic-Musique-Denoise-1.1.0-macOS.pkg` (macOS) ci-dessous. Si la version 1.0 est installée, le plugin propose
lui-même la mise à jour. Guide complet :
https://github.com/abdoulhamadywone-dot/kora-music/blob/diagnostic-musique-denoise/docs/GUIDE.md
