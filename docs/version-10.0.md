# Version 10.0 : l'IA qui se démarque, la mi-temps qui compte

Captures : [`captures/10.0/`](captures/10.0/).

## 1. IA : démarquage dans l'espace libre

Avant, les joueurs sans ballon de l'équipe en possession se plaçaient par rapport au ballon et à
leur poste, sans regarder où étaient les adversaires. En 10.0, chacun cherche autour de son poste
l'espace le plus libre où le porteur peut le servir :

- loin des adversaires, avec une ligne de passe ouverte depuis le porteur ;
- sans se coller à un coéquipier ni au porteur, ni partir trop loin pour une passe sûre ;
- une option vers l'avant vaut plus ;
- le choix est revu toutes les 0,3 à 0,7 s : plus souvent pour un joueur qui lit bien le jeu (Passe
  et Technique), avec une marge pour ne pas hésiter d'une image à l'autre.

Mesuré sur 60 matchs simulés : écart moyen entre un coéquipier du porteur et le défenseur le plus
proche de **5,36 m à 5,88 m** ; passes réussies de 80 % à 81-83 % selon le format (mesure faite avant la
correction du comptage ci-dessous ; avec le comptage corrigé, qui inclut remises de la tête et relances
longues, les taux sont plus bas et plus justes : 55 % en 3 contre 3, 72-74 % en 5 et 6 contre 5 et 6).

## 2. Causerie de mi-temps (carrière équipe) et mot du coach (carrière joueur)

À la mi-temps d'un match de carrière, la séquence télé attend votre décision :

| Causerie | Quand elle porte |
|---|---|
| Continuez comme ça | tout va bien (plus efficace sur un groupe en confiance) |
| Réveillez-vous ! | on est mené (moins efficace si l'écart est trop grand, sur un groupe fragile ou après « Galvaniser » avant le match) ; contre-productive quand on mène |
| Restez concentrés | protéger un avantage, surtout d'un but |
| Lâchez-vous | prendre des risques quand il faut marquer |

L'effet (de -2 à +4 points) s'applique aux attributs de toute l'équipe pour la seconde période ;
la réaction du vestiaire s'affiche. Rond : pas de causerie. En carrière joueur, le coach commente
votre note en direct (« Tu es notre meilleur joueur, continue ! » … « Simplifie ton jeu ou je te sors »).
La séquence télé de mi-temps doit être activée (Options).

## 3. Temps forts du match

Une courbe montre qui a dominé, tranche par tranche (possession pondérée par la proximité du but
adverse, tirs), avec les buts marqués : la première période à la mi-temps, tout le match à la fin
et dans le détail du résultat (Carré).

## 4. Autres corrections

| Relevé | Cause | Correction |
|---|---|---|
| Détail du résultat : « Passes réussies » supérieures aux passes tentées, précision jusqu'à 200 % | une passe aérienne amortie de la poitrine était comptée deux fois réussie ; remises de la tête et relances longues du gardien non comptées comme tentées | comptage corrigé ; nouveau test `test_stats_consistency` sur 288 fiches de joueurs |
