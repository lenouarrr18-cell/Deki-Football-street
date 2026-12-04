#ifndef DEKI_RENDER_H
#define DEKI_RENDER_H

#include "match.h"

void render_init(void);
/* Dessine une frame complete (scene 3D + HUD) et echange les tampons. */
void render_frame(const Match *m, float dt, float fps);
void render_shutdown(void);

#endif
