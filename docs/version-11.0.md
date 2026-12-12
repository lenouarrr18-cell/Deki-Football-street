# Version 11.0 : la défense répond, la carrière se resserre

Captures : [`captures/11.0/`](captures/11.0/).

## 1. Défense : couper les lignes de passe

Depuis la 10.0, les attaquants cherchent l'espace libre. En 11.0, la défense répond : un défenseur
qui marque un adversaire se place un peu du côté du porteur du ballon, sur la ligne de passe entre
le porteur et son attaquant (à 1,6 m de l'attaquant). Plus son attribut Défense est élevé, plus il
coupe la ligne (de 15 % à 50 % du placement). Il ne le fait pas quand le porteur est tout près
(moins de 2,5 m : il faut alors presser) ni trop loin (plus de 14 m).

## 2. Statistiques de passes honnêtes

En mesurant l'effet de la défense, deux défauts de comptage sont apparus :

| Relevé | Cause | Correction |
|---|---|---|
| Passes réussies tombées sous 70 % | les dégagements de la tête (duel aérien gagné sans viser personne) comptaient comme passes, réussies à 29 % | seule une remise de la tête vers un coéquipier est une passe |
| Relances longues du gardien perdues 9 fois sur 10 | le gardien visait le coéquipier le plus avancé, même marqué | il vise le coéquipier le plus libre dans le camp adverse, dans l'espace loin de son marqueur ; sans coéquipier libre, c'est un dégagement (non compté) |
| Gardien crédité d'un but contre son camp | il touchait un tir déjà dans le but | le but revient au tireur |

Mesuré sur 60 matchs IA contre IA de 3 min, avec ce comptage plus juste :

| Format | Passes par match | Réussies | Buts par match |
|---|---|---|---|
| 3v3 handball | 64 | 62 % | 9,4 |
| 3v3 petit but | 85 | 74 % | 11,9 |
| 5v5 handball | 78 | 75 % | 6,3 |
| 5v5 petit but | 84 | 81 % | 6,3 |
| 6v6 handball sorties | 83 | 76 % | 3,8 |
| 6v6 petit but sorties | 84 | 78 % | 5,5 |

Contre l'IA, un joueur « passeur » réussit 78 à 80 % de ses passes ; les interceptions montent avec
la difficulté (3,3 en Facile, 5,1 en Légende), la défense lisant mieux le jeu.

## 3. Carrière joueur : le concurrent au poste

Le meilleur coéquipier à votre poste devient votre concurrent. Chaque semaine, le coach compare :

- si vous jouez tous les deux, celui qui a la meilleure note (d'au moins 0,5) gagne la semaine ;
- si un seul joue et obtient au moins 6,5, il prend l'avantage ;
- un concurrent nettement plus fort (5 points de note générale ou plus) grignote du terrain une semaine sur quatre.

Le duel va de -9 à +9. À +3, vous prenez l'ascendant (confiance du coach +4) ; à -3, il vous passe
devant (-4) ; à ±6, la presse tranche (confiance +3, ou moral -6). Le duel est remis à égalité chaque
saison et à chaque transfert. Écran **Ambitions et coach** : nom et note du concurrent, barre du duel
(vert : vous menez, rouge : il mène).

## 4. Carrière manager : la réunion avec le président

À la 4e journée de championnat (mi-saison, semaine toujours jouée), le président vous convoque. Il
rappelle votre place et l'objectif, puis vous choisissez :

| Choix | Devant l'objectif (ou à une place) | Loin derrière |
|---|---|---|
| Demander un budget de transfert | accordé si sa confiance est d'au moins 50 : 1 200 F + 300 F par place d'avance (président -3) | refusé (président -4) |
| Renégocier l'objectif | si vous êtes devant ou à l'objectif : objectif relevé d'une place, prime de 800 F, président +6, supporters +4 | objectif abaissé d'une place, président -7, supporters -2 |
| Maintenir le cap | président +4, cohésion +3 | président -2, cohésion +4, moral du groupe +2 |

La réunion passe avant tout autre événement de la semaine.

## 5. Tests

- `career_test` : `test_rival` (concurrent au même poste, duel, ascendant et dépassement, bornes,
  remise à zéro, absent en carrière manager) et `test_board` (réunion convoquée, texte, les trois
  choix devant et derrière l'objectif).
- `sim_test` : taux de passes réussies au-dessus de 70 %, cohérence des statistiques, attribution du
  but au tireur.
- Captures : `carriere_joueur_ambitions` (concurrent), `carriere_reunion_president`.
