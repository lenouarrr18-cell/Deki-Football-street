# Maquettes des menus (§10.1)

Écran 480×272. Tous les menus s'affichent sur un match de démonstration en arrière-plan.

Depuis la version 1.2, les écrans principaux sont en fenêtres. Captures produites sur PC par
`tools/ui_preview.c` avec le vrai code de l'interface (le terrain 3D y est remplacé par un fond uni) :
[menu](captures/menu_exhibition.png), [exhibition](captures/exhibition.png),
[pause](captures/pause.png), [parade](captures/match_parade.png), [plongeons](captures/plongeons.png).
Version 1.3 (vrai moteur de rendu sur PC, `scripts/scene-preview.sh`) : [terre](captures/terre-1.3.png), [synthétique de nuit](captures/synthe-1.3.png), [béton](captures/beton-1.3.png), [urbain](captures/urbain-1.3.png), [but](captures/terre_but-1.3.png), [ralenti](captures/terre_ralenti-1.3.png), [menu](captures/menu-1.3.png), [options](captures/options-1.3.png).

```
MENU PRINCIPAL (1.2)
+--------------------------------------------------------------+
| DEKI  FOOTBALL STREET                              LAG (logo) |
+--------------------------------------+-----------------------+
| MATCH EXHIBITION                     | Match exhibition      |
| Match rapide contre l'IA      (logo) |                       |
+------------------+-------------------+    [joueur 3D animé]  |
| Carrière équipe  | Carrière joueur   |                       |
| Gère ton club    | Ta légende        |                       |
+------------------+-------------------+ De 2v2 à 6v6,         |
|    Tutoriel      | Éditeur de clubs  | 4 terrains...         |
+-----------+------+-----+-------------+-----------------------+
|  Options  | Commandes  |  Crédits    |
+-----------+------------+-------------+
| INFO | astuces qui défilent ...                               |
+--------------------------------------------------------------+
```

Version 1.0 (liste simple), conservée pour mémoire :

```
MENU PRINCIPAL                       MATCH EXHIBITION
+------------------------------+     +----------------------------------------+
|            DEKI              |     |            MATCH EXHIBITION            |
|       FOOTBALL STREET        |     | Domicile        < AS Baobab (52) >     |
|   +----------------------+   |     | Extérieur              Équipe de rue   |
|   | Match exhibition     |   |     | Format                 5 contre 5      |
|   | Carrière équipe      |   |     | Buts           Handball, avec gardien  |
|   | Carrière joueur      |   |     | Terrain             Béton de quartier  |
|   | Tutoriel     nouveau |   |     | Durée                       3 minutes  |
|   | Éditeur de clubs     |   |     | Difficulté                     Normal  |
|   | Options              |   |     | Limites          Murets (jeu continu)  |
|   | Commandes            |   |     | Fautes                            Oui  |
|   | Crédits              |   |     |            LANCER LE MATCH             |
|   +----------------------+   |     | Gauche/Droite : modifier  Rond : retour|
+------------------------------+     +----------------------------------------+

MATCH (HUD)                          CARRIÈRE : TABLEAU DE BORD
+------------------------------+     +----------------------------------------+
|     | BAO  2 - 1  MAN |      |     | (logo) AS Baobab                       |
|     |      1:42       |      |     | Tournoi de quartier - saison 1         |
|                              |     | Budget : 1500 F  Trophées : 0          |
|        [terrain 3D]          |     | Objectif : Gagner le tournoi pour monter|
|                              |     | Quart de finale                        |
| 10 K. Diallo                 |     | (logo) contre US Lagune (49, Pressing) |
| [endurance]          60 fps  |     |   Jouer le match / Classement / Effectif|
+------------------------------+     |   Recrutement / Entraînement / Quitter  |
                                     +----------------------------------------+
```

Autres écrans : pause (menu à gauche, statistiques en direct à droite), remplacements
(qui sort, qui entre, endurance), résultat (score, tirs au but, homme du match, notes de l'équipe),
classement, effectif (liste + attributs détaillés), recrutement, entraînement, progression de
l'avatar, éditeur de club (aperçu 3D du maillot et logo), éditeur de joueur (aperçu 3D tournant),
clavier virtuel, tutoriel (bandeau d'instructions en haut du terrain).
