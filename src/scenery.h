/*
 * Textures du decor generees par le jeu (sans dependance PSP) : detail du sol de chaque surface,
 * panneaux publicitaires de marques imaginaires, tribunes de public, facades d'immeubles.
 * Pixels au format de la PSP (0xAABBGGRR).
 */
#ifndef DEKI_SCENERY_H
#define DEKI_SCENERY_H

#define GROUND_TEX 64           /* sol : 64 x 64, gris clair a moduler par la couleur du terrain */
#define AD_W 128                /* panneaux : AD_COUNT bandes de AD_W x AD_H empilees */
#define AD_H 32
#define AD_COUNT 8
#define CROWD_W 64              /* public : 64 x 64, quatre rangees de spectateurs */
#define CROWD_H 64
#define FACADE_TEX 32           /* facade : 32 x 32, deux fenetres sur deux etages */

void scenery_ground(unsigned int *out, int surface);
void scenery_ads(unsigned int *out);
void scenery_crowd(unsigned int *out, unsigned int seed);
void scenery_facade(unsigned int *out);

#endif
