# Crédits et licences (§9, §18)

## Jeu

DEKI FOOTBALL STREET, version 12.0. Conception d'après le cahier des charges DEKI FOOTBALL STREET
(`docs/DEKI_FOOTBALL_STREET_Cahier_des_charges.docx`). Code écrit pour le projet.

## Contenus

- **Clubs, joueurs, villes, quartiers, compétitions** : tous fictifs, générés par le jeu (`src/data.c`).
  Les noms de joueurs combinent des prénoms et noms de famille courants ; aucune combinaison ne vise
  une personne réelle. Aucune marque, aucun logo ni maillot réel.
- **Musique et effets sonores** : entièrement synthétisés en temps réel par le jeu (`src/synth.c`),
  aucun échantillon externe. Boucle de percussions originale d'inspiration afrobeat.
- **Graphismes** : géométrie et textures (sol, maillots, publicités, public, façades) générées par le code
  (`src/mesh.c`, `src/kit.c`, `src/scenery.c`). Les marques des panneaux sont imaginaires.
- **Corps des joueurs** (12.0) : dérivés du maillage de base et des cibles de morphologie de
  **MakeHuman** (makehumancommunity.org), publiés sous licence **CC0 1.0** (domaine public) ; copie des
  fichiers utilisés et de la licence dans `assets_src/makehuman/`. Découpe des vêtements, coiffures,
  yeux et textures générés par les scripts du projet (`tools/assets/`).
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
| Blender / `bpy` (préparation des joueurs, hors jeu) | GPL (outil, rien de Blender n'est inclus dans le jeu) |
| NumPy (préparation des joueurs, hors jeu) | BSD |
| MakeHuman, maillage de base et cibles (données incluses après transformation) | CC0 1.0 |
| Police Inter (incluse sous forme de planches de glyphes) | SIL OFL 1.1 |

Aucune bibliothèque tierce n'est incluse dans l'EBOOT en dehors du PSPSDK ; données tierces : les glyphes de la police Inter (OFL) et les corps dérivés de MakeHuman (CC0).

## Distribution

Homebrew non commercial. PSP est une marque de Sony Interactive Entertainment ; ce projet n'est ni
affilié ni approuvé par Sony. PPSSPP est un émulateur libre indépendant.
