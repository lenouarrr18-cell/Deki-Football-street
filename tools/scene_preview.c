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


/* balles arretees : coup franc avec mur, touche a deux mains, seance de tirs au but */
static void set_pieces(void)
{
    InputState in;
    memset(&in, 0, sizeof in);
    options.exhibition.surface = SURFACE_SYNTHETIC;
    options.exhibition.bounds = BOUNDS_OUTS;
    options.exhibition.team_size = 5;
    options.exhibition.goal_type = GOAL_HANDBALL;
    cursor = MAIN_EXHIBITION; in.confirm = 1; step(&in);
    in.start = 1; step(&in);
    /* faute a 9 m du but adverse */
    for (int tries = 0; tries < 400 && !(game.state == STATE_RESTART && game.restart_type == RESTART_FREEKICK); tries++) {
        game.setpiece = 0; game.ball.controller = -1; game.state = STATE_PLAYING;
        Player *att = &game.players[3], *def = &game.players[game.team_size + 2];
        att->x = game.hl - 9.0f; att->z = 2.5f; att->face = 1.5708f;
        def->x = att->x - 0.6f; def->z = 2.5f; def->face = 1.5708f;
        def->data.attr[ATTR_DEFENSE] = 10; att->data.attr[ATTR_BALANCE] = 95;
        def->tackle_timer = 0.3f; def->tackle_kind = 0; def->stumble_timer = att->stumble_timer = 0.0f;
        def->kick_cooldown = att->kick_cooldown = 0.0f; def->sinbin_timer = 0.0f;
        game.ball.held_by = -1;
        game.ball.x = att->x + 0.3f; game.ball.z = 2.5f; game.ball.y = BALL_RADIUS;
        game.ball.vx = game.ball.vy = game.ball.vz = 0.0f;
        step(&in);
    }
    for (int k = 0; k < 100 && game.state == STATE_RESTART; k++) step(&in);
    for (int k = 0; k < 30; k++) { in.move_x = 1.0f; in.move_z = -0.4f; step(&in); }
    snap("scene_coupfranc");
    in.shoot = 1; in.shoot_held = 1; step(&in);
    for (int k = 0; k < 12; k++) { in.shoot_held = 1; step(&in); }
    for (int k = 0; k < 9; k++) step(&in);
    snap("scene_coupfranc_tir");
    /* touche */
    for (int k = 0; k < 400 && game.state != STATE_PLAYING; k++) step(&in);
    game.setpiece = 0; game.ball.controller = -1; game.ball.held_by = -1;
    game.ball.x = 3.0f; game.ball.z = game.hw - 0.4f; game.ball.y = BALL_RADIUS;
    game.ball.vx = 0.0f; game.ball.vz = 10.0f; game.ball.vy = 0.0f; game.ball.last_team = 1;
    for (int k = 0; k < 200 && !(game.setpiece && game.restart_type == RESTART_THROWIN); k++) step(&in);
    for (int k = 0; k < 20; k++) step(&in);
    snap("scene_touche");
    in.pass = 1; step(&in);
    for (int k = 0; k < 6; k++) step(&in);
    snap("scene_touche_lancer");
    /* seance de tirs au but */
    game.settings.knockout = 1;
    game.golden_goal = 1;
    game.time_left = 0.01f;
    game.score[0] = game.score[1] = 1;
    game.state = STATE_PLAYING; game.setpiece = 0;
    int shot_snap = 0;
    for (int k = 0; k < 60 * 120 && screen == SCREEN_MATCH; k++) {
        if (game.setpiece && game.so_live && game.so_team == 0 && game.setpiece_timer > 0.8f) {
            if (!shot_snap) { snap("scene_tab"); shot_snap = 1; }
            in.shoot = 1;
        }
        if (game.so_live && game.so_taken[0] >= 3 && game.setpiece && game.so_team == 1 && shot_snap == 1) {
            for (int j = 0; j < 30; j++) step(&in);
            snap("scene_tab_score");
            shot_snap = 2;
        }
        step(&in);
        if (game.state == STATE_ENDED) break;
    }
    for (int k = 0; k < 30; k++) step(&in);
    snap("scene_tab_fin");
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
    if (argc > 2 && strcmp(argv[2], "balles") == 0) { set_pieces(); return 0; }   /* balles arretees seules */
    snap("scene_menu");
    play(SURFACE_DIRT, BOUNDS_WALLS, "scene_terre", 1);
    play(SURFACE_CONCRETE, BOUNDS_OUTS, "scene_beton", 0);
    play(SURFACE_SYNTHETIC, BOUNDS_WALLS, "scene_synthe", 0);
    play(SURFACE_URBAN, BOUNDS_WALLS, "scene_urbain", 0);
    set_pieces();
    return 0;
}
