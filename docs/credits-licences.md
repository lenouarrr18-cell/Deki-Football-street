# Crédits et licences (§9, §18)

## Jeu

DEKI FOOTBALL STREET, version 1.3. Conception d'après le cahier des charges DEKI FOOTBALL STREET
(`docs/DEKI_FOOTBALL_STREET_Cahier_des_charges.docx`). Code écrit pour le projet.

## Contenus

- **Clubs, joueurs, villes, quartiers, compétitions** : tous fictifs, générés par le jeu (`src/data.c`).
  Les noms de joueurs combinent des prénoms et noms de famille courants ; aucune combinaison ne vise
  une personne réelle. Aucune marque, aucun logo ni maillot réel.
- **Musique et effets sonores** : entièrement synthétisés en temps réel par le jeu (`src/synth.c`),
  aucun échantillon externe. Boucle de percussions originale d'inspiration afrobeat.
- **Graphismes** : géométrie et textures (sol, maillots, publicités, public, façades) générées par le code
  (`src/mesh.c`, `src/kit.c`, `src/scenery.c`). Les marques des panneaux sont imaginaires.
- **Police** : Inter (Rasmus Andersson), licence SIL Open Font License 1.1, convertie en planches de glyphes
  par `scripts/make_font.py` (`src/font_data.c`).
- **Images du menu PSP** (`assets/ICON0.PNG`, `assets/PIC1.PNG`) : générées par
  `scripts/make_assets.py` avec la police par défaut de Pillow (Aileron, domaine public CC0).

## Outils et bibliothèques

| Composant | Licence |
|---|---|
| PSPSDK / pspdev (libgu, libgum, pspctrl, pspaudiolib, libpspdebug…) | BSD (licence PSPSDK) |
| Chaîne GCC de pspdev | GPL (outil de compilation, non incluse dans le jeu) |
| Pillow (génération des images, hors jeu) | MIT-CMU |
| Police Inter (incluse sous forme de planches de glyphes) | SIL OFL 1.1 |

Aucune bibliothèque tierce n'est incluse dans l'EBOOT en dehors du PSPSDK ; seule donnée tierce : les glyphes de la police Inter (OFL).

## Distribution

Homebrew non commercial. PSP est une marque de Sony Interactive Entertainment ; ce projet n'est ni
affilié ni approuvé par Sony. PPSSPP est un émulateur libre indépendant.
