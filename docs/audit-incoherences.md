# Audit des incohérences — version 2.1

Relecture complète du jeu (règles, IA, gardiens, interface, rendu), suite au retour
« sur coup franc le tireur conduit la balle ». Chaque point indique ce qui se passait
en 2.0, la correction apportée en 2.1, ou pourquoi le point reste en l'état.

## A. Balles arrêtées (corrigé en 2.1)

| # | Incohérence en 2.0 | Correction 2.1 |
|---|---|---|
| A1 | **Coup franc** : le tireur humain repartait balle au pied, comme en jeu normal. | Nouveau mode « balle arrêtée » : le ballon reste immobile jusqu'à la première touche. Le stick fait pivoter le tireur autour du ballon pour viser. On ne peut que passer, lober ou tirer. |
| A2 | **Coup franc de l'IA** : aucune action prévue pour un joueur de champ, donc l'IA conduisait le ballon. | L'IA vise pendant 0,6 à 1,2 s. À portée, elle frappe enroulé, au-dessus ou autour du mur, du côté opposé au gardien. Sinon elle passe. |
| A3 | **Penalty humain** : le tireur pouvait dribbler. | Le tireur ne peut que viser et tirer : jauge de puissance, R pour un tir placé, L pour un piqué. |
| A4 | **Penalty** : le gardien IA lisait la frappe comme une frappe ordinaire et arrêtait presque tout. | Le gardien choisit un côté au moment de la frappe : bon côté environ une fois sur trois, et il peut partir trop tard. Si votre équipe défend, c'est vous qui choisissez avec le stick. Résultat : environ 70 % de penalties réussis. |
| A5 | **Touche** jouée au pied, voire conduite. | Touche à la main : le ballon est tenu à deux mains au-dessus de la tête (nouvelle animation), puis lancé en cloche, moins fort qu'au pied. Le tir est impossible. |
| A6 | **Corner** : on pouvait conduire le ballon. | Passe courte, centre (R + bouton de profondeur) ou tir direct. Le tireur reste orienté vers le terrain. |
| A7 | **Coup d'envoi** : on pouvait foncer ou tirer, et les adversaires pouvaient entrer dans le camp adverse. | Le coup d'envoi se joue par une passe. Chacun reste dans son camp jusqu'à la première touche. |
| A8 | **Pas de mur** sur coup franc. | Mur de 2 ou 3 défenseurs à 3,5 m, sur la ligne ballon-but, quand le coup franc est à portée de tir. |
| A9 | Les adversaires n'étaient tenus à distance que pendant 1 s, puis pouvaient tacler un tireur immobile. | Distance réglementaire (3,4 m, 4 m sur penalty) tenue tant que le ballon n'est pas joué. Aucun tacle possible sur le tireur. |
| A10 | Après la remise en jeu, la défense ne pouvait pas toucher le ballon pendant 1 s, ce qui rendait toute interception impossible. | La protection s'arrête dès la frappe : le mur peut contrer. |
| A11 | Le tireur pouvait toucher le ballon deux fois de suite. | Pas de double touche (0,7 s). |
| A12 | Le gardien pouvait « sortir dans les pieds » d'un tireur de coup franc à l'arrêt. | Pendant une balle arrêtée, le gardien se place et attend. |
| A13 | Pendant qu'un coéquipier tirait, L changeait de joueur : le ballon restait orphelin. | Le tireur garde la main jusqu'à la frappe. |
| A14 | Un joueur exclu pouvait être désigné pour le coup d'envoi. | Le coup d'envoi revient au joueur actif le plus proche. |
| A15 | Un joueur humain qui ne jouait jamais la remise en jeu bloquait le match. | Au bout de 10 s, l'IA joue à sa place. |

## B. Tirs au but (corrigé en 2.1)

| # | Incohérence en 2.0 | Correction 2.1 |
|---|---|---|
| B1 | La séance de tirs au but était **tirée au sort** et invisible : le match se terminait directement. | La séance est jouée : 5 tirs chacun en alternance, arrêt dès qu'une équipe ne peut plus revenir, puis mort subite. Vous tirez pour votre équipe et choisissez le plongeon de votre gardien. |
| B2 | Rien n'affichait la séance. | Panneau « TIRS AU BUT » : un carré vert pour un but, un rouge pour un échec, et le score. |
| B3 | Le tireur pouvait reprendre un ballon repoussé. | Après le tir, seul le gardien peut toucher le ballon. Un arrêt, un ballon qui repart ou une sortie compte comme un échec. |

## C. Terrain et interface (corrigé en 2.1)

| # | Incohérence en 2.0 | Correction 2.1 |
|---|---|---|
| C1 | Penalties sifflés sans **point de penalty** tracé, et pas de point central. | Points tracés à la distance réelle utilisée par le moteur. |
| C2 | **Radar** trop grand et opaque : il masquait le bas du terrain. | Radar compact et translucide. |
| C3 | Aucune indication des commandes pendant une balle arrêtée. | Bandeau d'aide selon le type (coup franc, corner, touche, penalty, sortie de but, coup d'envoi) et le préréglage A ou B. |
| C4 | Aucune indication de la direction visée. | Chevrons animés au sol, devant le ballon, dans la direction visée. |
| C5 | Repère « prochain joueur (L) » affiché pendant les balles arrêtées. | Masqué tant que le ballon est arrêté. |

## D. Points connus laissés en l'état (choix de jeu ou travail futur)

- **Pas de hors-jeu ni de mi-temps** : choix volontaire du football de rue (règles du cahier des charges, `docs/regles.md`).
- **Tirs au but** : chaque équipe tire vers le but qu'elle attaque, et non vers un seul but.
- **Pas de contrôle direct du gardien** par le joueur humain, en dehors du choix du plongeon sur penalty.
- **Le mur ne saute pas** : il contre seulement les frappes basses ou à hauteur d'homme.
- **Pas de coup franc indirect** : toutes les fautes donnent un coup franc direct, ou un penalty dans la zone.
- **Le chronomètre tourne** pendant que le tireur vise (comme au football). Le délai automatique de 10 s empêche de gagner du temps.
