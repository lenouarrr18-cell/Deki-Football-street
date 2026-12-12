# Version 9.0 : jouer comme des humains

Cinq chantiers à partir des retours sur la 8.0 : des règles du football à faire respecter, des
passes et des réceptions qui dépendent vraiment de la qualité des joueurs, des mouvements fluides au
lieu d'une animation « robot », et deux carrières (manager et joueur) bien plus poussées.
Captures : [`captures/9.0/`](captures/9.0/).

## 1. Règles du football respectées

| Avant | 9.0 |
|---|---|
| Les équipes gardaient le même côté tout le match | **changement de côté à la mi-temps** (sens d'attaque selon la période) |
| Pas de temps additionnel | **temps additionnel** à la fin de chaque période selon les arrêts de jeu (buts, cartons, fautes, changements) : panneau du quatrième arbitre, décompte, commentaire ; la séquence de mi-temps vient après |
| Un joueur exclu pouvait être remplacé | avec les sorties (format officiel), **expulsion définitive** : le joueur exclu n'est pas remplacé, l'IA non plus ne tente plus de le faire |
| But marqué directement sur une touche accordé | **refusé** : six mètres (ou corner s'il entre dans son propre but) |
| Match repris à la mi-temps (entrée de l'avatar en carrière joueur) : seconde période mal détectée | corrigé |

## 2. Passes et réceptions : le déchet dépend des joueurs

Mesuré avec le nouvel outil `scripts/pass-quality.sh` (milliers de passes simulées, par distance,
par qualité du passeur et du receveur).

| Avant (8.0) | Cause | 9.0 |
|---|---|---|
| Beaucoup de passes perdues, même entre bons joueurs | erreur d'angle uniforme, presque la même pour tous | erreur en cloche (la plupart des passes sont justes, quelques-unes ratées), d'autant plus grande que la passe est mal notée, longue, sous pression ; la vision la réduit |
| Passes trop molles ou trop fortes | puissance fixe, sans tenir compte du frottement du terrain | puissance calculée pour que le ballon arrive à bonne vitesse selon la surface et la météo (terre, sable, béton, pluie) ; erreur de dosage selon la qualité |
| Passes interceptées par des défenseurs loin de la trajectoire | un défenseur proche tentait l'interception à chaque image | un seul essai par défenseur, chance réduite pour une passe bien notée et rapide |
| Contrôles ratés au hasard | seuil de contrôle presque fixe | un bon contrôleur amortit un ballon rapide ; pression, pluie et vitesse font rater les moins doués, qui font alors une touche longue |
| Ballon à mi-hauteur perdu par le receveur | duel aérien même sur une passe de son équipe | le receveur amortit de la poitrine ou de la tête, ou remet de la tête à un coéquipier |
| Choix de passe risqués | le couloir libre comptait peu | un bon passeur évite les couloirs fermés et les passes trop longues |

Résultat : 75 % de passes réussies en 8.0, **84 %** en 9.0, avec un écart net selon le niveau
(76 % pour un passeur faible, 81 % moyen, 84 % bon).

## 3. Mouvements fluides, plus humains

- **Fondu inertiel** entre les gestes : quand un joueur change d'action (course, frappe, tacle,
  plongeon), la pose ne saute plus ; l'écart avec la pose précédente s'amortit en quelques
  centièmes de seconde (`anim_test` : saut de 55 cm ramené à 8 cm).
- **Marche** distincte de la course, avec un passage progressif de 2 à 3,6 m/s.
- **Foulée** plus naturelle : genou fléchi à l'appui, bassin au plus bas au milieu de l'appui,
  épaules qui compensent le bassin.
- **Inclinaison à l'accélération**, **course à reculons** (pas inversés), **pas chassés** du
  défenseur qui temporise, posture de protection du ballon.
- Vitesse, accélération et orientation lissées par joueur : plus de demi-tours instantanés.
- Nouvelle vue de l'outil `preview` (vue 4) : la foulée image par image.

## 4. Carrière manager

- **Causerie d'avant-match** : quatre discours (confiance, exigence, sans pression, galvaniser), ou
  aucun. Leur effet dépend du contexte (favori ou outsider, derby, match à élimination, moral du
  groupe, série de défaites) et s'use si l'on répète le même. L'adjoint réagit, le moral bouge après
  le match.
- **Rapport sur l'adversaire** : notes par ligne, forme, joueur clé, point fort et point faible,
  absents, choc des styles et conseil tactique.
- **Choc des styles** : pressing, possession, contre, direct et bloc bas se contrent les uns les
  autres (±5 % dans les matchs simulés et dans les vôtres).
- **Vestiaire** : un titulaire attendu qui ne joue pas perd le moral ; au bout de trois semaines il
  demande son transfert (une offre arrive), refuse de prolonger ; le faire rejouer ou lui promettre du
  temps de jeu le calme. Humeur affichée dans l'effectif.
- **Rapport du staff** : progrès de la semaine, joueur qui monte le plus.

## 5. Carrière joueur

- **Ambition de saison**, choisie dans les deux premières semaines : place de titulaire, buts,
  note moyenne, trophée, sélection nationale ou Ballon d'Or. Objectif chiffré selon le poste, jauge,
  récompense (points de progression) ou déception en fin de saison.
- **Bureau du coach** : demander du temps de jeu, une augmentation ou un transfert (délai de trois
  semaines entre deux demandes, réponse selon les notes et le statut).
- **Ballon d'Or** : classement en cours de saison (notes, buts, passes décisives, homme du match,
  niveau de la division, titre), point presse à mi-saison, remise à la fin de la saison.
- Nouvel écran « Ambitions et coach » dans le hub.

## 6. Autres changements relevés

| Relevé | Correction |
|---|---|
| Le frottement du terrain était recalculé séparément à plusieurs endroits | une seule fonction, utilisée par le ballon, les passes et les receveurs |
| Une passe aérienne réussie de la poitrine ou une remise en une touche ne comptait pas comme passe réussie | comptée dans les statistiques |
| Le receveur prévu ignorait un ballon qui « s'éloignait » de lui | il le suit jusqu'au contrôle |
| Annonce du temps additionnel trop longue (coupée) | « Le 4e arbitre annonce N minutes de plus » |
| Sauvegardes de carrière | format 3, avec migration automatique des sauvegardes 8.0 |
