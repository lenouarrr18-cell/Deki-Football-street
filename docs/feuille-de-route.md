# Feuille de route — vers un jeu excellent

Scan complet du projet en version 2.2. On a relu le code (environ 14 000 lignes de C), les
outils, la CI et la documentation, et on les a comparés au cahier des charges
(`docs/DEKI_FOOTBALL_STREET_Cahier_des_charges.docx`).

Légende :
- **P1** : ce qui manque le plus pour un jeu « pro » ;
- **P2** : forte valeur ajoutée ;
- **P3** : finitions.
- Effort : **S** = moins d'un jour, **M** = quelques jours, **L** = une à deux semaines.

---

## 1. Ce qui a été fait en 2.2

| Domaine | Amélioration |
|---|---|
| Moteur | **Pas fixe de simulation** : la physique avance par pas de 1/60 s au plus, quel que soit le framerate. À 20 i/s le match reste identique (passes, tirs, collisions). Avant, un gros `dt` faisait traverser le ballon et sauter des contacts. Un test à 20 i/s a été ajouté. |
| Ballon | **Nouveau modèle** : un vrai ballon à 32 panneaux (12 pentagones noirs, 20 hexagones blancs, coutures grises), plus fin (20 × 14 segments). |
| Ballon | **Rotation physique** : le ballon roule dans sa direction de déplacement, à la bonne vitesse (v / R), et tourne sur lui-même avec l'effet. Avant, il tournait toujours autour du même axe. |
| Joueurs | **Anatomie** : mollets, genoux et mâchoire ajoutés. Les silhouettes sont moins « tubes » et les visages ont du menton. Le modèle passe de 53 à 56 pièces et compte environ 3 700 sommets. |
| Structure | **`match.c` découpé** : 3 400 lignes réparties en `match.c` (cœur du match), `match_setpiece.c` (remises en jeu, balles arrêtées, tirs au but), `match_keeper.c` (gardiens) et `match_internal.h` (constantes et helpers partagés). Le comportement est vérifié identique, au chiffre près, par les tests de simulation. |
| Outils | **CI modernisée** : actions sur Node 24, cache hebdomadaire du SDK PSP (le build passe d'environ 15 min à environ 2 min une fois le cache chaud), build en `-Werror`, et **release GitHub automatique** à chaque tag `v*`. |
| Outils | **`-Werror`** sur les tests hôtes (ASan + UBSan) et option `WERROR=1` pour le build PSP. |
| Outils | **Analyse statique** : `scripts/lint.sh` lance clang-tidy (bugprone et clang-analyzer). Deux défauts potentiels ont été corrigés : un classement de carrière lu hors bornes si la sauvegarde est corrompue, et le tableau du menu pause. |
| Outils | **`.editorconfig`** : style commun (4 espaces, LF, 120 colonnes), quel que soit l'éditeur. |

---

## 2. Ce qu'on a oublié (écarts avec le cahier des charges)

| § CdC | Exigence | État actuel | Priorité |
|---|---|---|---|
| 6.4 | **Remappage des actions**, en plus des préréglages | Seuls deux préréglages (A et B) existent. | P1 · M |
| 10.3 | **Architecture de localisation** prête pour l'anglais, le portugais et l'espagnol | `lang.h` existe, mais environ 70 textes seulement passent par `TR()`. Le reste (options, aide, tutoriel, HUD, carrière) est écrit en dur en français. | P1 · M |
| 9.1 | **Musique** afrobeat, coupé-décalé, amapiano, rap | Musique synthétisée procédurale, sans vrais morceaux. | P2 · L |
| 9.2 | Sons de **quartier**, encouragements, **chaussures** | Le public, les sifflets et le ballon existent. Pas d'ambiance de quartier ni de bruits de pas. | P2 · M |
| 12.5 | **Profil de qualité réduite** si nécessaire | Aucun réglage de qualité (ombres, public, maillage). | P2 · S |
| 14.5 | Performances **mesurées sur plusieurs configurations PPSSPP** | Aucune mesure consignée (`docs/plan-de-tests.md` ne contient pas de tableau de FPS). | P1 · S (à faire par le testeur) |
| 16 | **Versions PPSSPP testées** (livrable) | À remplir après les tests. | P1 · S |
| 7.5 | IA qui tient compte de la **surface** | La surface change le frottement du ballon, mais pas les décisions de l'IA (par exemple, moins de passes à ras de terre sur terre battue). | P3 · S |
| 3.3 | Carrière joueur : **demande de passe** | Présente (L), mais rien ne la montre à l'écran. Il manque un retour visuel, par exemple une bulle au-dessus de l'avatar. | P3 · S |
| 6.2 | **Célébration** déclenchée par le joueur | Célébrations automatiques seulement. Pas de choix au bouton. | P3 · S |
| 4.2 | Règles **configurables** : conditions de victoire | La durée, le but en or et les tirs au but existent. Pas de match en « premier à N buts ». | P3 · S |

Tout le reste du cahier des charges est en place :
- les 3 modes (exhibition, carrière équipe, carrière joueur) ;
- les formats de 2v2 à 6v6, et le 5v5 avec remplaçants en carrière ;
- les 2 types de buts, les 4 surfaces, les personnalités et les styles collectifs ;
- les éditeurs de joueur et de club, avec logo ;
- les compétitions, du quartier jusqu'à l'Afrique ;
- la sauvegarde versionnée et validée (écriture atomique) ;
- les volumes séparés, la caméra réglable et le tutoriel ;
- les crédits et licences.

---

## 3. Améliorations par domaine

### 3.1 Gameplay

| Priorité | Amélioration | Effort |
|---|---|---|
| P1 | **Mode entraînement** libre : tirs, coups francs, dribbles contre des plots, sans chrono. C'est indispensable pour apprendre les gestes techniques. | M |
| P1 | **Remappage complet des boutons** (voir § 2). | M |
| P2 | **Contrôle manuel du gardien** (bouton de bascule), avec des sorties et des plongeons au stick. | M |
| P2 | **Mur qui saute** sur les coups francs, et pas de côté du mur au moment de la frappe. | S |
| P2 | **Règle de l'avantage** : laisser jouer quand l'équipe qui subit la faute garde le ballon. | S |
| P2 | **Tirs au but sur un seul but**, comme en vrai. Pour l'instant, chaque équipe tire vers le but qu'elle attaque. | S |
| P3 | **Tactiques en match** : pressing haut, bloc bas, contre-attaque, réglables depuis la pause. | M |
| P3 | Option **mi-temps**, avec changement de côté, pour les matchs longs. | S |
| P3 | Match en **« premier à N buts »**, format typique du football de rue. | S |

### 3.2 Intelligence artificielle

| Priorité | Amélioration | Effort |
|---|---|---|
| P2 | Adaptation à la **surface** et au **score** : l'équipe qui mène gère, celle qui est menée prend des risques en fin de match. | S |
| P2 | **Marquage individuel** sur le meilleur joueur adverse, pour le style « défense agressive ». | M |
| P3 | Gestes techniques de l'IA choisis **selon la position du défenseur**, et pas seulement selon la personnalité. | M |

### 3.3 Graphismes et modélisation

| Priorité | Amélioration | Effort |
|---|---|---|
| P1 | **LOD des joueurs** : un modèle simplifié (environ 1 200 sommets) au-delà de 15 m. C'est le gain de performance n°1 en 6v6 sur une vraie PSP. | M |
| P1 | **Profil qualité** (normal ou rapide) : LOD forcé, public allégé, ombres simples. | S |
| P2 | **Visages texturés** : une petite texture 32×32 en CLUT 4 bits pour les yeux et la bouche, au lieu de la géométrie. Cela donne plus d'expression pour moins de sommets. | M |
| P2 | **Plus de coiffures et de morphologies** : tresses, locks, crâne rasé, grand et fin, trapu. Les paramètres existent déjà dans `kit.c`. | M |
| P2 | **Arbitre visible** sur le terrain, avec son sifflet et ses gestes, et **public 3D** en billboards animés. | M |
| P2 | **Maillots texturés** : numéro et nom dans le dos rendus en texture plutôt qu'en géométrie. | M |
| P3 | **Météo et heure** : coucher de soleil, nuit sous projecteurs, pluie sur terre battue (traces au sol). | M |
| P3 | **Angles de caméra** supplémentaires : TV latérale, derrière le joueur, vue aérienne. | S |
| P3 | Filet de but qui **réagit** à l'impact du ballon. Une ondulation existe déjà ; on peut ajouter une déformation locale. | S |

### 3.4 Interface et langues

| Priorité | Amélioration | Effort |
|---|---|---|
| P1 | **Passer tous les textes par `TR()`**, puis ajouter `lang_en.c`. C'est l'architecture demandée par le cahier des charges. | M |
| P2 | **Police accentuée** : la police affiche aujourd'hui les accents sans accent (é devient e). Il faut ajouter les glyphes é, è, à, ç, ô à `font_data.c`. | S |
| P2 | **Écran de statistiques de carrière** : meilleurs buteurs, passeurs décisifs, cartons. | M |
| P3 | Galerie des **ralentis** sauvegardés et des trophées. | M |

### 3.5 Audio

| Priorité | Amélioration | Effort |
|---|---|---|
| P2 | **Vrais échantillons** (ADPCM ou VAG) pour le ballon, les pas, le sifflet et le public. Le synthétiseur reste pour la musique. Outils : Audacity et sox pour couper et normaliser, puis un script de conversion vers des tableaux C. | M |
| P2 | **Musique originale** dans les styles demandés. On peut composer avec LMMS (gratuit), puis lire des pistes compressées (Atrac3 via `sceAudiocodec`, ou MP3 via libmad). | L |
| P3 | **Commentaires** courts enregistrés (« GOAAAL ! », « Quelle frappe ! »), d'abord en français. | M |

### 3.6 Carrière

| Priorité | Amélioration | Effort |
|---|---|---|
| P2 | **Blessures** légères et **suspensions** par cumul de cartons. Les cartons existent déjà en match. | M |
| P2 | **Classement des buteurs** par compétition, et trophée individuel. | S |
| P3 | Amélioration des **installations** (terrain d'entraînement : bonus de progression), à garder simple comme le demande le cahier des charges. | M |

### 3.7 Technique et structure

| Priorité | Amélioration | Effort |
|---|---|---|
| P1 | **SDK PSP épinglé** : la CI installe la version « latest » de pspdev. Il faut fixer une version datée pour que les builds soient reproductibles. | S |
| P2 | **Découper `ui.c`** (environ 1 600 lignes) en `ui_match.c` (HUD, pause, résultat), `ui_options.c` et `ui.c` (navigation), et **`render.c`** (environ 1 300 lignes) en `render_pitch.c` et `render_players.c`. | M |
| P2 | **Compteurs de performance** à l'écran (avec l'option FPS) : temps de simulation, de rendu et nombre de sommets. Ils servent au critère 14.5. | S |
| P2 | **Tests d'images** : comparer les captures `scene-preview` à des images de référence, avec une tolérance, pour détecter les régressions visuelles en CI. | M |
| P3 | **Pool mémoire** et mesure du pic de RAM, pour garder une marge sur la PSP-1000 (32 Mo). | S |

### 3.8 Logiciels et outils recommandés

| Outil | Usage | Statut |
|---|---|---|
| **PSPSDK / pspdev** (gcc 14) | Compilation PSP | En place (CI) |
| **PPSSPP** + **GE debugger** | Tester et inspecter les commandes graphiques image par image | À utiliser pour le profilage |
| **psplink** + **PSPLinkUSB** | Debug sur vraie PSP (gdb, printf) | Recommandé |
| **GitHub Actions** | Build, tests, release | En place, modernisé en 2.2 |
| **ASan / UBSan** | Tests hôtes | En place |
| **clang-tidy** | Analyse statique (`scripts/lint.sh`) | **Ajouté en 2.2** |
| **clang-format** | Mise en forme automatique | Recommandé, après accord sur un style (`.editorconfig` ajouté en 2.2) |
| **Blender** + script `tools/obj2c.py` | Modéliser des pièces (coiffures, stade) et les exporter en tableaux C, en gardant le reste procédural | Recommandé (P2) |
| **Audacity / sox / LMMS** | Sons et musique originaux | Recommandé (P2) |
| **Aseprite / GIMP** | Textures 4 bits (visages, maillots, logos) | Recommandé (P2) |
| **gushim** (maison) | Rendu des scènes sur PC sans PSP | En place |

---

## 4. Ordre conseillé

1. **Tests réels sur PPSSPP et sur PSP**, avec mesure des FPS : vous, avec le tableau de `docs/plan-de-tests.md`.
2. Version 2.3, sur la jouabilité : mode entraînement, remappage, mur qui saute, tirs au but sur un seul but, épinglage du SDK.
3. Version 2.4, sur la performance et la présentation : LOD, profil qualité, police accentuée, textes en `TR()` puis anglais.
4. Version 2.5, sur l'audio : échantillons, musique originale.
5. Version 3.0, sur le contenu : coiffures, arbitre et public 3D, météo, blessures et buteurs en carrière.
