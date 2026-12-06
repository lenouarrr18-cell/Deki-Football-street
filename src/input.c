/*
 * Lecture des commandes PSP.
 * Prereglage A, facon PES (defaut depuis la 6.0) :
 *   avec le ballon : X passe, Carre tir, Rond centre, Triangle passe en profondeur (L + : lobee),
 *                    L (appui bref) geste technique, L + X une-deux, L + Carre pique, R sprint
 *   sans le ballon : X pression (maintenu), Carre interception / tacle debout (maintenu : second
 *                    defenseur), Rond tacle glisse, Triangle sortie du gardien (maintenu),
 *                    L changer de joueur (carriere joueur : demander la passe), R sprint
 *   L + R : super annulation.
 * Prereglage B, classique (5.0) : X passe / jockey, Carre tir / tacle (R + : glisse), Rond profondeur
 *   (R + : centre) / pressing d'un coequipier, Triangle geste / sortie du gardien, L changement.
 * Les menus utilisent toujours X pour valider et Rond pour revenir.
 */
#include <pspctrl.h>
#include <math.h>
#include "input.h"

#define ANALOG_DEADZONE 0.25f

static unsigned int prev_buttons = 0;
static int prev_stick_dir = 0;   /* 1 haut, 2 bas, 3 gauche, 4 droite */
static int preset = 0;
static int l_frames = -1;          /* images depuis l'appui sur L (-1 : relache) */
static int l_combo;                /* un autre bouton a servi pendant que L etait maintenu */
#define L_TAP_FRAMES 14            /* au-dela, L maintenu sert de modificateur : pas de geste au relachement */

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
    unsigned int faces = PSP_CTRL_CROSS | PSP_CTRL_SQUARE | PSP_CTRL_CIRCLE | PSP_CTRL_TRIANGLE;
    int l_down = (b & PSP_CTRL_LTRIGGER) != 0, r_down = (b & PSP_CTRL_RTRIGGER) != 0;
    out->switch_held = l_down;
    out->switch_player = (pressed & PSP_CTRL_LTRIGGER) != 0;
    out->cancel = l_down && r_down && preset == 0;
    out->skill = 0;
    if (preset == 0) {
        out->pass = (pressed & PSP_CTRL_CROSS) != 0;
        out->pass_held = (b & PSP_CTRL_CROSS) != 0;                 /* sans ballon : pression */
        out->shoot = (pressed & PSP_CTRL_SQUARE) != 0;              /* sans ballon : tacle debout */
        out->shoot_held = (b & PSP_CTRL_SQUARE) != 0;
        out->team_press = (b & PSP_CTRL_SQUARE) != 0 && !out->shoot; /* Carre maintenu : second defenseur */
        out->cross = out->slide = (pressed & PSP_CTRL_CIRCLE) != 0;
        out->lob = (pressed & PSP_CTRL_TRIANGLE) != 0;              /* L + Triangle : profondeur lobee */
        out->keeper_rush = (b & PSP_CTRL_TRIANGLE) != 0;
        out->lob_held = 0;
        /* L : appui bref = geste technique (au relachement), sinon modificateur ; L + R = super annulation */
        if (l_down) {
            if (l_frames < 0) { l_frames = 0; l_combo = 0; }
            else l_frames++;
            if ((pressed & faces) || r_down) l_combo = 1;
        } else if (l_frames >= 0) {
            if (!l_combo && l_frames < L_TAP_FRAMES) out->skill = 1;
            l_frames = -1;
        }
    } else {
        out->pass = (pressed & PSP_CTRL_CROSS) != 0;
        out->shoot = (pressed & PSP_CTRL_SQUARE) != 0;
        out->shoot_held = (b & PSP_CTRL_SQUARE) != 0;
        out->lob = (pressed & PSP_CTRL_CIRCLE) != 0;
        out->skill = (pressed & PSP_CTRL_TRIANGLE) != 0;
        out->pass_held = (b & PSP_CTRL_CROSS) != 0;
        out->lob_held = (b & PSP_CTRL_CIRCLE) != 0;
        out->team_press = out->lob_held;
        out->keeper_rush = (b & PSP_CTRL_TRIANGLE) != 0;
        /* combinaisons du classique : R + Rond = centre, R + Carre (sans ballon) = tacle glisse */
        out->cross = out->lob && r_down;
        if (out->cross) out->lob = 0;
        out->slide = out->shoot && r_down;
        l_frames = -1;
    }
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
