# DEKI FOOTBALL STREET

Jeu de football de rue africain en 3D pour PSP (homebrew `EBOOT.PBP`), jouable dans l'émulateur
PPSSPP sur Android, Windows, etc. Cahier des charges :
[`docs/DEKI_FOOTBALL_STREET_Cahier_des_charges.docx`](docs/DEKI_FOOTBALL_STREET_Cahier_des_charges.docx).

## État : version 12.0 (vrais corps humains MakeHuman préparés dans Blender, skinning matériel), à tester dans PPSSPP

| Phase | Contenu | État |
|---|---|---|
| 0 | Compilation, EBOOT minimal, procédure reproductible | validée sur PPSSPP Android |
| 1-2 | Match jouable 2v2 à 6v6, IA, gardiens, petit poteau, 4 terrains | v0.02 validée ; v1.0 à tester |
| 3 | Gameplay complet : passes (courte, profondeur, lobée), tir, tacle, gestes, protection, célébrations, endurance, attributs, personnalités, styles, difficulté | à tester |
| 4 | Règles : murets ou sorties (touche, corner, renvoi), fautes (coup franc, penalty), but en or, tirs au but, remplacements, statistiques et notes | à tester |
| 5 | Carrière équipe et carrière joueur, éditeurs de clubs et de joueurs, sauvegardes, tutoriel, son, options | à tester |
| 6 | Images du menu PSP, paquet de distribution, documentation complète | fait |
| 2.1 | Balles arrêtées : ballon immobile jusqu'à la frappe, visée au stick (chevrons au sol), mur sur coup franc, touche à deux mains, coup d'envoi en passe, penalty avec choix du plongeon ; IA qui tire ses coups francs ; séance de tirs au but jouée avec panneau ; points de penalty ; radar translucide ; audit complet des incohérences ([`docs/audit-incoherences.md`](docs/audit-incoherences.md)) | à tester |
| 3.0 | Carrières refondues ([`docs/carrieres-vision.md`](docs/carrieres-vision.md)) : monde persistant de 40 clubs en 5 divisions, saison de 10 semaines (championnat + coupe, montées/descentes), vieillissement et transferts entre clubs de l'IA, messagerie et presse, statistiques, récompenses, palmarès et 24 succès, blessures, suspensions, forme, fraîcheur, moral, 3 emplacements par mode. **Carrière joueur** : confiance de l'entraîneur et statut (entrée à la mi-temps pour un remplaçant), objectifs de match, note en direct, bulle « Passe ! », ateliers d'entraînement joués, traits spéciaux actifs en match, boutique, offres de clubs et prêts, sélection nationale fictive (coupe des nations), retraite, score de légende, reconversion en entraîneur. **Carrière équipe** : effectif de 12 (réserve), capitaine, contrats, entraînement individuel, dispositif / mentalité / style / tireurs (aussi en pause), mercato avec fenêtres, contre-propositions et offres reçues, recruteurs et centre de formation, finances détaillées, installations, staff, président (limogeage et offres d'emploi), supporters, cohésion ; événements à choix, derbys, matchs simulés commentés | à tester |
| 3.1 | Présentation « télé » : avant-match animé (survol du stade, entrée des joueurs depuis le tunnel, alignement, compositions des deux équipes, titre de la compétition et derbys), mi-temps et fin de match en plan large avec score, buteurs et statistiques comparées, bandeau de but (minute, buteur, doublé, coup du chapeau), commentaire enrichi (égalisation, avantage, retournement, but tardif, ambiance pendant les temps calmes, dernière minute, but en or), ralentis multi-angles (bord du terrain, derrière le but, plan large, gros plan ; Gauche/Droite pour changer, second passage automatique), cérémonie du trophée en 3D en fin de saison (coupe ou bouclier, joueurs en fête, confettis, caméra en orbite), transitions animées entre les menus ; option « Présentation télé » | à tester |
| 4.0 | **Multijoueur** : match à deux sur la même PSP (duo contre l'IA ou face à face : J1 stick + L, J2 boutons + R, action contextuelle passe / tir chargé / tacle), match **ad hoc** entre deux PSP (Wi-Fi local, PPSSPP) en lockstep déterministe avec détection de désynchronisation. **Modes** (nouveau menu « Modes de jeu ») : tournoi de quartier (2 poules, demi-finales, finale, trophée), roi du terrain (le gagnant reste, challengers de plus en plus forts, record), défis du jour (3 par jour, étoiles), matchs à thème (sans gardien, buts de loin doublés, mort subite, ballon fou). **IA tactique** : contre-attaques, pressing haut, bloc bas quand elle mène, urgence quand elle est menée, corners joués court ou en retrait, règle de l'avantage, jaune au cumul de fautes, niveau Légende. **Ambiance** : météo (pluie qui ralentit les joueurs et fait filer le ballon, vent de poussière, soirée), chants de tribune (claps, « o-lé »), musique de match, 4 décors de stade (quartier, marché, front de mer, cité), densité du public, couleur des banderoles | à tester |
| 4.1 | **Audit du gameplay** ([`docs/audit-gameplay-4.1.md`](docs/audit-gameplay-4.1.md)), mesuré sur des centaines de matchs simulés (`scripts/gameplay-stats.sh`). Passes réussies de 30 % à 80 % : l'IA lit les lignes de passe, le receveur vient au-devant du ballon, une seule tentative d'interception par défenseur. L'**IA sprinte** (et s'épuise) : le sprint balle au pied ne suffit plus à la semer. Défense : couverture du dernier défenseur, tacles au contact, porteur qui contourne, passe en retrait au gardien. Pressing d'un coéquipier (Rond maintenu) réparé. Vrais tirs cadrés. Face-à-face à deux sans avantage de difficulté. Fautes « par derrière » bien classées | à tester |
| 12.0 | **De vrais joueurs** ([`docs/version-12.0.md`](docs/version-12.0.md), captures [`docs/captures/12.0/`](docs/captures/12.0/)). Corps humains issus du maillage MakeHuman (CC0), préparés par script dans Blender (morphologie athlétique, poids des os, vêtements découpés et décollés, textures cuites avec Cycles : lèvres, sourcils, paupières, occlusion ambiante) ; 4 visages, 16 coiffures construites sur le cuir chevelu, yeux, mains (gants du gardien) ; skinning matériel du GE (8 os par pièce) ; version allégée pour les joueurs lointains et les ombres (865 triangles contre 3 493) | à tester |
| 11.0 | **La défense répond, la carrière se resserre** ([`docs/version-11.0.md`](docs/version-11.0.md), captures [`docs/captures/11.0/`](docs/captures/11.0/)). Défenseurs qui coupent la ligne de passe entre le porteur et leur attaquant ; remises de la tête et relances longues du gardien mieux visées et comptées honnêtement (passes réussies 62 % en 3v3, 75-76 % en 5v5 et 6v6) ; but attribué au tireur quand le gardien touche un ballon déjà rentré ; carrière joueur : concurrent au poste et duel hebdomadaire ; carrière manager : réunion avec le président à mi-saison (budget, objectif, cap) | à tester |
| 10.0 | **L'IA qui se démarque, la mi-temps qui compte** ([`docs/version-10.0.md`](docs/version-10.0.md), captures [`docs/captures/10.0/`](docs/captures/10.0/)). Joueurs sans ballon qui cherchent l'espace libre et une ligne de passe ouverte (écart au défenseur +10 %) ; causerie de mi-temps en carrière équipe et mot du coach en carrière joueur ; courbe des temps forts ; statistiques de passes corrigées (précision qui pouvait dépasser 100 %) | à tester |
| 9.1 | **Arbitrage, regard, conférence de presse** ([`docs/version-9.1.md`](docs/version-9.1.md), captures [`docs/captures/9.1/`](docs/captures/9.1/)). Cartons ramenés à une faute sur cinq, rouge pour une occasion de but manifeste annulée (jaune dans la surface), retour à la faute après un avantage sans suite ; tête qui suit le ballon, posture de réception ; conférence de presse d'après-match aux trois tons dans les deux carrières | à tester |
| 9.0 | **Jouer comme des humains** ([`docs/version-9.0.md`](docs/version-9.0.md), captures [`docs/captures/9.0/`](docs/captures/9.0/)). **Règles** : changement de côté, temps additionnel, expulsion définitive, but sur touche refusé. **Passes** : erreur selon la qualité, dosage selon le terrain, contrôles et amortis réalistes, 84 % de passes réussies (75 % avant). **Animation** : fondu inertiel entre les gestes, marche, foulée naturelle, course à reculons, pas chassés. **Carrière manager** : causerie, rapport adverse, choc des styles, vestiaire (frustration, demande de transfert, promesses), rapport du staff. **Carrière joueur** : ambitions de saison, bureau du coach, course au Ballon d'Or | à tester |
| 8.0 | **L'étape ultra supérieure** ([`docs/version-8.0.md`](docs/version-8.0.md), captures [`docs/captures/8.0/`](docs/captures/8.0/)). **Incohérences signalées** : engagement au centre à la mi-temps, receveur qui vient au ballon, jeu en une touche (reprise directe, tap-in, remise, lob) au lieu du tacle sur les passes de son équipe, relance du gardien sur un côté ou dégagement long, bloc qui s'écarte à la relance, gardien dirigeable ballon en main et sur les six mètres. **Audit** : pas de hors-jeu sur corner, touche, six mètres ; main au joueur visé par un centre ; placements de corner et de touche ; passe en retrait jouée au pied ; statistiques de tirs cadrés. **3D** : 16 coiffures (pics, crête teinte, tresses plaquées, queue de cheval, boucles, platine), gabarits variés, foulée athlétique. **Menus** : sélection qui glisse, faisceaux et poussières, Options défilantes | à tester |
| 7.0 | **L'étape supérieure** ([`docs/version-7.0.md`](docs/version-7.0.md), captures [`docs/captures/7.0/`](docs/captures/7.0/)). **Gameplay** : contrôle orienté (stick à la réception, R pour pousser loin), appel en profondeur commandé (L + Rond), feinte de frappe (passe pendant la charge), hors-jeu facultatif (sorties, 4v4 et plus), défenseurs qui suivent les appels. **Animations** : retourné acrobatique, ciseau, amorti de la poitrine, transitions en fondu, 10 coiffures, 3 motifs de maillot. **Compétition** : classement des Divisions face à 9 clubs IA (match décisif contre le leader, buteurs et passeurs), coupe des clubs à 16 en élimination directe, palmarès et 17 succès, récompenses (3 ballons, 3 maillots, stade des champions), sauvegarde v8. **Présentation** : chants selon le score (tambours, sifflets, victoire), commentaire contextuel (enjeu, but acrobatique, infériorité, hors-jeu), après-match détaillé (12 statistiques, déroulé des buts), 3 angles de ralenti en plus, menus animés | à tester |
| 6.0 | **Version compétitive** ([`docs/competitif-6.0.md`](docs/competitif-6.0.md)). **Commandes façon PES** par défaut ([`docs/commandes.md`](docs/commandes.md)) : avec le ballon, X passe, Carré tir, Rond centre, Triangle passe en profondeur, L appui bref geste, R sprint, L + R super annulation ; sans le ballon, X pression, Carré interception et tacle debout, Rond tacle glissé, Triangle sortie du gardien, Carré maintenu second défenseur, L curseur (et appel en carrière joueur). Ancienne disposition en préréglage B. **Mode Divisions** : échelle de 10 divisions, saisons de 10 matchs, montée, maintien, descente, match décisif, abandon compté 0-3, titres et meilleure division sauvegardés. **Tirs au but** directs et **entraînement libre** (sans chrono, face à un gardien). **Assistances** : passes assistées, semi-assistées ou manuelles, visée des tirs assistée ou manuelle. IA Légende plus forte | à tester |
| 5.0 | **Vraie 3D** ([`docs/refonte-5.0.md`](docs/refonte-5.0.md)) : caméra télé qui pivote, anticipe et zoome (parallaxe), tremble sur les buts ; **ombres portées** des joueurs animés, des poteaux et de la barre (deux par projecteur la nuit) ; brouillard de profondeur, ciel à horizon mobile, collines, ville et nuages lointains ; éclairage selon l'heure et la météo avec lumière renvoyée par le sol. **Stade** : tribune à gradins avec toit, virages derrière les buts, jusqu'à ~1 000 **supporters 3D** aux couleurs de leur équipe (ola, debout sur les occasions, écharpes tendues sur les buts de leur équipe), pylônes de 16 m avec halos, terrain usé devant les buts. **Menus** : stade survolé par une caméra de grue, tuiles en verre, entrée en cascade, reflet sur la tuile choisie. **Ballon** : traînée de l'air, rebond qui freine, résistance au roulement ; remplacements de l'IA seulement à l'arrêt du jeu | à tester |
| 2.2 | Simulation à pas fixe (identique à 20 ou 60 i/s) ; ballon à 32 panneaux qui roule dans sa direction ; joueurs avec mollets, genoux et mâchoire ; `match.c` découpé en 3 modules ; CI plus rapide (cache du SDK), `-Werror`, release auto sur tag ; analyse statique `scripts/lint.sh` ; feuille de route complète ([`docs/feuille-de-route.md`](docs/feuille-de-route.md)) | à tester |
| 2.0 | Gameplay « pro » : gardiens refaits (placement sur l'angle, sorties dans les pieds, captation des centres et poing, plongeons recalculés en direct, parades qui sortent du cadre, relance à la main) ; inertie des joueurs et inclinaison dans les virages, duels d'épaule, déséquilibres ; contrôle de la poitrine, têtes, reprises de volée, déviations ; tacle debout et tacle glissé, cartons et exclusions temporaires ; interceptions actives, jockey, pressing d'un coéquipier ; tir visé au stick, tir placé enroulé, piqué, poteaux et barre ; une-deux, centres ; 6 gestes techniques selon la direction ; changement de joueur directionnel ; IA (marquage, appels en profondeur, passes dans la course, choix du tir) ; nouvelles animations (tête, volée, piqué, tacle debout, déséquilibre, jockey, roulette, sombrero, poing, sortie, relance), bouche et chaussures ; filet qui se gonfle, public qui réagit aux occasions ; commentaire à l'écran, cartons, coup d'envoi, statistiques (possession, tirs cadrés, interceptions, cartons) | à tester |
| 1.3 | Refonte graphique : sol texturé (bandes de tonte, béton, latérite, terrain peint), ciel en dégradé, match de nuit sous projecteurs, panneaux publicitaires, tribune de supporters, immeubles à fenêtres, palmiers, poteaux ronds et filets, ombres douces ; maillots texturés (6 motifs, numéros, écusson) ; police lisse ; interface en dégradés et bandeaux inclinés ; tableau de score TV, radar, étiquette du joueur contrôlé, bandeau de but ; ralenti après chaque but ; caméra plus proche | à tester |
| 1.2 | Menu principal en tuiles et fenêtres, face-à-face, statistiques en pause ; plongeons en 4 temps (ras du sol, lucarne, parade, ralenti) ; changement de joueur manuel / semi-assisté / assisté ; jauge de tir ; traînée du ballon | à tester |
| 1.1 | Joueurs 3D articulés (squelette, maillages arrondis, éclairage), animations de course, frappe, tacle, plongeon du gardien, célébrations ; ballon à pentagones | à tester |

Captures des nouveautés 4.0 (modes de jeu, match à deux, météo, décors de stade ; `scripts/scene-preview.sh build-tests/v4 quatre`) : [`docs/captures/v4.0/`](docs/captures/v4.0/).

Captures de la présentation télé 3.1 (vrai moteur de rendu exécuté sur PC, `scripts/scene-preview.sh build-tests/tv tele`) : [`docs/captures/tele-3.1/`](docs/captures/tele-3.1/).

Captures des carrières 3.0 (vraie interface exécutée sur PC, `scripts/ui-preview.sh`) : [`docs/captures/carrieres-3.0/`](docs/captures/carrieres-3.0/).

Captures de la 2.2 (vrai moteur de rendu exécuté sur PC, `scripts/scene-preview.sh`) : [`docs/captures/`](docs/captures/).

Aperçu des nouveaux joueurs 3D (rendu sur PC par `tools/preview.c`) : [`docs/apercu-joueurs-3d.png`](docs/apercu-joueurs-3d.png).

Liste de vérification pour le test : [`docs/plan-de-tests.md`](docs/plan-de-tests.md).

## Contenu

- **Match exhibition** : 40 clubs fictifs sur 5 niveaux, équipes de rue ou vos clubs créés ;
  2v2 à 6v6 ; buts de handball avec gardien ou petit poteau ; béton, terre battue, synthétique,
  urbain aménagé ; murets ou sorties ; fautes ; durée et difficulté réglables.
- **Carrière équipe** : du tournoi de quartier à la coupe africaine (coupes et ligues), budget,
  recrutement, entraînement, effectif, classement.
- **Carrière joueur** : création de l'avatar, contrôle de ce seul joueur, appel de balle,
  expérience et attributs plafonnés, transferts.
- **Éditeur** : clubs (nom, abréviation, logo, maillots, style, effectif) et joueurs
  (apparence, poste, personnalité, attributs) avec clavier virtuel.
- **Tutoriel** guidé en 7 étapes.
- **Son** 100 % synthétisé par le jeu (aucun fichier audio) : frappes, rebonds, sifflet, public,
  musique d'inspiration afrobeat ; volumes séparés.
- **Sauvegardes** versionnées avec somme de contrôle, écriture sûre et copie de secours.
- **Options** : caméra (distance, hauteur, réactivité), deux préréglages de commandes, fps.

## Commandes (préréglage A)

| Bouton | Action |
|---|---|
| Stick / croix | Se déplacer |
| R | Sprint ; immobile avec le ballon : protéger |
| X | Passe |
| Carré | Tir (maintenir : jauge de puissance) ; sans le ballon : tacle |
| Rond | Passe en profondeur (R + Rond : lobée) |
| Triangle | Geste technique ; après un but : célébration |
| L | Changer de joueur, vers le repère blanc (carrière joueur : demander la passe) |
| START | Pause, remplacements |

Préréglage B et détails : [`docs/commandes.md`](docs/commandes.md).

## Installer et jouer

Chaque push compile l'EBOOT dans GitHub Actions : artefact **DekiFootballStreet-EBOOT**.
Décompresser dans `PSP/GAME` pour obtenir `PSP/GAME/DekiFootballStreet/EBOOT.PBP`, puis lancer dans PPSSPP.
Détails : [`docs/installation.md`](docs/installation.md).

## Compiler

```bash
sudo ./scripts/install-pspdev.sh /opt   # une seule fois
./scripts/test.sh                        # tests sur PC (match, carrières, sauvegardes, interface)
./scripts/lint.sh                        # analyse statique (clang-tidy)
./scripts/build.sh                       # produit build/EBOOT.PBP
./scripts/package.sh                     # produit dist/DekiFootballStreet-3.1.zip
```

Procédure détaillée : [`docs/phase0-compilation.md`](docs/phase0-compilation.md).

## Documentation

| Document | Contenu |
|---|---|
| [`docs/feuille-de-route.md`](docs/feuille-de-route.md) | Scan complet, oublis du cahier des charges, améliorations prioritaires |
| [`docs/carrieres-vision.md`](docs/carrieres-vision.md) | Vision des carrières joueur et équipe, plan 2.3 → 3.0, choix C99 / C++ |
| [`docs/manuel.md`](docs/manuel.md) | Manuel du joueur |
| [`docs/regles.md`](docs/regles.md) | Règles du jeu appliquées par le moteur |
| [`docs/commandes.md`](docs/commandes.md) | Liste des commandes |
| [`docs/maquettes-menus.md`](docs/maquettes-menus.md) | Maquettes des menus |
| [`docs/architecture.md`](docs/architecture.md) | Architecture technique |
| [`docs/plan-de-tests.md`](docs/plan-de-tests.md) | Tests automatiques et liste de tests PPSSPP |
| [`docs/journal-bugs.md`](docs/journal-bugs.md) | Journal des bugs |
| [`docs/installation.md`](docs/installation.md) | Installation et versions testées |
| [`docs/credits-licences.md`](docs/credits-licences.md) | Crédits et licences |

## Organisation du code

| Fichier | Rôle |
|---|---|
| `src/main.c` | Point d'entrée PSP, boucle de jeu, mesure du temps |
| `src/input.c` | Commandes, préréglages A/B |
| `src/match.c` | Règles, physique, IA, fautes, remises en jeu, remplacements, notes (sans PSP) |
| `src/career.c` | Compétitions, classements, finances, marché, avatar (sans PSP) |
| `src/data.c` | Attributs, personnalités, styles, clubs fictifs (sans PSP) |
| `src/render.c` | Rendu 3D libgu, éclairage, décor, caméra, texte, logos, aperçu des joueurs |
| `src/anim.c`, `src/mesh.c` | Squelette, animations et maillages 3D des joueurs (sans PSP) |
| `src/ui.c`, `src/ui_career.c`, `src/ui_editor.c` | Écrans : menus, match, carrières, éditeurs, tutoriel |
| `src/lang.h`, `src/lang_fr.c` | Textes de l'interface (localisation) |
| `src/synth.c`, `src/audio.c` | Synthétiseur et sortie audio |
| `src/savefmt.c`, `src/save.c` | Formats de sauvegarde et écriture sûre |
| `tests/` | `sim_test`, `career_test`, `unit_test`, `anim_test`, `ui_smoke_test` |
| `tools/preview.c`, `tools/ui_preview.c` | Aperçus sur PC des poses des joueurs et des écrans (images) |
| `scripts/` | Installation de PSPDEV, compilation, tests, paquet, images du menu |
