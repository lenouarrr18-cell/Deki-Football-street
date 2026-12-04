#ifndef DEKI_RENDER_H
#define DEKI_RENDER_H

#include "match.h"

/* Couleurs au format GU 8888 : 0xAABBGGRR */
#define RGBA(r, g, b, a) (((unsigned int)(a) << 24) | ((unsigned int)(b) << 16) | ((unsigned int)(g) << 8) | (unsigned int)(r))

void render_init(void);
void render_shutdown(void);

/* Une frame : render_begin, render_scene (3D), puis primitives 2D, puis render_end. */
void render_begin(void);
void render_scene(const Match *m, float dt);
void render_rect(int x, int y, int w, int h, unsigned int color);
/* quadrilatere 2D, couleur par sommet : haut-gauche, haut-droit, bas-droit, bas-gauche */
void render_quad(const float xy[8], const unsigned int col[4]);
/* point du terrain -> ecran (camera du match), 0 si invisible */
int render_project(float x, float y, float z, float *sx, float *sy);
/* Texte UTF-8 (accents francais pris en charge), police 8x8 agrandie par scale, avec ombre. */
void render_text(int x, int y, int scale, unsigned int color, const char *s);
int render_text_width(const char *s, int scale);
void render_text_centered(int y, int scale, unsigned int color, const char *s);
void render_end(void);

/* Conversion d'une couleur 0xRRGGBB (kits, peau) au format GU. */
unsigned int render_rgb(uint32_t rgb);
/* Reglages de camera (§6.5), valeurs 0..4. */
void render_set_camera(int distance, int height, int speed);
/* camera de ralenti (basse, proche du ballon) */
void render_set_replay_camera(int on);
/* Apercu 3D d'un joueur (editeur), a droite de l'ecran ; a appeler apres render_begin. */
/* Motif et couleur secondaire du maillot du prochain apercu (remis a uni apres chaque apercu). */
void render_set_preview_kit(int pattern, uint32_t second);
void render_player_preview(const PlayerData *d, uint32_t shirt, uint32_t shorts, float angle);
/* Apercu anime : pose en boucle ; shift deplace le joueur vers la droite de l'ecran (m). */
typedef enum { PREVIEW_IDLE, PREVIEW_RUN, PREVIEW_KICK, PREVIEW_CELEBRATE, PREVIEW_AIRPLANE, PREVIEW_SKILL,
               PREVIEW_KEEPER } PreviewPose;
void render_player_preview_pose(const PlayerData *d, uint32_t shirt, uint32_t shorts, float angle, int pose,
                                float shift);
/* Logo de club en 2D. */
void render_logo(int x, int y, int size, int shape, uint32_t c1, uint32_t c2);
/* Fond uni (ecrans sans match en arriere-plan). */
void render_clear(unsigned int color);

#endif
