# DEKI FOOTBALL STREET

Jeu de football de rue en 3D pour PSP (homebrew `EBOOT.PBP`), jouable dans l'émulateur PPSSPP
sur Android, Windows, etc. Cahier des charges : [`docs/DEKI_FOOTBALL_STREET_Cahier_des_charges.docx`](docs/DEKI_FOOTBALL_STREET_Cahier_des_charges.docx).

## État actuel : Phase 0 validée, Phases 1 à 3 en cours

Version 0.02 :

- **Menu principal** avec un match de démonstration en fond ; carrières annoncées « bientôt ».
- **Match exhibition** réglable (§3.1) : format **2v2 à 6v6**, buts **handball avec gardien** ou
  **petit poteau sans gardien**, terrain **béton, terre battue ou synthétique**, durée 2/3/5/8 min,
  difficulté facile/normal/difficile. Le fond du menu montre les réglages en direct.
- Taille du terrain adaptée au format (24 m en 2v2, 44 m en 6v6).
- IA : placement en attaque et en défense, passes, tirs, tacles, gardiens ; sans gardien,
  le dernier défenseur protège le petit but.
- Coup d'envoi par l'équipe qui vient d'encaisser, adversaires à distance.
- Score, chronomètre, annonce des buts, pause (reprendre / recommencer / commandes / quitter), écran de résultat.
- Texte affiché par le GPU (score, menus, fps), avec les accents français.

Pas encore fait : audio, éditeurs, carrières, sauvegarde, remises en jeu (le ballon rebondit
sur les murets en attendant le document de règles, §17).

## Commandes (préréglage provisoire)

| Bouton | Action |
|---|---|
| Stick analogique / croix | Se déplacer |
| R | Sprint |
| X | Passe (vers le coéquipier dans votre direction) |
| Carré | Tir · sans le ballon : tacle |
| Rond | Passe lobée |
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
| `src/ui.c` | Menus, réglages d'exhibition, pause, résultat, affichage du score |
| `src/config.h` | Dimensions des buts, formats autorisés |
| `tests/sim_test.c` | Simulation de matchs complets sur PC et vérification d'invariants |
