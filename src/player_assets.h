/*
 * Modeles 3D des joueurs, issus du maillage humain MakeHuman (CC0) retravaille dans Blender
 * (tools/assets/build_players.py) : peau texturee (occlusion ambiante cuite), maillot, short,
 * chaussettes, chaussures, yeux, cheveux. Animation par skinning materiel du GE (jusqu'a 8 os par piece).
 */
#ifndef DEKI_PLAYER_ASSETS_H
#define DEKI_PLAYER_ASSETS_H

#include <stdint.h>

#define SKIN_BONES 13
#define SKIN_FACES 4
#define SKIN_HEAD_TEX 128
#define SKIN_ARMS_TEX 64
#define SKIN_LEGS_TEX 32
#define SKIN_HANDS_TEX 32

/* Sommet au format du GE : GU_WEIGHT_8BIT | GU_WEIGHTS(8) | GU_TEXTURE_16BIT | GU_NORMAL_8BIT | GU_VERTEX_32BITF. */
typedef struct {
    uint8_t w[8];           /* poids des os de la palette, 128 = 1.0 */
    uint16_t u, v;          /* 32768 = 1.0 */
    int8_t n[3], pad;
    float p[3];             /* metres, pose de liaison, repere du joueur */
} SkinVtx;

typedef struct {
    const SkinVtx *vtx;
    const uint16_t *idx;    /* triangles */
    uint16_t nvtx, nidx;
    uint8_t palette[8];     /* os du jeu (Bone) dans l'ordre des poids */
    uint8_t npal;
} SkinPiece;

typedef enum { SP_HEAD, SP_EYES, SP_HAIR, SP_ARMS, SP_HANDS, SP_LEGS, SP_SHIRT, SP_SHORTS, SP_SOCKS, SP_BOOTS, SP_COUNT } SkinPieceId;

/* Coiffures (meme ordre que HAIR_STYLES) : jusqu'a 3 pieces, chacune teinte par la couleur des cheveux
 * (0) ou la seconde couleur (1, meches et teintures). Texture de meches en gris. */
#define SKIN_HAIR_PIECES 16
#define SKIN_HAIR_STYLES 16
#define SKIN_HAIR_TEX 64
#define SKIN_EYE_TEX 32
typedef struct { uint8_t n, piece[3], color[3]; } SkinHairStyle;
extern const SkinPiece skin_hair_pieces[SKIN_HAIR_PIECES];
extern const SkinHairStyle skin_hair_styles[SKIN_HAIR_STYLES];
/* Versions allegees (joueurs lointains, ombres) : memes UV, memes textures. Pas d'yeux. */
extern const SkinPiece skin_pieces_lod[SP_COUNT];
extern const SkinPiece skin_heads_lod[SKIN_FACES];
extern const SkinPiece skin_hair_pieces_lod[SKIN_HAIR_PIECES];
extern const uint16_t *const skin_hair_tex;
extern const uint16_t *const skin_eyes_tex;

/* Inverse des matrices de liaison (colonnes, comme Mat4) : os courant x inverse = matrice de skinning. */
extern const float skin_invbind[SKIN_BONES][16];
extern const SkinPiece skin_pieces[SP_COUNT];      /* SP_HEAD vide : voir skin_heads */
extern const SkinPiece skin_heads[SKIN_FACES];
extern const uint16_t *const skin_head_tex[SKIN_FACES];
extern const uint16_t *const skin_arms_tex;
extern const uint16_t *const skin_legs_tex;
extern const uint16_t *const skin_hands_tex;
extern const float skin_head_box[6];      /* centre (x, y, z) et demi-tailles de la tete, repere de l'os de la tete */

#endif
