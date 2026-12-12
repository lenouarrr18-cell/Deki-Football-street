/*
 * Joueurs realistes : skinning materiel du GE (voir skin.h).
 */
#include <pspkernel.h>
#include <pspgu.h>
#include <pspgum.h>
#include <string.h>
#include "skin.h"
#include "player_assets.h"
#include "kit.h"

#define SKIN_VTYPE (GU_WEIGHT_8BIT | GU_WEIGHTS(8) | GU_TEXTURE_16BIT | GU_NORMAL_8BIT | GU_VERTEX_32BITF | \
                    GU_INDEX_16BIT | GU_TRANSFORM_3D)

/* Ancienne tete (ellipsoide de mesh.c) : centre et rayons dans le repere de l'os de la tete. */
static const float old_head[6] = { 0.0f, 0.19f, 0.01f, 0.102f, 0.122f, 0.112f };

void skin_head_fit(Mat4 *out)
{
    mat_identity(out);
    for (int k = 0; k < 3; k++) {
        float s = skin_head_box[3 + k] / old_head[3 + k];
        out->m[k * 5] = s;
        out->m[12 + k] = skin_head_box[k] - s * old_head[k];
    }
}

static void bones_for(const SkinPiece *p, const Skeleton *sk)
{
    for (int k = 0; k < p->npal; k++) {
        int b = p->palette[k];
        Mat4 m;
        mat_mul(&m, &sk->bone[b], (const Mat4 *)skin_invbind[b]);
        sceGuBoneMatrix((unsigned)k, (const ScePspFMatrix4 *)&m);
    }
}

static void draw_piece(const SkinPiece *p, const Skeleton *sk)
{
    if (!p->nidx) return;
    bones_for(p, sk);
    sceGumDrawArray(GU_TRIANGLES, SKIN_VTYPE, p->nidx, p->idx, p->vtx);
}

static void tex16(const uint16_t *t, int size)
{
    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexMode(GU_PSM_5650, 0, 0, 0);
    sceGuTexImage(0, size, size, size, t);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGB);
    sceGuTexFilter(GU_LINEAR, GU_LINEAR);
    sceGuTexWrap(GU_CLAMP, GU_CLAMP);
    sceGuTexScale(1.0f, 1.0f);
    sceGuTexOffset(0.0f, 0.0f);
}

/* Les textures de peau sont peintes en blanc (detail et ombres cuites) : la teinte du joueur les colore,
 * un peu relevee car l'occlusion ambiante cuite assombrit deja l'ensemble. */
static unsigned int skin_tint(unsigned int c)
{
    unsigned int out = c & 0xFF000000u;
    for (int k = 0; k < 3; k++) {
        unsigned int v = (c >> (k * 8)) & 255u;
        v = v * 400u / 256u + 22u;
        if (v > 255u) v = 255u;
        out |= v << (k * 8);
    }
    return out;
}

void skin_draw(const Mat4 *root, const Skeleton *sk, const SkinLook *look, int shadow)
{
    ScePspFMatrix4 g;
    memcpy(&g, root->m, sizeof g);
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadMatrix(&g);
    int face = look ? look->face % SKIN_FACES : 0;
    if (face < 0) face = 0;
    const SkinHairStyle *hs = &skin_hair_styles[(unsigned)(look ? look->hair_style : 0) % SKIN_HAIR_STYLES];
    int lod = shadow || (look && look->lod);
    const SkinPiece *body = lod ? skin_pieces_lod : skin_pieces;
    const SkinPiece *head = lod ? &skin_heads_lod[face] : &skin_heads[face];
    const SkinPiece *hair = lod ? skin_hair_pieces_lod : skin_hair_pieces;
    if (shadow) {
        draw_piece(head, sk);
        for (int i = SP_ARMS; i < SP_COUNT; i++) draw_piece(&body[i], sk);
        for (int k = 0; k < hs->n; k++) draw_piece(&hair[hs->piece[k]], sk);
        return;
    }
    if (!look) return;   /* le rendu couleur exige une apparence ; seule l'ombre s'en passe */
    /* peau : tete, bras, genoux */
    unsigned int tint = skin_tint(look->skin);
    sceGuColor(tint);
    tex16(skin_head_tex[face], SKIN_HEAD_TEX);
    sceGuTexWrap(GU_REPEAT, GU_CLAMP);   /* projection cylindrique : la couture arriere deborde u = 1 */
    draw_piece(head, sk);
    /* yeux (non teintes) et coiffure (meches grises teintes) */
    sceGuColor(0xFFFFFFFFu);
    tex16(skin_eyes_tex, SKIN_EYE_TEX);
    if (!lod) draw_piece(&skin_pieces[SP_EYES], sk);
    tex16(skin_hair_tex, SKIN_HAIR_TEX);
    sceGuTexWrap(GU_REPEAT, GU_CLAMP);
    for (int k = 0; k < hs->n; k++) {
        sceGuColor(hs->color[k] ? look->hair2 : look->hair);
        draw_piece(&hair[hs->piece[k]], sk);
    }
    sceGuColor(tint);
    tex16(skin_arms_tex, SKIN_ARMS_TEX);
    draw_piece(&body[SP_ARMS], sk);
    tex16(skin_hands_tex, SKIN_HANDS_TEX);
    if (look->keeper) sceGuColor(look->gloves);     /* gants : mains teintes, relief des doigts conserve */
    draw_piece(&body[SP_HANDS], sk);
    sceGuColor(tint);
    tex16(skin_legs_tex, SKIN_LEGS_TEX);
    draw_piece(&body[SP_LEGS], sk);
    /* maillot : texture du club (motif, numeros) */
    if (look->kit) {
        sceGuTexMode(GU_PSM_8888, 0, 0, 0);
        sceGuTexImage(0, KIT_TEX, KIT_TEX, KIT_TEX, look->kit);
        sceGuTexWrap(GU_REPEAT, GU_CLAMP);
        sceGuColor(0xFFFFFFFFu);
    } else {
        sceGuDisable(GU_TEXTURE_2D);
        sceGuColor(look->shirt);
    }
    draw_piece(&body[SP_SHIRT], sk);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuColor(look->shorts);
    draw_piece(&body[SP_SHORTS], sk);
    sceGuColor(look->socks);
    draw_piece(&body[SP_SOCKS], sk);
    sceGuColor(look->boots);
    draw_piece(&body[SP_BOOTS], sk);
}

/* Budget du joueur le plus lourd : corps + la coiffure la plus chargee. */
static int heaviest_hair(const SkinPiece *pieces, int tri)
{
    int best = 0;
    for (int s = 0; s < SKIN_HAIR_STYLES; s++) {
        int n = 0;
        for (int k = 0; k < skin_hair_styles[s].n; k++) {
            const SkinPiece *p = &pieces[skin_hair_styles[s].piece[k]];
            n += tri ? p->nidx / 3 : p->nvtx;
        }
        if (n > best) best = n;
    }
    return best;
}

int skin_vertex_total(void)
{
    int n = skin_heads[0].nvtx;
    for (int i = SP_EYES; i < SP_COUNT; i++) n += skin_pieces[i].nvtx;
    return n + heaviest_hair(skin_hair_pieces, 0);
}

int skin_triangle_total(void)
{
    int n = skin_heads[0].nidx;
    for (int i = SP_EYES; i < SP_COUNT; i++) n += skin_pieces[i].nidx;
    return n / 3 + heaviest_hair(skin_hair_pieces, 1);
}

int skin_triangle_total_lod(void)
{
    int n = skin_heads_lod[0].nidx;
    for (int i = SP_ARMS; i < SP_COUNT; i++) n += skin_pieces_lod[i].nidx;
    return n / 3 + heaviest_hair(skin_hair_pieces_lod, 1);
}
