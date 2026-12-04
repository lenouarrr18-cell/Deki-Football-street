# Installation et versions testées (§14, §15)

## Jouer dans PPSSPP (Android, Windows, Linux, macOS)

1. Récupérer le paquet : onglet **Actions** du dépôt GitHub → dernière exécution « Build EBOOT »
   → artefact **DekiFootballStreet-EBOOT**, ou `./scripts/package.sh` en local
   (produit `dist/DekiFootballStreet-1.2.zip`).
2. Décompresser le zip **directement dans le dossier `PSP/GAME`** de PPSSPP. On doit obtenir
   exactement `PSP/GAME/DekiFootballStreet/EBOOT.PBP`.
   Sur Android, le dossier `PSP` se trouve en général à la racine du stockage interne
   (ou dans le dossier choisi dans PPSSPP : *Paramètres → Système → Dossier mémoire*).
3. PPSSPP → onglet *Jeux* → lancer *DEKI FOOTBALL STREET*.

**Erreur « Could not find executable ms0:/PSP/GAME/DekiFootballStreet/EBOOT.PBP »** : le dossier
est imbriqué (par exemple `PSP/GAME/DekiFootballStreet-1.0/PSP/GAME/DekiFootballStreet`).
Déplacer le dossier `DekiFootballStreet` (celui qui contient `EBOOT.PBP`) directement dans
`PSP/GAME`, puis supprimer le dossier vide. Vérifié avec PPSSPP 1.20.4 (Android).

Réglages PPSSPP conseillés : rendu Vulkan ou OpenGL par défaut, résolution ×2 ou plus, aucun
réglage particulier n'est nécessaire.

## PSP réelle

Console avec firmware personnalisé (homebrew non signé) : copier le dossier `PSP` à la racine de la
Memory Stick. Le jeu n'a été testé que dans PPSSPP ; un test sur console reste à faire.

## Compiler

Voir `docs/phase0-compilation.md` (PSPDEV, `scripts/build.sh`, intégration continue).

## Versions testées

| Plateforme | Version | Résultat | Date |
|---|---|---|---|
| PPSSPP Android | version du testeur (à préciser) | v0.02 : menus, accents, HUD, match, 60 fps | 4 déc. 2026 |
| PPSSPP Android | 1.20.4 | v1.0 : icône et image de fond affichées ; lancement impossible si le dossier est imbriqué (paquet corrigé) | 4 déc. 2026 |
| PSP réelle | — | non testé | — |

Merci d'indiquer dans le journal (`docs/journal-bugs.md`) la version de PPSSPP (menu *À propos*),
l'appareil et le fps observé.
