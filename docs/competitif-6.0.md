# Version 6.0 : la version compétitive

Objectif : des commandes au standard des jeux de football de référence, des modes complets, et un
vrai défi pour les joueurs confirmés. Captures : [`captures/6.0/`](captures/6.0/)
(`scripts/ui-preview.sh`).

## 1. Commandes façon PES (préréglage A, par défaut)

Chaque bouton a un rôle avec le ballon et un autre sans. Liste complète, avec le préréglage B
(disposition classique des versions 5.x) : [`commandes.md`](commandes.md).

| Bouton | Avec le ballon | Sans le ballon |
|---|---|---|
| X | passe (L + : une-deux) | pression : le joueur va au contact, côté but, puis temporise |
| Carré | tir chargé (R + : enroulé, L + : piqué) | interception, tacle debout ; maintenu : second défenseur |
| Rond | centre (passe lobée hors des couloirs) | tacle glissé |
| Triangle | passe en profondeur (L + : lobée) | sortie du gardien, tant que le bouton est maintenu |
| L | appui bref : geste technique (R + : sombrero) | curseur : changer de joueur ; carrière joueur : appel |
| R | sprint ; immobile : protéger le ballon | sprint |
| L + R | super annulation : arrêt sous la semelle, frappe annulée | annule le changement automatique de joueur |

Points techniques :

- Le moteur lit des actions, pas des boutons. Le préréglage B reste donc entièrement jouable, comme
  le match à deux (manette partagée) et l'ad hoc.
- L sert à la fois de modificateur (une-deux, piqué, lobée), de curseur et de bouton de geste. Le geste
  ne part qu'au relâchement d'un appui de moins d'un quart de seconde, sans aucun autre bouton
  pendant l'appui.
- La sortie du gardien envoie le gardien sur le porteur (il plonge dans les pieds dans sa surface) ou
  sur un ballon libre, sauf si un tir adverse est en route.
- Ad hoc : 5 bits de commandes en plus, version du protocole 2. Une 5.0 et une 6.0 refusent de jouer
  ensemble.

## 2. Modes complétés

| Mode | Contenu |
|---|---|
| **Divisions** (nouveau) | Échelle de 10 divisions, de la 10 à l'élite, avec des saisons de 10 matchs. Une victoire vaut 3 points, un nul 1. On monte dès que le seuil est atteint (18 points en division 10, puis plus exigeant ; titre de l'élite à 23). Sous le seuil de maintien en fin de saison, on descend. Les adversaires viennent de clubs de plus en plus forts, et l'IA passe de Facile (divisions 10-9) à Légende (2-1). Les deux derniers matchs de la saison sont un cran plus durs, et le dernier est un match décisif, en soirée, contre le leader. Abandonner compte comme une défaite 0-3. Le club et le format ne se changent qu'entre deux saisons. Une montée ou un titre déclenche la cérémonie du trophée. Tout est sauvegardé : saison en cours, forme (V/N/D), meilleure division, titres, saisons jouées. |
| **Tirs au but** (nouveau) | Une séance directe : 5 tirs chacun, puis mort subite. On peut la rejouer. |
| **Entraînement libre** (nouveau) | Sans chrono. Les adversaires restent immobiles et leur gardien joue : idéal pour travailler gestes, frappes et passes. |
| Match à deux, ad hoc, tournoi, roi du terrain, défis, thèmes | Inchangés, accessibles dans le même menu. |

Équilibrage des Divisions, mesuré par `net_test` sur 40 saisons simulées :

- un joueur moyen (70 % de victoires en bas, en baisse de 5 points par division) plafonne vers la
  division 3 ;
- un expert atteint l'élite.

## 3. Niveau compétitif

- **Passes** (Options) :
  - *assistées* : le jeu choisit le partenaire dans un cône large autour du stick ;
  - *semi-assistées* : seul un partenaire bien dans l'axe est servi, dans un cône serré, sinon le
    ballon part dans l'axe ;
  - *manuelles* : le ballon part exactement dans la direction du stick, plus appuyé.
- **Visée des tirs** (Options) :
  - *assistée* : la frappe reste dans le cadre ;
  - *manuelle* : on peut viser au-delà du poteau, donc rater le cadre, mais la frappe gagne 15 % de
    précision.
- À deux sur la même PSP et en ad hoc, les assistances sont forcées sur *assistées* pour que les deux
  camps aient les mêmes règles.
- **IA Légende** : facteur d'adresse porté de 1,20 à 1,24. Contre l'humain simulé de
  `gameplay-stats.sh`, la Légende gagne désormais en moyenne, quel que soit le style de jeu :

  | Style de l'humain simulé | Score moyen (humain - Légende) |
  |---|---|
  | fonceur | 2,33 - 2,60 |
  | passeur | 1,93 - 2,52 |

  Les autres niveaux gardent leur progression.

## 4. Vérifications

- `./scripts/test.sh` : les six suites sont OK. Les nouveautés couvertes :
  - règles et progression des Divisions ;
  - format d'options v7 ;
  - assistances des passes et des tirs ;
  - parcours de l'interface : Divisions (match, abandon, montée), tirs au but, entraînement à chrono
    figé.
- `./scripts/lint.sh` et la compilation PSP (`WERROR=1 ./scripts/build.sh`) passent sans
  avertissement.
