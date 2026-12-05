/*
 * Lecture des commandes PSP.
 * Prereglage A (par defaut) :
 *   stick / croix : deplacement     R : sprint, protection du ballon
 *   X : passe      Carre : tir / tacle      Rond : passe en profondeur (R + Rond : lobee)
 *   Triangle : geste technique      L : changer de joueur / demander la passe
 * Prereglage B : Carre passe, X tir / tacle, Triangle passe en profondeur, Rond geste technique.
 * Les menus utilisent toujours X pour valider et Rond pour revenir.
 */
#include <pspctrl.h>
#include <math.h>
#include "input.h"

#define ANALOG_DEADZONE 0.25f

static unsigned int prev_buttons = 0;
static int prev_stick_dir = 0;   /* 1 haut, 2 bas, 3 gauche, 4 droite */
static int preset = 0;

void input_set_preset(int p) { preset = p ? 1 : 0; }

void input_init(void)
{
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
}

void input_poll(InputState *out)
{
    SceCtrlData pad;
    sceCtrlReadBufferPositive(&pad, 1);

    unsigned int b = pad.Buttons;
    unsigned int pressed = b & ~prev_buttons;
    prev_buttons = b;

    float ax = ((float)pad.Lx - 128.0f) / 128.0f;
    float az = ((float)pad.Ly - 128.0f) / 128.0f;
    float len = sqrtf(ax * ax + az * az);
    if (len < ANALOG_DEADZONE) {
        ax = az = 0.0f;
    } else {
        /* re-echelonne pour que la zone morte ne cree pas de saut */
        float scaled = (len - ANALOG_DEADZONE) / (1.0f - ANALOG_DEADZONE);
        if (scaled > 1.0f) scaled = 1.0f;
        ax = ax / len * scaled;
        az = az / len * scaled;
    }

    out->stick_x = ax;
    out->stick_z = az;

    /* La croix directionnelle a priorite sur le stick. */
    float dx = 0.0f, dz = 0.0f;
    if (b & PSP_CTRL_LEFT)  dx -= 1.0f;
    if (b & PSP_CTRL_RIGHT) dx += 1.0f;
    if (b & PSP_CTRL_UP)    dz -= 1.0f;
    if (b & PSP_CTRL_DOWN)  dz += 1.0f;
    if (dx != 0.0f || dz != 0.0f) {
        float l = sqrtf(dx * dx + dz * dz);
        ax = dx / l;
        az = dz / l;
    }

    out->pad = 0;
    static const struct { unsigned int psp, pad; } map[] = {
        { PSP_CTRL_UP, PAD_UP }, { PSP_CTRL_DOWN, PAD_DOWN }, { PSP_CTRL_LEFT, PAD_LEFT }, { PSP_CTRL_RIGHT, PAD_RIGHT },
        { PSP_CTRL_CROSS, PAD_CROSS }, { PSP_CTRL_CIRCLE, PAD_CIRCLE }, { PSP_CTRL_SQUARE, PAD_SQUARE },
        { PSP_CTRL_TRIANGLE, PAD_TRIANGLE }, { PSP_CTRL_LTRIGGER, PAD_L }, { PSP_CTRL_RTRIGGER, PAD_R },
        { PSP_CTRL_START, PAD_START }, { PSP_CTRL_SELECT, PAD_SELECT },
    };
    for (unsigned int k = 0; k < sizeof map / sizeof map[0]; k++)
        if (b & map[k].psp) out->pad |= map[k].pad;

    out->move_x = ax;
    out->move_z = az;   /* bas de l'ecran = vers la camera = +z */
    out->sprint = (b & PSP_CTRL_RTRIGGER) != 0;
    if (preset == 0) {
        out->pass = (pressed & PSP_CTRL_CROSS) != 0;
        out->shoot = (pressed & PSP_CTRL_SQUARE) != 0;
        out->shoot_held = (b & PSP_CTRL_SQUARE) != 0;
        out->lob = (pressed & PSP_CTRL_CIRCLE) != 0;
        out->skill = (pressed & PSP_CTRL_TRIANGLE) != 0;
        out->pass_held = (b & PSP_CTRL_CROSS) != 0;
        out->lob_held = (b & PSP_CTRL_CIRCLE) != 0;
    } else {
        out->pass = (pressed & PSP_CTRL_SQUARE) != 0;
        out->shoot = (pressed & PSP_CTRL_CROSS) != 0;
        out->shoot_held = (b & PSP_CTRL_CROSS) != 0;
        out->lob = (pressed & PSP_CTRL_TRIANGLE) != 0;
        out->skill = (pressed & PSP_CTRL_CIRCLE) != 0;
        out->pass_held = (b & PSP_CTRL_SQUARE) != 0;
        out->lob_held = (b & PSP_CTRL_TRIANGLE) != 0;
    }
    out->switch_held = (b & PSP_CTRL_LTRIGGER) != 0;
    out->switch_player = (pressed & PSP_CTRL_LTRIGGER) != 0;
    out->start = (pressed & PSP_CTRL_START) != 0;
    out->select = (pressed & PSP_CTRL_SELECT) != 0;

    /* navigation : croix directionnelle, ou stick pousse franchement */
    int stick_dir = 0;
    float sx = ((float)pad.Lx - 128.0f) / 128.0f, sz = ((float)pad.Ly - 128.0f) / 128.0f;
    if (fabsf(sx) > 0.6f || fabsf(sz) > 0.6f) {
        if (fabsf(sz) >= fabsf(sx)) stick_dir = sz < 0 ? 1 : 2;
        else stick_dir = sx < 0 ? 3 : 4;
    }
    int stick_edge = stick_dir != prev_stick_dir ? stick_dir : 0;
    prev_stick_dir = stick_dir;
    out->up = (pressed & PSP_CTRL_UP) != 0 || stick_edge == 1;
    out->down = (pressed & PSP_CTRL_DOWN) != 0 || stick_edge == 2;
    out->left = (pressed & PSP_CTRL_LEFT) != 0 || stick_edge == 3;
    out->right = (pressed & PSP_CTRL_RIGHT) != 0 || stick_edge == 4;
    out->confirm = (pressed & PSP_CTRL_CROSS) != 0;
    out->back = (pressed & PSP_CTRL_CIRCLE) != 0;
    out->square = (pressed & PSP_CTRL_SQUARE) != 0;
    out->triangle = (pressed & PSP_CTRL_TRIANGLE) != 0;
}
