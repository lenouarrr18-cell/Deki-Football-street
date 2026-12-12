# Audit du gameplay — version 4.1

J'ai relu tout le moteur de match (`match.c`, `match_keeper.c`, `match_setpiece.c`) et pris des mesures
sur des centaines de matchs simulés avec un nouvel outil, `tools/gameplay_stats.c`
(`scripts/gameplay-stats.sh`). L'outil fait deux choses :

- il joue des matchs IA contre IA dans six formats, chaque affiche dans les deux sens ;
- il joue des matchs d'un **joueur humain simulé** contre l'IA, à chaque difficulté, avec deux profils :
  - le **fonceur** sprinte balle au pied droit vers le but et frappe à 10 m ;
  - le **passeur** joue simple, vers l'avant.

Si le fonceur gagne plus que le passeur, la défense de l'IA est exploitable.

Chaque point ci-dessous donne ce qui était mesuré ou constaté en 4.0, la cause, la correction et la
mesure après correction.

## A. Incohérences (bugs)

| # | Constat en 4.0 | Cause | Correction 4.1 |
|---|---|---|---|
| A1 | **Pressing d'un coéquipier (Rond maintenu) sans effet** pour l'équipe du joueur. | La demande était effacée à chaque image et posée après la mise à jour des coéquipiers, qui ont des numéros plus petits que le joueur contrôlé. Elle était aussi stockée dans une variable globale partagée entre matchs. | La demande est rangée dans le match, par équipe, et appliquée à l'image suivante : tous les coéquipiers la voient. Test automatique. |
| A2 | **« Tirs cadrés » faux** : 64 à 96 % de tirs cadrés, mais moins de buts que de tirs cadrés en petit but. | Le tir était déclaré cadré au départ, d'après la précision estimée. | Un tir est compté cadré à l'arrivée : but marqué par le tireur, ou arrêt du gardien. Tir de la tête compris. Mesure : 45 à 58 % avec gardien. |
| A3 | **Interceptions tirées 60 fois par seconde** : chaque image où le ballon passait près d'un défenseur relançait le dé. | Aucun souvenir des essais déjà faits. | Un seul essai par défenseur et par passe. La chance dépend de l'écart entre la trajectoire et le joueur. |
| A4 | **Un adversaire collé au passeur captait le ballon dès la première image**, même s'il partait dans l'autre sens (19 % des passes perdues l'étaient ainsi). | Le contrôle ne regardait que la distance au ballon. | Un ballon frappé qui s'éloigne déjà d'un joueur ne peut plus être capté par lui. Le porteur garde sa conduite. |
| A5 | **Face-à-face à deux (local ou ad hoc)** : la difficulté réglée avantageait le joueur 2. Ses coéquipiers IA étaient plus rapides, interceptaient et taclaient mieux, son gardien était meilleur. | La difficulté s'applique toujours à l'équipe 1. | En face-à-face entre deux humains, la difficulté est neutre. En duo contre l'IA, elle reste. Test automatique. |
| A6 | **Après un but, les humains reprenaient des joueurs fixes**, qui pouvaient être le gardien (duo à petit effectif) ou un joueur exclu. | Numéros codés en dur. | Chaque humain reprend un joueur de champ actif de son équipe, différent de l'autre humain. Test automatique. |
| A7 | **Classement des fautes « par derrière » faux** : deux joueurs côte à côte, même orientation, comptaient comme un tacle par derrière (plus de 90 % des fautes). | Comparaison des regards au lieu des positions. | Le tacle est par derrière si le tacleur est dans le dos du porteur. Les fautes sont revenues à environ 2 par match. |
| A8 | Le joueur 2 ne pouvait pas choisir sa célébration en face-à-face. | Seule l'équipe 0 était lue. | Chaque joueur choisit pour son équipe. |
| A9 | Touche sans dernier toucheur connu : toujours pour l'équipe 0. | Valeur par défaut. | Touche pour l'équipe qui défend cette moitié. |
| A10 | Ballon lancé depuis les mains du gardien : le test « ballon tenu » était mort, car fait après sa remise à zéro. | Ordre des instructions. | Le test est fait avant la remise à zéro. |
| A11 | Passe en retrait captée par le gardien non comptée comme réussie. | Seuls les contrôles au pied étaient comptés. | Comptée. |

## B. Déséquilibres mesurés

| # | Mesure en 4.0 | Cause | Correction 4.1 | Mesure en 4.1 |
|---|---|---|---|---|
| B1 | **Passes réussies : 28 à 37 %** ; 31 à 50 interceptions par match ; ballon sans propriétaire la moitié du temps (85 à 100 s sur 180). | A3 et A4. Choix de passe aveugle : un adversaire dans la ligne retirait seulement 3 points. Le receveur visait le milieu entre le ballon et le point de passe, et le marqueur arrivait avant. | **Lecture des lignes de passe** : pour chaque adversaire, le temps de vol du ballon est comparé à ce qu'il peut couvrir. L'IA ne passe pas si la ligne est fermée, sauf sous forte pression. Le receveur vient au-devant du ballon, au premier point qu'il peut atteindre, au sprint. Passe dans la course, avec une avance égale au temps de vol. | **64 à 83 %** de passes réussies, 5 à 9 interceptions, 70 à 80 s de ballon sans propriétaire. |
| B2 | **Sprint humain imbattable** : l'IA ne dépassait jamais 6,5 m/s, contre 8,5 m/s pour un humain qui sprinte. Le bot fonceur battait l'IA à tous les niveaux, même en Légende (3,2-2,4). | L'IA ne sprintait jamais, et son endurance ne baissait presque pas. | **Sprint de l'IA**, payé en endurance comme pour un humain. Elle sprinte pour : <br>– aller sur un porteur ou un ballon libre proche (dans sa moitié, au pressing) ; <br>– recevoir une passe ou faire un appel ; <br>– porter une contre-attaque ; <br>– se replier quand elle est dépassée. <br>Balle au pied, l'humain sprinte 8 % moins vite, et plus il va vite, plus sa touche est longue, donc plus facile à chiper. Avantage aux tacles sur un porteur lancé. | Le fonceur ne fait plus mieux que le passeur. En Légende, les deux perdent (2,1-2,4 et 2,05-2,35). |
| B3 | **Défenseur qui accompagne le porteur sur 10 m sans intervenir.** | Le défenseur visait un point devant le ballon et restait à environ 1,3 m. Taux de tacle : 0,6 par seconde. | Le défenseur va au contact, côté but. Taux de tacle doublé, et plus élevé dans sa moitié. Dans le dos du porteur, il tacle beaucoup moins, car la faute serait probable. | 12 à 15 tacles par match (contre 8 à 10), fautes stables (environ 2 par match). |
| B4 | **Dernier défenseur absent** : quand le porteur adverse entrait dans sa moitié, le défenseur restant cherchait un autre attaquant à marquer et laissait un boulevard vers le gardien. | Le marquage excluait le porteur. | **Couverture** : le dernier défenseur de champ (hors joueur qui presse) se place entre le porteur et le but, à distance de tacle, et recule avec lui. | Buts en 3v3 : 11,2 → 10,4 par match. |
| B5 | **Porteur IA qui fonce droit dans le défenseur.** | Il visait toujours le but en ligne droite. | Il évite un adversaire placé juste devant par le côté le plus libre, sans aller contre le muret. | — |
| B6 | **Le gardien n'était jamais une solution de passe** : un défenseur pressé dans son camp s'enfermait. | Les gardiens étaient exclus des receveurs. | **Passe en retrait au gardien**, si la ligne est libre, quand le défenseur est pressé sans autre solution. Le gardien relance, et les adversaires s'écartent. | — |
| B7 | **Relance du gardien** : lancer lobé « tendu » (vitesse × 1,25) qui dépassait le receveur. | Vitesse forcée. | Lancer à ras du sol dans la course du partenaire. | — |
| B8 | **Légende : jusqu'à 10 m/s en sprint**, puisque la difficulté (+20 %) multipliait aussi la vitesse de sprint. | — | La difficulté ne compte qu'aux trois quarts sur la vitesse (+15 % en Légende). Elle compte en entier sur les tacles, les interceptions, les gardiens et la visée. | — |

## C. Vérifié, sans anomalie

- **Asymétrie domicile / extérieur** : l'écart apparent venait du tirage des clubs. Avec chaque affiche
  jouée dans les deux sens, l'écart est nul.
- **Buts juste après l'engagement (3v3)** : environ un tiers des buts. Mais avec 10 buts par match, les
  8 secondes qui suivent chaque engagement couvrent 44 % du temps de jeu. Il n'y a donc pas
  d'anomalie.
- **Ballon bloqué** (plus de 6 s sans propriétaire), **match qui ne se termine pas** : jamais sur 560
  matchs.

## D. Laissé en l'état

- **Plus de buts en 3v3 qu'en 6v6** (10 contre 5 par match) : petit terrain, deux joueurs de champ,
  c'est le rythme voulu du football de rue.
- **Remplacements de l'IA** : avec le sprint, l'IA fait 3 à 4 changements par match. C'est voulu : le
  banc sert enfin.

## Outil de mesure

```
scripts/gameplay-stats.sh [matchs]     # 40 par configuration par défaut, environ 10 s
```

Le test `sim_test` vérifie aussi, à chaque lancement :

- plus de 70 % de passes réussies ;
- des tirs cadrés cohérents ;
- un sprint de l'IA au-delà de 7 m/s ;
- le pressing demandé ;
- l'égalité en face-à-face ;
- la réattribution des joueurs après un but.
