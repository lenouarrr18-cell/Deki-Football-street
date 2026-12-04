# Architecture (§12)

Langage C99, PSPSDK (pspdev), rendu libgu, cible 480×272 à 60 fps (minimum visé 30 fps).
Principe : toute la logique (match, carrières, données, sauvegardes, son) est indépendante de la PSP
et testée sur PC ; seules quelques couches minces parlent au matériel.

```
                 main.c (boucle, temps, callbacks système)
                    │
      input.c ──► ui.c / ui_career.c / ui_editor.c ──► render.c (libgu)
     (pspctrl)      │        │          │               audio.c ──► synth.c
                    ▼        ▼          ▼               save.c  ──► savefmt.c
                 match.c  career.c   data.c             lang_fr.c
```

| Module | Rôle | Dépend de la PSP |
|---|---|---|
| `main.c` | point d'entrée, callbacks de sortie, boucle, mesure du temps et des fps | oui |
| `input.c` | lecture des boutons, zone morte du stick, préréglages A/B, fronts montants | oui |
| `render.c` | terrain, décor, joueurs low-poly, caméra réglable, texte (police GPU), logos, aperçu 3D | oui |
| `audio.c` | canal audio PSP qui appelle le synthétiseur | oui |
| `save.c` | écriture sûre sur Memory Stick (TMP → vérification → BAK → BIN) | oui |
| `match.c` | règles, physique du ballon, IA, gardiens, fautes, remises en jeu, remplacements, notes | non |
| `career.c` | compétitions, calendrier, classement, simulation des autres matchs, finances, marché, avatar | non |
| `data.c` | attributs, postes, personnalités, styles, génération des 40 clubs fictifs | non |
| `savefmt.c` | formats versionnés avec CRC32 (options, clubs, carrières), validation des valeurs | non |
| `synth.c` | effets, ambiance de public, boucle musicale, mixage 16 voix | non |
| `lang.h`, `lang_fr.c` | table des textes de l'interface (localisation) | non |
| `ui*.c` | écrans ; `ui_internal.h` partage l'état entre eux | via render/save |

## Boucle de jeu

`main.c` mesure `dt` (borné à 50 ms), lit les commandes, appelle `ui_update(in, dt)` puis `ui_draw`.
Le match avance à pas variable ; l'IA et la physique sont écrites pour rester stables jusqu'à 50 ms.

## Match

`Match` contient la configuration, les deux `MatchTeam` (nom, couleurs, style, banc, statistiques
par joueur de l'effectif), les joueurs (`Player` avec une copie de leur `PlayerData`) et le ballon.
États : `PLAYING`, `GOAL` (célébration), `RESTART` (remise en jeu), `ENDED`. Les événements sonores
sont signalés par des bits (`EV_*`) que l'interface transforme en sons.

## Données sauvegardées

Structures à types de taille fixe, taille vérifiée à la compilation (`PlayerData` 36 octets,
`ClubData` 328, `Career` 2984). En-tête commun : « DKFS », version, taille, CRC32. Les anciennes
versions des options (v1) restent lisibles. Toute valeur incohérente est corrigée ou le fichier est
refusé : une sauvegarde abîmée ne peut pas faire planter le jeu.

## Localisation

Les textes de l'interface passent par `TR(id)` (`lang.h`). Ajouter une langue : copier `lang_fr.c`,
traduire, et l'enregistrer dans `lang_set`. Les noms générés (joueurs, clubs) sont neutres.

## Performances

Géométrie sans texture (cubes ombrés par face), sol découpé en tuiles de 2 m (évite les défauts de
découpage du GE), lignes en segments de 1 m, police 8×8 dans une texture 128×128.
Un joueur = 8 boîtes environ (la face du dessous n'est jamais dessinée, ni la face arrière du décor fixe) ;
en 6v6 avec le décor urbain, une frame compte de l'ordre de 800 appels de dessin, à surveiller dans PPSSPP (fps affiché).

## Tests

`scripts/test.sh` (aussi lancé par l'intégration continue) :
`sim_test` (matchs complets dans tous les formats, remises en jeu, fautes, remplacements, élimination),
`career_test` (calendriers, montée, marché, avatar), `unit_test` (sauvegardes, corruption, versions,
synthétiseur), `ui_smoke_test` (parcours de tous les écrans avec des bouchons de rendu, détection des
textes hors écran, sous AddressSanitizer et UBSan).
