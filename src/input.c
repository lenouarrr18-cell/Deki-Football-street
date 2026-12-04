/*
 * Lecture des commandes PSP.
 * Prereglage par defaut :
 *   stick analogique / croix directionnelle : deplacement
 *   R : sprint            X : passe          Carre : tir
 *   Rond : passe lobee    L : changer de joueur
 *   START : pause         SELECT : (dans la pause) recommencer
 */
#include <pspctrl.h>
#include <math.h>
#include "input.h"

#define ANALOG_DEADZONE 0.25f

static unsigned int prev_buttons = 0;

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

    out->move_x = ax;
    out->move_z = az;   /* bas de l'ecran = vers la camera = +z */
    out->sprint = (b & PSP_CTRL_RTRIGGER) != 0;
    out->pass = (pressed & PSP_CTRL_CROSS) != 0;
    out->shoot = (pressed & PSP_CTRL_SQUARE) != 0;
    out->lob = (pressed & PSP_CTRL_CIRCLE) != 0;
    out->switch_player = (pressed & PSP_CTRL_LTRIGGER) != 0;
    out->start = (pressed & PSP_CTRL_START) != 0;
    out->select = (pressed & PSP_CTRL_SELECT) != 0;
}
