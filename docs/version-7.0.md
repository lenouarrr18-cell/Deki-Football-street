# Version 7.0 : l'étape supérieure

Quatre chantiers : gameplay avancé, animations et 3D, compétition, présentation et son.
Captures : [`captures/7.0/`](captures/7.0/), produites par `scripts/ui-preview.sh` (interface) et
`scripts/scene-preview.sh <dossier> sept` (rendu 3D).

## 1. Gameplay avancé

| Nouveauté | Comment | Détails |
|---|---|---|
| **Contrôle orienté** | stick maintenu au moment de la réception ; avec R, le ballon est poussé loin devant | le joueur se tourne vers le stick dès le premier contact. Poussée de 5,5 à 8 m/s selon le contrôle du joueur. Pas deux contrôles orientés de suite (0,7 s) |
| **Appel en profondeur commandé** | L + Rond avec le ballon (préréglage A) | le coéquipier le plus avancé part dans l'espace, 9 m devant lui, pendant 2,6 s. Il reste ensuite servi par une passe en profondeur |
| **Feinte de frappe** | pendant la charge du tir, appuyer sur passe (X) | la frappe est annulée et le joueur feinte : le défenseur part dans le vent |
| **Hors-jeu (facultatif)** | *Exhibition → Hors-jeu* | règle de l'avant-dernier défenseur, dans le camp adverse, devant le ballon, au départ de la passe. Active seulement avec les sorties et en 4 contre 4 ou plus (sinon l'option affiche « Oui (sorties, 4v4 et +) »). Coup franc indirect pour l'adversaire, statistique par équipe |
| **Défense plus fine** | IA | le défenseur suit l'appel en profondeur de l'attaquant qu'il marque (toujours pour l'équipe du joueur, à partir de Difficile pour l'adversaire) |

## 2. Animations et 3D

- **Retourné acrobatique et ciseau** : ballon aérien entre 0,95 et 1,75 m, près du but adverse.
  - Joueur humain : tir (Carré) au bon moment.
  - IA : selon la technique du joueur.
  - Dos au but, le joueur tente un retourné ; sinon un ciseau.
  - La frappe est plus imprécise qu'un tir normal, mais spectaculaire.
- **Amorti de la poitrine** : animation propre.
- **Transitions plus douces** : chaque geste, frappe ou acrobatie entre et sort de la pose de
  course par un fondu au lieu de basculer d'une image à l'autre.
- **Coiffures** : 10 styles au lieu de 5. Nouveaux : courts et barbe, dreadlocks, coupe haute et
  moustache, chignon, rasés et barbe.
- **Maillots** : 3 motifs en plus (chevron, damier, épaules), liserés sur les côtés et bas du
  maillot dans la seconde couleur.

## 3. Compétition et modes

| Mode | Contenu |
|---|---|
| **Divisions : classement** | La division compte désormais 10 clubs : le tien et 9 rivaux IA. Les rivaux se rencontrent en calendrier aller (méthode du cercle), leurs résultats sont simulés selon leur force. Le match décisif de fin de saison oppose le leader du classement. Carré fait défiler trois vues : saison, classement (J, V, N, D, différence, points) et buteurs et passeurs du club. Le rang s'affiche dans la vue saison. Montée et maintien restent au seuil de points de la 6.0 |
| **Coupe des clubs** (nouveau) | 16 clubs de tous les niveaux. Tableau progressif : les plus faibles d'abord, les meilleurs dans l'autre moitié du tableau. Élimination directe en 4 tours : huitièmes, quarts, demies et finale en soirée. But en or puis tirs au but en cas d'égalité. L'IA monte d'un cran en demi-finale et d'un autre en finale. Trophée en 3D pour le vainqueur |
| **Palmarès et succès** (nouveau) | Statistiques de tous les matchs contre l'IA, en exhibition et dans les modes : matchs, V/N/D, buts, plus large victoire, coupes, tournois, roi du terrain, étoiles, divisions. **17 succès** : de « Premier succès » à « Champion », en passant par « Remontada », « Acrobate » et « Sang-froid ». Chaque succès débloqué s'annonce par un bandeau |

Récompenses débloquées par les succès :

| Récompense | Succès | Où la choisir |
|---|---|---|
| Ballon rétro | Coup du chapeau | *Options → Ballon* |
| Ballon fluo | Vainqueur de coupe | *Options → Ballon* |
| Ballon en or | Champion (élite) | *Options → Ballon* |
| Maillot à chevron | Ça monte ! (montée) | *Éditeur → Motif du maillot* |
| Maillot damier | Roi du quartier (tournoi) | *Éditeur → Motif du maillot* |
| Maillot à épaules | Indéboulonnable (5 victoires au roi du terrain) | *Éditeur → Motif du maillot* |
| Stade des champions | L'élite (division 1) | *Options → Décor du stade* |

Le stade des champions a un anneau supérieur continu, un bandeau doré, des lumières de toit et des
banderoles dorées.

Sauvegarde : format d'options **v8** (107 octets de contenu, au lieu de 55). Il contient :
- le hors-jeu ;
- les statistiques ;
- les succès ;
- le ballon choisi ;
- les coupes gagnées ;
- les buteurs et passeurs des Divisions.

Un fichier 6.0 (v7) se relit sans perte ; les ajouts prennent leur valeur par défaut.

## 4. Présentation et son

- **Chants selon le score.** Le public est celui de l'équipe à domicile.
  - Tambours de tension et « al-lez ! » en fin de match serrée (écart d'au plus un but, dans le
    dernier cinquième du temps ou au but en or).
  - Sifflets quand l'équipe est menée de deux buts.
  - Chant de victoire sur la grosse caisse quand elle mène de deux buts.
  - La rumeur du public baisse quand l'équipe est largement menée et monte en fin de match serrée.
  - Tous ces sons sont synthétisés, comme le reste.
- **Commentaire contextuel.**
  - Enjeu du match annoncé au premier temps calme : journée, match décisif, finale de coupe.
  - But acrobatique, but de loin compté double.
  - Infériorité numérique.
  - Hors-jeu répétés : « tombe encore dans le piège du hors-jeu ».
- **Après-match détaillé** (Carré sur l'écran de résultat).
  - 12 statistiques comparées en barres : possession, tirs, tirs cadrés, passes, passes réussies,
    précision, tacles, interceptions, arrêts, fautes, hors-jeu, cartons.
  - Déroulé des buts avec le temps de jeu, le buteur, « c.s.c. » et le but en or.
- **Ralentis.** 3 nouveaux angles :
  - caméra aérienne suspendue ;
  - vue du gardien, sur la ligne de but, décalée d'un poteau ;
  - caméra tournante autour du ballon.

  Le second passage automatique varie d'un but à l'autre entre 5 angles. Gauche/Droite parcourt
  les 7.
- **Menus animés.**
  - Le bandeau de titre glisse depuis la gauche et le sous-titre apparaît ensuite.
  - La barre de sélection respire et un reflet la traverse.
  - Les lignes du menu des modes entrent en cascade.

## 5. Vérifications

- `./scripts/test.sh` : les six suites passent sous ASan/UBSan. Les nouveautés sont couvertes :
  - contrôle orienté, appel, feinte, hors-jeu actif et inactif (`sim_test`) ;
  - poses du retourné, du ciseau et de l'amorti, pieds au-dessus du sol (`anim_test`) ;
  - classement (calendrier, cohérence des points, leader au match décisif, leader moyen proche du
    seuil de montée), coupe (200 parcours), succès et récompenses (`net_test`) ;
  - format v8, relecture d'un fichier v7, correction d'un bilan incohérent, nouveaux chants
    audibles et non saturés (`unit_test`) ;
  - parcours de l'interface : coupe jusqu'au bout, palmarès, vues des Divisions, journal des buts,
    choix des chants selon le score (`ui_smoke_test`).
- `./scripts/lint.sh` et `WERROR=1 ./scripts/build.sh` passent sans avertissement.
- `./scripts/gameplay-stats.sh 20` : équilibre inchangé (passes réussies autour de 80 %, la Légende
  gagne contre l'humain simulé).
