/*
 * Textures de maillot generees par le jeu (sans dependance PSP) : motif du club, numero dans le dos,
 * petit numero et ecusson sur la poitrine, leger grain du tissu.
 * Repere de la texture (voir mesh_torso_tex) : x fait le tour du buste, dos centre en x = 16,
 * poitrine centree en x = 48 ; y va du col (0) a la taille (63).
 */
#ifndef DEKI_KIT_H
#define DEKI_KIT_H

#include <stdint.h>

#define KIT_TEX 64

/* Pixels au format de la PSP (0xAABBGGRR). shirt et second en 0xRRGGBB. number 0 = sans numero. */
void kit_texture(unsigned int *out, uint32_t shirt, uint32_t second, int pattern, int number);
/* Couleur des numeros : la secondaire si elle se lit bien, sinon blanc ou noir. */
uint32_t kit_number_color(uint32_t shirt, uint32_t second);
/* Couleur d'accent des chaussures d'un joueur (0xRRGGBB), stable pour un meme joueur. */
uint32_t kit_boot_accent(int number, int skin, int hair);

#endif
