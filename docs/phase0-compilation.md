# Phase 0 : faisabilité et procédure de compilation

Ce document répond au §13 (Phase 0) et au §14.1 du cahier des charges : générer un EBOOT.PBP
minimal, le lancer dans PPSSPP et documenter une procédure de compilation reproductible.

## État au 4 décembre 2026 : Phase 0 validée

| Critère (§14.1) | État |
|---|---|
| Chaîne PSPDEV installée | ✅ psp-gcc 15.2.0 (release précompilée pspdev, Linux x86_64) |
| EBOOT.PBP généré | ✅ `build/EBOOT.PBP` (environ 170 Ko), 0 avertissement de compilation |
| Lancement dans PPSSPP | ✅ vérifié sur Android (PPSSPP, 4 décembre 2026) : terrain, joueurs et IA s'affichent et jouent |
| Procédure documentée et répétable | ✅ ce document, `scripts/` et la CI GitHub Actions |

La logique de match est en plus testée sur PC (`scripts/test.sh`) : 12 matchs IA contre IA
complets sans valeur invalide, ballon et joueurs toujours dans les limites, buts et arrêts du gardien observés.

## Option 1 : sans rien installer (recommandée depuis Android, §12.6)

Chaque push sur GitHub lance le workflow **Build EBOOT** (`.github/workflows/build.yml`) :

1. Ouvrir le dépôt sur GitHub, onglet **Actions**, dernière exécution de « Build EBOOT ».
2. Télécharger l'artefact **DekiFootballStreet-EBOOT** (fichier zip).
3. Le décompresser : on obtient `PSP/GAME/DekiFootballStreet/EBOOT.PBP`.
4. Dans PPSSPP : *Jeux* → naviguer jusqu'au dossier `DekiFootballStreet` → lancer.
   Sur PSP réelle (custom firmware) : copier le dossier `PSP` à la racine de la carte mémoire.

Cette option évite d'installer la chaîne PSP sur le téléphone (Termux/PSPDEV non garanti).

## Option 2 : compilation locale (Linux, WSL sous Windows, ou serveur cloud)

```bash
# 1. Installer PSPDEV (une seule fois, environ 170 Mo)
sudo ./scripts/install-pspdev.sh /opt
export PSPDEV=/opt/pspdev
export PATH=$PSPDEV/bin:$PATH

# 2. Tests de logique (n'importe quel compilateur C sur PC)
./scripts/test.sh

# 3. Compiler
./scripts/build.sh          # produit build/EBOOT.PBP
```

Prérequis : `curl`, `tar`, `cmake` ≥ 3.10, `make` ou `ninja`.
Sous macOS, utiliser l'archive macOS de https://github.com/pspdev/pspdev/releases.

## Option 3 : Termux sur Android (non testée)

PSPDEV ne publie pas de binaire Android/ARM. Il faudrait recompiler toute la chaîne dans Termux,
ce qui est long et fragile. Conformément au §12.6, on considère cette voie comme non acquise :
utiliser l'option 1.

## Vérification dans PPSSPP : ce qu'il faut observer

- Un terrain en béton gris avec lignes blanches, murets ocre, deux buts de handball.
- 5 joueurs verts (domicile) contre 5 jaunes, gardiens en couleur foncée, un ballon blanc.
- Un cube cyan au-dessus du joueur contrôlé.
- Le score et le chronomètre (3:00) en haut, le compteur d'images/seconde en bas à droite.
- Noter le fps affiché, la version de PPSSPP et l'appareil (à reporter dans le journal de tests, §16).

## Choix techniques retenus pour le prototype

- **Langage** : C99, sans dépendance externe autre que PSPSDK.
- **Rendu** : `libgu`/`libgum` de PSPSDK (accès direct au GE de la PSP), géométrie sans texture.
- **Texte** : police 8x8 de PSPSDK convertie en texture et dessinée par le GPU (accents français
  via CP437). L'affichage par `pspDebugScreen` a été abandonné : PPSSPP n'affiche pas les écritures
  directes du CPU dans l'écran quand le rendu matériel est utilisé.
- **Logique de match** indépendante de la PSP (`src/match.c`) pour pouvoir la tester sur PC.
- **Build** : CMake via `psp-cmake`, fonction `create_pbp_file` fournie par PSPDEV.
