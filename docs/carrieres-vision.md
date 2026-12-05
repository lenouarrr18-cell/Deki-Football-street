# Les carrières de DEKI FOOTBALL STREET : du prototype à l'exceptionnel

Le mode **Carrière joueur** s'inspire du genre « devenir une légende » : on incarne un seul joueur,
de ses débuts jusqu'à la gloire.
Le mode **Carrière équipe** s'inspire du genre « manager / ligue de maître » : on dirige un club
sur plusieurs saisons.

On reprend les **mécaniques de ces genres** (progression, transferts, objectifs, narration),
mais tout doit rester **original** : noms, menus, présentation et identité africaine de rue.
Le jeu ne copie aucun écran, aucun nom et aucun système déposé d'un jeu existant.

Légende :
- **P1** : le cœur, ce sans quoi le mode paraît vide.
- **P2** : ce qui rend le mode attachant.
- **P3** : ce qui le rend exceptionnel.
- Effort : **S** = moins d'un jour, **M** = quelques jours, **L** = une à deux semaines.

---

## Bilan de la version 3.0 (réalisé)

**Fait :** C1 à C12 ; J1, J5, J6, J7, J9, J11, J12, J14 à J17, J19 à J22, J24, J26 ; E1 à E3, E6 à E20 ;
N1 à N4, N6.

**Fait sous une forme simplifiée :**
- J2 (archétype) : la personnalité choisie à la création fixe les plafonds, sans archétype séparé ;
- J8 (arbre de compétences) : 8 traits spéciaux achetables, chacun avec un effet réel dans le moteur ;
- J18 (agent) : les messages de l'agent et les offres de clubs, sans négociation du salaire ;
- E4 (consignes individuelles) : capitaine, tireurs et entraînement individuel, sans consigne de
  placement par joueur ;
- E5 (rapport d'adversaire) : l'avant-match montre la note, la forme et le classement de l'adversaire ;
- C10 (matchs simulés) : résumé des buts, cartons et blessures, minute par minute.
- E21 (banc de touche) : remplacé par « Simuler » et le changement de tactique en pause ;
- J11 (entrée du remplaçant) : à la mi-temps, après une première mi-temps simulée, au lieu de la
  60e minute.

**Pas fait (à reprendre) :** J3 (prologue jouable), J4 (geste signature et célébration
personnelle), J10 (postes secondaires), J13 (relations avec les coéquipiers), J23 (caméra joueur),
J25 (conseils de placement), N5 (musique propre aux carrières).

## 0. Ce qui existait avant (version 2.2)

| Élément | Carrière équipe | Carrière joueur |
|---|---|---|
| Progression | 5 niveaux : quartier → commune → région → national → coupe africaine | Idem. L'avatar change de club à chaque montée. |
| Compétition | 8 équipes, en coupe ou en championnat. Les autres matchs sont simulés. | Idem |
| Effectif | 8 joueurs : 5 titulaires et 3 remplaçants | L'avatar est titulaire d'office |
| Marché | 6 joueurs à vendre, prix fixe, remplacement direct d'un joueur | — |
| Entraînement | 5 axes collectifs, avec un gain aléatoire après chaque match | — |
| Progression individuelle | — | Expérience → points d'attribut, avec un plafond par niveau et par personnalité |
| Objectifs | Monter de niveau | Nombre de buts dans la saison |
| Argent | Primes de compétition | — |
| Historique | 8 derniers matchs, trophées, meilleur niveau atteint | Matchs, buts, passes décisives, note moyenne |

**Constat :** les fondations sont saines (sauvegarde fiable, simulation des autres matchs,
progression par niveaux), mais les deux modes manquent de **trois choses** :
1. **Un monde vivant** : aujourd'hui, les clubs adverses sont tirés au sort à chaque compétition.
   Rien ne persiste : ni les rivaux, ni les joueurs qui vieillissent, ni les transferts entre clubs de l'IA.
2. **Des décisions qui comptent** : pas de contrats, de moral, de blessures ni de relations.
   Rien n'oblige à faire des choix.
3. **Une narration** : il ne se passe rien entre les matchs. Pas de messages, d'événements,
   de presse ni d'écran de célébration de fin de saison.

---

## 1. Socle commun aux deux modes (à faire en premier)

Ces systèmes servent aux deux carrières. Ils conditionnent tout le reste.

| # | Élément | Détail | Prio | Effort |
|---|---|---|---|---|
| C1 | **Monde persistant** | Les 40 clubs de la base, avec leurs effectifs, vivent toute la carrière (environ 13 Ko, ce qui passe largement dans la sauvegarde PSP). Chaque compétition puise dans ce monde, si bien qu'on retrouve ses rivaux d'une saison à l'autre. | P1 | M |
| C2 | **Calendrier de saison** | Une saison = un championnat de niveau, plus une coupe à élimination directe en parallèle. Les semaines s'enchaînent avec les matchs, l'entraînement et les jours de repos. C'est l'écran central des deux modes. | P1 | M |
| C3 | **Vieillissement et évolution** | Chaque joueur a un âge (le champ `age` existe déjà) et un potentiel. Il progresse jusqu'à 27 ans environ, décline après 31 ans et prend sa retraite vers 35 ans. Des jeunes sont générés pour le remplacer. | P1 | M |
| C4 | **Transferts entre clubs IA** | Entre deux saisons, les clubs IA achètent, vendent et prêtent. Les meilleurs joueurs montent vers les gros clubs. Cela fait vivre le monde et crée des surprises. | P2 | M |
| C5 | **Messagerie / fil d'actualité** | Une boîte de messages (voir le § 4) : résultats, offres, blessures, objectifs, rumeurs. Tout le système de narration repose dessus. | P1 | M |
| C6 | **Statistiques complètes** | Pour chaque joueur et chaque saison : matchs, buts, passes décisives, note moyenne, cartons, homme du match. On en tire des classements des buteurs et des passeurs par compétition. | P1 | S |
| C7 | **Récompenses individuelles** | En fin de saison : meilleur joueur, meilleur buteur, meilleur jeune et équipe-type du niveau. Une **cérémonie de fin de saison** avec un écran dédié. | P2 | S |
| C8 | **Blessures et suspensions** | Blessures légères à moyennes, liées à la fatigue et aux tacles, de 1 à 4 matchs d'absence. Suspension après 2 jaunes ou 1 rouge. Les cartons existent déjà en match. | P2 | M |
| C9 | **Forme et fatigue entre les matchs** | Chaque joueur a une forme (de 1 à 5 flèches) qui évolue selon les notes récentes, et une fraîcheur qui baisse quand les matchs s'enchaînent. C'est la base de la gestion de la rotation. | P2 | S |
| C10 | **Matchs simulés plus riches** | La simulation produit des buteurs et des passeurs, pas seulement un score. On peut aussi **simuler son propre match**, avec un résumé texte des actions minute par minute. | P2 | M |
| C11 | **Trophées et palmarès** | Une salle des trophées en 3D, réutilisant le moteur. Le palmarès du club et du joueur est consultable. | P3 | M |
| C12 | **Plusieurs sauvegardes de carrière** | 3 emplacements, avec confirmation avant écrasement (CdC §10.2) et une sauvegarde automatique après chaque match. | P1 | S |

---

## 2. Carrière joueur : « vers la légende »

**Fantasme à servir :** partir de rien (un terrain de quartier à Abidjan, Dakar ou Lagos),
se faire repérer, signer un contrat, devenir titulaire, puis capitaine, être appelé en sélection
et finir en légende du football africain.

### 2.1 Création et identité

| # | Élément | Détail | Prio | Effort |
|---|---|---|---|---|
| J1 | **Création complète** | Nom, surnom affiché à l'écran, ville d'origine, poste et poste secondaire, pied fort, taille et morphologie, visage, coiffure et accessoires. L'éditeur existe déjà : il faut l'étendre. | P1 | S |
| J2 | **Archétype de départ** | Le joueur choisit un profil (dribbleur de rue, buteur, meneur, défenseur dur, rapide…) qui fixe les attributs de départ et le plafond par attribut. La personnalité existe déjà. | P1 | S |
| J3 | **Prologue jouable** | Un match de rue, en tutoriel narratif, où un recruteur vous remarque. Il sert d'entrée émotionnelle dans la carrière. | P2 | M |
| J4 | **Gestes signature et célébration** | Le joueur débloque et choisit sa célébration de but et son geste favori (petit pont, roulette…). | P3 | S |

### 2.2 Progression et entraînement

| # | Élément | Détail | Prio | Effort |
|---|---|---|---|---|
| J5 | **Note de match en direct** | Une note de 1 à 10 évolue pendant le match selon les passes réussies, les duels, les tirs, le placement et les pertes de balle. Elle s'affiche discrètement dans le HUD. **C'est le moteur de tout le mode.** | P1 | M |
| J6 | **Objectifs de match** | 1 à 3 objectifs fixés par l'entraîneur avant chaque match : « 1 but », « 80 % de passes réussies », « 3 tacles », « note ≥ 7 ». Les réussir accélère l'expérience et la confiance du coach. | P1 | M |
| J7 | **Mini-jeux d'entraînement** | Entre les matchs, des exercices courts et jouables : tirs sur cibles, slalom, passes dans des portes, centres, coups francs. Le score fait gagner de l'expérience ciblée. Le moteur de match sert de bac à sable. | P1 | M |
| J8 | **Arbre de compétences** | En plus des attributs, des **traits spéciaux** à débloquer : « frappe enroulée+ », « dribble de rue », « tireur de penalty », « leader », « infatigable ». Chaque trait a un effet réel et mesuré dans le moteur. | P2 | M |
| J9 | **Plafonds et potentiel** | Le potentiel est caché au départ et révélé peu à peu. La progression ralentit près du plafond (règle du CdC : jamais invincible). Le déclin arrive après 31 ans. | P1 | S |
| J10 | **Postes secondaires** | Jouer souvent à un autre poste le rend jouable sans pénalité de placement. | P3 | S |

### 2.3 Vie de club et relations

| # | Élément | Détail | Prio | Effort |
|---|---|---|---|---|
| J11 | **Confiance de l'entraîneur** | Une jauge qui monte avec les notes et les objectifs réussis. Elle détermine le statut : remplaçant, rotation, titulaire, joueur clé, capitaine. Un remplaçant commence le match sur le banc et entre à la 60e minute (les remplacements existent déjà). | P1 | M |
| J12 | **Statut dans l'effectif** | Le statut fixe le temps de jeu, le salaire et le brassard. Le passage au statut de capitaine fait l'objet d'un événement dédié. | P2 | S |
| J13 | **Relations avec les coéquipiers** | Les affinités se créent par les passes décisives données et reçues. Un coéquipier proche vous fait plus de passes dans le moteur d'IA. Il y a aussi un rival au poste. | P3 | M |
| J14 | **Moral** | Le moral baisse si on joue peu, si l'équipe perd ou en cas de conflit. Il influe légèrement sur les attributs en match. | P2 | S |

### 2.4 Contrats, transferts, sélection

| # | Élément | Détail | Prio | Effort |
|---|---|---|---|---|
| J15 | **Contrats** | Durée, salaire et clause de départ. Des offres arrivent selon les performances. On peut accepter, négocier (un aller-retour simple) ou refuser. | P1 | M |
| J16 | **Choisir son club** | Aujourd'hui, le transfert est automatique et aléatoire à la montée. Il faut le remplacer par **2 ou 3 offres de clubs** au choix, avec leur niveau, le temps de jeu promis et le salaire. Le **prêt** est possible pour gagner du temps de jeu. | P1 | S |
| J17 | **Sélection nationale fictive** | Une convocation quand la note moyenne et le niveau suffisent. On joue des matchs internationaux, puis une **coupe d'Afrique des nations fictive** tous les 2 ans. C'est le sommet du mode. | P2 | M |
| J18 | **Agent** | Un personnage qui commente vos options : « Le club de Kumasi propose un prêt ». Il donne une voix à la narration. | P3 | S |

### 2.5 Hors terrain

| # | Élément | Détail | Prio | Effort |
|---|---|---|---|---|
| J19 | **Popularité / réputation** | Elle monte avec les buts, les trophées et les gestes spectaculaires. Elle débloque des sponsors (tenue, chaussures). | P2 | S |
| J20 | **Argent et achats** | Le salaire et les primes permettent d'acheter des chaussures (effet léger), un coach personnel (expérience +10 %) ou une maison pour la famille. Ce sont des objectifs de vie, pas du pay-to-win. | P3 | M |
| J21 | **Presse** | Avant ou après les gros matchs, 2 ou 3 choix de réponse (humble, confiant, provocateur). Ils agissent sur le moral, la confiance du coach et les supporters. | P3 | M |
| J22 | **Retraite et héritage** | Un écran de fin de carrière avec la frise de la carrière, les records et la note « légende ». Il ouvre ensuite une **carrière d'entraîneur** dans le mode équipe, avec son ancien club. | P3 | M |

### 2.6 En match (spécifique au mode joueur)

| # | Élément | Détail | Prio | Effort |
|---|---|---|---|---|
| J23 | **Caméra joueur** | Une caméra centrée sur l'avatar, plus basse, pour un vrai ressenti « je suis ce joueur ». | P1 | S |
| J24 | **Demande de passe visible** | Une bulle au-dessus de l'avatar, et un coéquipier qui répond par un regard ou une passe. Le geste L existe déjà, mais rien ne s'affiche. | P1 | S |
| J25 | **Conseils de placement** | Une flèche discrète vers la zone idéale quand l'avatar est mal placé (désactivable). Elle aide à comprendre la note. | P2 | M |
| J26 | **Avance rapide** | Quand l'avatar est sur le banc ou loin de l'action, on peut accélérer le temps. | P2 | S |

---

## 3. Carrière équipe : « ligue de maître » et « manager »

**Fantasme à servir :** reprendre un petit club de quartier sans moyens, avec des joueurs moyens,
puis construire patiemment une dynastie jusqu'au titre continental, en découvrant des pépites
et en gérant l'argent.

### 3.1 Effectif et tactique

| # | Élément | Détail | Prio | Effort |
|---|---|---|---|---|
| E1 | **Effectif élargi** | Passer de 8 à **12 joueurs** (5 titulaires et 7 remplaçants ou réservistes), pour permettre la rotation, les blessures et les jeunes. Aujourd'hui `SQUAD_SIZE` vaut 8, ce qui impose une migration de sauvegarde. | P1 | M |
| E2 | **Écran de composition** | Choisir les titulaires, le remplaçant gardien, le capitaine et les **tireurs désignés** (penalty, coup franc, corner). Le moteur doit ensuite utiliser ces tireurs. | P1 | S |
| E3 | **Tactique d'équipe** | Style (les 5 styles existent dans l'IA), pressing, hauteur du bloc, largeur et vitesse de jeu. Plusieurs schémas en 5 contre 5 : 2-2, 1-2-1, 2-1-1, 1-1-2. | P1 | M |
| E4 | **Consignes individuelles** | Pour chaque joueur : « reste derrière », « monte », « marque le n°10 adverse ». | P2 | M |
| E5 | **Rapport de match et d'adversaire** | Avant le match : la forme de l'adversaire, son joueur dangereux et son style. Après le match : les statistiques, les notes des joueurs et l'homme du match. | P2 | S |

### 3.2 Recrutement et transferts

| # | Élément | Détail | Prio | Effort |
|---|---|---|---|---|
| E6 | **Vrai marché des transferts** | Une recherche par poste, âge, note et prix, sur **tout le monde persistant** (C1), et plus seulement sur 6 joueurs générés. On fait une offre au club. Le club accepte, refuse ou contre-propose. Le joueur négocie ensuite son salaire. | P1 | L |
| E7 | **Fenêtres de transfert** | Une en intersaison, une courte à mi-saison. Elles donnent du rythme et de la tension. | P1 | S |
| E8 | **Vendre et recevoir des offres** | Les clubs IA font des offres pour vos meilleurs joueurs. Il faut choisir entre l'argent et le sportif. | P1 | M |
| E9 | **Recruteurs** | On envoie un recruteur dans une région (Afrique de l'Ouest, Centrale, de l'Est, Australe, Maghreb). Il rapporte des **pépites** dont le potentiel est caché, révélé à plusieurs niveaux de précision. Ce système fait la saveur du genre « manager ». | P2 | M |
| E10 | **Prêts, échanges, joueurs libres** | Prêter un jeune pour qu'il joue, échanger un joueur contre un autre plus de l'argent, recruter les joueurs libres en fin de contrat. | P2 | M |
| E11 | **Centre de formation** | Chaque saison, 2 ou 3 jeunes de 15-16 ans sortent du centre. Leur qualité dépend du niveau des installations. On les fait monter en équipe première ou on les prête. | P2 | M |

### 3.3 Finances et club

| # | Élément | Détail | Prio | Effort |
|---|---|---|---|---|
| E12 | **Budget simplifié** | Recettes : billetterie, sponsors, primes et ventes. Dépenses : salaires, transferts et installations. Un écran de bilan avec une courbe sur les 6 derniers mois. Le CdC demande une gestion simple : 4 lignes de recettes et 3 de dépenses suffisent. | P1 | M |
| E13 | **Contrats et salaires** | Chaque joueur a un salaire et une durée de contrat. Il faut prolonger ou laisser partir. La masse salariale est plafonnée par le budget. | P1 | M |
| E14 | **Installations** | Terrain (de la terre au synthétique, ce qui change le terrain à domicile), centre d'entraînement (vitesse de progression), centre de formation (qualité des jeunes), tribunes (recettes). Ce sont des investissements pluriannuels. | P2 | M |
| E15 | **Attentes du président** | Un objectif de saison négocié : maintien, milieu de tableau, montée ou titre. Une jauge de confiance du président, avec **licenciement** possible et offres d'autres clubs. On peut alors changer de club en restant manager. | P2 | M |
| E16 | **Supporters** | Une jauge de ferveur qui influe sur l'affluence (recettes) et sur l'ambiance sonore à domicile. Elle relie la gestion et la présentation. | P3 | S |

### 3.4 Entraînement et développement

| # | Élément | Détail | Prio | Effort |
|---|---|---|---|---|
| E17 | **Entraînement par joueur** | Un axe par joueur (en plus de l'axe collectif actuel) et une reconversion de poste. Une intensité réglable, qui crée un risque de blessure. | P2 | M |
| E18 | **Moral et cohésion** | La cohésion monte quand on garde les mêmes joueurs ensemble et baisse après trop de transferts. Elle donne un bonus léger aux passes en match. Le moral de chaque joueur dépend de son temps de jeu. | P2 | M |
| E19 | **Staff** | Adjoint, préparateur physique, recruteur et médecin, chacun avec un niveau. On les recrute et on les paie. | P3 | M |

### 3.5 Pendant le match (spécifique au mode équipe)

| # | Élément | Détail | Prio | Effort |
|---|---|---|---|---|
| E20 | **Changement tactique en pause** | Changer le style et le pressing depuis le menu pause. Les remplacements y sont déjà possibles. | P1 | S |
| E21 | **Mode « banc de touche »** | Regarder le match sans jouer (vue tactique ou caméra TV), en donnant seulement des consignes. On peut le basculer en accéléré. | P3 | M |

---

## 4. Narration et présentation (ce qui rend « exceptionnel »)

| # | Élément | Détail | Prio | Effort |
|---|---|---|---|---|
| N1 | **Événements scénarisés** | Une banque d'environ 60 événements courts déclenchés par des conditions : derby, série de victoires, blessure du capitaine, joueur qui demande à partir, pépite qui explose, retour au club formateur… Chacun propose 1 à 3 choix avec des conséquences. | P2 | M |
| N2 | **Rivalités et derbys** | Des clubs proches géographiquement, et des rivaux qui se créent après des matchs tendus. Ces matchs ont un enjeu plus fort, un public plus bruyant et un bandeau « DERBY ». | P2 | S |
| N3 | **Écrans de transition** | Avant-match (affiche, enjeu, compositions), après-match (résumé, note, buteurs), fin de saison (classement final animé, trophée soulevé). Ils réutilisent le moteur 3D (célébrations existantes). | P1 | M |
| N4 | **Journal de quartier** | La « Une » d'un journal fictif après les gros résultats, avec un titre généré à partir du match (« Kofi offre le titre à Bè ! »). | P3 | S |
| N5 | **Musique et ambiance de carrière** | Un thème musical qui évolue avec le niveau (quartier → continental). Le public est plus bruyant aux niveaux élevés. | P3 | S |
| N6 | **Succès / défis** | 30 défis de carrière : « Gagner la coupe africaine avec un club de quartier », « 100 buts en carrière »… Ils sont affichés dans les Crédits ou dans le profil. | P3 | S |

---

## 5. Équilibrage : les règles d'or

1. **Aucune spirale infinie.** Un riche club ne doit pas tout acheter : plafond salarial, joueurs qui refusent de cirer le banc, et clubs IA qui se renforcent aussi.
2. **Progression visible mais lente.** L'avatar part entre 55 et 60 de note et atteint 85-90 vers 27 ans s'il est bon. Il ne dépasse jamais 92 (règle du CdC).
3. **Chaque décision a un coût.** Recruter coûte de la cohésion, s'entraîner fort expose aux blessures, faire jouer les jeunes peut coûter des points.
4. **Le terrain décide.** Un bon match joué doit compter plus que n'importe quelle statistique de gestion. Les bonus de moral et de cohésion restent légers (±3 % au plus).
5. **Tests automatiques d'équilibrage** (dans la lignée de `career_test`) : simuler 20 saisons sans joueur humain et vérifier :
   - que les meilleurs clubs varient d'une saison à l'autre ;
   - que l'argent reste dans des bornes raisonnables ;
   - que l'âge moyen reste stable ;
   - que l'avatar n'est pas invincible.

---

## 6. Architecture technique proposée

**Nouveaux modules C :**
- `career_world.c` : monde persistant, vieillissement, transferts IA, centre de formation ;
- `career_season.c` : calendrier, championnat et coupe, récompenses ;
- `career_finance.c` : budget, contrats, installations ;
- `career_events.c` : messagerie et événements narratifs (les événements sont des tables de données, pas du code) ;
- `career_player.c` et `career_team.c` : règles propres à chaque mode.
- `career.c` reste la façade utilisée par l'interface.

**Interface :**
- `ui_career.c` est découpé en `ui_career_hub.c`, `ui_career_squad.c`, `ui_career_market.c` et `ui_career_player.c` ;
- un widget de **liste triable et filtrable** est partagé entre le marché, l'effectif et les statistiques.

**Sauvegarde :**
- passage à `CAREER_VERSION 2`, avec **migration** automatique d'une carrière v1 (pas de perte pour les testeurs) ;
- taille estimée de 25 à 40 Ko par carrière : monde (13 Ko) + contrats + statistiques + messages. C'est négligeable pour la Memory Stick ;
- écriture atomique, comme aujourd'hui.

**Mémoire :**
- en jeu, la carrière occupe moins de 64 Ko de RAM, contre 24 Mo disponibles pour le jeu sur une PSP-1000. Aucune contrainte.

---

## 7. Faut-il passer en C++ ?

**Non. Ce n'est pas nécessaire pour ce projet, et ce serait même contre-productif.** Voici pourquoi.

| Argument pour le C++ | Réalité dans ce projet |
|---|---|
| « Les grands jeux sont en C++ » | Vrai pour les moteurs de 200 personnes, qui ont besoin de classes, de templates et d'écosystèmes (Unreal, middleware). Sur PSP, beaucoup de jeux et la quasi-totalité des homebrews sont en C ou en « C avec quelques classes ». La qualité d'un jeu vient de la conception et des tests, pas du langage. |
| Organisation du code | Le C99 du projet est déjà découpé en modules clairs (match, gardien, balles arrêtées, carrière, UI, rendu). Les carrières enrichies se structurent tout aussi bien en modules C, avec des tables de données. |
| Performance | Identique. Le même compilateur (gcc) produit le même code machine. |
| Sécurité mémoire | Elle vient de nos tests ASan, UBSan et clang-tidy, qui sont déjà en place. |
| Coût d'une migration | Réécrire et retester environ 14 000 lignes, adapter le shim PC, les outils et la CI, et augmenter la taille de l'EBOOT (runtime C++, exceptions). Le risque de régression est élevé, et le joueur n'y gagne rien de visible. |
| Sauvegardes | Nos structures de taille fixe sont écrites telles quelles, ce qui est simple, vérifié à la compilation et versionné. Les classes C++ compliqueraient cela sans bénéfice. |

**Quand le C++ deviendrait-il pertinent ?** Seulement en cas de passage à un moteur tiers écrit
en C++, ou d'une équipe de plusieurs développeurs habitués au C++. Même dans ce cas,
la PSP supporte un mélange C et C++, ce qui permettrait une transition partielle sans tout réécrire.

**Décision : on reste en C99.** On investit l'effort dans les fonctionnalités de carrière
ci-dessus, qui sont exactement ce qui fera la différence pour le joueur.

---

## 8. Plan de livraison conseillé

| Version | Contenu | Résultat pour le joueur |
|---|---|---|
| **2.3 : socle** | C1 monde persistant, C2 calendrier (championnat + coupe), C3 vieillissement, C6 statistiques, C12 3 emplacements, E1 effectif de 12, sauvegarde v2 avec migration | « Mon monde vit, je retrouve mes rivaux » |
| **2.4 : carrière joueur** | J5 note en direct, J6 objectifs de match, J11 confiance du coach et statut, J15-J16 contrats et choix du club, J23-J24 caméra et demande de passe, N3 écrans de transition | « Je me bats pour ma place, je choisis mon destin » |
| **2.5 : carrière équipe** | E2 composition et tireurs, E3 tactique, E6-E8 vrai marché et offres, E12-E13 budget et contrats, E15 objectifs du président, E20 tactique en pause | « Je construis mon équipe et je gère mon club » |
| **2.6 : profondeur** | J7 mini-jeux d'entraînement, J8 traits, E9 recruteurs et pépites, E11 centre de formation, E14 installations, C4 transferts IA, C8 blessures et suspensions, C9 forme | « Chaque saison raconte une histoire différente » |
| **3.0 : légende** | J17 sélection et coupe d'Afrique fictive, N1 événements, N2 derbys, C7 récompenses, C11 salle des trophées, J21 presse, J22 retraite → carrière d'entraîneur, N6 défis | « Je deviens une légende du football africain » |

Chaque version reste jouable et testable seule, avec des tests automatiques d'équilibrage sur 20 saisons.
