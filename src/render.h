#ifndef DEKI_RENDER_H
#define DEKI_RENDER_H

#include "match.h"

/* Couleurs au format GU 8888 : 0xAABBGGRR */
#define RGBA(r, g, b, a) ((unsigned int)(((a) << 24) | ((b) << 16) | ((g) << 8) | (r)))

void render_init(void);
void render_shutdown(void);

/* Une frame : render_begin, render_scene (3D), puis primitives 2D, puis render_end. */
void render_begin(void);
void render_scene(const Match *m, float dt);
void render_rect(int x, int y, int w, int h, unsigned int color);
/* Texte UTF-8 (accents francais pris en charge), police 8x8 agrandie par scale, avec ombre. */
void render_text(int x, int y, int scale, unsigned int color, const char *s);
int render_text_width(const char *s, int scale);
void render_text_centered(int y, int scale, unsigned int color, const char *s);
void render_end(void);

/* Couleurs de maillot, partagees avec l'interface. */
unsigned int render_team_color(int team);

#endif
