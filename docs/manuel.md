# Manuel du joueur — DEKI FOOTBALL STREET 1.3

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
  changement de joueur (manuel, semi-assisté, assisté), radar du terrain, ralenti après un but.
- **Commandes** et **Crédits**.

Commandes détaillées : voir `docs/commandes.md`. Règles complètes : `docs/regles.md`.

## En match

- Habillage façon retransmission : tableau de score en haut à gauche (équipes, score, chrono),
  radar du terrain en bas au centre (joueurs, ballon ; désactivable dans les Options).
- Le joueur contrôlé porte un anneau cyan au sol avec une flèche dans son sens de course, et une
  étiquette au-dessus de lui (numéro, nom, barre d'endurance). Un petit repère blanc indique le
  coéquipier que L sélectionnera.
- Tir : maintenez le bouton pour remplir la jauge « TIR » (au-dessus du radar), relâchez pour frapper.
- Après un but : bandeau aux couleurs de l'équipe, puis ralenti de l'action avec une caméra TV
  (X pour passer ; désactivable dans les Options).
- Les gardiens plongent sur les tirs puissants (ras du sol ou en lucarne) : ils captent le ballon
  ou le détournent sur le côté. Une belle parade déclenche un ralenti et le bandeau « PARADE ! ».
- Les frappes puissantes laissent une traînée derrière le ballon.
- Le sprint et les gestes techniques fatiguent ; un joueur épuisé ralentit et rate plus ses gestes.
- Avec le ballon : passe vers le coéquipier visé, passe en profondeur dans sa course, passe lobée,
  tir, crochet, protection du ballon (R sans direction).
- Sans le ballon : tacle (attention aux fautes par derrière), changement de joueur avec L.
- Après un but de votre équipe, le bouton de geste change la célébration.
- START : pause (reprendre, recommencer, remplacements, commandes, quitter) avec les statistiques
  du match en direct (tirs, passes réussies, tacles, arrêts).

## Carrière équipe

Progression : **tournoi de quartier** (élimination à 8) → **coupe communale** (élimination à 8)
→ **championnat régional** (ligue à 6, les 2 premiers montent) → **championnat national**
(ligue à 8, les 2 premiers montent) → **coupe africaine** (élimination à 8).
Si vous échouez, vous rejouez le même niveau la saison suivante.

- **Effectif** : X sur un joueur puis X sur un autre pour les échanger ; les 5 premiers sont titulaires.
- **Recrutement** : 6 joueurs libres par compétition, payés avec le budget (primes de victoire,
  de titre et de montée). La recrue remplace le joueur choisi.
- **Entraînement** : choisissez l'axe de travail ; l'effectif progresse un peu après chaque match,
  dans la limite du niveau de la compétition.
- **Classement** : tableau de la ligue ou équipes encore en lice, et vos derniers résultats.
- Abandonner un match en cours compte comme une défaite 0-3.
- La carrière est sauvegardée après chaque match et à chaque changement important.

## Carrière joueur

Vous contrôlez uniquement votre joueur (L : demander la passe ; les coéquipiers vous cherchent plus).
Chaque match rapporte de l'expérience selon votre note, vos buts et vos passes décisives ;
tous les 100 points d'expérience, vous gagnez 2 points d'attribut à répartir dans **Progression**.
Les attributs sont plafonnés selon le niveau (vous n'êtes jamais invincible). Quand votre club monte,
un club du niveau supérieur vous recrute. Objectif de chaque compétition : un nombre de buts.

## Éditeur

Club : nom et abréviation (clavier virtuel), forme et couleurs du logo, maillots et shorts domicile
et extérieur, motif du maillot (uni, rayures, cerceaux, écharpe, moitiés, fines rayures), style de jeu, effectif. Joueur : nom, numéro, poste, pied fort, personnalité,
couleur de peau, coiffure, accessoire, attributs. Les clubs créés apparaissent dans l'exhibition
et peuvent démarrer une carrière équipe. Supprimer un club ne touche pas aux carrières en cours.

## Sauvegardes

Dossier `PSP/SAVEDATA/DEKIFS00000` : `OPTIONS.BIN`, `CLUBS.BIN`, `CAREERT.BIN` (carrière équipe),
`CAREERP.BIN` (carrière joueur), et leurs copies de secours `.BAK`. Chaque fichier est vérifié
(somme de contrôle) ; une écriture interrompue ne détruit jamais la dernière sauvegarde valide.
