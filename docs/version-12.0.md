# Version 12.0 : de vrais joueurs

Captures : [`captures/12.0/`](captures/12.0/).

Les joueurs « jouets » (ellipsoïdes et cylindres) laissent la place à de **vrais corps humains**,
sculptés à partir du maillage de base de **MakeHuman** (licence CC0) et préparés dans **Blender**.
Ils sont animés par le squelette du jeu, avec le *skinning* matériel du processeur graphique de la PSP.

## 1. La chaîne d'assets (`tools/assets/`)

Tout est généré par script, reproductible, sans retouche à la main :

```
/chemin/vers/python-avec-bpy tools/assets/build_players.py      # écrit src/player_assets.c
/chemin/vers/python-avec-bpy tools/assets/build_players.py --preview dossier/   # rendus Cycles
```

`bpy` est Blender sous forme de module Python (`pip install bpy`, Python 3.13). Étapes :

| Étape | Outil | Détail |
|---|---|---|
| Morphologie | MakeHuman (cibles `.target`) | homme jeune, athlétique, proportions idéales ; 4 visages (nez, bouche, menton, sourcils), même crâne pour que les coiffures aillent à tous |
| Poids des os | Blender, *bone heat* | 13 os du squelette du jeu ; aucun sommet orphelin |
| Recalage | `rig.py` | chaque segment est ramené aux longueurs du squelette du jeu (même animation qu'avant) |
| Vêtements | `build_players.py` | maillot, short, chaussettes, chaussures découpés sur le corps, bords redressés (col en V arrondi, manches, ourlets), décollés de la peau |
| Décimation | Blender, *Collapse* | tête 820 triangles, maillot 560, etc. |
| Textures | Blender Cycles, cuisson haute → basse définition | couleur (lèvres, sourcils, paupières) × occlusion ambiante ; tête en projection cylindrique (visage d'un seul tenant, couture derrière le crâne), bras / mains / jambes en UV compactes |
| Coiffures | `hair.py` | 16 coiffures (court, rasé, afro, tresses, crête, barbe, dreadlocks, high-top, moustache, chignon, pics, iroquoise, tresses plaquées, queue de cheval, boucles, dessus seul) construites sur le cuir chevelu |
| Export | `export_c.py` | tableaux C : sommets 28 octets (8 poids, UV 16 bits, normale 8 bits, position), index 16 bits, textures 5650 |

## 2. Rendu sur la PSP (`src/skin.c`)

- **Skinning matériel** : chaque pièce charge au plus 8 matrices d'os (`sceGuBoneMatrix`), le GE
  mélange les sommets ; une seule passe par pièce, pas de calcul sur le CPU.
- **Teintes** : textures de peau peintes en blanc, colorées par la teinte du joueur (5 teintes) ;
  coiffures teintes par la couleur des cheveux et des mèches ; mains teintes par les gants du gardien
  (relief des doigts conservé).
- **Maillot** : la texture du club (motif, couleur secondaire, numéro) est enroulée sur le nouveau
  maillot, avec la même projection qu'avant.
- **Niveau de détail** : au-delà de 9 m de la caméra (la caméra de match en plan large), chaque pièce
  passe à sa version allégée, mêmes UV et mêmes textures. Les ombres projetées utilisent toujours
  la version allégée.

| Joueur | Triangles |
|---|---|
| Proche (ralentis, présentation, menus), coiffure la plus lourde | 3 493 |
| Lointain et ombre | 865 |

Le visage d'un joueur est choisi à partir de son nom (toujours le même pour un même joueur).
Le bandeau et le brassard de capitaine sont conservés et recalés sur la nouvelle tête.

## 3. Outils

- `scripts/scene-preview.sh dossier joueurs` : galerie des 16 coiffures × teintes (portraits) et
  quatre plans en pied, dont un gardien.
- Le moteur d'aperçu PC (`tools/gushim`) gère désormais les poids, les normales 8 bits, les index
  16 bits et les textures 5650. L'aperçu complet du match est plus rapide qu'en 11.0 (5 min contre
  6 min 20) grâce au niveau de détail.
- `anim_test` contrôle les données générées : index dans les bornes, poids normalisés à 128,
  palettes de 8 os au plus, budgets de triangles.

## 4. Ce qui reste à tester sur PSP / PPSSPP

- Fluidité en 6v6 avec la météo et le public au maximum (le budget est calculé, pas encore mesuré
  sur la console).
- Aspect des visages en 480 × 272 : la texture de la tête fait 128 × 128.
