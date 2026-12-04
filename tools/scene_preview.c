/*
 * Captures du vrai moteur de rendu (src/render.c) sur PC, grace a l'emulation logicielle de la libgu
 * (tools/gushim). Parcourt le menu, un match, un but et son ralenti, et ecrit des images PPM.
 * Usage : ./scripts/scene-preview.sh [dossier]
 */
#include <stdio.h>
#include <string.h>
#include "../src/ui_internal.h"
#include "pspgu.h"
#include "../src/anim.h"

void input_set_preset(int p) { (void)p; }

/* carte memoire en RAM */
static unsigned char f_opt[OPTIONS_MAX_BYTES];
static int n_opt;
SaveResult save_load_options(Options *o) { if (n_opt && options_deserialize(o, f_opt, n_opt)) return SAVE_OK; options_default(o); return SAVE_NONE; }
SaveResult save_write_options(const Options *o) { n_opt = options_serialize(o, f_opt, sizeof f_opt); return SAVE_OK; }
SaveResult save_load_clubs(CustomClubs *c) { c->count = 0; return SAVE_NONE; }
SaveResult save_write_clubs(const CustomClubs *c) { (void)c; return SAVE_OK; }
SaveResult save_load_career(int s, Career *c) { (void)s; (void)c; return SAVE_NONE; }
SaveResult save_write_career(int s, const Career *c) { (void)s; (void)c; return SAVE_OK; }
void save_delete_career(int s) { (void)s; }

static const char *dir;
static char path_buf[64];

static void step(InputState *in)
{
    ui_update(in, 1.0f / 60.0f);
    ui_draw(1.0f / 60.0f, 60.0f);
    memset(in, 0, sizeof *in);
}

static void snap(const char *name)
{
    char path[512];
    snprintf(path, sizeof path, "%s/%s.ppm", dir, name);
    gushim_save_ppm(path);
    printf("%s\n", path);
}

/* lance une exhibition sur la surface donnee et capture quelques instants de jeu */
static void play(int surface, int bounds, const char *name, int with_goal)
{
    InputState in;
    memset(&in, 0, sizeof in);
    options.exhibition.surface = surface;
    options.exhibition.bounds = bounds;
    options.exhibition.team_size = 5;
    cursor = MAIN_EXHIBITION; in.confirm = 1; step(&in);
    in.start = 1; step(&in);
    for (int k = 0; k < 150; k++) { in.move_x = 1.0f; step(&in); }
    snap(name);
    if (with_goal) {
        int goal_fr = -1;
        char buf[64];
        int got_replay = 0, got_dive = 0, got_slide = 0, got_head = 0;
        for (int fr = 0; fr < 60 * 60 * 3 && screen == SCREEN_MATCH; fr++) {
            in.move_x = (fr / 120) % 2 ? 1.0f : -1.0f;
            in.move_z = (fr / 75) % 3 - 1.0f;
            if (fr % 40 == 0) in.shoot = 1;
            ui_update(&in, 1.0f / 60.0f);
            memset(&in, 0, sizeof in);
            if (screen != SCREEN_MATCH) break;
            /* actions : plongeon du gardien, tacle glisse, tete */
            int action = 0;
            for (int i = 0; i < game.num_players && game.state == STATE_PLAYING; i++) {
                const Player *p = &game.players[i];
                const char *tag = NULL;
                if (!got_dive && p->dive_timer > DIVE_TIME - 0.42f && p->dive_timer < DIVE_TIME - 0.36f) { got_dive = 1; tag = "plongeon"; }
                else if (!got_slide && p->tackle_kind && p->tackle_timer > 0.18f && p->tackle_timer < 0.22f) { got_slide = 1; tag = "tacle"; }
                else if (!got_head && p->kick_type == KICK_HEADER && p->kick_anim > 0.12f && p->kick_anim < 0.16f) { got_head = 1; tag = "tete"; }
                if (tag) { snprintf(buf, sizeof buf, "%s_%s", name, tag); action = 1; break; }
            }
            ui_draw(1.0f / 60.0f, 60.0f);
            if (action) snap(buf);
            int want = goal_fr < 0 && game.state == STATE_GOAL && game.state_timer < GOAL_PAUSE - 0.5f;
            if (want) { goal_fr = fr; snprintf(buf, sizeof buf, "%s_but", name); snap(buf); }
            if (goal_fr >= 0 && fr == goal_fr + 150) { snprintf(buf, sizeof buf, "%s_ralenti", name); snap(buf); got_replay = 1; }
            if (got_replay && got_dive && got_head && got_slide) break;
        }
    }
    in.start = 1; step(&in);
    if (with_goal) { snprintf(path_buf, sizeof path_buf, "%s_pause", name); snap(path_buf); }
    /* quitter : dernier element du menu pause */
    for (int k = 0; k < 4; k++) { in.down = 1; step(&in); }
    in.confirm = 1; step(&in);
    for (int k = 0; k < 3; k++) step(&in);
}

int main(int argc, char **argv)
{
    dir = argc > 1 ? argv[1] : ".";
    render_init();
    InputState in;
    memset(&in, 0, sizeof in);
    ui_init(7);
    options.home_club = 3;
    for (int k = 0; k < 90; k++) step(&in);
    snap("scene_menu");
    play(SURFACE_DIRT, BOUNDS_WALLS, "scene_terre", 1);
    play(SURFACE_CONCRETE, BOUNDS_OUTS, "scene_beton", 0);
    play(SURFACE_SYNTHETIC, BOUNDS_WALLS, "scene_synthe", 0);
    play(SURFACE_URBAN, BOUNDS_WALLS, "scene_urbain", 0);
    return 0;
}
