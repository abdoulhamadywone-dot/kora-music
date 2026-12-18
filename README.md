# Diagnostic Musique Deesser

**Diagnostic Music (Khus)** — un petit effet, une grande utilité.

Un deesser intelligent en deux parties, dans une petite fenêtre (3 petits boutons), pour Cubase (de Cubase 5
32 bits aux versions récentes), FL Studio, Studio One, Ableton Live, Reaper, Logic...

![Deesser](docs/screenshot.png)

## Les deux parties
- **DEESSER** (bouton *Sifflantes*) : trouve tout seul les « s », « ch », « t » trop forts. Il compare la part
  des très hautes fréquences au corps de la voix avec ce qui est habituel pour cette voix : il n'y a **pas de
  seuil à régler**, et le résultat est le même que la voix soit forte ou faible. Il n'abaisse que les bandes où se
  trouve le sifflement (6 bandes de 4 à 12,5 kHz), et jamais plus que ce qui dépasse : la voix ne zozote pas et
  n'est pas étouffée.
- **REDEESSER** (bouton *Douceur*) : adoucit les aigus durs de tout le morceau (2,5 à 8 kHz), seulement quand
  une bande devient plus dure que d'habitude ou ressort de ses voisines. Le son devient fluide.
- **Clarté** : ajoute de l'air au-dessus de 10 kHz, retenu sur les sifflantes et les moments durs : la clarté
  revient sans le côté aiguisé.
- **Écoute** : n'entendre que ce qui est retiré.
- L'écran montre en direct la courbe de ce qui est retiré, la réduction en dB et un voyant « S » quand une
  sifflante passe.
- Latence de 2,5 ms seulement (lecture et arrêt immédiats), moins de 1 % d'un cœur de processeur.
- Fonctionne hors ligne (Internet sert seulement à signaler une nouvelle version).

## Installation (Windows)
Téléchargez `Diagnostic-Musique-Deesser-<version>-Windows-Setup.exe` dans les
[versions](https://github.com/abdoulhamadywone-dot/kora-music/releases) (versions `deesser-v...`).
L'installeur copie le VST3 en 64 bits et en 32 bits (Cubase 5 compris). Guide : [docs/GUIDE.md](docs/GUIDE.md).

## Compilation et tests
```
cmake -S . -B build -DDEESSER_BUILD_HOSTTEST=ON
cmake --build build --config Release --target DiagnosticDeesser_VST3 deesser_tests deesser_hosttest deesser_flowtest
build/deesser_tests build [voix.wav]
```
- `deesser_tests` : les sifflantes baissent, les voyelles gardent leurs aigus et leur niveau, rien ne change quand
  tout est coupé, même travail à -24 dB, Clarté sur les voyelles mais pas sur les sifflantes, REDEESSER sur un aigu
  dur, robustesse, CPU ; sur un vrai enregistrement si on le donne.
- `deesser_hosttest` : charge le VST3 comme un logiciel (32 et 64 bits).
- `deesser_flowtest` : utilise la fenêtre comme une personne.
