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
    in.confirm = 1; step(&in);      /* passer l'avant-match */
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
            /* ralenti : trois changements d'angle (Droite) */
            if (goal_fr >= 0 && (fr == goal_fr + 200 || fr == goal_fr + 260 || fr == goal_fr + 320)) in.right = 1;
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
            if (goal_fr >= 0 && fr == goal_fr + 150) { snprintf(buf, sizeof buf, "%s_ralenti", name); snap(buf); }
            if (goal_fr >= 0 && fr == goal_fr + 230) { snprintf(buf, sizeof buf, "%s_ralenti_but", name); snap(buf); }
            if (goal_fr >= 0 && fr == goal_fr + 290) { snprintf(buf, sizeof buf, "%s_ralenti_large", name); snap(buf); }
            if (goal_fr >= 0 && fr == goal_fr + 350) { snprintf(buf, sizeof buf, "%s_ralenti_grosplan", name); snap(buf); got_replay = 1; }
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
    in.confirm = 1; step(&in);      /* passer l'avant-match */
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

/* presentation tele : avant-match, mi-temps, fin de match, ceremonies du trophee */
static void tv_scenes(void)
{
    InputState in;
    memset(&in, 0, sizeof in);
    options.exhibition.surface = SURFACE_DIRT;
    options.exhibition.bounds = BOUNDS_WALLS;
    options.exhibition.team_size = 5;
    options.exhibition.duration_min = 2;
    cursor = MAIN_EXHIBITION; in.confirm = 1; step(&in);
    in.start = 1; step(&in);
    static const struct { int frame; const char *name; } shots[] = {
        { 100, "tv_survol" }, { 300, "tv_entree" }, { 400, "tv_entree_fin" }, { 500, "tv_compo_dom" }, { 640, "tv_compo_ext" },
    };
    int fr = 0;
    for (unsigned k = 0; k < sizeof shots / sizeof shots[0]; k++) {
        while (fr < shots[k].frame) { step(&in); fr++; }
        snap(shots[k].name);
    }
    for (int k = 0; k < 400 && tv_active(); k++) step(&in);
    /* mi-temps */
    game.time_left = game.settings.duration_min * 30.0f + 0.2f;
    game.score[0] = 1;
    match_ctx = CTX_CAREER;     /* 10.0 : causerie de mi-temps du mode carriere */
    for (int k = 0; k < 600 && !tv_active(); k++) step(&in);
    for (int k = 0; k < 150; k++) step(&in);
    snap("tv_mitemps");
    in.down = 1; step(&in); in.down = 0; step(&in);
    in.down = 1; step(&in); in.down = 0;
    for (int k = 0; k < 10; k++) step(&in);
    snap("tv_mitemps_causerie");
    in.confirm = 1; step(&in);
    in.confirm = 0;
    for (int k = 0; k < 5; k++) step(&in);
    match_ctx = CTX_EXHIBITION;
    /* fin du match */
    game.time_left = 0.3f;
    for (int k = 0; k < 900 && !tv_active(); k++) step(&in);
    for (int k = 0; k < 160; k++) step(&in);
    snap("tv_fin");
    in.confirm = 1; step(&in);
    for (int k = 0; k < 4; k++) step(&in);
    /* ceremonies : bouclier de championnat puis coupe */
    tv_trophy_open(&db[3], 2, "CHAMPIONS !", "Saison 1 - Première division", NULL);
    for (int k = 0; k < 200; k++) step(&in);
    snap("tv_trophee_championnat");
    tv_trophy_open(&db[7], 1, "VAINQUEURS DE LA COUPE !", "Saison 2 - Coupe du quartier", NULL);
    for (int k = 0; k < 300; k++) step(&in);
    snap("tv_trophee_coupe");
    go(SCREEN_MAIN);
    for (int k = 0; k < 3; k++) step(&in);
}

/* Nouveautes 4.0 : modes de jeu, match a deux, meteo et decors de stade */
static void v4_scenes(void)
{
    InputState in;
    memset(&in, 0, sizeof in);
    ui_set_date(2026, 12, 5);
    /* meteo et decors : exhibition 5v5 */
    static const struct { int surface, weather, stadium, crowd; const char *name; } looks[] = {
        { SURFACE_CONCRETE, WEATHER_RAIN, 0, 1, "v4_pluie_quartier" },
        { SURFACE_DIRT, WEATHER_DUST, 1, 2, "v4_poussiere_marche" },
        { SURFACE_SYNTHETIC, WEATHER_CLEAR, 2, 2, "v4_front_de_mer" },
        { SURFACE_URBAN, WEATHER_EVENING, 3, 2, "v4_soiree_cite" },
    };
    for (int k = 0; k < 4; k++) {
        options.exhibition.weather = looks[k].weather;
        options.stadium = looks[k].stadium;
        options.crowd = looks[k].crowd;
        options.banner = 3 + k * 3;
        render_set_ambience(options.stadium, options.crowd, kit_rgb(options.banner));
        play(looks[k].surface, k == 1 ? BOUNDS_OUTS : BOUNDS_WALLS, looks[k].name, 0);
        go(SCREEN_MAIN);
        for (int f = 0; f < 3; f++) step(&in);
    }
    options.exhibition.weather = WEATHER_CLEAR;
    options.stadium = 0;
    options.crowd = 1;
    render_set_ambience(0, 1, kit_rgb(3));

    /* menu principal avec la tuile des modes, puis menu des modes */
    cursor = MAIN_MODES; step(&in);
    for (int f = 0; f < 20; f++) { cursor = MAIN_MODES; step(&in); }
    snap("v4_menu_principal");
    modes_open();
    for (int f = 0; f < 30; f++) step(&in);
    snap("v4_modes");
    /* match a deux : reglages puis match face a face */
    in.confirm = 1; step(&in);
    for (int f = 0; f < 20; f++) step(&in);
    snap("v4_match_a_deux_reglages");
    options.exhibition.team_size = 4;
    in.start = 1; step(&in);
    in.confirm = 1; step(&in);
    for (int f = 0; f < 200; f++) {
        in.pad = PAD_CIRCLE | (f % 50 < 10 ? PAD_R : 0);
        in.stick_x = -0.8f; in.stick_z = 0.3f;
        step(&in);
    }
    snap("v4_match_a_deux");
    in.start = 1; step(&in);
    cursor = 0; in.up = 1; step(&in);
    in.confirm = 1; step(&in);
    /* ad hoc */
    go(SCREEN_MODES); cursor = 1; in.confirm = 1; step(&in);
    for (int f = 0; f < 10; f++) step(&in);
    snap("v4_adhoc_reglages");
    /* tournoi */
    go(SCREEN_MODES); cursor = 2; in.confirm = 1; step(&in);
    in.start = 1; step(&in);
    for (int f = 0; f < 20; f++) step(&in);
    snap("v4_tournoi");
    /* roi du terrain */
    go(SCREEN_MODES); cursor = 3; in.confirm = 1; step(&in);
    in.start = 1; step(&in);
    for (int f = 0; f < 20; f++) step(&in);
    snap("v4_roi_du_terrain");
    /* defis du jour */
    go(SCREEN_MODES); cursor = 4; in.confirm = 1; step(&in);
    for (int f = 0; f < 20; f++) step(&in);
    snap("v4_defis_du_jour");
    /* match a theme */
    go(SCREEN_MODES); cursor = 5; in.confirm = 1; step(&in);
    for (int f = 0; f < 20; f++) step(&in);
    snap("v4_match_a_theme");
    go(SCREEN_OPTIONS);
    for (int f = 0; f < 20; f++) step(&in);
    snap("v4_options");
    go(SCREEN_MAIN);
}

/* Plans du stade sans HUD : jeu vers un but (camera qui pivote), celebration du public, nuit. */
static void stadium_render(int frames)
{
    for (int f = 0; f < frames; f++) {
        render_begin();
        render_scene(&game, 1.0f / 60.0f);
        render_end();
    }
}

static void stadium_shots(int surface, const char *tag)
{
    InputState in;
    char name[64];
    memset(&in, 0, sizeof in);
    options.exhibition.surface = surface;
    options.exhibition.bounds = BOUNDS_WALLS;
    options.exhibition.team_size = 5;
    options.crowd = 2;
    render_set_ambience(options.stadium, options.crowd, 0xFFD020);
    cursor = MAIN_EXHIBITION; in.confirm = 1; step(&in);
    in.start = 1; step(&in);
    in.confirm = 1; step(&in);
    for (int k = 0; k < 30; k++) step(&in);
    /* action devant le but de droite */
    game.state = STATE_PLAYING; game.setpiece = 0;
    game.ball.x = game.hl - 4.0f; game.ball.z = 1.5f; game.ball.y = 0.11f;
    game.ball.vx = game.ball.vz = game.ball.vy = 0.0f; game.ball.controller = -1;
    game.players[2].x = game.hl - 4.6f; game.players[2].z = 1.2f;
    game.players[game.team_size + 1].x = game.hl - 2.8f; game.players[game.team_size + 1].z = 0.8f;
    stadium_render(90);
    snprintf(name, sizeof name, "stade_%s_but_droit", tag); snap(name);
    game.ball.x = -game.hl + 5.0f; game.ball.z = -2.0f;
    game.players[2].x = -game.hl + 5.5f; game.players[2].z = -2.2f;
    stadium_render(90);
    snprintf(name, sizeof name, "stade_%s_but_gauche", tag); snap(name);
    /* but : le public de l'equipe qui marque saute, echarpes tendues */
    game.ball.x = game.hl + 0.4f; game.ball.z = 0.3f; game.ball.y = 0.5f;
    game.scorer = 2; game.state = STATE_GOAL; game.state_timer = GOAL_PAUSE - 1.0f;
    stadium_render(30);
    snprintf(name, sizeof name, "stade_%s_celebration", tag); snap(name);
    game.state = STATE_PLAYING;
    in.start = 1; step(&in);
    for (int k = 0; k < 4; k++) { in.down = 1; step(&in); }
    in.confirm = 1; step(&in);
    for (int k = 0; k < 3; k++) step(&in);
}

/* Nouveautes 7.0 : stade des champions, ballon en or, nouveaux angles de ralenti, gestes acrobatiques. */
static void v7_scenes(void)
{
    InputState in;
    memset(&in, 0, sizeof in);
    options.exhibition.surface = SURFACE_SYNTHETIC;
    options.exhibition.bounds = BOUNDS_OUTS;
    options.exhibition.team_size = 5;
    options.crowd = 2;
    options.stadium = 4;
    render_set_ambience(4, 2, 0xFFD020);
    render_set_ball_style(3);
    cursor = MAIN_EXHIBITION; in.confirm = 1; step(&in);
    in.start = 1; step(&in);
    in.confirm = 1; step(&in);
    for (int k = 0; k < 30; k++) step(&in);
    game.state = STATE_PLAYING; game.setpiece = 0;
    game.ball.x = game.hl - 5.0f; game.ball.z = 1.0f; game.ball.y = 0.11f;
    game.ball.vx = game.ball.vz = game.ball.vy = 0.0f; game.ball.controller = -1;
    game.players[2].x = game.hl - 5.6f; game.players[2].z = 0.8f;
    stadium_render(90);
    snap("v7_stade_champions");
    static const int cams[3] = { REPLAY_CAM_SPIDER, REPLAY_CAM_KEEPER, REPLAY_CAM_ORBIT };
    static const char *const names[3] = { "v7_ralenti_aerien", "v7_ralenti_gardien", "v7_ralenti_tournant" };
    for (int c = 0; c < 3; c++) {
        render_set_replay_camera(cams[c]);
        stadium_render(40);
        snap(names[c]);
    }
    /* retourne et ciseau, vus en gros plan */
    Player *p = &game.players[2];
    game.ball.x = p->x + 0.3f; game.ball.y = 1.4f; game.ball.z = p->z;
    p->face = 3.14159f;
    p->acro_kind = 1; p->acro_timer = ACRO_ANIM * 0.55f;
    render_set_replay_camera(REPLAY_CAM_CLOSE);
    stadium_render(30);
    snap("v7_retourne");
    p->face = 0.0f; p->acro_kind = 2; p->acro_timer = ACRO_ANIM * 0.5f;
    stadium_render(30);
    snap("v7_ciseau");
    render_set_replay_camera(0);
    render_set_ball_style(0);
    options.stadium = 0;
}

/* Galerie des joueurs realistes (12.0) : portraits (visages, coiffures, teintes) et plans en pied. */
static void player_gallery(void)
{
    static const char *const names[8] = { "A. Diallo", "K. Mensah", "S. Traore", "Y. Okafor", "B. Kone", "M. Sow",
                                          "J. Abena", "T. Ndiaye" };
    static const uint32_t shirts[4] = { 0x1E8C3A, 0xF2C40C, 0xC8102E, 0x1D4FA0 };
    char buf[64];
    for (int i = 0; i < HAIR_STYLES; i++) {
        PlayerData d;
        memset(&d, 0, sizeof d);
        snprintf(d.name, NAME_LEN, "%s", names[i % 8]);
        d.number = 2 + i;
        d.skin = (uint8_t)(i % SKIN_TONES);
        d.hair = (uint8_t)i;
        d.position = POS_MID;
        render_begin();
        render_clear(RGBA(70, 78, 92, 255));
        render_player_closeup(&d, shirts[i % 4], 0xF2F2F2, 0.35f, 0.95f, 1.6f, PREVIEW_IDLE);
        render_end();
        snprintf(buf, sizeof buf, "joueur_visage_%02d", i);
        snap(buf);
    }
    for (int i = 0; i < 4; i++) {
        PlayerData d;
        memset(&d, 0, sizeof d);
        snprintf(d.name, NAME_LEN, "%s", names[i]);
        d.number = 7 + i;
        d.skin = (uint8_t)(i + 1);
        d.hair = (uint8_t)(i * 3);
        render_begin();
        render_clear(RGBA(70, 78, 92, 255));
        render_set_preview_kit(i, 0xF2F2F2);
        render_player_closeup(&d, shirts[i], 0x101010, i * 1.6f, 3.6f, 0.95f, i == 3 ? PREVIEW_KEEPER : PREVIEW_IDLE);
        render_end();
        snprintf(buf, sizeof buf, "joueur_pied_%d", i);
        snap(buf);
    }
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
    if (argc > 2 && strcmp(argv[2], "joueurs") == 0) { player_gallery(); return 0; }   /* joueurs realistes */
    if (argc > 2 && strcmp(argv[2], "balles") == 0) { set_pieces(); return 0; }   /* balles arretees seules */
    if (argc > 2 && strcmp(argv[2], "tele") == 0) { tv_scenes(); return 0; }       /* presentation tele seule */
    if (argc > 2 && strcmp(argv[2], "quatre") == 0) { v4_scenes(); return 0; }     /* nouveautes 4.0 */
    if (argc > 2 && strcmp(argv[2], "sept") == 0) { v7_scenes(); return 0; }       /* nouveautes 7.0 */
    if (argc > 2 && strcmp(argv[2], "vite") == 0) {                                  /* apercu rapide du rendu */
        snap("scene_menu");
        play(SURFACE_DIRT, BOUNDS_WALLS, "scene_terre", 0);
        play(SURFACE_SYNTHETIC, BOUNDS_WALLS, "scene_synthe", 0);
        play(SURFACE_CONCRETE, BOUNDS_OUTS, "scene_beton", 0);
        play(SURFACE_URBAN, BOUNDS_WALLS, "scene_urbain", 0);
        stadium_shots(SURFACE_DIRT, "jour");
        stadium_shots(SURFACE_SYNTHETIC, "nuit");
        {
            extern int gushim_list_peak(void);
            fprintf(stderr, "liste d'affichage : pic %d Ko par image (PSP : 1024 Ko)\n", gushim_list_peak() / 1024);
        }
        return 0;
    }
    snap("scene_menu");
    play(SURFACE_DIRT, BOUNDS_WALLS, "scene_terre", 1);
    play(SURFACE_CONCRETE, BOUNDS_OUTS, "scene_beton", 0);
    play(SURFACE_SYNTHETIC, BOUNDS_WALLS, "scene_synthe", 0);
    play(SURFACE_URBAN, BOUNDS_WALLS, "scene_urbain", 0);
    set_pieces();
    return 0;
}
