# Installation et versions testées (§14, §15)

## Jouer dans PPSSPP (Android, Windows, Linux, macOS)

1. Récupérer le paquet : onglet **Actions** du dépôt GitHub → dernière exécution « Build EBOOT »
   → artefact **DekiFootballStreet-EBOOT**, ou `./scripts/package.sh` en local
   (produit `dist/DekiFootballStreet-1.0.zip`).
2. Décompresser : on obtient `PSP/GAME/DekiFootballStreet/EBOOT.PBP`.
3. PPSSPP → *Jeux* → naviguer jusqu'au dossier `DekiFootballStreet` → lancer.
   Pour qu'il apparaisse dans la liste des jeux, placer le dossier dans `PSP/GAME` du dossier
   mémoire de PPSSPP.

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
| PPSSPP Android | — | v1.0 : à tester (voir `docs/plan-de-tests.md`) | — |
| PSP réelle | — | non testé | — |

Merci d'indiquer dans le journal (`docs/journal-bugs.md`) la version de PPSSPP (menu *À propos*),
l'appareil et le fps observé.
