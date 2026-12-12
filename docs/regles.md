# Règles du jeu (§4, §17)

Ce document fixe les règles appliquées par le moteur (`src/match.c`). Les valeurs citées sont celles du code.

## Formats et terrains

| Format | Demi-longueur | Largeur | Joueurs |
|---|---|---|---|
| 2 contre 2 | 12 m | 14 m | 2 par équipe |
| 3 contre 3 | 14 m | 16 m | 3 |
| 4 contre 4 | 16 m | 18 m | 4 |
| 5 contre 5 | 20 m | 24 m | 5 (format des carrières) |
| 6 contre 6 | 22 m | 26 m | 6 |

Surfaces (§5.1) : chaque surface change le comportement du ballon.

| Surface | Frottement au sol | Rebond | Particularité |
|---|---|---|---|
| Béton de quartier | moyen | 0,55 | rebonds vifs |
| Terre battue | fort | 0,35 | rebonds légèrement irréguliers |
| Synthétique | faible | 0,45 | ballon qui file |
| Urbain aménagé | moyen | 0,50 | terrain peint au pied des immeubles |

## Types de buts (§4.1)

- **Buts de handball avec gardien** : 3 m × 2 m, chaque équipe a un gardien contrôlé par l'IA.
  Le gardien reste dans sa zone, capte ou repousse selon la vitesse du tir et ses attributs
  (Défense, Équilibre), puis relance à la main.
- **Petit poteau sans gardien** : 1,2 m × 0,6 m, pas de gardien ; le dernier défenseur couvre le but.

## Limites du terrain : deux variantes (au choix dans l'exhibition)

Le cahier des charges laissait le choix ouvert (§17) ; les deux sont proposées :

1. **Murets (jeu continu)** : le ballon rebondit sur les murets, il n'y a jamais d'arrêt de jeu
   hors buts et fautes. C'est le football de rue « cage ».
2. **Sorties et remises en jeu** :
   - ballon sorti sur le côté : **touche** pour l'adversaire du dernier joueur à l'avoir touché ;
   - ballon sorti derrière le but par l'attaquant : **renvoi** (le gardien relance, ou un défenseur) ;
   - ballon sorti derrière son propre but par un défenseur : **corner**.
   Pendant une remise en jeu (1,4 s), le chronomètre est arrêté, les joueurs se replacent et les
   adversaires doivent rester à 3,5 m ; ils ne peuvent pas toucher le ballon pendant 1 s après la reprise.
   Si le tireur est le joueur humain, c'est lui qui joue la remise en jeu.

## Fautes (option « Fautes », activée par défaut)

- Un tacle **raté** peut être une faute : 65 % de risque s'il est fait par derrière, 30 % pour une
  glissade de face, 10 % pour un tacle debout de face. Une glissade par derrière peut être sifflée
  même si elle touche le ballon.
- La réussite d'un tacle dépend de la Défense du tacleur contre l'Équilibre du porteur ;
  un porteur qui **protège** son ballon (R sans direction) est plus dur à déposséder.
- Faute hors de la surface : **coup franc** à l'endroit de la faute pour l'équipe victime.
- Faute dans la surface de but : **penalty** (7 m avec gardien, 5 m au petit poteau), tiré par le
  meilleur tireur de l'équipe ; les autres joueurs se placent derrière le point.
- **Cartons** (9.1) : environ une faute sur cinq. Glissade par derrière : souvent un jaune (rarement
  un rouge) ; tacle imprudent : parfois un jaune (plus souvent pour un joueur agressif) ; troisième,
  sixième… faute d'un joueur : jaune ; deux jaunes : rouge.
- **Occasion de but manifeste** (9.1) : attaquant qui file seul au but avec le ballon, fauché par
  derrière sans autre défenseur pour couvrir : rouge. Dans la surface, si le défenseur tentait de
  jouer le ballon (pas une glissade par derrière) : penalty et jaune seulement.
- **Avantage** : si l'équipe victime garde le ballon en attaque, l'arbitre laisse jouer. Si elle le
  perd dans les 3 s sans avoir tiré, il revient à la faute (9.1).
- **Rouge** : avec les sorties (format officiel), expulsion définitive, le joueur n'est pas remplacé ;
  avec les murets, exclusion temporaire comme au football de rue.
- **Passe en retrait** au pied vers son gardien : il ne la prend pas à la main.

## Score, temps, fin de match

- Durée réglable (2, 3, 5 ou 8 minutes en exhibition ; même durée en carrière).
- Après un but : célébration (2,8 s), puis engagement par l'équipe qui a encaissé.
- **Mi-temps** à la moitié du temps : les équipes **changent de côté**, engagement pour l'autre équipe.
- **Temps additionnel** à la fin de chaque période selon les arrêts de jeu (buts, cartons, fautes,
  changements), annoncé par le quatrième arbitre.
- Un but marqué **directement sur une touche** est refusé (six mètres, ou corner s'il entre dans son
  propre but). Pas de hors-jeu sur corner, touche ou six mètres.
- **Élimination directe** (coupes de la carrière) : en cas d'égalité, prolongation d'une minute
  avec **but en or**, puis **tirs au but** (5 tirs chacun puis mort subite) si l'égalité persiste.

## Remplacements (§3.2)

3 remplacements par match, un joueur sorti ne revient pas. L'IA remplace ses joueurs fatigués
(endurance < 35 %). Le joueur fait les siens depuis la pause (équipes avec effectif).

## Statistiques et notes

Pour chaque joueur : buts, passes décisives, tirs, passes tentées et réussies, tacles, arrêts, fautes.
Note sur 10 : 6 + 1 par but + 0,7 par passe décisive + 0,25 par tacle + 0,04 par passe réussie
+ 0,3 par arrêt − 0,2 par faute, + 0,5 en cas de victoire, − 0,4 en cas de défaite, bornée entre 3 et 10.

## Attributs, personnalités, styles (§7)

- **Vitesse, Accélération** : vitesse de course et réactivité. **Endurance** : vitesse de fatigue ;
  sous 35 % d'endurance un joueur ralentit.
- **Contrôle** : rayon de contrôle, prise de balle des ballons rapides, conduite.
- **Passe** : précision des passes. **Tir, Précision, Puissance** : choix et qualité des frappes.
- **Défense** : tacles, interceptions, arrêts du gardien. **Équilibre** : résistance aux tacles et aux gestes.
- **Technique** : réussite des gestes techniques.
- Personnalités : le dribbleur tente plus de gestes, le passeur et l'organisateur passent plus et plus loin,
  le finisseur tire de plus loin, le défenseur agressif presse et tacle plus, le joueur rapide plonge
  dans la profondeur.
- Styles collectifs : possession (passes courtes plus fréquentes), pressing (deux joueurs pressent,
  ligne haute), contre-attaque (bloc bas, attaquants restent haut), jeu direct (passes longues et lobées,
  tirs de loin), défense compacte (bloc resserré dans l'axe), équilibré.

## Difficulté (§7.5)

Facile / Normal / Difficile modifient la vitesse, la précision et la réactivité de l'équipe adverse
(×0,85 / ×1 / ×1,12). L'IA n'est jamais parfaite : ses tirs ont toujours une dispersion.
