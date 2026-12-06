# Version 8.0 : l'étape ultra supérieure

Quatre chantiers, à partir des retours de test de la 7.0 : les incohérences signalées, un audit des
autres incohérences, des joueurs 3D plus stylés et des menus plus vivants.
Captures : [`captures/8.0/`](captures/8.0/).

## 1. Incohérences signalées, corrigées

| Signalé | Cause | Correction |
|---|---|---|
| Pas de remise en jeu au centre à la mi-temps | le match n'avait pas de mi-temps | à la moitié du temps (hors but en or et mort subite), coup de sifflet, replacement et engagement au centre pour l'autre équipe, annoncé par le commentaire |
| Les passes n'arrivent pas, il faut aller chercher le ballon : pas de tap-in possible | le joueur humain qui reçoit la passe restait immobile tant qu'on ne touchait pas au stick (seule l'IA venait au-devant du ballon) | stick au neutre, le receveur va tout seul au premier point de la trajectoire qu'il peut atteindre ; une direction tenue reprend la main (appel, décrochage) |
| Sur corner ou touche de son équipe, le receveur tacle au lieu de frapper | sans le ballon, Carré déclenchait toujours un tacle, même quand le ballon arrivait d'un coéquipier | ballon d'un coéquipier en route : Carré demande une **reprise directe**, X une **remise en une touche**, Rond un **lob en une touche**, exécutés dès que le ballon arrive (au sol, de volée, de la tête ou en acrobatie) |
| Pas de tap-in | aucune frappe en une touche sur un ballon au sol | reprise directe au sol pour l'humain (demandée ou Carré maintenu) et pour l'IA près du but sur une passe ou un centre d'un coéquipier |
| Relances du gardien risquées dans l'axe | relance vers le partenaire le plus proche, même marqué | relance vers un partenaire démarqué, de préférence écarté sur un côté (dans l'axe de son camp, il doit être très libre) ; sinon **dégagement long** vers l'attaquant le plus haut ou le côté le moins garni |
| Les défenseurs viennent coller le gardien après un arrêt ou un six mètres | aucun placement de relance | le bloc s'ouvre : défenseurs écartés dans les couloirs au bord de la surface, milieux qui décrochent, attaquants hauts, au sprint. Le gardien garde le ballon au moins 2 s pour leur laisser le temps |
| Impossible de diriger le gardien ballon en main | gardien toujours piloté par l'IA | dans tous les modes sauf la carrière joueur, le joueur prend la main du gardien quand il capte le ballon et sur les six mètres : déplacement dans la surface, **X** lancer à la main ou passe, **Rond** passe longue lobée, **Carré** dégagement de volée, relance automatique après 6 s. La main revient ensuite au joueur de champ le mieux placé |

## 2. Autres incohérences relevées et corrigées

| Incohérence | Correction |
|---|---|
| Hors-jeu sifflé sur corner, touche et six mètres | ces remises en jeu ne donnent jamais de hors-jeu (règle du football) |
| Après un centre réussi, on gardait le centreur au lieu du joueur visé | la main passe au joueur visé par le centre, qui vient au ballon |
| Le contrôle n'était transféré au tireur d'une balle arrêtée que si le joueur était dans l'équipe 1 | transfert pour l'équipe du joueur, quelle qu'elle soit |
| Corner : placement des joueurs approximatif (tous décalés vers le poteau) | attaquants étagés entre les poteaux dans la surface, un à l'entrée de la surface, un ou deux restent derrière ; défenseurs au marquage côté but et au premier poteau |
| Touche : le lanceur sans solution courte | deux coéquipiers viennent se proposer à 4-7 m |
| Pendant la préparation d'un corner, d'une touche ou d'un six mètres, les joueurs quittaient leur placement | chacun garde sa position jusqu'à ce que le ballon soit joué |
| Passe en retrait au pied prise à la main par le gardien | interdit : le gardien la joue en une touche (relance ou dégagement) |
| Statistiques : plus de buts que de tirs cadrés (petits buts) | tout but compte comme tir cadré |
| Options : 20 lignes serrées qui se chevauchaient | liste défilante à lignes aérées, barre de défilement |

Mesuré et laissé tel quel : la part des buts marqués dans les 8 s qui suivent un engagement
(jusqu'à 40 % en 3 contre 3) découle de la fréquence des buts sur un petit terrain (un but toutes
les 16 s environ), pas d'un défaut de placement.

## 3. Joueurs 3D plus stylés

- **6 nouvelles coiffures** (16 au total) : pics méchés, crête teinte, tresses plaquées, queue de
  cheval, boucles, dessus platine. Seconde couleur de cheveux pour les mèches décolorées et les
  teintures. Choix dans l'éditeur.
- **Gabarits** : chaque joueur a sa taille (± 6 %) et sa carrure, d'après son nom, son poste
  (défenseurs plus costauds) et sa puissance. Gardiens un peu plus grands.
- **Course athlétique** : le genou monte devant, le talon remonte sous la fesse au sprint, poussée
  de la pointe, bras qui pompent coudes à angle droit, bascule des hanches, buste penché au sprint,
  regard droit devant.
- **Attente vivante** : transfert du poids d'un pied sur l'autre, buste qui respire, regard qui
  balaie le terrain.
- Techniquement : formes inclinables et maillages composés (une bande de triangles pour plusieurs
  mèches). Budget de 4 900 sommets par joueur au plus, vérifié par `anim_test`.

## 4. Menus

- Barre de sélection qui **glisse** d'une ligne à l'autre (ressort amorti), halo, chevron animé,
  éclat bref à chaque changement.
- Fond : faisceaux de lumière obliques qui balaient l'écran et poussières dorées en suspension,
  par-dessus le survol du stade en 3D.
- Options en liste défilante.

## 5. C++ ou autre langage ?

Le jeu reste en C99. Les défauts relevés tenaient à la conception (receveur passif, tacle sur
Carré, relance du gardien) et au réglage, pas au langage. Le PSPSDK accepte le C++, mais une
réécriture coûterait des mois sans rien apporter au joueur. Le C garde le contrôle total de la
mémoire et du processeur de la PSP (333 MHz, 32 Mo).

## 6. Tests

`sim_test` vérifie désormais (`test_fixes_8`) : engagement au centre à la mi-temps, reprises
directes (pas de tacle sur une passe de son équipe), receveur qui vient au ballon, passe en retrait
jouée au pied, gardien humain ballon en main, bloc écarté à la relance, lancer à la main.
