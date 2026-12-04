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
| `render.c` | terrain, décor, joueurs articulés éclairés, ballon, caméra réglable, texte (police GPU), logos, aperçu 3D | oui |
| `anim.c` | squelette de 13 os, poses (course, frappe, tacle, geste, protection, gardien, plongeon, célébrations), mélange et cinématique directe | non |
| `kit.c` | textures de maillot : 6 motifs, numéros dans le dos et sur la poitrine, écusson, grain du tissu | non |
| `scenery.c` | textures du décor : sol de chaque surface (bruit périodique), panneaux publicitaires imaginaires, public, façades | non |
| `font.c`, `font_data.c` | police Inter en planches 4 bits (petite et grande taille), largeurs et avances des glyphes | non |
| `mesh.c` | maillages arrondis générés au démarrage (ellipsoïdes, capsules effilées, normales analytiques), ballon à pentagones | non |
| `audio.c` | canal audio PSP qui appelle le synthétiseur | oui |
| `save.c` | écriture sûre sur Memory Stick (TMP → vérification → BAK → BIN) | oui |
| `match.c` | règles, physique du ballon, IA, gardiens, fautes, remises en jeu, remplacements, notes | non |
| `career.c` | compétitions, calendrier, classement, simulation des autres matchs, finances, marché, avatar | non |
| `data.c` | attributs, postes, personnalités, styles, génération des 40 clubs fictifs | non |
| `savefmt.c` | formats versionnés avec CRC32 (options, clubs, carrières), validation des valeurs | non |
| `synth.c` | effets, ambiance de public, boucle musicale, mixage 16 voix | non |
| `lang.h`, `lang_fr.c` | table des textes de l'interface (localisation) | non |
| `ui*.c` | écrans ; `ui_home.c` menu principal en tuiles ; `ui_internal.h` partage l'état entre eux | via render/save |

## Boucle de jeu

`main.c` mesure `dt` (borné à 50 ms), lit les commandes, appelle `ui_update(in, dt)` puis `ui_draw`.
Le match avance à pas variable ; l'IA et la physique sont écrites pour rester stables jusqu'à 50 ms.

## Match

`Match` contient la configuration, les deux `MatchTeam` (nom, couleurs, style, banc, statistiques
par joueur de l'effectif), les joueurs (`Player` avec une copie de leur `PlayerData`) et le ballon.
États : `PLAYING`, `GOAL` (célébration), `RESTART` (remise en jeu), `ENDED`. Les événements sonores
sont signalés par des bits (`EV_*`) que l'interface transforme en sons.

## Moteur de match 2.0

- **Gardien** (`keeper_update`, `keeper_dive`, `keeper_touch`, `keeper_deflect`) : placement sur l'axe
  but-ballon, avance limitée à 1,2 m ; temps de réaction (Défense) avant de partir ; plongeon vers le
  point d'arrivée prévu (effet compris), vitesse bornée par l'Accélération ; prise selon Défense et
  Contrôle et la vitesse du ballon ; sinon parade vers l'extérieur, claquette au-dessus de la barre
  ou ballon relâché devant, toujours en éloignant le ballon du but. Sorties dans les pieds, centres
  (prise ou poing), relance à la main ou au pied ; les adversaires s'écartent pendant qu'il a le ballon.
- **Joueurs** : vitesse de rotation `(7 + 5 Accél.) × (1 − 0,45 min(1, v/8))`, réduite balle au pied ;
  la course suit le corps ; `turn_rate` sert à incliner le corps. Collisions pondérées par l'Équilibre,
  duels d'épaule (`shoulder_duel`), état `stumble_timer`.
- **Ballon** : effet (`curl`, rotation de la vitesse en rad/s), poteaux et barre (cylindres de 6 cm),
  `shot_live` pour reconnaître poteau, à côté, au-dessus et arrêt.
- **Contrôle** (`resolve_control`) : interceptions sur passe adverse, tacle debout ou glissé dans un
  cône devant le tacleur, déviation des ballons trop rapides, volées, duels aériens (`aerial_duel` :
  poitrine ou tête).
- **Fautes** : gravité 0 à 2, carton jaune, rouge = exclusion temporaire (`sinbin_timer`) ; un exclu
  est ignoré partout via `active()`.
- **Faits de jeu** : `Match.highlight` (un par image) alimente le commentaire, `EV_CHANCE`, `EV_POST`
  et `EV_CARD` le public et les sons ; `possession[2]` est cumulée en secondes.

## Données sauvegardées

Structures à types de taille fixe, taille vérifiée à la compilation (`PlayerData` 36 octets,
`ClubData` 328, `Career` 2984). En-tête commun : « DKFS », version, taille, CRC32. Les anciennes
versions des options (v1) restent lisibles. Toute valeur incohérente est corrigée ou le fichier est
refusé : une sauvegarde abîmée ne peut pas faire planter le jeu.

## Localisation

Les textes de l'interface passent par `TR(id)` (`lang.h`). Ajouter une langue : copier `lang_fr.c`,
traduire, et l'enregistrer dans `lang_set`. Les noms générés (joueurs, clubs) sont neutres.

## Joueurs en 3D

Chaque joueur est un squelette de 13 os (bassin, buste, tête, bras, avant-bras, cuisses, tibias,
pieds). `anim.c` calcule les angles des articulations à partir de l'état du joueur (vitesse et phase
de la foulée, frappe, tacle, geste, protection, gardien, plongeon, célébration), puis les matrices
de chaque os. `mesh.c` génère au démarrage environ 30 pièces arrondies (maillot, short, peau,
chaussettes, chaussures, cheveux selon la coiffure, bandeau, brassard, gants du gardien) dans le
repère de leur os. `render.c` charge la matrice de l'os, choisit la couleur de la pièce et laisse le
GPU éclairer (soleil directionnel et lumière ambiante, ombrage de Gouraud). Aucun fichier de modèle :
tout est du code, vérifiable sur PC avec `tools/preview.c`, qui rend une planche de poses en image
(vue 2 : séquence de plongeon). `tools/ui_preview.c` dessine les vrais écrans de l'interface en image.

## Changement de joueur et plongeons

`match_switch_candidate` choisit le coéquipier qui atteindra le plus vite la position anticipée du
ballon (avantage à ceux qui courent déjà vers lui et, en défense, à ceux placés entre le ballon et
le but). `auto_switch` applique le mode choisi (manuel, semi-assisté, assisté, avec un délai
anti-va-et-vient). Le plongeon du gardien est décidé quand un tir adverse rapide passera hors de sa
portée : le moteur calcule le point et la hauteur de passage, puis `keeper_dive` déroule les phases
(appel, envol à vitesse fixe, réception, relevé) partagées avec l'animation (`DIVE_*` dans `anim.h`).

## Performances

Sol découpé en tuiles de 2 m (évite les défauts de découpage du GE) avec une texture 64×64 répétée tous
les 4 m et des couleurs de sommets (bandes de tonte, assombrissement près des murets) ; lignes en bandes
de 10 cm par segments de 1 m ; tribune et panneaux en morceaux de 4 m. Textures générées au démarrage :
sol 64×64, publicités 128×256, public 64×64, façades 32×32, un maillot 64×64 par joueur (régénéré
seulement quand il change). Police Inter en planches 4 bits avec palette.
Un joueur = environ 2 300 sommets en bandes de triangles et 13 matrices ; en 6v6, une frame compte
de l'ordre de 30 000 sommets éclairés, à surveiller dans PPSSPP (fps affiché). Le décor reste en boîtes
ombrées par face, sans éclairage.

## Tests

`scripts/test.sh` (aussi lancé par l'intégration continue) :
`sim_test` (matchs complets dans tous les formats, remises en jeu, fautes, remplacements, élimination),
`career_test` (calendriers, montée, marché, avatar), `unit_test` (sauvegardes, corruption, versions,
synthétiseur), `anim_test` (toutes les poses : valeurs finies, os sans déformation, pieds au-dessus
du sol, budget de sommets), `ui_smoke_test` (parcours de tous les écrans avec des bouchons de rendu, détection des
textes hors écran, sous AddressSanitizer et UBSan).

Captures sur PC : `scripts/ui-preview.sh` (écrans de l'interface, rendu logiciel simplifié) et
`scripts/scene-preview.sh`, qui compile le **vrai** `render.c` avec une émulation logicielle du
sous-ensemble de la libgu utilisé (`tools/gushim` : matrices, éclairage, textures 8888 et 4 bits,
mélange, profondeur, découpage) pour voir le terrain, le décor, les joueurs et le HUD sans PSP.

## Ralenti après un but

`ui.c` copie chaque image du `Match` (environ 2 Ko) dans un tampon circulaire de 4 s pendant le jeu.
Après le bandeau du but, le match est figé et les images sont rejouées à 45 % avec une caméra basse
(`render_set_replay_camera`) ; X, Rond ou START passent. Le tampon est vidé à chaque remise en jeu.
