#ifndef DEKI_UI_H
#define DEKI_UI_H

#include "input.h"

/* Enchainement des ecrans (§10.1) : menu principal, reglages, match, pause, resultat. */
void ui_init(unsigned int seed);
void ui_update(const InputState *in, float dt);
void ui_draw(float dt, float fps);
/* Date du jour (defis du jour). */
void ui_set_date(int year, int month, int day);

#endif
