/*
 * Dessin des joueurs realistes (maillage MakeHuman retravaille, voir player_assets.h) par skinning
 * materiel : chaque piece charge au plus 8 matrices d'os (os courant x inverse de liaison), le GE
 * melange les sommets. Meme appel pour la silhouette de l'ombre portee.
 */
#ifndef DEKI_SKIN_H
#define DEKI_SKIN_H

#include "anim.h"

typedef struct {
    int face;                   /* visage 0..SKIN_FACES-1 */
    unsigned int skin;          /* teinte de peau (0xAABBGGRR) */
    const unsigned int *kit;    /* texture du maillot (KIT_TEX x KIT_TEX, 8888), ou NULL : couleur unie */
    unsigned int shirt, shorts, socks, boots, gloves;
    unsigned int hair, hair2;   /* couleurs des cheveux et des meches */
    int hair_style;             /* 0..HAIR_STYLES-1 */
    int keeper;                 /* gants */
    int lod;                    /* 1 : version allegee (joueur lointain) */
} SkinLook;

/* root : matrice du joueur dans le monde (ou monde x ombre). shadow : silhouette sans couleur ni texture,
 * toujours dessinee avec la version allegee. */
void skin_draw(const Mat4 *root, const Skeleton *sk, const SkinLook *look, int shadow);
/* Sommets et triangles dessines pour un joueur (budget). */
int skin_vertex_total(void);
int skin_triangle_total(void);
int skin_triangle_total_lod(void);
/* Distance a la camera au-dela de laquelle la version allegee suffit (metres). */
#define SKIN_LOD_DIST 9.0f
/* Matrice qui recale une piece concue pour l'ancienne tete (ellipsoide) sur la tete realiste. */
void skin_head_fit(Mat4 *out);

#endif
