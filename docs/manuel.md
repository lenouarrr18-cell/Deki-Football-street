# Manuel du joueur — DEKI FOOTBALL STREET 3.1

Football de rue africain en 3D pour PSP et PPSSPP. Du 2 contre 2 au 6 contre 6, sur béton,
terre battue, synthétique ou terrain urbain, avec des buts de handball ou des petits poteaux.

## Menu principal

Le menu est une grille de tuiles : naviguez avec la croix ou le stick dans les quatre directions.
La fenêtre de droite présente le mode choisi avec le joueur vedette de votre club ; le bandeau du
bas fait défiler des astuces.


- **Match exhibition** : choisissez les deux équipes (équipe de rue, l'un des 40 clubs fictifs ou
  vos clubs créés), le format, les buts, le terrain, la durée, la difficulté, les limites
  (murets ou sorties) et les fautes. START lance directement le match.
- **Carrière équipe** : prenez un club de quartier (ou votre club créé) et menez-le jusqu'à la
  coupe africaine.
- **Carrière joueur** : créez votre joueur, signez dans un petit club et progressez.
- **Tutoriel** : 7 étapes guidées (déplacement, sprint, passe, geste, tir, tacle, changement de joueur).
- **Éditeur de clubs** : jusqu'à 8 clubs personnalisés.
- **Options** : volumes séparés (général, musique, effets), fps, caméra, préréglage des commandes,
  changement de joueur (manuel, semi-assisté, assisté), radar du terrain, ralenti après un but,
  présentation télé (avant-match, mi-temps, fin de match, trophées).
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
