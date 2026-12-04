# Crédits et licences (§9, §18)

## Jeu

DEKI FOOTBALL STREET, version 1.0. Conception d'après le cahier des charges DEKI FOOTBALL STREET
(`docs/DEKI_FOOTBALL_STREET_Cahier_des_charges.docx`). Code écrit pour le projet.

## Contenus

- **Clubs, joueurs, villes, quartiers, compétitions** : tous fictifs, générés par le jeu (`src/data.c`).
  Les noms de joueurs combinent des prénoms et noms de famille courants ; aucune combinaison ne vise
  une personne réelle. Aucune marque, aucun logo ni maillot réel.
- **Musique et effets sonores** : entièrement synthétisés en temps réel par le jeu (`src/synth.c`),
  aucun échantillon externe. Boucle de percussions originale d'inspiration afrobeat.
- **Graphismes** : formes géométriques générées par le code ; police 8×8 de libpspdebug (PSPSDK).
- **Images du menu PSP** (`assets/ICON0.PNG`, `assets/PIC1.PNG`) : générées par
  `scripts/make_assets.py` avec la police par défaut de Pillow (Aileron, domaine public CC0).

## Outils et bibliothèques

| Composant | Licence |
|---|---|
| PSPSDK / pspdev (libgu, libgum, pspctrl, pspaudiolib, libpspdebug…) | BSD (licence PSPSDK) |
| Chaîne GCC de pspdev | GPL (outil de compilation, non incluse dans le jeu) |
| Pillow (génération des images, hors jeu) | MIT-CMU |

Aucune bibliothèque tierce n'est incluse dans l'EBOOT en dehors du PSPSDK.

## Distribution

Homebrew non commercial. PSP est une marque de Sony Interactive Entertainment ; ce projet n'est ni
affilié ni approuvé par Sony. PPSSPP est un émulateur libre indépendant.
