# Architecture (§12)

Langage C99, PSPSDK (pspdev), rendu libgu, cible 480×272 à 60 fps (minimum visé 30 fps).
Principe : toute la logique (match, carrières, données, sauvegardes, son) est indépendante de la PSP
et testée sur PC ; seules quelques couches minces parlent au matériel.

```
                 main.c (boucle, temps, callbacks système)
                    │
      input.c ──► ui.c / ui_career*.c / ui_editor.c ──► render.c (libgu)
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
| `match.c` | règles, physique du ballon, contrôle, joueurs, IA, fautes, remplacements, notes ; pas fixe de 1/60 s | non |
| `match_keeper.c` | gardiens : placement, sorties, centres, plongeons, prises et parades | non |
| `match_setpiece.c` | remises en jeu, balles arrêtées (tireur figé, mur, touche à la main), séance de tirs au but | non |
| `match_internal.h` | constantes, petits utilitaires et fonctions partagés entre les trois modules du match (privé) | non |
| `career.c` | monde persistant (40 clubs, 5 divisions), saison (championnat, coupe, montées), joueurs (âge, potentiel, forme, fraîcheur, moral, blessures), simulation, fin de saison | non |
| `career_market.c` | mercato, offres et contre-propositions, offres reçues, contrats, recruteur, centre de formation, transferts de l'IA, finances, installations, staff, président | non |
| `career_story.c` | messages, événements à choix (tables de données), presse, récompenses, succès, carrière joueur (plafonds, traits, boutique, ateliers, objectifs, retraite, légende) | non |
| `career_internal.h` | outils partagés par les trois modules de carrière (privé) | non |
| `data.c` | attributs, postes, personnalités, styles, génération des 40 clubs fictifs | non |
| `savefmt.c` | formats versionnés avec CRC32 (options, clubs, carrières), validation des valeurs | non |
| `synth.c` | effets, ambiance de public, chants de tribune, boucles musicales (menus, match), mixage 16 voix | non |
| `coop.c` | partage de la manette entre deux joueurs : directions, action contextuelle (passe / tir chargé / tacle), sprint | non |
| `net.c` | match ad hoc en lockstep : paquets de commandes redondants, retard de 4 images, poignée de main (réglages, graine, clubs), somme de contrôle de l'état | non |
| `net_psp.c` | liaison ad hoc PSP : modules réseau, groupe ad hoc, datagrammes PDP vers l'autre console | oui |
| `net_loop.c` | liaison sur PC : boucle locale en mémoire avec pertes et retard (tests du lockstep) | non |
| `modes.c` | tournoi de quartier (poules, phase finale, simulation), roi du terrain (challengers), défis du jour (générés depuis la date) | non |
| `lang.h`, `lang_fr.c` | table des textes de l'interface (localisation) | non |
| `ui*.c` | écrans ; `ui_home.c` menu principal en tuiles ; `ui_career.c` (emplacements, tableau de bord, avant / après match, classements, messages, événements, fin de saison, palmarès, lancement des matchs), `ui_career_team.c` (effectif, tactique, transferts, offres, club, recrutement), `ui_career_player.c` (progression, boutique, ateliers), `ui_tv.c` (présentation télé : avant-match, mi-temps, fin de match, bandeau de but, cérémonie du trophée), `ui_modes.c` (modes de jeu 4.0 : menu, réglages, salle d'attente ad hoc, tournoi, roi du terrain, défis, pilotage des matchs à deux et en réseau) ; `ui_internal.h` et `ui_career_internal.h` partagent l'état | via render/save |

## Boucle de jeu

`main.c` mesure `dt` (borné à 50 ms), lit les commandes, appelle `ui_update(in, dt)` puis `ui_draw`.
Depuis la 2.2, `match_update` découpe chaque image en pas fixes de 1/60 s au plus (`match_step`) : la
physique est la même à 60, 30 ou 20 images/s. Les appuis ne comptent qu'au premier pas ; les
événements (sons) et le fait de jeu (commentaire) sont cumulés sur l'image.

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

## Balles arrêtées et tirs au but (2.1)

- **`Match.setpiece`** : après `end_restart` (et au coup d'envoi dans `reset_positions`), le ballon est
  immobile et attribué au tireur (`resolve_control` sort tout de suite, `update_ball` n'est pas
  appelé). `setpiece_hold` replace le tireur à 0,55 m derrière le ballon selon son orientation
  (touche : ballon à 2,05 m, tenu à deux mains) ; `setpiece_face_limit` borne l'orientation selon
  le type. Le premier `kick()` du tireur remet `setpiece` à 0 (pas de double touche : 0,7 s).
- **Tireur humain** (`setpiece_taker`) : le stick fait pivoter, puis `human_actions` reçoit des
  commandes filtrées (pas de geste ; pas de tir sur touche et coup d'envoi ; tir seul sur penalty).
  Au bout de 10 s, `setpiece_ai` joue à sa place. Tireur IA : délai de 0,6 à 1,2 s, puis frappe
  enroulée à portée sur coup franc, centre sur corner, passe sinon ; `throw_release` transforme le
  coup en lancer à la main.
- **Mur** (`setup_wall`) : 2 ou 3 défenseurs à 3,5 m sur la ligne ballon-but si le coup franc est à
  portée. `setpiece_distances` tient les adversaires à 3,4 m (4 m sur penalty) et chaque équipe dans
  son camp au coup d'envoi ; le gardien se place sans sortir.
- **Penalty** (`penalty_keeper`) : au moment de la frappe, le gardien IA choisit un côté (bon côté
  0,28 + 0,12 Défense, départ à temps 0,4 + 0,2 Équilibre, sinon figé) ; un humain qui défend
  choisit avec le stick.
- **Tirs au but** (`start_shootout`, `so_next`, `so_watch`, `so_result`) : une suite de
  `RESTART_PENALTY` en alternance ; les autres joueurs attendent dans le rond central ; seul le gardien
  peut toucher le ballon après le tir. Un but passe par `score_goal` sans changer le score ; un arrêt,
  un ballon qui repart, une sortie (`start_restart` intercepté) ou 3 s écoulées comptent comme un
  échec. 5 tirs chacun avec arrêt anticipé, puis mort subite (16 tirs maximum).

## Données sauvegardées

Structures à types de taille fixe, taille vérifiée à la compilation (`PlayerData` 36 octets,
`ClubData` 328, `Career` 23 256 en version 2, moins de 64 Ko). Carrières : 3 emplacements par mode
(`CAREERT0..2`, `CAREERP0..2`) ; une carrière v1 (`CAREERT`/`CAREERP`) est convertie dans le monde
persistant au chargement de l'emplacement 1, l'ancien fichier n'est supprimé qu'après une écriture réussie. En-tête commun : « DKFS », version, taille, CRC32. Les anciennes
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

En 5.0, s'ajoutent :
- l'ombre portée de chaque joueur, soit le même nombre de sommets, non éclairés (deux ombres la nuit) ;
- jusqu'à environ 1 000 supporters (12 à 18 sommets chacun, un appel de dessin par tribune).

Le pic de liste d'affichage mesuré est de 444 Ko sur 1 024 Ko.

## Tests

`scripts/test.sh` (aussi lancé par l'intégration continue) :
`sim_test` (matchs complets dans tous les formats, remises en jeu, fautes, remplacements, élimination, deux joueurs humains, matchs à thème, météo),
`career_test` (calendriers, montée, marché, avatar), `unit_test` (sauvegardes, corruption, versions,
synthétiseur), `net_test` (manette partagée, lockstep avec pertes, modes), `anim_test` (toutes les poses : valeurs finies, os sans déformation, pieds au-dessus
du sol, budget de sommets), `ui_smoke_test` (parcours de tous les écrans avec des bouchons de rendu, détection des
textes hors écran, sous AddressSanitizer et UBSan).

Captures sur PC : `scripts/ui-preview.sh` (écrans de l'interface, rendu logiciel simplifié) et
`scripts/scene-preview.sh`, qui compile le **vrai** `render.c` avec une émulation logicielle du
sous-ensemble de la libgu utilisé (`tools/gushim` : matrices, éclairage, textures 8888 et 4 bits,
mélange, profondeur, découpage) pour voir le terrain, le décor, les joueurs et le HUD sans PSP.

## Ralenti après un but

`ui.c` copie chaque image du `Match` (environ 2 Ko) dans un tampon circulaire de 4 s pendant le jeu.
Après le bandeau du but, le match est figé et les images sont rejouées à 45 % avec une caméra basse
(`render_set_replay_camera(REPLAY_CAM_SIDE)`), puis les 40 % de fin à 35 % depuis un autre angle
(`REPLAY_CAM_GOAL` ou `REPLAY_CAM_CLOSE`) ; Gauche/Droite choisit l'angle (bord du terrain, derrière
le but, plan large, gros plan) ; X, Rond ou START passent. Le tampon est vidé à chaque remise en jeu.

## Présentation télé (3.1)

`render_set_cine(const RenderCine *)` remplace la caméra du match par une caméra libre (œil, cible)
et peut imposer à chaque joueur une célébration (`pose[i]`, temps `pose_t`), cacher le ballon et les
repères de contrôle, dessiner un trophée (coupe ou bouclier en tubes et cônes, socle) et une pluie de
confettis ; `render_set_cine(NULL)` rend la main au match. `ui_tv.c` construit ses plans sur une
**copie** du `Match` (animations remises à zéro, joueurs déplacés : file depuis le tunnel, ligne face à
la tribune, arc autour du trophée), si bien que le vrai match n'est jamais modifié. Les séquences
(avant-match, mi-temps, fin) sont appelées depuis l'écran du match dans `ui.c` : `tv_update` retourne 1
tant qu'une séquence occupe l'écran (le match ne tourne pas), `tv_halftime_check` détecte le passage de
la moitié du chrono, `tv_fulltime_pending` retarde `finish_match` jusqu'à la fin du plan. L'avant-match
est décidé à la première image (après les réglages de `launch_match` : atelier, entrée à la mi-temps).
La cérémonie du trophée est l'écran `SCREEN_CAREER_TROPHY` (scène construite avec `match_init` pour le
club, seulement ses joueurs). Les transitions de menu sont un volet dessiné par `ui_draw` après `go()`.

## Multijoueur, modes et ambiance (4.0)

**Deux humains** : `Match.human2` est un second joueur contrôlé (équipe 0 en duo, équipe 1 en face à
face). `match_update2(m, in, in2, dt)` fait jouer `human2` avec `in2` en échangeant temporairement les
champs du premier humain (`swap_humans`) : tout le code de contrôle existant sert aux deux. Les deux
humains ne prennent jamais le même joueur.

**Une PSP, deux joueurs** : `input_poll` remplit aussi l'état brut (`pad`, `stick_x/z`) ; `coop_split`
en tire deux `InputState` (J1 : stick/croix + L ; J2 : Triangle/X/Carré/Rond + R) selon que l'équipe de
chacun a le ballon.

**Ad hoc** : les deux consoles exécutent la même simulation déterministe (même graine, mêmes réglages,
mêmes clubs envoyés dans la poignée de main) et n'échangent que les commandes (4 octets par image).
Chaque paquet répète les 8 dernières commandes ; la commande locale est appliquée 4 images plus tard,
ce qui laisse le temps de recevoir celle de l'autre console ; si elle manque, le match attend
(« En attente de l'autre PSP »). Toutes les 60 images, une somme de contrôle (graine, score, ballon,
positions) est échangée : une différence arrête le match (« Désynchronisation »). Le match avance par
pas fixes de 1/60 s (au plus 4 par image affichée) ; pas de ralenti, de pause ni de séquences télé, qui
dépendent du temps local. `net_psp.c` : `sceNetAdhocctlConnect` sur un groupe fixe, puis datagrammes
PDP vers la première console trouvée dans le groupe.

**IA tactique** : `team_tactics` donne chaque image une phase à chaque équipe (construction,
contre-attaque, défense, pressing, bloc bas) et une urgence (menée en fin de match) ; les cibles de
placement, les courses et les choix de passe/tir en dépendent. L'arbitre applique l'avantage (faute
légère hors de la surface, équipe fautée en attaque avec le ballon à portée) et le cumul de fautes.

**Météo** : `MatchSettings.weather` agit sur la physique (frottement, rebond, accélération) et sur le
rendu : palette du terrain recalculée (`build_weather_palette`), puis voile, rideau de pluie, volutes
de poussière ou vignettage du soir dessinés en 2D après la scène (`draw_weather`). Décor du stade,
densité du public et banderoles : `render_set_ambience`. Chants : `SFX_CHANT_CLAP` / `SFX_CHANT_SING`
jouent une séquence rythmée dans le fil audio ; `synth_set_music(2)` choisit la boucle de match.

**Sauvegarde** : options v6 (records des modes, défis du jour, décor, public, banderoles, musique,
météo et thèmes de l'exhibition).

## Audit du gameplay (4.1)

- `pass_lane()` (match.c) estime si un adversaire peut couper une passe, en comparant sa distance à la
  trajectoire au temps de vol du ballon. `choose_receiver()` s'en sert, et l'IA ne passe pas si la ligne
  est fermée. `pass_lead()` vise la position du receveur à l'arrivée du ballon.
- Interceptions : `Ball.inter_mask`, un essai par défenseur et par passe. Un ballon frappé qui s'éloigne
  d'un joueur ne peut plus être capté par lui.
- `ai_sprint()` : sprint de l'IA, coût en endurance ; `run_speed()` ne compte la difficulté qu'aux trois
  quarts sur la vitesse.
- Couverture du dernier défenseur, porteur qui évite, passe en retrait au gardien : `ai_field_target_raw()`
  et `ai_on_ball()`.
- `Match.press_mate[2]` / `press_next[2]` : pressing demandé par un humain, appliqué à l'image suivante.
  `Match.shot_taker` : tir cadré compté à l'arrivée.
- `skill()` est neutre en face-à-face (second humain dans l'équipe 1) ; `reset_humans()` après un but.
- Outil de mesure : `tools/gameplay_stats.c` (`scripts/gameplay-stats.sh`).

## Vraie 3D, stade et public (5.0)

Voir [`refonte-5.0.md`](refonte-5.0.md).

- **Caméra** (`update_camera`, render.c) :
  - travelling à 45 % et panoramique pour le reste ;
  - anticipation lissée (`cam_lead_x/z`) ;
  - zoom : `cam_fov` varie entre 32 et 56° pour compenser la distance ;
  - tremblement (`cam_shake`) ;
  - plan proche reculé à 2,5 m en match, pour la précision du z sur 16 bits ;
  - `render_project` utilise le même champ ;
  - `render_set_flyover` : caméra de grue du fond des menus.
- **Ombres portées** :
  - `shadow_matrix` écrase la géométrie sur le plan y = 0,04 le long de la lumière ;
  - `draw_body_ex(..., proj)` redessine le squelette sans couleur ni texture ;
  - `GU_GREATER` pendant la passe d'ombres : un pixel d'ombre déjà posé refuse les suivants, donc pas
    de double assombrissement ;
  - les poses sont calculées une fois par image (`frame_anim`), pour que l'ombre et le corps partagent
    la même ;
  - de nuit : les deux pylônes les plus proches (`floodlight_pos`).
- **Atmosphère** :
  - `fog_on` : `sceGuFog` vers la couleur de l'horizon ;
  - `draw_far_scenery` : collines, ville, nuages, dessinés sans écriture de profondeur
    (`sceGuDepthMask`) ;
  - `draw_sky` : trois teintes, horizon projeté ;
  - `setup_scene_lights` : soleil, contre-jour et lumière du sol (`GU_LIGHT2`) selon la palette et la
    météo.
- **Stade** :
  - `draw_tiered_stand(Stand)` : gradins par morceaux de 4 m, et supporters en plans tournés vers la
    caméra, en un seul `GU_TRIANGLES` par tribune ;
  - équipe soutenue tirée d'un hachage du siège (`fan_team`) ;
  - réactions : `crowd_excite`, ola périodique, but (`scorer`) ;
  - `draw_stand_roof`, `draw_end_stands`, `draw_floodlight` (halo additif `GU_FIX`) ;
  - usure du sol : `ground_wear` dans `build_ground`.
- **Émulateur** (`tools/gushim`) : fonctions de profondeur, masque de profondeur, brouillard par
  sommet, facteurs de mélange `GU_FIX`, et pic de liste d'affichage par image (`gushim_list_peak`).
- **Ballon** (`update_ball`) : traînée quadratique au-delà de 12 m/s, perte horizontale au rebond par
  surface, décélération de roulement de 0,3 m/s². `ai_substitutions` attend l'arrêt du jeu.

## Version compétitive (6.0)

Voir [`competitif-6.0.md`](competitif-6.0.md).

- **Commandes** : `input.c` traduit les boutons en actions (`InputState`) selon le préréglage. Le
  moteur ne lit que des actions : `cross`, `slide`, `keeper_rush`, `team_press`, `cancel` s'ajoutent en
  6.0. Le geste du préréglage A part au relâchement d'un appui bref sur L (`L_TAP_FRAMES`), sans autre
  bouton pendant l'appui. Ad hoc : 5 bits de plus dans `NetInput`, `NET_VERSION` 2.
- **Sortie du gardien** : `keeper_rush[team]` (match.h), entretenu tant que Triangle est maintenu ;
  `match_keeper.c` envoie le gardien sur le porteur, ou sur le ballon libre sauf tir adverse en cours.
- **Divisions** : règles pures dans `modes.c` (`div_record`, `div_outcome`, `div_opponent`), écran et
  enchaînement dans `ui_modes.c`. La saison en cours est rangée dans les options (format v7,
  55 octets).
- **Entraînement** : `match_set_training` (équipe 1 passive sauf son gardien, chrono arrêté).
  **Tirs au but** : `match_begin_shootout` juste après `match_init`. `tv_cancel_intro` saute
  l'avant-match.
- **Assistances** : `Match.assist_pass` et `assist_shot`, appliqués au joueur humain. Ils sont forcés à 0
  à deux et en ad hoc. `human_receiver` choisit le cône (large, serré) ou aucun receveur.
  `shoot_aimed` accepte une visée au-delà du poteau (|aim| entre 1 et 1,4).

## L'étape supérieure (7.0)

Fichiers touchés :
- `match.c` : contrôle orienté, appel, feinte, hors-jeu, acrobaties, journal des buts.
- `anim.c` : poses du retourné, du ciseau et de l'amorti ; fondus d'entrée et de sortie.
- `mesh.c`, `kit.c` : coiffures, motifs, couleurs du ballon.
- `modes.c` : classement, coupe, succès.
- `ui_modes.c` : écrans coupe et palmarès, vues des Divisions.
- `synth.c` : tambours, sifflets, chant de victoire.
- `ui.c` : chants selon le score, commentaire, après-match, menus animés.
- `render.c` : stade des champions, angles de ralenti.

Points clés :

- **Hors-jeu** :
  - la position est mémorisée au départ de la passe (`offside_player`) ;
  - elle est jugée quand le receveur prend le ballon (`resolve_control`), ce qui déclenche un coup
    franc par `start_restart`.
  - Le reste du moteur ne change pas, et le déterminisme du lockstep est préservé.
- **Acrobaties** :
  - elles sont décidées dans `aerial_duel` ;
  - le joueur porte `acro_kind` et `acro_timer`, que le rendu lit (`AnimInput.acro`).
  - `acro_goals` compte les buts marqués pendant l'animation (commentaire et succès).
- **Classement des Divisions** :
  - il est entièrement recalculé à partir de la graine de saison et des résultats du joueur
    (`div_results`). Rien de plus n'est sauvegardé ;
  - un calendrier par la méthode du cercle donne exactement 9 journées aller, puis le match décisif
    contre le leader ;
  - chaque match entre rivaux est tiré selon leur force, ce qui maintient autant de victoires que
    de défaites dans le classement.
- **Coupe** :
  - `Cup` garde les créneaux engagés à chaque tour et les scores ;
  - les autres matchs sont simulés par `career_simulate` avec la même convention qu'au tournoi ;
  - les constantes sont préfixées `CLUBCUP_` pour ne pas croiser la coupe de la carrière.
- **Succès** :
  - `ach_update` est une fonction pure, testée par `net_test`. Elle combine un `MatchFacts` (le
    match qui vient de finir) et un `Records` (le palmarès) ;
  - `records_match_end` (ui_modes.c) l'appelle après chaque match contre l'IA, en exhibition et
    dans les modes (pas à deux ni en ad hoc).
- **Ballon** : `mesh_ball_style` recolore le ballon déjà construit grâce à une classe par sommet
  (panneau, pentagone, coutures), puis le cache est vidé avant l'envoi au GPU.
- **Sauvegarde** :
  - options v8, avec `OPTIONS_MAX_BYTES` porté à 160 ;
  - les compteurs sont sur 16 bits bornés ;
  - le nombre de succès gardés est vérifié contre `ACH_COUNT` par les tests.
- **Chants** :
  - `crowd_chant_choice` (ui.c) choisit le chant d'après l'écart, le chrono et le but en or ;
  - `synth.c` joue 3 nouvelles séquences de 32 pas (doubles croches à 120 bpm), toujours sans
    fichier audio.

## Joueurs réalistes (12.0)

`tools/assets/build_players.py` (Blender en module Python) transforme le maillage MakeHuman (CC0,
`assets_src/makehuman/`) en `src/player_assets.c` : pièces skinnées (tête par visage, yeux, bras, mains,
jambes, maillot, short, chaussettes, chaussures, 16 coiffures) en version complète et allégée,
textures 5650 et matrices inverses de liaison des 13 os. `src/skin.c` les dessine avec le skinning
matériel du GE (`sceGuBoneMatrix`, 8 os par pièce) ; `render.c` remplit l'apparence (`SkinLook`)
à partir des couleurs du joueur et du maillot, et choisit la version allégée au-delà de 9 m de la caméra.

