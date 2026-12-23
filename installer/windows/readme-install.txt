Diagnostic Musique Denoise — nettoyage de voix gratuit, sans artefacts
Made By Diagnostic Music (Khus)

Cet installeur copie le plugin VST3 en version 64 bits ET 32 bits, au format
reconnu par toutes les versions de Cubase (de Cubase 5 aux versions récentes) :
    64 bits : C:\Program Files\Common Files\VST3\DiagnosticDenoise.vst3
    32 bits : C:\Program Files (x86)\Common Files\VST3\DiagnosticDenoise.vst3
Cubase utilise automatiquement celle qui correspond à sa version.

Après l'installation, dans Cubase :
  1. Si Cubase était ouvert pendant l'installation, fermez-le et relancez-le.
  2. Sur votre piste de voix (piste audio), ouvrez un emplacement d'insert.
     Diagnostic Musique Denoise se trouve dans la catégorie "Restoration"
     (fabricant "Diagnostic Music"). Dans les Cubase récents, vous pouvez aussi
     taper "Denoise" dans le champ de recherche.
  3. Lancez la lecture, cliquez sur ANALYSER, laissez jouer au moins
     10 secondes, puis cliquez sur TERMINER L'ANALYSE. Le plugin coche ce qu'il
     a trouvé : souffle, ronflette, grondement, repisse du casque, voix autour,
     ambiance sous la voix, écho de la pièce.
  4. Le panneau "3 · SONS AUTOUR" liste les sons reconnus pendant la lecture
     (moutons, chèvres, vaches, coqs, chiens, motos, klaxons, groupe
     électrogène, pilon, radio...). Cochés = enlevés, décochés = gardés.

Hors ligne : la reconnaissance des sons est calculée sur l'ordinateur, sans
internet. À l'export (Fichier > Exporter > Mixage audio), le résultat est
identique à ce que vous entendez.

Mode "Mixage" (par défaut) : le plugin écoute 1,2 s en avance pour reconnaître
chaque son avant qu'il passe ; Cubase compense ce délai, la voix reste calée.
Pour enregistrer (chanteur qui s'écoute à travers le plugin), choisissez le
mode "Direct" (latence faible).

Repisse du casque : pour l'enlever vraiment, activez le side-chain du plugin
(bouton side-chain en haut de la fenêtre du plugin dans Cubase) et envoyez-y la
piste instrumentale (envoi / send de la piste instrumentale vers
"Diagnostic Musique Denoise - Side-Chain").

Cubase 5 : le plugin apparaît dans le menu des effets d'insert, catégorie
"Restoration". S'il n'y est pas, ouvrez Périphériques > Informations sur les
plug-ins, onglet "Plug-ins VST", et vérifiez qu'il y est coché.

Le plugin fonctionne aussi dans FL Studio, Studio One, Ableton Live, Reaper,
Bitwig, etc. Il est gratuit et open source. La reconnaissance des sons utilise
le modèle YAMNet (Google, licence Apache 2.0).
