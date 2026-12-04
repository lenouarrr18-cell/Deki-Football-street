# DEKI FOOTBALL STREET

Jeu de football de rue en 3D pour PSP (homebrew `EBOOT.PBP`), jouable dans l'émulateur PPSSPP
sur Android, Windows, etc. Cahier des charges : [`docs/DEKI_FOOTBALL_STREET_Cahier_des_charges.docx`](docs/DEKI_FOOTBALL_STREET_Cahier_des_charges.docx).

## État actuel : version 0.03

Validé dans PPSSPP (Android, 60 fps) : menus, exhibition 2v2 à 6v6, petit poteau, terrains, score.

Nouveau en 0.03 :

- **Son** entièrement synthétisé par le jeu (aucun fichier audio, donc aucun problème de licence, §9.1) :
  frappes plus ou moins fortes, touches de balle, rebonds sur les murets, sifflet (coup d'envoi, but,
  triple coup de fin), public qui s'anime près des buts et exulte sur les buts, sons de menu,
  boucle de percussions originale façon afrobeat dans les menus. Le son suit la position du ballon (stéréo).
- **Gestes techniques** (§6.3) : Triangle déclenche un crochet balle au pied qui déséquilibre
  les adversaires proches. Limité par un temps de recharge et l'endurance ; il peut rater si le joueur est fatigué.
  L'IA en utilise aussi quand elle est pressée.
- **Endurance** (§6.1) : le sprint et les gestes la consomment, elle remonte au repos ; barre affichée en bas à gauche.
- **Options** (§9.3) : volume général, musique et effets séparés, affichage des fps.
- **Sauvegarde** (§11) des options et des derniers réglages d'exhibition : fichier versionné avec
  somme de contrôle, écriture vérifiée qui ne détruit jamais la dernière sauvegarde valide, copie de secours.

Déjà en place depuis 0.02 : menu principal avec match de démonstration, match exhibition réglable
(format 2v2 à 6v6, buts handball ou petit poteau, béton / terre battue / synthétique, durée, difficulté),
terrain dimensionné selon le format, IA (placement, passes, tirs, tacles, gardiens, couverture du petit but),
coup d'envoi, pause, écran de résultat.

Pas encore fait : éditeurs de joueurs et de clubs, carrières, remises en jeu (le ballon rebondit
sur les murets en attendant le document de règles, §17), tutoriel.

## Commandes (préréglage provisoire)

| Bouton | Action |
|---|---|
| Stick analogique / croix | Se déplacer |
| R | Sprint (consomme l'endurance) |
| X | Passe (vers le coéquipier dans votre direction) |
| Carré | Tir · sans le ballon : tacle |
| Rond | Passe lobée |
| Triangle | Geste technique (crochet), dans la direction du stick |
| L | Changer de joueur |
| START | Pause |

## Compiler

```bash
sudo ./scripts/install-pspdev.sh /opt   # une seule fois
./scripts/test.sh                        # tests de la logique de match sur PC
./scripts/build.sh                       # produit build/EBOOT.PBP
```

Sans installation : chaque push compile l'EBOOT dans GitHub Actions (artefact `DekiFootballStreet-EBOOT`).
Détails dans [`docs/phase0-compilation.md`](docs/phase0-compilation.md).

## Organisation du code

| Fichier | Rôle (§12.4) |
|---|---|
| `src/main.c` | Point d'entrée PSP, callbacks système, boucle de jeu, mesure du temps |
| `src/input.c` | Lecture des commandes et traduction en actions (prépare le remappage) |
| `src/match.c` | Règles, physique du ballon, joueurs, IA, score, chronomètre (sans dépendance PSP) |
| `src/render.c` | Rendu 3D (libgu), caméra, texte et panneaux 2D |
| `src/ui.c` | Menus, réglages d'exhibition, options, pause, résultat, affichage du score, sons du match |
| `src/synth.c` | Synthétiseur : effets sonores, public, musique (sans dépendance PSP) |
| `src/audio.c` | Sortie audio PSP (appelle le synthétiseur) |
| `src/savefmt.c` | Format de sauvegarde versionné avec CRC32 (sans dépendance PSP) |
| `src/save.c` | Écriture sûre sur la carte mémoire |
| `src/config.h` | Dimensions des buts, formats autorisés |
| `tests/sim_test.c` | Simulation de matchs complets sur PC et vérification d'invariants |
| `tests/unit_test.c` | Sauvegarde (corruption, troncature, versions) et synthétiseur |
