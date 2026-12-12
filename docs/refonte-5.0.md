# Refonte visuelle et réalisme — version 5.0

Objectif : qu'on **sente la vraie 3D**, avec un stade vivant, un public, un terrain marqué par le jeu,
des menus dynamiques et une physique de ballon plus réaliste. Les failles trouvées en chemin sont
listées à la fin.

Toutes les images de ce document viennent du **vrai moteur de rendu** (`src/render.c`), compilé sur PC
avec l'émulation logicielle de la libgu (`tools/gushim`). Pour les reproduire :

```
./scripts/scene-preview.sh dossier vite
```

![Caméra qui pivote vers le but, virages et tribune en perspective](captures/5.0/stade_jour_but_droit.png)
![Nuit : deux ombres par joueur, pylônes, brouillard](captures/5.0/stade_nuit_but_droit.png)
![Menu : stade survolé derrière des tuiles en verre](captures/5.0/scene_menu.png)

## 1. Sensation de profondeur

| Avant (4.1) | Pourquoi ça faisait « plat » | 5.0 |
|---|---|---|
| La caméra **glissait** parallèlement au terrain (translation pure). | Tous les plans défilaient à la même vitesse : aucune parallaxe. | **Caméra télé** posée en tribune. Elle ne suit le jeu qu'à 45 % en travelling et fait le reste en **panoramique** : les plans proches et lointains défilent à des vitesses différentes. Elle **anticipe** le jeu (elle regarde où va le ballon) et **zoome** : elle compense l'éloignement vers les buts, se resserre sur les balles arrêtées et s'ouvre quand le ballon file. Elle **tremble** sur les buts, les poteaux et les frappes très lourdes. Les réglages distance, hauteur et réactivité restent dans les Options. |
| Ombre = tache ronde sous les pieds. | Rien ne reliait les corps au sol. | **Ombres portées** : la silhouette animée de chaque joueur (bras, jambes, plongeons, tacles) est projetée au sol selon le soleil, avec celles des poteaux et de la barre. **De nuit**, chaque joueur a deux ombres, une par projecteur proche. Un test de profondeur strict empêche les ombres qui se chevauchent de noircir. La tache de contact reste sous les pieds. |
| Ciel en dégradé fixe, immeubles nets jusqu'à l'horizon. | Pas de perspective atmosphérique. | **Brouillard de profondeur** : les plans lointains se fondent dans la couleur de l'horizon, plus vite sous la pluie et dans la poussière. Ciel en trois teintes, avec une **ligne d'horizon qui suit la caméra**. |
| Décor limité aux immeubles derrière la tribune. | Pas d'arrière-plans. | **Trois plans lointains** qui défilent lentement quand la caméra pivote : collines à 125 m, ville à 70 m (fenêtres allumées la nuit), nuages qui dérivent à 170 m. |
| Éclairage des joueurs identique partout. | — | **Lumière selon l'heure et la météo** : soleil blanc à midi, chaud en fin de journée, projecteurs froids la nuit, ciel gris sous la pluie. **Contre-jour** pour détacher les silhouettes, **lumière renvoyée par le sol** (le dessous des corps prend la teinte du terrain : rouge sur la latérite, vert sur le synthétique). |

## 2. Stade et supporters

- **Tribune principale à gradins** : contremarches et marches en béton, avec le fond à l'ombre.
  Il y a 5, 8 ou 11 rangs selon l'option Public. **Toit** en porte-à-faux sur poteaux, avec un
  bandeau à la couleur des banderoles.
- **Virages** derrière les buts : 3 rangs si le public est normal, 6 si le stade est plein.
- **Supporters en 3D** (jusqu'à environ 1 000) :
  - silhouette : buste en trapèze et tête, en plans tournés vers la caméra, dessinés en un seul lot
    par tribune ;
  - couleurs : on porte le maillot de son équipe (première ou seconde couleur). Le virage gauche
    soutient l'équipe à domicile, le virage droit les visiteurs. La tribune principale est partagée.
    S'y ajoutent des neutres en tenues variées ;
  - réactions :
    - ondulation au repos ;
    - tout le monde debout sur les occasions ;
    - **ola** qui fait le tour de temps en temps ;
    - sur un but, les supporters de l'équipe qui marque **sautent écharpe tendue**, ceux de
      l'adversaire restent assis.
- **Pylônes d'éclairage** de 16 m aux quatre coins, de jour comme de nuit : treillis et rampe de
  12 projecteurs tournée vers le terrain. La nuit, les lampes s'allument avec un **halo lumineux**.
- **Terrain usé** :
  - herbe pelée devant les buts, au rond central et dans l'axe, de façon irrégulière ;
  - la matière apparaît sur le synthétique et la terre ;
  - traces sombres sur le béton et le terrain peint.
- Le décor (immeubles, marché, front de mer) recule derrière une tribune profonde. La nuit, les
  façades s'assombrissent.

## 3. Menus

- **Fond vivant** : le match de démonstration est filmé par une **caméra de grue** qui survole le
  stade en arc devant la tribune et monte et descend lentement.
- **Lisibilité** : le voile est dense à gauche, sous les tuiles, et léger à droite. Les tuiles non
  choisies et la fenêtre de présentation sont en **verre teinté** : on voit le stade à travers.
- **Animations** :
  - les tuiles entrent **en cascade** depuis la gauche, avec un léger rebond ;
  - la fenêtre de présentation arrive par la droite ;
  - un **reflet balaie** la tuile choisie toutes les 2,5 s.

## 4. Réalisme du jeu

- **Traînée de l'air** en carré de la vitesse : une frappe lourde ralentit en fin de course.
- **Rebond** : le ballon perd aussi de la vitesse horizontale au contact du sol. La perte dépend de la
  surface (la terre freine le plus).
- **Résistance au roulement** : une décélération constante s'ajoute au frottement, et le ballon finit
  par s'arrêter net au lieu de rouler indéfiniment au ralenti.
- **Remplacements de l'IA à l'arrêt du jeu** seulement : sur une balle arrêtée ou quand le gardien a
  le ballon en main, comme au vrai football. Avant, un joueur pouvait être remplacé en pleine action.

Les mesures de `scripts/gameplay-stats.sh` sont restées dans les mêmes fourchettes qu'en 4.1 :

| Mesure | Fourchette |
|---|---|
| Passes réussies | 63 à 84 % |
| Fautes par match | environ 2 |
| Buts en 5v5 | environ 3,5 par équipe |

## 5. Failles et incohérences corrigées pendant la refonte

| # | Constat | Correction |
|---|---|---|
| R1 | Le public était une texture plate qui « sautait » en bloc (la texture glissait). | Supporters individuels en 3D, avec leurs réactions selon leur équipe. |
| R2 | Sur un but, tout le stade sautait, y compris les supporters de l'équipe qui encaisse. | Seuls les supporters de l'équipe qui marque célèbrent. |
| R3 | Les ombres des joueurs ne suivaient pas les poses (plongeon, tacle : même tache ronde). | Ombres portées calculées sur le squelette animé. |
| R4 | Le fond des menus était presque invisible (voile à 75 % d'opacité, tuiles opaques). | Voile en dégradé et tuiles en verre teinté. |
| R5 | L'IA remplaçait des joueurs en pleine action. | Seulement à l'arrêt du jeu. |
| R6 | Un ballon à faible vitesse roulait très longtemps (frottement seulement proportionnel). | Résistance au roulement constante. |
| R7 | Les projecteurs n'existaient que la nuit, comme posés pour l'occasion. | Pylônes permanents, allumés la nuit. |

## Budget PSP

- **Liste d'affichage** : pic mesuré de 444 Ko par image, stade plein, sur 1 024 Ko disponibles.
  `scene-preview.sh vite` l'affiche.
- **Sommets** :
  - public : un seul appel de dessin par tribune ;
  - ombres portées : une seconde passe sur le squelette, sans éclairage ni texture ;
  - arrière-plans : quelques centaines de sommets, sans écriture de profondeur.
- **À surveiller dans PPSSPP** : le nombre d'images par seconde affiché, en 6v6, stade plein et de
  nuit (deux ombres par joueur).
