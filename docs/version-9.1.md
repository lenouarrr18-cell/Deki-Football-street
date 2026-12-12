# Version 9.1 : arbitrage, regard, conférence de presse

Suite de la 9.0, à partir d'un nouvel audit mesuré (`scripts/gameplay-stats.sh`, plus d'un millier de
fautes analysées). Captures : [`captures/9.1/`](captures/9.1/).

## 1. Arbitrage réaliste (lois du jeu)

| Relevé | Avant | 9.1 |
|---|---|---|
| Trop de cartons | environ une faute sur trois sanctionnée (35 %), rouges tirés au hasard | environ une sur cinq (22 %) : glissade par derrière souvent avertie, tacle imprudent rarement (plus souvent pour un joueur agressif) |
| Occasion de but manifeste | inexistante | un attaquant qui file seul au but avec le ballon, fauché par derrière sans autre défenseur pour couvrir : **rouge**. Dans la surface, une tentative de jouer le ballon ne vaut qu'un **jaune** (le penalty répare déjà l'occasion, loi 12). Commentaire dédié |
| Avantage sans suite | l'avantage était définitif, même si l'équipe perdait le ballon aussitôt | l'arbitre attend 3 s : si l'équipe qui a subi la faute perd le ballon (sans avoir frappé), il **revient à la faute** (coup franc à l'endroit de la faute) |

Vérifié par `sim_test` (`test_referee_91`).

## 2. Mouvements encore plus humains

- **Regard** : la tête suit le ballon (le cou tourne jusqu'à 65°, le buste prend le reste) et se lève
  ou se baisse selon sa hauteur. Le porteur alterne des coups d'œil au ballon et la tête relevée
  pour voir le jeu.
- **Réception** : à l'approche d'une passe, le receveur écarte les bras pour l'équilibre et fléchit
  les appuis, prêt à amortir.
- Tout passe par le fondu inertiel de la 9.0 : pas de saut quand un geste commence ou finit.
- Outil `preview` : vue 5 (regard et réception) ; correction de la pose de base de l'outil.

## 3. Conférence de presse d'après-match (carrières manager et joueur)

Après chaque match de club, un journaliste pose une question selon ce qui s'est passé : large
victoire, victoire, nul, défaite, lourde défaite, derby gagné ou perdu (manager) ; triplé, but,
grosse prestation, match raté, banc de touche ou analyse du match (joueur).

| Ton | Manager | Joueur |
|---|---|---|
| Humble | protège et rassure le groupe | plaît au coach |
| Ambitieux | enflamme les supporters, engage (une promesse de victoire après un nul est jugée au match suivant) | fait monter la popularité, agace parfois le coach |
| Exigeant | secoue le groupe (moral en baisse) mais plaît au président | « si ça continue, je partirai » : envie de départ, coach fâché |

Répéter le même discours l'use (moitié de l'effet à la 3e fois, plus rien ensuite). Rond : pas de
commentaire. Chaque déclaration est reprise dans la messagerie.

## 4. Autres corrections

| Relevé | Correction |
|---|---|
| Outil d'aperçu des animations : pose de base en léger déséquilibre | état de chute initialisé à « aucun » |
