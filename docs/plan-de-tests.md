# Plan de tests (§16)

## 1. Tests automatiques (PC et intégration continue)

`./scripts/test.sh` — doit afficher `OK` pour les six suites. `./scripts/gameplay-stats.sh` donne les mesures de gameplay (buts, tirs cadrés, passes réussies, fautes, sprint, humain simulé contre chaque difficulté) : voir [`audit-gameplay-4.1.md`](audit-gameplay-4.1.md).

| Suite | Vérifie |
|---|---|
| `sim_test` | 4.1 : plus de 70 % de passes réussies, tirs cadrés cohérents, sprint de l'IA, pressing demandé par le joueur, égalité en face-à-face, joueurs humains réattribués après un but ; plongeons des gardiens ; aucune parade dans son propre but ; poteaux ; tir placé enroulé, piqué, visée au stick ; cartons et exclusions temporaires (l'exclu ne touche plus le ballon, puis revient) ; une-deux et changement de joueur directionnel ; gestes selon la direction ; tir chargé (jauge) ; modes de changement de joueur (manuel, semi-assisté, assisté, L vers le candidat) ; 80 matchs IA contre IA (2v2 à 6v6, deux types de buts) sans valeur invalide ni sortie de terrain ; tir humain face au but ; engagement après un but ; clubs des 5 niveaux avec sorties, fautes et remplacements ; touche, renvoi, corner ; élimination directe (toujours un vainqueur, but en or, tirs au but) ; règles des remplacements ; penalty sur faute dans la surface |
| `career_test` | monde persistant : structure de la saison, carrière invaincue jusqu'à l'élite (5 championnats, 5 coupes), relégation et limogeage ; marché (recherche, contre-proposition, refus, agent libre, mercato fermé, installations, recruteur, vente, échanges) ; tous les événements et leurs choix ; carrière joueur jusqu'à la retraite et reconversion ; conversion des sauvegardes v1 ; équilibrage 3 × 20 saisons (champions variés, argent borné, âge moyen stable, note max ≤ 92) |
| `unit_test` | options (v1 à v7), clubs et carrières : relecture identique, corruption, troncature, version future, valeurs incohérentes ; synthétiseur sans saturation, chants de tribune et musique de match audibles |
| `net_test` | manette partagée (appui bref = passe, appui long = tir chargé, tacle, directions du J2, sprint) ; paquets de commandes ; lockstep sur boucle locale avec 0 %, 25 % et 40 % de pertes et du retard : les deux consoles jouent exactement le même match, identique à une simulation de référence ; détection d'une désynchronisation ; abandon vu par l'autre console ; tournoi (200 tournois : 3 matchs de poule par équipe, un champion), roi du terrain, défis du jour (même jour = mêmes défis, tous les types tirés) |
| `anim_test` | 546 poses (course, frappe des deux pieds, tête, volée, piqué, tacle debout et glissé, déséquilibre, jockey, inclinaison, gestes, protection, gardien, plongeon des deux côtés, poing, sortie, relance, 4 célébrations) : matrices finies, os sans déformation, tête à hauteur normale, pieds au-dessus du sol ; maillages valides ; budget de sommets |
| `ui_smoke_test` | parcours de tous les écrans : éditeur et clavier, exhibition avec club créé et remplacement, tutoriel, carrière équipe (emplacements, tous les écrans du tableau de bord, 2 saisons jouées / simulées, limogeage, remplacement d'une carrière, cérémonie du trophée), carrière joueur (atelier joué, matchs, progression, retraite, devenir entraîneur) ; modes de jeu (match à deux face à face et duo joués avec la manette partagée, salle d'attente ad hoc, tournoi complet, roi du terrain, défi du jour, match à thème) ; aucun texte hors écran ; AddressSanitizer et UBSan |

## 2. Tests dans PPSSPP (à faire par le testeur, version 6.0)

Cocher et reporter les anomalies dans `docs/journal-bugs.md` (version PPSSPP, appareil, fps).

### Démarrage et menus
- [ ] Icône et image de fond du jeu visibles dans la liste des jeux PPSSPP
- [ ] Menu principal : 9 tuiles (dont « Modes de jeu »), musique, match de démonstration derrière
- [ ] Options : volumes, fps, caméra (distance, hauteur, réactivité), préréglage A/B ; conservées après redémarrage
- [ ] Commandes : changement de préréglage avec Gauche/Droite

### Nouveautés 6.0 (version compétitive)
- [ ] Préréglage A par défaut. Avec le ballon : X passe, Carré tir chargé, Rond centre, Triangle passe en profondeur, L + Triangle lobée, L bref + stick geste, R + L bref sombrero, R sprint
- [ ] L + R balle au pied : le joueur s'arrête net, une frappe en charge est annulée
- [ ] Sans le ballon : X maintenu, le joueur va au contact puis temporise ; Carré tacle debout ; Rond tacle glissé ; Carré maintenu, un coéquipier presse ; Triangle maintenu, le gardien sort sur le porteur
- [ ] L sans le ballon : changement de joueur ; carrière joueur : bulle « Passe ! »
- [ ] Après un but : L bref change la célébration
- [ ] Préréglage B : ancienne disposition ; écran Commandes à jour pour A et B ; rappels de balles arrêtées (corner : Rond centre en A)
- [ ] Divisions : choix du club, tableau (barre de points, seuils de maintien et de montée, carrés V/N/D, prochain adversaire), match, retour au tableau avec le total à jour
- [ ] Divisions : abandon par la pause, défaite 0-3 ; Triangle refusé en cours de saison
- [ ] Divisions : montée ou titre, cérémonie du trophée puis nouvelle saison dans la division supérieure ; conservé après redémarrage
- [ ] Tirs au but : la séance démarre directement, résultat et Rejouer
- [ ] Entraînement libre : chrono figé, adversaires immobiles, gardien actif ; sortie par la pause
- [ ] Options Passes : semi-assistées, une passe hors de l'axe part dans le vide ; manuelles, le ballon suit exactement le stick
- [ ] Options Visée des tirs manuelle : un tir visé large sort du cadre
- [ ] Ad hoc entre une 5.0 et une 6.0 : la connexion ne se fait pas (versions différentes) ; entre deux 6.0 : toutes les commandes passent
- [ ] Crédits : « version 6.0 »

### Nouveautés 5.0 (vraie 3D, stade, réalisme)
- [ ] Caméra : quand le jeu va vers un but, la caméra pivote (la tribune et les virages défilent en perspective) et zoome ; elle tremble sur un but ou un poteau
- [ ] Ombres : la silhouette des joueurs au sol suit leurs gestes (course, tacle, plongeon) ; deux ombres par joueur de nuit (synthétique, soirée) ; pas de zone plus sombre là où deux ombres se croisent
- [ ] Tribune à gradins et toit ; virages derrière les buts avec Public normal ou plein ; aucun virage avec Public clairsemé
- [ ] Supporters : couleurs des deux équipes ; debout sur une occasion ; ola de temps en temps ; sur un but, seuls les supporters de l'équipe qui marque sautent avec l'écharpe
- [ ] Pylônes aux quatre coins ; la nuit, lampes allumées avec halo
- [ ] Brouillard : immeubles et collines lointains un peu voilés, davantage sous la pluie et dans la poussière
- [ ] Terrain plus usé devant les buts et au rond central
- [ ] Menus : stade survolé derrière les tuiles, tuiles en verre, entrée en cascade au retour au menu, reflet sur la tuile choisie
- [ ] Ballon : une longue frappe ralentit en fin de course ; un ballon qui roule finit par s'arrêter
- [ ] Remplacements de l'IA : jamais en pleine action (seulement sur balle arrêtée ou ballon dans les mains du gardien)
- [ ] fps affiché en 6v6, stade plein, de nuit : noter la valeur dans le journal des bugs
- [ ] Crédits : « version 5.0 »

### Nouveautés 4.1 (gameplay)
- [ ] L'IA fait des passes qui arrivent (moins de ballons perdus dans les pieds adverses) ; ses receveurs viennent au-devant du ballon
- [ ] En sprintant balle au pied, on n'est plus intouchable : l'IA sprinte aussi, la touche de balle s'allonge, et un défenseur se place entre vous et le but
- [ ] Rond maintenu en défense : un coéquipier part presser le porteur
- [ ] Un défenseur IA pressé dans son camp remet parfois au gardien, qui relance
- [ ] Fautes : surtout les tacles par derrière ; environ 2 par match
- [ ] Match à deux face à face en Légende : aucun camp avantagé
- [ ] Statistiques de fin de match : les tirs cadrés sont plausibles (environ la moitié des tirs)

### Nouveautés 4.0
- [ ] Match à deux, face à face : J1 (stick + L, anneau cyan) et J2 (boutons + R, anneau orange) jouent chacun leur équipe ; appui bref = passe, appui long = tir chargé (jauge « J2 » pour le second), tacle sans ballon ; sprint
- [ ] Match à deux, duo : les deux joueurs dans la même équipe, jamais sur le même joueur ; changement de joueur automatique
- [ ] Ad hoc (deux PSP ou deux PPSSPP avec réseau ad hoc) : « Créer » d'un côté, « Rejoindre » de l'autre ; le match démarre avec les réglages de l'hôte ; les deux écrans restent identiques jusqu'au bout (score, positions) ; START → « Quitter le match ? » ; couper le Wi-Fi d'une console → « Liaison perdue » après ~5 s
- [ ] Tournoi : 3 journées de poule (tableaux à jour, résultats des autres matchs), demi-finale et finale (soirée) ; victoire → cérémonie du trophée ; élimination → la suite se simule ; Triangle abandonne
- [ ] Roi du terrain : victoire → série +1 et challenger plus fort ; défaite → « Détrôné » ; record conservé après redémarrage
- [ ] Défis du jour : 3 défis, changent le lendemain ; remontada commence menée ; étoile gagnée une seule fois par défi
- [ ] Match à thème : sans gardien, but de loin = 2 points, mort subite (premier but gagne), ballon fou
- [ ] Météo : pluie (traits de pluie, sol sombre, ballon qui file), poussière (brume ocre), soirée (ciel couchant, projecteurs) ; aussi en exhibition (ligne « Météo »)
- [ ] IA : contre-attaques, pressing haut, bloc bas quand elle mène ; « Avantage ! » ; jaune au cumul de fautes ; niveau Légende
- [ ] Ambiance : claps et « o-lé » des tribunes, musique de match (désactivable), 4 décors de stade, public clairsemé / plein (supporters derrière les buts), couleur des banderoles ; conservés après redémarrage

### Nouveautés 3.1 (présentation télé)
- [ ] Avant-match : survol, entrée des joueurs, alignement, compositions des deux équipes ; X passe ; START met en pause puis reprend la séquence
- [ ] Titre de l'avant-match en carrière : journée / tour de coupe ; « Derby » contre le rival
- [ ] Pas d'avant-match au tutoriel, à l'atelier, ni pour une entrée à la mi-temps
- [ ] Mi-temps (au milieu du chrono) puis fin du match : score, buteurs, barres de statistiques ; X reprend / continue
- [ ] Ralenti : nom de l'angle affiché, Gauche/Droite change d'angle, second passage automatique, X passe
- [ ] Bandeau de but après la reprise : minute, buteur, « doublé » / « coup du chapeau »
- [ ] Commentaire : égalisation, avantage, phrases d'ambiance quand il ne se passe rien, « Plus qu'une minute », « Dernières secondes »
- [ ] Fin de saison gagnée (titre ou coupe) : cérémonie du trophée, puis bilan ; une seule fois par saison
- [ ] Options > Présentation télé = Non : aucune séquence, ni cérémonie ; conservé après redémarrage
- [ ] Menus : volet animé entre les écrans, pas de ralentissement visible
- [ ] fps pendant l'avant-match et la cérémonie (confettis) sur PSP / PPSSPP

### Nouveautés 3.0 (carrières)
- [ ] Emplacements : créer 2 carrières dans le même mode, continuer chacune, remplacer (Triangle ×2), effacer (Carré ×2)
- [ ] Ancienne sauvegarde 2.x : la carrière est retrouvée (convertie) dans l'emplacement 1
- [ ] Tableau de bord : prochain match, classement, forme, jauges ; un événement s'affiche et son choix a un effet visible (moral, argent, message)
- [ ] Avant-match → Jouer : composition respectée (blessés et suspendus absents du banc), tireurs désignés frappent les balles arrêtées, dispositif visible sur le terrain
- [ ] Avant-match → Simuler : résumé des buts et cartons, classement mis à jour
- [ ] Pause > Tactique (carrière équipe) : X change la mentalité (le bloc avance/recule), Gauche/Droite le style
- [ ] Transferts : filtre par poste, abordables/tous, contre-proposition puis signature ; mercato fermé hors fenêtres
- [ ] Offres reçues pour un joueur : vente, argent crédité, joueur remplacé
- [ ] Club : amélioration d'une installation et d'un staff, recettes et dépenses cohérentes
- [ ] Recruteur : rapport après 1-2 semaines, signature d'un prospect en réserve ; jeunes du centre en fin de saison
- [ ] Fin de saison : bilan, récompenses, montée / descente, saison suivante (joueurs vieillis, nouveaux jeunes)
- [ ] Limogeage (objectif raté, président < 15) : offres d'emploi, nouveau club
- [ ] Carrière joueur : remplaçant = entrée à la mi-temps (score de la 1re mi-temps affiché), note en direct, bulle « Passe ! » avec L
- [ ] Objectifs de match réussis / manqués dans l'après-match, confiance et statut qui évoluent
- [ ] Atelier d'entraînement : 3 contre 3, 90 s, résultat et XP ; un seul par semaine
- [ ] Traits spéciaux achetés : effet perceptible (ex. Fusée plus rapide, Finisseur plus précis)
- [ ] Boutique, offres de clubs en fin de saison (transfert, prêt, prolongation), sélection nationale
- [ ] Retraite (âge ≥ 33) : écran de légende, « Devenir entraîneur »
- [ ] Crédits : « version 3.0 »

### Nouveautés 2.2 (moteur, modélisation)
- [ ] Ballon : pentagones noirs et hexagones blancs visibles ; il roule dans le sens de sa course (y compris en diagonale) et tourne sur lui-même sur un tir enroulé
- [ ] Joueurs : mollets et genoux visibles, menton sur les visages ; pas de pièce qui « flotte »
- [ ] Si les fps chutent (6v6, effets) : le jeu ralentit visuellement mais le match reste cohérent (pas de ballon qui traverse un joueur ou un poteau)
- [ ] Relever les fps moyens par format (2v2, 4v4, 6v6) et par version de PPSSPP dans `docs/installation.md`

### Nouveautés 2.1 (balles arrêtées, tirs au but)
- [ ] Coup franc : le ballon ne bouge pas tant qu'on ne le frappe pas ; le stick fait tourner le tireur autour du ballon (chevrons au sol) ; X passe, Rond lobée, Carré tir (R enroulé, L piqué)
- [ ] Coup franc près du but : mur de 2 ou 3 adversaires à distance ; l'IA tire ses coups francs (enroulés) ou passe, sans jamais conduire
- [ ] Touche : ballon tenu à deux mains au-dessus de la tête, lancer à la main ; pas de tir possible
- [ ] Corner : passe courte, centre (R + Rond) ou tir ; penalty : visée et tir uniquement
- [ ] Penalty adverse : stick vers un côté au moment de la frappe = plongeon de votre gardien
- [ ] Coup d'envoi : une passe obligatoire, chacun dans son camp jusque-là
- [ ] Bandeau d'aide des commandes pendant chaque balle arrêtée (préréglages A et B)
- [ ] Coupe ou carrière à élimination : match nul après le but en or = séance de tirs au but jouée (5 tirs puis mort subite), panneau vert/rouge, score affiché sur l'écran de fin
- [ ] Points de penalty et point central tracés ; radar plus petit et translucide

### Nouveautés 2.0 (gameplay)
- [ ] Gardiens : se placent sur l'angle, sortent dans les pieds (face-à-face), captent ou boxent les centres, plongent du bon côté ; une parade ne rentre jamais dans le but ; relance à la main vers un partenaire libre
- [ ] Gardiens moins faibles : on ne marque plus à chaque tir, mais un tir bien placé (près du poteau, enroulé) passe
- [ ] Inertie : virages plus larges en sprint et balle au pied, freinage sur demi-tour, inclinaison du corps
- [ ] Duels d'épaule : un joueur plus costaud fait tituber l'autre ; le porteur peut perdre le ballon
- [ ] Tir : visée au stick au relâchement ; R = tir placé enroulé (courbe visible) ; L = piqué ; poteaux et barre renvoient le ballon (son métallique, clameur)
- [ ] Têtes et reprises de volée sur centre (R + profondeur depuis un couloir), contrôle de la poitrine
- [ ] Tacle debout (Carré) et glissé (R + Carré) ; faute par derrière = carton ; rouge = joueur exclu au bord du terrain avec compteur
- [ ] Interceptions des passes adverses ; jockey (X maintenu sans ballon) ; pressing d'un coéquipier (Rond maintenu)
- [ ] Une-deux (L + X) : vous gardez le passeur, le ballon revient dans votre course
- [ ] Gestes selon le stick : neutre = feinte, avant = crochet de vitesse / petit pont, côté = passement, arrière = roulette, R + geste = sombrero
- [ ] L + direction : sélectionne le coéquipier dans cette direction ; en mode assisté, le contrôle ne saute plus quand vous courez vers le ballon
- [ ] IA : marquage, appels en profondeur, passes dans la course, tirs du côté opposé au gardien
- [ ] Animations : tête, volée, piqué, tacle debout, joueur qui titube, jockey, roulette, sombrero, poing et sortie du gardien, relance à la main ; bouche et bande sur les chaussures
- [ ] Présentation : commentaire en haut à droite, carton brandi, bandeau « COUP D'ENVOI », filet qui se gonfle sur un but, public qui se lève sur les occasions, anneau blanc du prochain joueur, radar avec gardiens dans leur couleur
- [ ] Pause et fin de match : possession, tirs (cadrés), interceptions, cartons
- [ ] Écran Commandes : nouvelles commandes pour les préréglages A et B

### Nouveautés 1.3 (graphismes)
- [ ] Sol : bandes de tonte (synthétique), grain de la latérite, béton, terrain peint ; plus sombre au pied des murets
- [ ] Ciel en dégradé ; synthétique de nuit avec pylônes d'éclairage et double ombre des joueurs
- [ ] Panneaux publicitaires sur les murets (ou sur pieds sans murets), tribune de supporters qui saute après un but
- [ ] Immeubles à fenêtres, palmiers, poteaux ronds et filets à mailles ; rien ne disparaît ni ne clignote quand la caméra bouge
- [ ] Maillots texturés : motif du club (rayures, cerceaux, écharpe, moitiés…), numéro dans le dos, écusson ; motif réglable dans l'éditeur de clubs
- [ ] Textes lisses dans tous les écrans ; interface en dégradés, titres sur bandeaux inclinés
- [ ] Match : tableau de score en haut à gauche, radar en bas (désactivable dans Options), étiquette nom + endurance au-dessus du joueur contrôlé, anneau et flèche au sol
- [ ] But : bandeau aux couleurs de l'équipe, puis ralenti avec caméra TV (X pour passer, désactivable dans Options)
- [ ] Fluidité : 60 fps (sinon noter le fps affiché sur chaque terrain)

### Nouveautés 1.2
- [ ] Menu principal en tuiles : navigation dans les 4 directions, joueur 3D animé dans la fenêtre de droite, bandeau d'astuces
- [ ] Exhibition : fenêtre « face-à-face » (logos, notes, étoiles) qui suit les choix d'équipes
- [ ] Pause : statistiques en direct
- [ ] Plongeons : ras du sol et en lucarne, prise ou parade sur le côté, relevé ; ralenti et bandeau « PARADE ! »
- [ ] Jauge de tir : tir placé (appui bref) et frappe puissante (jauge pleine)
- [ ] Changement de joueur : repère blanc, modes Manuel / Semi-assisté / Assisté dans les Options
- [ ] Traînée derrière le ballon sur les frappes puissantes

### Joueurs en 3D (1.1)
- [ ] Joueurs arrondis et éclairés, sans pièces détachées ; coiffures, bandeau, brassard, gants du gardien
- [ ] Course : bras et jambes en opposition, foulée plus ample au sprint
- [ ] Frappe (jambe armée puis accompagnement), tacle glissé, geste technique, protection
- [ ] Gardien : posture d'attente, ballon tenu, plongeon sur les tirs rapides
- [ ] Célébrations : sauts, avion, glissade à genoux, coéquipiers qui lèvent les bras
- [ ] Ballon rond avec pentagones noirs, qui roule
- [ ] Aperçu du joueur dans l'éditeur

### Match exhibition
- [ ] Choix des équipes (équipe de rue, clubs de la base, club créé), couleurs des maillots
- [ ] Les 4 terrains, dont « Urbain aménagé » (décor d'immeubles, public)
- [ ] Murets : rebonds ; Sorties : touche, corner, renvoi avec replacement
- [ ] Fautes : coup franc, penalty ; tacle par derrière souvent sifflé
- [ ] Passe (X), passe en profondeur (Rond), lobée (R + Rond), tir, crochet, protection (R immobile)
- [ ] Célébration après un but, choix avec Triangle
- [ ] Remplacements depuis la pause, 3 maximum
- [ ] Écran de résultat : notes, homme du match
- [ ] Fluidité : fps ≥ 30 en 6v6 (valeur attendue : 60)

### Tutoriel
- [ ] Les 7 étapes s'enchaînent, message de fin, retour au menu

### Éditeur
- [ ] Créer un club, nom au clavier virtuel (accents), logo, maillots, style
- [ ] Modifier un joueur (apparence visible dans l'aperçu 3D), attributs
- [ ] Club enregistré, retrouvé après redémarrage, utilisable en exhibition et en carrière

### Carrière équipe
- [ ] Nouvelle carrière, choix du club, tableau de bord
- [ ] Match de coupe à égalité : but en or puis tirs au but
- [ ] Classement, effectif (échanges), recrutement, entraînement
- [ ] Sauvegarde : quitter puis « Continuer la carrière »
- [ ] Montée de niveau après un titre ou une 2e place

### Carrière joueur
- [ ] Création de l'avatar (pas de poste de gardien), signature dans un club
- [ ] En match : contrôle verrouillé sur l'avatar, L demande la passe
- [ ] Points d'attribut après les matchs, plafonds, transfert à la montée

### Robustesse
- [ ] Quitter le jeu pendant une sauvegarde puis relancer : la sauvegarde précédente est intacte
- [ ] Mise en veille / reprise de PPSSPP pendant un match

### Version 7.0 (dans PPSSPP)

| # | Vérification | Attendu |
|---|---|---|
| 7.1 | Recevoir une passe en tenant le stick vers le but adverse, puis la même chose avec R | le joueur se tourne vers le stick ; avec R, le ballon part loin devant et le joueur le poursuit |
| 7.2 | L + Rond avec le ballon | bandeau « Appel en profondeur », l'attaquant le plus avancé part dans l'espace |
| 7.3 | Charger un tir (Carré) puis appuyer sur X | la frappe est annulée, feinte de frappe |
| 7.4 | Exhibition 5v5, sorties, hors-jeu Oui : passe à un attaquant derrière la défense | coup de sifflet, coup franc adverse, « Hors-jeu de ... » ; avec les murets, l'option affiche « Oui (sorties, 4v4 et +) » et rien n'est sifflé |
| 7.5 | Centre au second poteau, Carré dos au but puis face au but | retourné puis ciseau, pieds jamais sous la pelouse |
| 7.6 | Éditeur : coiffures et motifs | 10 coiffures ; chevron, damier et épaules sautés tant qu'ils ne sont pas débloqués |
| 7.7 | Divisions : Carré trois fois | classement de 10 clubs, puis buteurs et passeurs, puis retour à la saison ; le dernier match oppose le leader |
| 7.8 | Coupe des clubs jusqu'à la finale | tableau à 16, IA plus dure en demi et en finale, trophée si victoire |
| 7.9 | Gagner un match 5-0 contre l'IA Légende | bandeau « Succès » ; palmarès : Premier succès, Mur de béton, Festival, Tombeur de légendes |
| 7.10 | Options : Ballon, Décor du stade après déblocage | les ballons et le stade débloqués apparaissent, les autres sont sautés |
| 7.11 | Fin de match à 1-1 dans la dernière minute ; mené 0-2 | tambours et « al-lez ! » ; sifflets et public plus calme |
| 7.12 | Écran de résultat, Carré | 12 statistiques comparées, déroulé des buts avec le temps |
| 7.13 | Ralenti après un but : Gauche/Droite | 7 angles, dont aérien, gardien et tournant |
| 7.14 | Charger une sauvegarde 6.0 | Divisions et réglages conservés, statistiques et succès à zéro |

### Version 8.0

| # | Test | Attendu |
|---|---|---|
| 8.1 | Laisser filer un match de 2 min jusqu'à la moitié | coup de sifflet, replacement, engagement au centre pour l'autre équipe, « Mi-temps ! » au commentaire |
| 8.2 | Faire une passe, ne plus toucher au stick | le receveur vient au-devant du ballon |
| 8.3 | Pendant une passe ou un centre vers son attaquant près du but, appuyer sur Carré avant l'arrivée | reprise directe, pas de tacle |
| 8.4 | Même chose avec X puis Rond | remise en une touche, puis lob en une touche |
| 8.5 | Corner pour son équipe | attaquants dans la surface entre les poteaux ; Rond : centre, la main passe au joueur visé |
| 8.6 | Laisser le gardien capter un tir | la main passe au gardien ; les défenseurs s'écartent ; X lancer, Rond passe longue, Carré dégagement ; après 6 s, relance automatique |
| 8.7 | Six mètres pour son équipe | la main au gardien, Carré : long dégagement ; défenseurs écartés sur les côtés |
| 8.8 | Passe en retrait au gardien | il ne la prend pas à la main : il la joue en une touche |
| 8.9 | Hors-jeu activé, corner ou touche vers un joueur seul devant | pas de hors-jeu |
| 8.10 | Éditeur : parcourir les coiffures | 16 coiffures, dont pics méchés, crête teinte, tresses plaquées, queue de cheval, boucles, dessus platine |
| 8.11 | Regarder les joueurs courir et attendre | foulée de sprint marquée, attente vivante ; tailles et carrures variées |
| 8.12 | Options : descendre jusqu'à Retour | la liste défile, barre de défilement, aucune ligne qui se chevauche |
| 8.13 | Naviguer dans un menu | la barre de sélection glisse d'une ligne à l'autre |

### Version 9.0

| # | Test | Attendu |
|---|---|---|
| 9.1 | Match avec deux équipes de bons joueurs, passes courtes | très peu de passes perdues, ballon qui arrive à bonne vitesse |
| 9.2 | Même chose avec des joueurs faibles, sous pression | plus de passes imprécises et de contrôles ratés |
| 9.3 | Passe à mi-hauteur vers un coéquipier | amorti de la poitrine ou de la tête |
| 9.4 | Regarder un joueur passer de la marche au sprint, puis frapper | aucune pose qui saute, foulée fluide |
| 9.5 | Défenseur face à un dribbleur | pas chassés, course à reculons |
| 9.6 | Carrière manager, avant-match : Causerie (gauche/droite), Rapport adverse | réaction de l'adjoint, rapport lisible |
| 9.7 | Laisser un titulaire sur le banc 3 semaines | moral en baisse, demande de transfert, offre reçue, prolongation refusée |
| 9.8 | Carrière joueur, semaine 1 : Ambitions et coach | choix d'une ambition, objectif chiffré, jauge |
| 9.9 | Bureau du coach : trois demandes | réponses, délai de 3 semaines |
| 9.10 | Finir une saison | bilan de l'ambition, Ballon d'Or |
| 9.11 | Charger une sauvegarde de carrière 8.0 | chargée sans perte |

### Version 9.1

| # | Test | Attendu |
|---|---|---|
| 9.12 | Jouer plusieurs matchs avec fautes | cartons nettement moins fréquents qu'en 9.0 |
| 9.13 | Faucher par derrière un attaquant seul face au but | carton rouge, « Occasion de but manifeste annulée » au commentaire |
| 9.14 | Même faute dans la surface, tacle debout | penalty et carton jaune seulement |
| 9.15 | Avantage accordé, puis perdre le ballon tout de suite | l'arbitre revient à la faute |
| 9.16 | Regarder les joueurs sans ballon | la tête suit le ballon ; le porteur lève la tête par moments |
| 9.17 | Passe vers un coéquipier, regarder le receveur | bras écartés, appuis fléchis avant le contrôle |
| 9.18 | Carrière manager, après un match | conférence de presse : question liée au résultat, trois tons, effets affichés |
| 9.19 | Après un nul, ton Ambitieux, puis perdre le match suivant | « Promesse non tenue » au début de la conférence suivante |
| 9.20 | Carrière joueur, rester sur le banc puis répondre Exigeant | confiance du coach en baisse, envie de départ |

### Version 10.0

| # | Test | Attendu |
|---|---|---|
| 10.1 | Garder le ballon et regarder ses coéquipiers | ils s'écartent des défenseurs et se placent là où une passe est possible |
| 10.2 | Carrière équipe : mener 1-0 à la mi-temps, choisir « Restez concentrés » | réaction positive du vestiaire |
| 10.3 | Mener à la mi-temps, choisir « Réveillez-vous ! » | « Le discours tombe à plat » |
| 10.4 | Mi-temps, Rond | reprise sans causerie |
| 10.5 | Carrière joueur, mi-temps | mot du coach selon votre note |
| 10.6 | Mi-temps puis fin de match | courbe des temps forts (première période, puis tout le match), buts marqués |
| 10.7 | Résultat, Carré (détail) | précision des passes jamais au-dessus de 100 %, courbe des temps forts |

### Version 11.0

| # | Test | Attendu |
|---|---|---|
| 11.1 | Garder le ballon face à une défense de bon niveau | les défenseurs se placent entre vous et vos coéquipiers, passes plus risquées |
| 11.2 | Remise de la tête vers un coéquipier, puis détail du résultat | comptée comme passe ; précision jamais au-dessus de 100 % |
| 11.3 | Laisser le gardien relancer long | ballon vers un coéquipier libre dans le camp adverse |
| 11.4 | Carrière joueur, Ambitions et coach | nom et note du concurrent, barre du duel |
| 11.5 | Carrière joueur : deux ou trois bons matchs de suite | message « vous prenez l'ascendant », confiance du coach en hausse |
| 11.6 | Carrière manager : jouer jusqu'à la 4e journée de championnat | réunion avec le président (place, objectif, trois choix) |
| 11.7 | Réunion : « Renégocier l'objectif » en tête du classement | objectif relevé, prime de 800 F, message |
| 11.8 | Réunion : « Demander un budget » loin de l'objectif | refus du président |

### Version 12.0

- [ ] Menu principal : le joueur de l'aperçu est un corps humain, maillot texturé avec numéro.
- [ ] Éditeur de joueurs : chaque coiffure et chaque teinte s'affichent correctement (pas de trou entre
      les cheveux et le front, barbe et moustache en place).
- [ ] Match 6v6 de nuit avec pluie : fluidité (fps affiché) et ombres des joueurs.
- [ ] Ralenti en gros plan : visage (yeux, lèvres), mains, chaussures ; pas de pièce qui flotte.
- [ ] Gardien : gants colorés, plongeon sans déformation visible.
- [ ] Bandeau et brassard de capitaine posés sur la nouvelle tête.
- [ ] Passage du plan large au gros plan : le changement de niveau de détail ne saute pas aux yeux.

