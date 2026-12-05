/* Partage de la manette entre deux joueurs : voir coop.h. */
#include <math.h>
#include <string.h>
#include "coop.h"

void coop_reset(CoopPad *c)
{
    memset(c, 0, sizeof *c);
    c->last_dir[0] = c->last_dir[1] = -1;
}

static void one_player(CoopPad *c, int k, const InputState *raw, int ball, float dt, InputState *o)
{
    static const unsigned int dirs[2][4] = {
        { PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT },
        { PAD_TRIANGLE, PAD_CROSS, PAD_SQUARE, PAD_CIRCLE },
    };
    unsigned int act_bit = k == 0 ? PAD_L : PAD_R;
    unsigned int pad = raw->pad, prev = c->prev;

    float dx = 0.0f, dz = 0.0f;
    if (pad & dirs[k][0]) dz -= 1.0f;
    if (pad & dirs[k][1]) dz += 1.0f;
    if (pad & dirs[k][2]) dx -= 1.0f;
    if (pad & dirs[k][3]) dx += 1.0f;
    int digital = dx != 0.0f || dz != 0.0f;
    int dir_code = digital ? (int)((dx + 1.0f) * 3.0f + (dz + 1.0f)) : -1;
    if (digital) {
        float l = sqrtf(dx * dx + dz * dz);
        o->move_x = dx / l;
        o->move_z = dz / l;
    } else if (k == 0) {
        o->move_x = raw->stick_x;
        o->move_z = raw->stick_z;
    }

    /* sprint : stick a fond, ou meme direction gardee */
    if (dir_code >= 0 && dir_code == c->last_dir[k]) c->run[k] += dt;
    else c->run[k] = 0.0f;
    c->last_dir[k] = dir_code;
    float stick = sqrtf(raw->stick_x * raw->stick_x + raw->stick_z * raw->stick_z);
    o->sprint = c->run[k] >= COOP_RUN_TIME || (k == 0 && !digital && stick > 0.95f);

    int held = (pad & act_bit) != 0, was = (prev & act_bit) != 0;
    if (held && !was) { c->hold[k] = 0.0f; c->charging[k] = 0; }
    if (held) c->hold[k] += dt;
    if (!ball) c->charging[k] = 0;

    if (ball) {
        if (held) {
            if (c->hold[k] >= COOP_TAP && !c->charging[k] && was) {
                o->shoot = 1;           /* debut de la jauge */
                c->charging[k] = 1;
            }
            if (c->charging[k]) o->shoot_held = 1;
        } else if (was) {
            if (!c->charging[k] && c->hold[k] < COOP_TAP) o->pass = 1;
            c->charging[k] = 0;         /* shoot_held retombe : le moteur frappe */
        }
    } else {
        if (held && !was) o->shoot = 1;                     /* tacle */
        if (held && c->hold[k] > 0.25f) o->pass_held = 1;   /* defense placee */
    }
}

void coop_split(CoopPad *c, const InputState *raw, int ball1, int ball2, float dt, InputState *p1, InputState *p2)
{
    memset(p1, 0, sizeof *p1);
    memset(p2, 0, sizeof *p2);
    one_player(c, 0, raw, ball1, dt, p1);
    one_player(c, 1, raw, ball2, dt, p2);
    c->prev = raw->pad;
    /* menus et pause : partages */
    p1->start = p2->start = raw->start;
    p1->select = raw->select;
    p1->up = raw->up; p1->down = raw->down; p1->left = raw->left; p1->right = raw->right;
    p1->confirm = raw->confirm; p1->back = raw->back;
    p1->pad = p2->pad = raw->pad;
}
