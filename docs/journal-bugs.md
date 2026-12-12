# Journal des bugs (§16)

| # | Version | Description | Cause | Correction | État |
|---|---|---|---|---|---|
| 1 | 0.01 | HUD invisible dans PPSSPP | PPSSPP ignore les écritures CPU dans le framebuffer (pspDebugScreen) | texte rendu par le GPU (police 8×8 en texture) | corrigé (0.02) |
| 2 | 0.01 | Marqueur du joueur jaune au lieu de cyan | couleurs GU au format ABGR | macro `RGBA` | corrigé (0.02) |
| 3 | 0.02 | IA bloquée au milieu (tacles en ping-pong, passes en arrière) | tacle qui renvoie le ballon, taux de tacle trop élevé | le tacle gagne le ballon, taux réduit, passes selon le gain de terrain | corrigé (0.02) |
| 4 | 0.02 | Le gardien relançait trop vite | minuterie décrémentée deux fois | une seule décrémentation | corrigé (0.02) |
| 5 | 0.02 | Trop de buts en 2v2 | portée de tir non adaptée aux petits terrains | portée proportionnelle, dispersion plus forte au petit poteau | corrigé (0.03) |
| 6 | 1.0 | Joueur poussé hors du terrain par une collision | les collisions étaient résolues après le recadrage | recadrage après les collisions | corrigé (1.0, trouvé par `sim_test`) |
| 7 | 1.0 | Arrêts du gardien comptés deux fois | double incrément | un seul incrément, uniquement sur tir adverse | corrigé (1.0) |
| 8 | 1.0 | Décalages d'entiers signés dans la macro de couleur | `255 << 24` en `int` | conversion en `unsigned` | corrigé (1.0, trouvé par UBSan) |
| 9 | 1.0 | Textes qui dépassaient l'écran (commandes, clavier, carrière) | lignes trop longues | textes raccourcis, vérification automatique dans `ui_smoke_test` | corrigé (1.0) |
| 10 | 1.0 | « Could not find executable » dans PPSSPP 1.20.4 | le zip contenait `PSP/GAME/...` ; décompressé dans `PSP/GAME`, le jeu se retrouvait dans un dossier imbriqué | le zip ne contient plus qu'un dossier `DekiFootballStreet/` à mettre dans `PSP/GAME` | corrigé |
| 11 | 1.0 | Animations « éclatées » : joueurs en boîtes séparées | modèle en cubes sans articulations | vrais modèles 3D articulés (squelette, maillages arrondis, éclairage) et animations de course, frappe, tacle, plongeon, célébrations | corrigé (1.1), à valider dans PPSSPP |
| 12 | 1.1 | Pied sous le sol pendant le tacle et le plongeon | angles des articulations | angles corrigés, contrôle automatique dans `anim_test` | corrigé (1.1, trouvé par `anim_test`) |
| 13 | 1.2 | Les gardiens plongeaient aussi sur les passes et comptaient deux fois dans le test | détection trop large, seuil du test | plongeon seulement sur un tir adverse | corrigé (1.2, trouvé par `sim_test`) |
| 14 | 1.2 | Pied qui traversait le sol quand le gardien se relève | interpolation des angles | le bassin remonte avant que le corps se redresse | corrigé (1.2, trouvé par `anim_test`) |
| 15 | 1.3 | Le défilement du bandeau d'astuces espaçait les lettres de 8 px | ancien pas fixe de la police 8×8 | avance réelle de chaque glyphe | corrigé (1.3, vu sur les captures) |
| 16 | 1.3 | Les captures PC étaient mises en pause au lieu de quitter le match | menu de pause parcouru trop loin | 4 appuis vers le bas | corrigé (outil de capture) |
| 17 | 1.3 | Gardiens trop faibles : une prise ratée laissait le ballon continuer dans le but | le ballon était seulement ralenti | parades qui sortent du cadre, au-dessus ou devant le gardien ; test automatique | corrigé (2.0) |
| 18 | 1.3 | Ballon trop rapide renvoyé vers le tireur | vitesse inversée à la réception | déviation aléatoire, sans retour en arrière | corrigé (2.0) |
| 19 | 2.0 (dév.) | Beaucoup de buts juste après une relance du gardien | attaquants collés au gardien qui interceptaient la relance | les adversaires s'écartent de 5,5 m, relance plus tendue | corrigé (trouvé par mesure des buts) |
| 20 | 2.0 (dév.) | Tirs enroulés qui partaient du mauvais côté | sens de rotation de l'effet inversé | même convention de rotation partout | corrigé (trouvé par mesure des tirs) |
| 21 | 2.0 (dév.) | Gardien qui courait au-devant des tirs aériens | la sortie sur les centres se déclenchait aussi sur les tirs | sortie aérienne seulement hors tir | corrigé |
| 22 | 2.0 (dév.) | Joueur hors du terrain à la fin d'une remise en jeu | positions de remise en jeu non recadrées | recadrage, exclus laissés au bord | corrigé (trouvé par `sim_test`) |
| 23 | 2.0 | Sur coup franc, le tireur conduisait le ballon (joueur humain et IA) | après la remise en jeu, le tireur humain reprenait le jeu normal ; aucune action IA pour un coup franc de joueur de champ | mode « balle arrêtée » : ballon immobile, le tireur vise et joue (passe, lob, tir), l'IA frappe ou passe ; test automatique | corrigé (2.1, signalé par le testeur) |
| 24 | 2.0 | Touche jouée au pied, penalty et coup d'envoi conduits | même cause | touche à deux mains, penalty tir seul, coup d'envoi en passe | corrigé (2.1) |
| 25 | 2.0 | Tirs au but invisibles (tirage au sort) | séance simulée | séance jouée, panneau des tirs | corrigé (2.1) |
| 26 | 2.1 (dév.) | Penalties presque tous arrêtés (41 % de réussite) | le gardien lisait la frappe et couvrait tout le côté choisi | choix du côté avec risque de partir trop tard ; 69 % de réussite mesurés | corrigé (trouvé par `sim_test`) |
| 27 | 2.1 | Le ballon tournait toujours autour du même axe, même en roulant de côté | rotation calculée comme un angle unique sur l'axe X | orientation 3D intégrée selon la vitesse réelle (roulement + effet) | corrigé (2.2) |
| 28 | 2.1 | À faible framerate, ballon qui traversait joueurs et poteaux, contacts manqués | simulation avancée d'un seul `dt` variable | pas fixe de 1/60 s au plus, jusqu'à 6 pas par image ; test à 20 i/s | corrigé (2.2) |
| 29 | 2.1 | Classement de carrière lu hors bornes avec une sauvegarde corrompue (nombre d'équipes < 2) | tableau d'ordre non initialisé | bornes vérifiées, tableau initialisé | corrigé (2.2, trouvé par clang-tidy) |
| 30 | 3.0 (dév.) | Des clubs montaient de plusieurs divisions en une saison | montées appliquées division par division pendant le calcul des classements | tous les classements calculés avant d'appliquer les montées | corrigé (trouvé par `career_test`) |
| 31 | 3.0 (dév.) | Monde qui s'appauvrissait puis s'enrichissait sur 30 saisons | progression, potentiel et jeunes mal réglés | courbes d'âge et de potentiel réglées ; moyennes des divisions stables sur 30 saisons | corrigé (test d'équilibrage) |
| 32 | 3.0 (dév.) | Relecture d'une carrière : places vides de prospects remplies d'attributs à 50 | la validation corrigeait aussi les joueurs vides | joueurs sans nom remis à zéro | corrigé (trouvé par `unit_test`) |
| 33 | 3.0 (dév.) | Menu des emplacements lu hors bornes en revenant du menu principal | curseur hérité de l'écran précédent | curseur borné à chaque écran de carrière | corrigé (trouvé par ASan dans `ui_smoke_test`) |
| 34 | 3.0 (dév.) | Colonnes des classements et listes décalées | alignement par espaces avec une police proportionnelle | colonnes placées au pixel, nombres alignés à droite | corrigé (vu sur les captures) |
| 35 | 3.1 (dév.) | Coupe dorée avec des reflets verts, bouclier creux | éclaircissement des couleurs sans plafond (débordement des composantes) ; disque dessiné comme un tube ouvert | éclaircissement borné, disque plein en deux cônes plats, fond de coupe | corrigé (vu sur les captures) |
| 36 | 3.1 (dév.) | Textes des bandeaux tele dessinés hors de l'écran pendant leur entrée | glissement depuis l'extérieur de l'écran | glissements courts, bandeau masqué tant qu'il est presque transparent | corrigé (trouvé par `ui_smoke_test`) |
| 37 | 3.1 (dév.) | Commentaire plus large que son bandeau avec un nom de club très long | nom complet dans les phrases de contexte | abréviation du club si le nom est trop long | corrigé (trouvé par `ui_smoke_test`) |
| 38 | 4.0 (dév.) | Gardien crédité d'un but contre son camp après qu'un adversaire a amorti le ballon de la poitrine | l'amorti de la poitrine ne changeait pas le dernier joueur à avoir touché le ballon | l'amorti compte comme une touche du joueur | corrigé (trouvé par `sim_test`) |
| 39 | 4.0 (dév.) | En duo, les deux humains finissaient sur le même joueur | le changement automatique (et celui après un carton rouge) ignorait le second humain | le second humain est exclu des candidats | corrigé (trouvé par `sim_test`) |
| 40 | 4.0 (dév.) | Environ 25 % de buts en plus avec l'IA tactique | contre-attaques déclenchées trop souvent, projection trop forte | contre seulement si les deux tiers des adversaires sont devant le ballon, depuis son camp ; poussée réduite | corrigé (moyennes de buts revenues à celles de la 3.1) |
| 41 | 4.0 (dév.) | Effets de pluie à peine visibles | voile et gouttes trop transparents | gouttes plus nombreuses, plus longues et plus opaques | corrigé (vu sur les captures) |
| 42 | 4.0 | Rond maintenu (pressing d'un coéquipier) sans effet | demande effacée à chaque image et posée après la mise à jour des coéquipiers | demande rangée dans le match et appliquée à l'image suivante | corrigé (4.1, audit) |
| 43 | 4.0 | Passes réussies : environ 30 % ; ballon sans propriétaire la moitié du temps | interception tirée à chaque image ; ballon qui s'éloigne capté par l'adversaire collé au passeur ; lignes de passe ignorées | un essai par défenseur, lecture des lignes de passe, receveur au-devant du ballon | corrigé (4.1, mesuré par `gameplay_stats`) |
| 44 | 4.0 | Sprint balle au pied imbattable, même en Légende | l'IA ne sprintait jamais | sprint de l'IA payé en endurance, sprint balle au pied un peu plus lent | corrigé (4.1, bot « fonceur ») |
| 45 | 4.0 | Tirs cadrés surestimés (jusqu'à 96 %) | décidés au départ du tir | comptés sur but ou arrêt | corrigé (4.1) |
| 46 | 4.0 | Face-à-face : la difficulté avantageait le joueur 2 | difficulté toujours appliquée à l'équipe 1 | neutre entre deux humains | corrigé (4.1) |
| 47 | 4.0 | Après un but, un humain pouvait reprendre le gardien ou un joueur exclu | numéros codés en dur | joueur de champ actif choisi | corrigé (4.1, `sim_test`) |
| 48 | 4.0 | Presque toutes les fautes classées « par derrière » | orientation comparée au lieu des positions | tacleur dans le dos du porteur | corrigé (4.1) |
| 49 | 5.0 (dév.) | Caméra télé beaucoup trop zoomée au coup d'envoi | distance de référence du zoom calculée avec un facteur 0,49 en trop | référence = distance réelle au centre du terrain | corrigé (vu sur les captures) |
| 50 | 5.0 (dév.) | Ombres de nuit trois fois trop longues | projecteurs supposés à 9,5 m de haut | pylônes de 16 m, ombre bornée | corrigé (vu sur les captures) |
| 51 | 5.0 (dév.) | Supporters qui semblaient flotter au-dessus des virages pendant la ola | soulèvement trop fort (22 cm en plus de la position debout) | 12 cm | corrigé (vu sur les captures) |
| 52 | 4.1 | L'IA remplaçait un joueur en pleine action | remplacements vérifiés toutes les 4 s, sans condition de jeu | seulement sur balle arrêtée ou ballon dans les mains du gardien | corrigé (5.0) |
| 53 | 4.1 | Fond des menus presque invisible | voile à 75 % et tuiles opaques | voile en dégradé, tuiles en verre | corrigé (5.0) |
| 54 | 4.1 | Sur un but, tout le public sautait, même les supporters de l'équipe qui encaisse | texture de public animée en bloc | supporters 3D par équipe | corrigé (5.0) |
| 55 | 5.0 | Outil de captures de l'interface (`ui-preview.sh`) qui ne compilait plus | fonction `render_set_flyover` ajoutée en 5.0 sans équivalent dans l'outil | fonction vide ajoutée à l'outil | corrigé (6.0) |
| 56 | 5.0 | Dans l'écran Commandes, les libellés longs (« X maintenu / Carré maintenu ») chevauchaient leur description | colonne des descriptions trop proche | colonne décalée de 14 pixels | corrigé (vu sur les captures 6.0) |
| 57 | 6.0 (dév.) | Visée manuelle « à côté » restait cadrée sur les petits buts | dépassement proportionnel à la demi-largeur utile (0,32 m) | dépassement proportionnel à la largeur réelle du but | corrigé (trouvé par `sim_test`) |
| 58 | 7.0 (dév.) | Pied sous la pelouse au plus bas du ciseau | bassin abaissé de 45 % pendant la chute | 30 % | corrigé (trouvé par `anim_test`) |
| 59 | 7.0 (dév.) | Budget de sommets des maillages dépassé (4 380 sur 4 000) | 7 maillages de coiffures en plus | subdivisions réduites (4 062), seuil du test porté à 4 500 : la réserve est de 9 000 sommets et un joueur ne dessine qu'une coiffure | corrigé |
| 60 | 7.0 (dév.) | Lecture de mémoire libérée en affichant le bandeau « Succès débloqué » | `toast()` garde le pointeur du texte, qui était sur la pile | texte dans un tampon statique | corrigé (trouvé par ASan dans `ui_smoke_test`) |
| 61 | 7.0 (dév.) | Compilation impossible du menu des modes | `CUP_ROUNDS` déjà défini par la coupe de la carrière | constantes de la coupe des clubs préfixées `CLUBCUP_` | corrigé |
| 62 | 7.0 (dév.) | Ralenti « vue du gardien » qui filmait le dos du gardien | caméra au centre de la ligne de but, sur l'axe ballon-but | caméra décalée d'un poteau, à l'opposé du ballon | corrigé (vu sur les captures) |
| 63 | 7.0 (dév.) | Ligne « Retour » des Options qui touchait l'aide en bas de l'écran | une ligne de plus (Ballon) | lignes espacées de 10 pixels au lieu de 11 | corrigé (vu sur les captures) |
| 64 | 7.0 | Pas d'engagement au centre à la mi-temps | pas de mi-temps dans le match | mi-temps à la moitié du temps, engagement pour l'autre équipe | corrigé (8.0, `sim_test`) |
| 65 | 7.0 | Passes qui n'arrivent pas, pas de tap-in | receveur humain immobile stick au neutre ; pas de reprise au sol | receveur qui vient au ballon, jeu en une touche | corrigé (8.0, `sim_test`) |
| 66 | 7.0 | Le receveur d'un corner ou d'une touche tacle au lieu de frapper | Carré sans ballon = tacle, toujours | Carré / X / Rond = reprise, remise, lob quand le ballon vient d'un coéquipier | corrigé (8.0) |
| 67 | 7.0 | Relances du gardien risquées, défenseurs collés au gardien | relance vers le plus proche ; aucun placement de relance | relance sur un côté ou dégagement long ; bloc qui s'écarte | corrigé (8.0, `sim_test`) |
| 68 | 7.0 | Gardien non dirigeable ballon en main | gardien toujours IA | le joueur prend la main du gardien (lancer, passe longue, dégagement) | corrigé (8.0, `sim_test`) |
| 69 | 7.0 | Hors-jeu sifflé sur corner, touche et six mètres | règle appliquée à toutes les passes | exception pour ces remises en jeu | corrigé (8.0, audit) |
| 70 | 7.0 | Après un centre, on garde le centreur | pas de changement de joueur sur `try_cross` | main au joueur visé | corrigé (8.0, audit) |
| 71 | 7.0 | Passe en retrait prise à la main par le gardien | aucune règle | jouée au pied en une touche | corrigé (8.0, audit) |
| 72 | 7.0 | Plus de buts que de tirs cadrés | but cadré seulement si le tir était encore « vivant » | tout but compte comme cadré | corrigé (8.0, `gameplay_stats`) |
| 73 | 7.0 | Options : lignes qui se chevauchent | 20 lignes à 10 pixels pour une police de 12 | liste défilante à 15 pixels | corrigé (8.0, vu sur les captures) |
| 74 | 8.0 (dév.) | Tresses plaquées qui couvraient les yeux | bandes centrées à hauteur des yeux | bandes relevées au-dessus des sourcils | corrigé (vu sur l'aperçu `preview` vue 3) |
| 75 | 8.0 | Beaucoup de passes perdues, même entre bons joueurs | erreur d'angle presque uniforme, puissance fixe, interceptions répétées à chaque image | erreur selon la qualité, dosage selon le frottement, un essai d'interception par défenseur | corrigé (9.0, `pass-quality.sh`) |
| 76 | 8.0 | Animation « robot », gestes qui sautent | poses recalculées sans mémoire | fondu inertiel, marche, foulée revue | corrigé (9.0, `anim_test`) |
| 77 | 9.0 (dév.) | Annonce du temps additionnel tronquée | message trop long pour le tampon | message raccourci | corrigé (compilation stricte) |
| 78 | 9.0 (dév.) | Lecture de mémoire hors portée au refus d'une prolongation | bandeau pointant vers un texte sur la pile | texte copié | corrigé (ASan) |
| 79 | 9.0 (dév.) | Rapport adverse transparent sur l'avant-match | fenêtre sans fond opaque | fond opaque | corrigé (vu sur les captures) |
| 80 | 9.0 | Trop de cartons (une faute sur trois), rouges au hasard | barème de cartons trop sévère | barème revu, rouge réservé aux occasions de but manifestes et aux fautes graves | corrigé (9.1, `gameplay-stats.sh`) |
| 81 | 9.0 | Avantage définitif même si l'équipe perdait le ballon aussitôt | aucune attente de l'arbitre | retour à la faute dans les 3 s | corrigé (9.1, `sim_test`) |
| 82 | 9.1 (dév.) | Aperçu des animations : joueurs en léger déséquilibre | état de chute à 0 au lieu de -1 dans l'outil | initialisé à « aucun » | corrigé (vu sur l'aperçu `preview` vue 5) |
| 83 | 9.1 | Précision des passes supérieure à 100 % dans le détail du résultat | passe aérienne amortie comptée deux fois ; remises de la tête et relances longues non comptées comme tentées | comptage corrigé | corrigé (10.0, `test_stats_consistency`, vu sur les captures) |
| 84 | 11.0 (dév.) | Passes réussies sous 70 % après l'arrivée de la défense qui coupe les lignes | dégagements de la tête comptés comme passes ; relances longues du gardien vers un coéquipier marqué | seules les remises vers un coéquipier comptent ; relance vers le coéquipier libre | corrigé (`sim_test`, `gameplay-stats.sh`) |
| 85 | 11.0 (dév.) | Gardien crédité d'un but contre son camp | il touchait un tir déjà rentré | but attribué au tireur | corrigé (`sim_test`, graine 8) |
| 86 | 11.0 (dév.) | Écran Ambitions et coach : dernière ligne du Ballon d'Or sous l'aide | ligne du concurrent ajoutée | record et trophées remontés à côté du titre | corrigé (vu sur les captures) |
| 87 | 12.0 (dév.) | Bras, jambes et cou presque noirs | îlots UV MakeHuman dispersés dans l'atlas du corps entier : la plupart des texels restaient vides | UV refaites par pièce (cylindrique pour la tête, compactes ailleurs), texels vides comblés | corrigé (galerie `scene-preview joueurs`) |
| 88 | 12.0 (dév.) | Plaques grises sur la peau | l'occlusion ambiante voyait la pièce basse définition comme obstacle | pièce basse définition invisible aux rayons, objets voisins exclus | corrigé (textures décodées) |
| 89 | 12.0 (dév.) | Lèvres sur le nez, sourcils sur le menton | v des UV Blender part du bas, la PSP du haut ; repère de la bouche MakeHuman sous le nez | v inversé pour les textures cuites ; lèvres recalées de 3 cm | corrigé (galerie) |
| 90 | 12.0 (dév.) | Avertissement d'analyse : apparence nulle dans `skin_draw` | seul le dessin de l'ombre s'en passe | garde explicite | corrigé (`lint.sh`) |

Listes complètes des incohérences relevées et corrigées : [`audit-incoherences.md`](audit-incoherences.md) (2.1), [`audit-gameplay-4.1.md`](audit-gameplay-4.1.md) (4.1) [`refonte-5.0.md`](refonte-5.0.md) (5.0) [`competitif-6.0.md`](competitif-6.0.md) (6.0), [`version-7.0.md`](version-7.0.md) (7.0) et [`version-8.0.md`](version-8.0.md) (8.0).

## Signaler un bug

Indiquer : version du jeu (écran Crédits), version de PPSSPP, appareil, fps affiché, écran concerné,
étapes pour reproduire, capture d'écran si possible.
