# Manuel du joueur — DEKI FOOTBALL STREET 6.0

Football de rue africain en 3D pour PSP et PPSSPP. Du 2 contre 2 au 6 contre 6, sur béton,
terre battue, synthétique ou terrain urbain, avec des buts de handball ou des petits poteaux.

## Menu principal

Le menu est une grille de tuiles : naviguez avec la croix ou le stick dans les quatre directions.
La fenêtre de droite présente le mode choisi avec le joueur vedette de votre club ; le bandeau du
bas fait défiler des astuces.


- **Match exhibition** : choisissez les deux équipes (équipe de rue, l'un des 40 clubs fictifs ou
  vos clubs créés), le format, les buts, le terrain, la durée, la difficulté, les limites
  (murets ou sorties) et les fautes. START lance directement le match.
- **Modes de jeu** (nouveau en 4.0) : match à deux, ad hoc, tournoi de quartier, roi du terrain,
  défis du jour, match à thème (voir plus bas).
- **Carrière équipe** : prenez un club de quartier (ou votre club créé) et menez-le jusqu'à la
  coupe africaine.
- **Carrière joueur** : créez votre joueur, signez dans un petit club et progressez.
- **Tutoriel** : 7 étapes guidées (déplacement, sprint, passe, geste, tir, tacle, changement de joueur).
- **Éditeur de clubs** : jusqu'à 8 clubs personnalisés.
- **Options** : volumes séparés (général, musique, effets), fps, caméra, préréglage des commandes,
  changement de joueur (manuel, semi-assisté, assisté), radar du terrain, ralenti après un but,
  présentation télé (avant-match, mi-temps, fin de match, trophées), décor du stade (quartier,
  marché, front de mer, cité), public (clairsemé, normal, plein à craquer), couleur des banderoles,
  musique pendant le match.
- **Commandes** et **Crédits**.

Commandes détaillées : voir `docs/commandes.md`. Règles complètes : `docs/regles.md`.

## En match

- Habillage façon retransmission : tableau de score en haut à gauche (équipes, score, chrono),
  radar du terrain en bas au centre (joueurs, ballon ; désactivable dans les Options).
- Le joueur contrôlé porte un anneau cyan au sol avec une flèche dans son sens de course, et une
  étiquette au-dessus de lui (numéro, nom, barre d'endurance). Un petit repère blanc indique le
  coéquipier que L sélectionnera.
- Tir : maintenez le bouton pour remplir la jauge « TIR » (au-dessus du radar), relâchez pour frapper.
- Après un but : bandeau aux couleurs de l'équipe, puis ralenti de l'action filmé comme à la
  télévision : un premier passage depuis le bord du terrain, puis la fin de l'action rejouée plus
  lentement depuis un autre angle. Gauche/Droite change d'angle (bord du terrain, derrière le but,
  plan large, gros plan), X passe ; désactivable dans les Options. À la reprise, un bandeau rappelle
  la minute, le buteur et son total (doublé, coup du chapeau).

## Ce qui change en 12.0 (de vrais joueurs)

- Les joueurs sont de vrais corps humains (maillage MakeHuman retravaillé dans Blender) : visage
  avec yeux, lèvres et sourcils, mains, maillot du club enroulé sur le torse avec le numéro.
- 4 visages (choisis d'après le nom du joueur), 5 teintes de peau et les 16 coiffures de l'éditeur,
  refaites sur la nouvelle tête ; le gardien porte des gants.
- De loin, le jeu dessine une version allégée des joueurs pour rester fluide ; les ralentis, la
  présentation d'avant-match et les menus montent tout le détail.

## Ce qui change en 11.0 (la défense répond, la carrière se resserre)

Détails et captures : [`version-11.0.md`](version-11.0.md).

- **Défense** : les défenseurs coupent la ligne de passe entre le porteur et l'attaquant qu'ils
  marquent, d'autant mieux que leur attribut Défense est élevé.
- **Gardien** : la relance longue cherche le coéquipier libre dans le camp adverse.
- **Concurrent au poste** (carrière joueur) : le meilleur coéquipier à votre poste vous dispute la
  place ; chaque semaine, les notes comptent. Écran Ambitions et coach : barre du duel.
- **Réunion avec le président** (carrière manager) à la 4e journée : demander un budget,
  renégocier l'objectif ou maintenir le cap.

## Ce qui change en 10.0 (l'IA qui se démarque, la mi-temps qui compte)

Détails et captures : [`version-10.0.md`](version-10.0.md).

- **Démarquage** : les coéquipiers du porteur cherchent l'espace libre et une ligne de passe ouverte.
- **Causerie de mi-temps** (carrière équipe, présentation télé activée) : Haut/Bas choisit
  (Continuez comme ça, Réveillez-vous !, Restez concentrés, Lâchez-vous), X valide, Rond : sans
  causerie. L'effet dépend du score et du moral, il joue sur la seconde période.
- **Mot du coach** à la mi-temps en carrière joueur, selon votre note.
- **Temps forts** : courbe de domination du match à la mi-temps, en fin de match et dans le détail
  du résultat (Carré).

## Ce qui change en 9.1 (arbitrage, regard, conférence de presse)

Détails et captures : [`version-9.1.md`](version-9.1.md).

- **Arbitrage** : moins de cartons ; rouge pour une occasion de but manifeste annulée (jaune dans la
  surface sur une tentative de jouer le ballon) ; retour à la faute si l'avantage ne donne rien.
- **Regard** : les joueurs suivent le ballon des yeux ; le porteur lève la tête pour voir le jeu ; le
  receveur d'une passe ouvre les bras et fléchit les appuis.
- **Conférence de presse** après chaque match de club (les deux carrières) : Haut/Bas choisit le ton
  (Humble, Ambitieux, Exigeant), X répond, Rond : pas de commentaire. Les effets s'affichent
  (moral, président, supporters ; ou coach, popularité, moral). Un même discours répété s'use ; une
  promesse de victoire faite après un nul est jugée au match suivant.

## Ce qui change en 9.0 (jouer comme des humains)

Détails et captures : [`version-9.0.md`](version-9.0.md).

- **Règles** : changement de côté à la mi-temps, temps additionnel, expulsion définitive avec les
  sorties, but direct sur touche refusé.
- **Passes et contrôles selon les joueurs** : un bon passeur est précis et dose bien (selon le terrain
  et la météo), un bon contrôleur amortit les ballons rapides ; sous pression, les joueurs faibles
  ratent plus. Passes à mi-hauteur amorties de la poitrine ou de la tête.
- **Mouvements fluides** : les gestes s'enchaînent sans à-coups, marche et course distinctes, foulée
  naturelle, course à reculons, pas chassés en défense.
- **Carrière équipe** : à l'avant-match, **Causerie** (Gauche/Droite : Confiance, Exigence, Sans
  pression, Galvaniser ; l'adjoint réagit) et **Rapport d'observation** de l'adversaire (forme,
  joueur clé, points forts et faibles, conseil tactique). Les styles de jeu se contrent (pressing,
  possession, contre, direct, bloc bas). Un titulaire laissé sur le banc trois semaines demande son
  transfert et refuse de prolonger ; le faire jouer le calme. Humeur visible dans l'effectif.
- **Carrière joueur** : nouvel écran **Ambitions et coach** dans le tableau de bord. Choisissez une
  ambition de saison avant la 3e semaine (titulaire, buteur, régularité, trophée, sélection, Ballon
  d'Or) : récompense ou déception en fin de saison. Au **bureau du coach**, demandez du temps de jeu,
  une augmentation ou un transfert (une demande toutes les 3 semaines). Classement du **Ballon d'Or
  africain** en cours de saison et remise en fin de saison.

## Ce qui change en 8.0 (l'étape ultra supérieure)

Détails et captures : [`version-8.0.md`](version-8.0.md).

- **Jeu en une touche** : quand un coéquipier vous passe le ballon (passe, centre, corner, touche),
  appuyez avant qu'il arrive : Carré reprise directe, X remise, Rond lob. Stick au neutre, le receveur
  vient tout seul au ballon.
- **Gardien dirigeable** (sauf carrière joueur) : quand il capte le ballon ou sur un six mètres, vous
  le contrôlez : X lancer ou passe, Rond passe longue, Carré dégagement ; relance automatique après 6 s.
- Mi-temps avec engagement au centre, placement réaliste sur corner et touche, joueurs 3D plus variés
  (16 coiffures), menus animés, Options en liste défilante.

## Ce qui change en 7.0 (l'étape supérieure)

Détails et captures : [`version-7.0.md`](version-7.0.md).

- **Nouveaux gestes.**
  - Contrôle orienté : stick maintenu quand le ballon arrive. Avec R, le ballon est poussé loin
    devant.
  - Appel en profondeur : L + Rond avec le ballon.
  - Feinte de frappe : X pendant la charge du tir.
  - Retourné ou ciseau : Carré sur un ballon aérien près du but.
- **Hors-jeu** (*Exhibition → Hors-jeu*) : seulement avec les sorties et en 4 contre 4 ou plus.
  Coup franc pour l'adversaire.
- **Divisions** : Carré fait défiler la saison, le classement des 10 clubs et les buteurs et
  passeurs de ton club. Le match décisif se joue contre le leader.
- **Coupe des clubs** : 16 clubs, élimination directe, IA de plus en plus dure, finale en soirée.
- **Palmarès et succès** (*Modes de jeu*) : tes statistiques et 17 succès.
  - Certains débloquent des récompenses : ballons rétro, fluo et en or (*Options → Ballon*),
    maillots à chevron, damier et épaules (*Éditeur*), stade des champions (*Options → Décor du
    stade*).
  - Les motifs et décors encore verrouillés sont sautés.
- **Après-match** : Carré affiche les statistiques détaillées et le déroulé des buts.
- **Ralenti** : Gauche/Droite parcourt 7 angles. Nouveaux : caméra aérienne, vue du gardien,
  caméra tournante.
- **Public** : il chante quand son équipe mène, siffle quand elle est menée de deux buts, et
  pousse au tambour en fin de match serrée.

## Ce qui change en 6.0 (version compétitive)

- **Commandes façon PES** (préréglage A, par défaut ; liste complète dans [`commandes.md`](commandes.md)) :

  | Bouton | Avec le ballon | Sans le ballon |
  |---|---|---|
  | X | passe | pression (maintenu) |
  | Carré | tir | interception, tacle debout ; maintenu : second défenseur |
  | Rond | centre | tacle glissé |
  | Triangle | passe en profondeur (L + : lobée) | sortie du gardien (maintenu) |
  | L | appui bref : geste technique | curseur (changer de joueur) ; carrière joueur : appel |
  | R | sprint | sprint |
  | L + R | super annulation : le joueur s'arrête, frappe annulée | annule le changement automatique |

  L'ancienne disposition reste disponible : préréglage B, dans Options ou dans l'écran Commandes.
- **Mode Divisions** (Modes de jeu) : on part de la division 10. Une saison compte 10 matchs : 3 points
  par victoire, 1 par nul. On monte dès que le total de points est atteint (barre verte). En fin de
  saison, sous la barre rouge, on descend. Plus on monte, plus les adversaires et l'IA sont forts.
  Le dernier match est un match décisif contre le leader. Abandonner un match compte comme une
  défaite 0-3. Titre de l'élite en division 1. Club et format se changent entre deux saisons
  (Triangle).
- **Tirs au but** : une séance directe, 5 tirs chacun puis mort subite.
- **Entraînement libre** : les adversaires restent immobiles, leur gardien joue, le chrono ne tourne
  pas. START puis Quitter pour sortir.
- **Assistances** (Options) : *Passes* assistées (le jeu choisit le partenaire), semi-assistées (seul
  un partenaire bien dans l'axe du stick est servi) ou manuelles (le ballon part exactement dans la
  direction du stick). *Visée des tirs* manuelle : on peut viser à côté, mais la frappe est plus précise.
- **IA Légende** plus forte.

## Ce qui change en 5.0 (vraie 3D, stade, réalisme)

- **Caméra télé** : elle pivote depuis la tribune au lieu de glisser. Elle regarde où va le jeu, zoome
  vers les buts et sur les balles arrêtées, et tremble sur les buts et les poteaux. Distance, hauteur
  et réactivité se règlent toujours dans les Options.
- **Ombres portées** : chaque joueur projette sa vraie silhouette au sol, deux ombres sous les
  projecteurs la nuit. Les poteaux et la barre aussi.
- **Stade** :
  - tribune à gradins avec toit, et virages derrière les buts (option Public) ;
  - supporters en 3D aux couleurs de leur équipe. Ils se lèvent sur les occasions, lancent la ola et
    sautent écharpe tendue quand leur équipe marque. Ceux de l'adversaire restent assis ;
  - pylônes d'éclairage, brouillard au loin, collines, ville et nuages ;
  - terrain usé devant les buts.
- **Menus** : le stade survolé en 3D derrière des tuiles en verre, qui entrent en cascade.
- **Ballon** : il ralentit dans l'air sur les frappes lourdes, freine à chaque rebond et finit par
  s'arrêter. L'IA ne fait ses remplacements qu'à l'arrêt du jeu.

## Ce qui change en 4.1 (gameplay)

- **L'IA sprinte** quand l'action le demande : pour aller au porteur, recevoir une passe, porter une
  contre-attaque, se replier. Comme vous, elle le paie en endurance. Balle au pied, votre sprint est un
  peu moins rapide et la touche de balle s'allonge : protégez le ballon (R sans direction), passez ou
  dribblez plutôt que de foncer tout droit.
- **Passes de l'IA** : elle regarde si un adversaire peut couper la passe avant de la tenter, et ses
  receveurs viennent au-devant du ballon. Pressée dans son camp, elle peut remettre à son gardien.
- **Défense de l'IA** : le dernier défenseur se place entre le porteur et le but, les défenseurs vont
  au contact pour tacler, et taclent rarement par derrière.
- **Rond maintenu** en défense envoie bien un coéquipier presser le porteur.
- **Match à deux face à face** : la difficulté ne favorise plus aucun camp.
- Statistiques : un tir est « cadré » s'il finit au fond ou dans les mains (ou les gants) du gardien.

## Modes de jeu (4.0)

- **Match à deux** : deux joueurs sur la même PSP. Formule « Face à face » (J1 contre J2) ou
  « Duo contre l'IA » (même équipe). Le **J1** (anneau cyan) court avec le stick ou la croix et
  agit avec **L** ; le **J2** (anneau orange) court avec Triangle / X / Carré / Rond (haut, bas,
  gauche, droite) et agit avec **R**. Action contextuelle : avec le ballon, appui bref = passe,
  appui long = tir chargé (relâcher pour frapper) ; sans le ballon, appui = tacle, maintien =
  défense placée. Sprint : stick poussé à fond, ou même direction gardée un instant. Le changement
  de joueur est automatique.
- **Ad hoc : deux PSP** : chaque joueur sur sa console (Wi-Fi local ; dans PPSSPP, activer le
  réseau ad hoc). L'un choisit « Créer la partie », l'autre « Rejoindre une partie ». L'hôte fixe
  les réglages et joue à domicile, l'invité amène son club. START ouvre la fenêtre « Quitter le
  match ? » (le match continue). Pas de pause, de ralenti ni de présentation télé en réseau. Si la
  liaison est coupée plus de 5 secondes, ou si les deux consoles divergent, le match s'arrête.
- **Tournoi de quartier** : votre club et 7 clubs de son niveau, 2 poules de 4 (3 journées), puis
  demi-finales (A1-B2, B1-A2) et finale en soirée, à élimination directe. Les autres matchs sont
  simulés. Une victoire finale ouvre la cérémonie du trophée. Triangle abandonne le tournoi.
- **Roi du terrain** : le gagnant reste. Matchs de 2 minutes sans nul (but en or puis tirs au
  but) ; chaque victoire amène un challenger plus fort (niveau du club et de l'IA). Meilleure série
  enregistrée.
- **Défis du jour** : 3 défis nouveaux chaque jour (date de la console) : large victoire, mur
  infranchissable, festival offensif, remontada (mené au coup d'envoi), match à thème, David contre
  Goliath. Chaque défi réussi rapporte une étoile.
- **Match à thème** : combinez « Sans gardien », « But de loin x2 » (but marqué de loin = 2 points),
  « Mort subite » (premier but gagnant) et « Ballon fou » (plus léger, rebondit davantage), avec la
  météo de votre choix.

## Météo et ambiance (4.0)

- **Pluie** : sol glissant, le ballon file et rebondit moins, les joueurs accélèrent moins vite.
- **Vent de poussière** : brume ocre, le ballon freine davantage.
- **Soirée** : ciel couchant, terrain sous les projecteurs.
- **Tribunes** : chants (claps rythmés, « o-lé » après un but ou quand l'équipe mène), plus
  fréquents quand le public est plein ; supporters debout derrière les buts au maximum.
- **IA** : l'adversaire contre-attaque après une récupération, presse haut, recule en bloc quand il
  mène en fin de match et pousse quand il est mené. L'arbitre laisse l'avantage et sanctionne le
  cumul de fautes (jaune à la 3e). Niveau **Légende** au-dessus de Difficile.

## Présentation télé

Activée par défaut (Options > Présentation télé). X ou Rond passe chaque séquence ; START met en pause.

- **Avant-match** : survol du stade avec le titre de la rencontre (match amical, journée de
  championnat, tour de coupe, « Derby » contre le rival du club), entrée des deux équipes depuis le
  tunnel, alignement face à la tribune, puis les compositions de chaque équipe (numéro, nom, poste)
  pendant que la caméra longe la ligne. Pas d'avant-match pour le tutoriel, les ateliers
  d'entraînement ni quand votre joueur entre à la mi-temps.
- **Mi-temps** et **fin du match** : plan large du terrain, score, buteurs et statistiques comparées
  (possession, tirs, passes réussies, tacles) ; à la fin, les vainqueurs fêtent leur victoire
  (« But en or ! » quand la prolongation est tranchée ainsi).
- **Commentaire** : en plus des faits de jeu, une phrase de contexte après chaque but (égalisation,
  prise d'avantage, retournement, but tardif, festival, contre son camp), des phrases d'ambiance
  pendant les temps calmes (domination, avance gérée, gardien sollicité), la dernière minute, les
  dernières secondes, le but en or et les tirs au but.
- **Trophées** : en carrière, un titre de champion, une coupe ou la coupe des nations ouvre une
  cérémonie en 3D avant le bilan de la saison : trophée sur son socle, joueurs du club en fête,
  confettis aux couleurs du club, caméra qui tourne autour de la scène.
- Les menus s'enchaînent avec un volet animé.
- Les gardiens se placent sur l'angle de tir et avancent quand le ballon approche ; ils sortent dans
  les pieds d'un attaquant seul, captent ou boxent les centres, reculent sur les lobes et plongent
  (ras du sol ou en lucarne) avec un temps de réaction qui dépend de leurs attributs. Une parade
  détourne le ballon hors du cadre ou au-dessus de la barre, jamais dans le but ; le gardien peut
  aussi relâcher le ballon devant lui. Il relance à la main vers un partenaire démarqué, sinon au pied.
- Bandeau de commentaire en haut à droite : frappes, arrêts, poteaux, tacles, interceptions, gestes,
  têtes, volées, cartons. Un carton brandi s'affiche avec le nom du joueur ; un rouge l'exclut 45 s
  (30 s sur un second jaune) : il attend au bord du terrain, le compteur est sous le tableau de score.
- Les frappes puissantes laissent une traînée derrière le ballon.
- Le sprint et les gestes techniques fatiguent ; un joueur épuisé ralentit et rate plus ses gestes.
- Les joueurs ont de l'inertie : à pleine vitesse ils tournent moins vite (encore moins balle au pied)
  et freinent fort sur un demi-tour. Au contact, les duels d'épaule se gagnent à l'Équilibre ; le
  perdant titube et peut perdre le ballon.
- Avec le ballon : tir visé au stick (placé enroulé avec R, piqué avec L), passe, une-deux (L + passe),
  profondeur, centre (R + profondeur depuis un couloir), 6 gestes selon la direction du stick,
  protection du ballon (R sans direction). Un ballon aérien se contrôle de la poitrine, se reprend
  de la tête ou de volée près du but.
- Sans le ballon : tacle debout ou glissé (R), jockey (passe maintenue), pressing d'un coéquipier
  (profondeur maintenue), interceptions automatiques sur les passes adverses, changement de joueur
  avec L ou L + direction. Liste complète : [`commandes.md`](commandes.md).
- Balles arrêtées (coup franc, corner, touche, sortie de but, penalty, coup d'envoi) : le ballon reste
  immobile jusqu'à la frappe. Le stick fait tourner le tireur autour du ballon (chevrons au sol), puis
  on joue : passe, passe lobée ou tir selon le cas (un bandeau rappelle les boutons). La touche se
  joue à deux mains, le coup d'envoi par une passe, le penalty par un tir. Les adversaires restent à
  distance ; près du but, ils forment un mur. Sur un penalty adverse, poussez le stick vers un côté
  au moment de la frappe pour faire plonger votre gardien.
- Match à élimination nul après le but en or : séance de tirs au but jouée, 5 tirs chacun puis mort
  subite ; le panneau affiche les tirs réussis (vert) et manqués (rouge).
- Après un but de votre équipe, le bouton de geste change la célébration.
- START : pause (reprendre, recommencer, remplacements, commandes, quitter) avec les statistiques
  du match en direct (possession, tirs et tirs cadrés, passes réussies, tacles, interceptions, arrêts).
  L'écran de fin rappelle la possession, les tirs, les cartons et l'homme du match.

## Carrières : le monde

Les deux carrières se déroulent dans le même **monde vivant** : 40 clubs répartis en 5 divisions de 8
(Ligue de quartier → Ligue communale → Ligue régionale → Championnat national → Ligue africaine).
Une saison dure **10 semaines** : 7 journées de championnat (2 montées, 2 descentes) et une coupe à
élimination directe (quarts, demies, finale) entre les clubs de la division. Les joueurs vieillissent,
progressent puis déclinent, partent à la retraite ; les clubs de l'IA recrutent et se vendent des joueurs.

- **Emplacements** : 3 carrières par mode. X : jouer ou créer ; Triangle deux fois : remplacer ;
  Carré deux fois : effacer. Les carrières des versions précédentes sont converties automatiquement.
- **Tableau de bord** : menu à gauche, prochain match, classement, forme (V/N/D), jauges à droite.
  Les événements (joueur mécontent, offre d'un sponsor, presse, derby…) s'affichent avant le tableau
  de bord : chaque choix a des conséquences.
- **Avant-match** : logos, forme, classement, derby ; **Jouer**, **Simuler** (résumé minute par minute)
  ou Retour. **Après-match** : note, objectifs, blessures, messages.
- **Classements** (Gauche/Droite : onglet) : championnat de chaque division (Haut/Bas), tableau de
  coupe, meilleurs buteurs, vos résultats. **Messages** : actualité, transferts, blessures, presse.
- **Palmarès** : saisons, trophées et 24 succès. **Fin de saison** : bilan, récompenses (meilleur joueur,
  meilleur buteur, révélation), montée ou descente, puis « Saison suivante ».
- Joueurs : forme (1 à 5), fraîcheur, moral, blessures (semaines), suspensions (rouge ou 3 jaunes).
  Les indisponibles sont écartés automatiquement. Abandonner un match compte comme une défaite 0-3.
- Sauvegarde automatique après chaque match et chaque décision importante.

## Carrière équipe

- **Effectif** (12 places : 5 titulaires, 3 remplaçants, 4 réservistes) : X puis X pour échanger,
  Gauche/Droite : entraînement individuel (un attribut), Triangle : capitaine, Carré deux fois :
  prolonger le contrat (3 ans), Start deux fois : libérer un réserviste. « ! » : fin de contrat.
- **Tactique** : dispositif (carré, losange, sapin, attaque), mentalité, style de jeu, tireurs de
  penalty / coup franc / corner, capitaine. En match, pause > Tactique : X change la mentalité,
  Gauche/Droite le style.
- **Transferts** : mercato ouvert semaines 1 à 3, 6 à 7 et à l'intersaison. Filtre par poste
  (Gauche/Droite), Triangle : seulement les joueurs abordables et prêts à venir / tous. Proposez un
  montant : sous 80 % du prix, refus ; entre 80 et 100 %, contre-proposition. Choisissez le joueur
  cédé en échange (ou une place libre de réserve). Les agents libres ne coûtent rien.
- **Offres** : offres reçues pour vos joueurs (X accepter, Carré refuser).
- **Club et finances** : recettes (billetterie, sponsors, primes, ventes) et dépenses de la saison,
  installations (terrain, entraînement, formation, tribunes) et staff (préparateur, recruteur,
  médecin), 3 niveaux chacun. Le **président** fixe un objectif ; sous 15 de confiance en fin de
  saison, vous êtes limogé et choisissez parmi des offres d'emploi.
- **Recrutement** : envoyez le recruteur dans une région ; ses prospects (potentiel estimé, plus précis
  avec un meilleur recruteur) signent en réserve. Le centre de formation livre 2 jeunes par saison.
- **Entraînement** : axe collectif et intensité (légère, normale, intense).

## Carrière joueur

- Création de l'avatar (pas de gardien) ; il signe dans un club de quartier, à 17 ans.
- En match vous ne contrôlez que lui (L : demander la passe, la bulle « Passe ! » s'affiche) ; sa
  **note en direct** est affichée en bas à droite.
- **Confiance de l'entraîneur** → statut : remplaçant (vous entrez à la mi-temps), rotation, titulaire,
  joueur clé, capitaine. Deux **objectifs** par match (buts, passes, note, tacles…) : +25 XP chacun.
- Tous les 100 XP : 2 points d'attribut (**Progression**), plafonnés selon la division. **Traits
  spéciaux** (8 points) : finisseur, frappe enroulée, dribbleur, infatigable, sang-froid, vision,
  fusée, mur — leurs effets sont réels en match.
- **Entraînement** : un atelier joué par semaine (3 contre 3, 90 secondes) : finition, conservation,
  défense. Réussi : XP, confiance, +1 dans un attribut.
- **Boutique** : salaire et primes servent à acheter chaussures, coach, kiné, maison, voiture.
- **Offres** (fin de saison) : transferts, prolongations, prêts, avec statut promis.
- **Sélection nationale** (fictive) : coupe des nations les saisons impaires, match amical sinon.
- **Retraite** possible dès 33 ans (forcée à 37) : score et titre de légende, puis « Devenir
  entraîneur » ouvre une carrière équipe dans votre dernier club (emplacement équipe libre requis).

## Éditeur

Club : nom et abréviation (clavier virtuel), forme et couleurs du logo, maillots et shorts domicile
et extérieur, motif du maillot (uni, rayures, cerceaux, écharpe, moitiés, fines rayures), style de jeu, effectif. Joueur : nom, numéro, poste, pied fort, personnalité,
couleur de peau, coiffure, accessoire, attributs. Les clubs créés apparaissent dans l'exhibition
et peuvent démarrer une carrière équipe. Supprimer un club ne touche pas aux carrières en cours.

## Sauvegardes

Dossier `PSP/SAVEDATA/DEKIFS00000` : `OPTIONS.BIN`, `CLUBS.BIN`, `CAREERT0.BIN` à `CAREERT2.BIN`
(carrières équipe), `CAREERP0.BIN` à `CAREERP2.BIN` (carrières joueur), et leurs copies de secours `.BAK`. Chaque fichier est vérifié
(somme de contrôle) ; une écriture interrompue ne détruit jamais la dernière sauvegarde valide.
