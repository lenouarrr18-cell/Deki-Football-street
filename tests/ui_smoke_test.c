/*
 * Test de fumee de l'interface sur PC : le rendu, la carte memoire et les commandes PSP
 * sont remplaces par des bouchons ; on parcourt tous les ecrans avec des appuis simules.
 * Verifie l'absence de plantage (a lancer avec -fsanitize=address,undefined)
 * et signale les textes qui sortent de l'ecran.
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../src/ui_career_internal.h"
#include "../src/font.h"

static int overflow_count = 0;
static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("ECHEC: " __VA_ARGS__); printf("\n"); } } while (0)

/* ---------- bouchons du rendu ---------- */
void render_begin(void) {}
void render_scene(const Match *m, float dt) { (void)m; (void)dt; }
void render_rect(int x, int y, int w, int h, unsigned int c) { (void)x; (void)y; (void)w; (void)h; (void)c; }
void render_quad(const float xy[8], const unsigned int col[4]) { (void)xy; (void)col; }
int render_project(float x, float y, float z, float *sx, float *sy) { (void)y; *sx = 240 + x * 9; *sy = 170 + z * 5; return 1; }
int render_text_width(const char *s, int scale) { return font_text_width(s, scale); }
void render_text(int x, int y, int scale, unsigned int c, const char *s)
{
    (void)c;
    int w = render_text_width(s, scale);
    if (x < 0 || x + w > SCR_WIDTH || y < 0 || y + 8 * scale > SCR_HEIGHT) {
        static char seen[40][64];
        for (int i = 0; i < overflow_count && i < 40; i++) if (strncmp(seen[i], s, 63) == 0) return;
        if (overflow_count < 40) snprintf(seen[overflow_count], 64, "%s", s);
        printf("  texte hors ecran (ecran %d) x=%d w=%d y=%d : %s\n", screen, x, w, y, s);
        overflow_count++;
    }
}
void render_text_centered(int y, int scale, unsigned int c, const char *s)
{
    render_text((SCR_WIDTH - render_text_width(s, scale)) / 2, y, scale, c, s);
}
void render_end(void) {}
unsigned int render_rgb(uint32_t rgb) { return rgb; }
void render_set_camera(int a, int b, int c) { (void)a; (void)b; (void)c; }
void render_set_ambience(int a, int b, uint32_t c) { (void)a; (void)b; (void)c; }
void render_set_replay_camera(int on) { (void)on; }
void render_set_flyover(int on) { (void)on; }
void render_set_ball_style(int s) { (void)s; }
void render_set_cine(const RenderCine *c) { (void)c; }
void render_player_preview(const PlayerData *d, uint32_t a, uint32_t b, float r) { (void)d; (void)a; (void)b; (void)r; }
void render_logo(int x, int y, int s, int sh, uint32_t a, uint32_t b) { (void)x; (void)y; (void)s; (void)sh; (void)a; (void)b; }
void render_player_preview_pose(const PlayerData *d, uint32_t a, uint32_t b, float r, int p, float s)
{ (void)d; (void)a; (void)b; (void)r; (void)p; (void)s; }
void render_clear(unsigned int c) { (void)c; }
void render_set_preview_kit(int p, uint32_t s) { (void)p; (void)s; }
void input_set_preset(int p) { (void)p; }

/* ---------- carte memoire en RAM (passe par les vrais formats) ---------- */
static unsigned char f_opt[OPTIONS_MAX_BYTES], f_clubs[CLUBS_MAX_BYTES], f_car[6][CAREER_MAX_BYTES];
static int n_opt, n_clubs, n_car[6];
SaveResult save_load_options(Options *o) { if (n_opt && options_deserialize(o, f_opt, n_opt)) return SAVE_OK; options_default(o); return SAVE_NONE; }
SaveResult save_write_options(const Options *o) { n_opt = options_serialize(o, f_opt, sizeof f_opt); return n_opt ? SAVE_OK : SAVE_WRITE_ERROR; }
SaveResult save_load_clubs(CustomClubs *c) { if (n_clubs && clubs_deserialize(c, f_clubs, n_clubs)) return SAVE_OK; c->count = 0; return SAVE_NONE; }
SaveResult save_write_clubs(const CustomClubs *c) { n_clubs = clubs_serialize(c, f_clubs, sizeof f_clubs); return n_clubs ? SAVE_OK : SAVE_WRITE_ERROR; }
SaveResult save_load_career(int s, Career *c) { return n_car[s] && career_deserialize(c, f_car[s], n_car[s]) ? SAVE_OK : SAVE_NONE; }
SaveResult save_write_career(int s, const Career *c) { n_car[s] = career_serialize(c, f_car[s], sizeof f_car[s]); return n_car[s] ? SAVE_OK : SAVE_WRITE_ERROR; }
void save_delete_career(int s) { n_car[s] = 0; }

/* ---------- pilotage ---------- */
typedef enum { K_NONE, K_UP, K_DOWN, K_LEFT, K_RIGHT, K_X, K_O, K_SQ, K_TRI, K_START } Key;

static void frame(Key k, float mx, float mz, int sprint)
{
    InputState in;
    memset(&in, 0, sizeof in);
    in.move_x = mx; in.move_z = mz; in.sprint = sprint;
    switch (k) {
    case K_UP: in.up = 1; break;
    case K_DOWN: in.down = 1; break;
    case K_LEFT: in.left = 1; break;
    case K_RIGHT: in.right = 1; break;
    case K_X: in.confirm = 1; in.pass = 1; break;
    case K_O: in.back = 1; in.lob = 1; break;
    case K_SQ: in.square = 1; in.shoot = 1; break;
    case K_TRI: in.triangle = 1; in.skill = 1; break;
    case K_START: in.start = 1; break;
    default: break;
    }
    ui_update(&in, 1.0f / 60.0f);
    ui_draw(1.0f / 60.0f, 60.0f);
}
static void press(Key k) { frame(k, 0, 0, 0); frame(K_NONE, 0, 0, 0); }
static void presses(Key k, int n) { for (int i = 0; i < n; i++) press(k); }
static void wait(int frames) { for (int i = 0; i < frames; i++) frame(K_NONE, 0, 0, 0); }
static void go_main(void) { for (int i = 0; i < 12 && screen != SCREEN_MAIN; i++) press(K_O); }
static void select_main(int item) { go_main(); cursor = item; press(K_X); }

/* Menu en tuiles : chaque tuile est atteignable et les fleches vont vers la bonne voisine. */
static void test_home_navigation(void)
{
    go_main();
    cursor = MAIN_EXHIBITION;
    press(K_DOWN);  CHECK(cursor == MAIN_TEAM_CAREER, "tuiles : bas depuis exhibition (%d)", cursor);
    press(K_RIGHT); CHECK(cursor == MAIN_PLAYER_CAREER, "tuiles : droite (%d)", cursor);
    press(K_DOWN);  CHECK(cursor == MAIN_EDITOR, "tuiles : bas vers editeur (%d)", cursor);
    press(K_LEFT);  CHECK(cursor == MAIN_TUTORIAL, "tuiles : gauche vers tutoriel (%d)", cursor);
    press(K_DOWN);  CHECK(cursor == MAIN_OPTIONS, "tuiles : bas vers options (%d)", cursor);
    press(K_RIGHT); CHECK(cursor == MAIN_CONTROLS, "tuiles : droite vers commandes (%d)", cursor);
    press(K_RIGHT); CHECK(cursor == MAIN_CREDITS, "tuiles : droite vers credits (%d)", cursor);
    press(K_UP); press(K_UP); press(K_UP);
    CHECK(cursor == MAIN_MODES, "tuiles : retour en haut (%d)", cursor);
    press(K_LEFT);  CHECK(cursor == MAIN_EXHIBITION, "tuiles : gauche vers exhibition (%d)", cursor);
    press(K_RIGHT); CHECK(cursor == MAIN_MODES, "tuiles : droite vers les modes (%d)", cursor);
    for (int k = 0; k < 600; k++) ui_draw(1.0f / 60.0f, 60.0f);   /* defilement du bandeau */
}

/* joue le match en cours (IA pour tout le monde, avec quelques actions humaines) */
static int tv_frames, trophies;
static void play_out(void)
{
    for (int f = 0; f < 60 * 60 * 30 && screen == SCREEN_MATCH; f++) {
        if (tv_active()) tv_frames++;
        Key k = (f % 97 == 0) ? K_SQ : (f % 61 == 0) ? K_X : (f % 233 == 0) ? K_TRI : K_NONE;
        frame(k, (f / 90) % 2 ? 1.0f : -0.3f, (f / 50) % 3 - 1.0f, f % 300 < 100);
    }
}


/* retourne au tableau de bord de carriere (evenements resolus, fenetres fermees) */
static void to_hub(void)
{
    for (int i = 0; i < 20 && screen != SCREEN_CAREER_HUB; i++) {
        if (screen == SCREEN_CAREER_EVENT || screen == SCREEN_CAREER_POSTMATCH || screen == SCREEN_CAREER_PRESS ||
            screen == SCREEN_RESULT) press(K_X);
        else if (screen == SCREEN_MATCH) { press(K_START); cursor = 0; press(K_UP); press(K_X); }
        else press(K_O);
    }
    wait(1);
    if (screen == SCREEN_CAREER_EVENT) { press(K_X); }
}

/* ouvre chaque entree du tableau de bord et y appuie sur quelques touches */
static void visit_hub(void)
{
    static const Key keys[] = { K_DOWN, K_RIGHT, K_X, K_LEFT, K_DOWN, K_X, K_SQ, K_TRI, K_UP, K_X, K_RIGHT, K_DOWN };
    for (int item = 1; item < career_hub_count() - 1; item++) {
        to_hub();
        int before = career.season * 100 + career.week;
        cursor = item; press(K_X);
        if (screen == SCREEN_CAREER_LEGEND || career.phase == PHASE_RETIRED) return;
        for (unsigned k = 0; k < sizeof keys / sizeof keys[0] && screen != SCREEN_CAREER_HUB; k++) {
            if (screen == SCREEN_MATCH || screen == SCREEN_MAIN) break;
            press(keys[k]);
        }
        CHECK(career.season * 100 + career.week == before || screen != SCREEN_MATCH, "visite sans match (%d)", item);
        if (screen == SCREEN_MATCH) { press(K_START); cursor = 0; press(K_UP); press(K_X); }
        CHECK(screen != SCREEN_MAIN, "visite : retour au menu principal (%d)", item);
    }
    to_hub();
}

/* une semaine de carriere : match joue (play) ou simule, bilan de fin de saison, offres */
static void season_step(int play)
{
    to_hub();
    if (getenv("DBG")) printf("step: screen %d phase %d season %d week %d\n", screen, career.phase, career.season, career.week);
    cursor = 0; press(K_X);
    if (screen == SCREEN_CAREER_PREMATCH) {
        if (play) {
            cursor = 0; press(K_X);
            if (screen == SCREEN_MATCH) {
                play_out();
                CHECK(screen == SCREEN_RESULT, "fin de match de carriere");
                press(K_X);
                CHECK(screen == SCREEN_CAREER_POSTMATCH, "apres-match (%d)", screen);
            }
        } else {
            /* Simuler : avant-derniere entree */
            cursor = 0; press(K_UP); press(K_UP); press(K_X);
        }
        press(K_X);
    } else if (screen == SCREEN_CAREER_TROPHY) {
        /* ceremonie du trophee : quelques secondes de scene 3D puis le bilan */
        trophies++;
        wait(180);
        press(K_X);
        CHECK(screen == SCREEN_CAREER_SEASON_END, "trophee puis bilan (%d)", screen);
        cursor = 0; press(K_X);
    } else if (screen == SCREEN_CAREER_SEASON_END) {
        cursor = 0; press(K_X);
    } else if (screen == SCREEN_CAREER_OFFERS) {
        cursor = 0; press(K_X);
    }
    to_hub();
}

/* match a deux : la manette brute est partagee (J1 : stick + L, J2 : boutons + R) */
static void play_out_coop(void)
{
    for (int f = 0; f < 60 * 60 * 30 && screen == SCREEN_MATCH; f++) {
        InputState in;
        memset(&in, 0, sizeof in);
        in.stick_x = (f / 90) % 2 ? 1.0f : -0.4f;
        in.stick_z = (float)((f / 50) % 3) - 1.0f;
        if ((f / 40) % 2) in.pad |= PAD_CIRCLE; else in.pad |= PAD_SQUARE;
        if (f % 120 < 8) in.pad |= PAD_L;          /* passe */
        if (f % 300 > 260) in.pad |= PAD_R;        /* tir charge */
        ui_update(&in, 1.0f / 60.0f);
        ui_draw(1.0f / 60.0f, 60.0f);
    }
}

static void test_modes(void)
{
    select_main(MAIN_MODES);
    CHECK(screen == SCREEN_MODES, "menu des modes");
    for (int i = 0; i < 9; i++) press(K_DOWN);      /* toutes les descriptions */
    press(K_O);
    CHECK(screen == SCREEN_MAIN && cursor == MAIN_MODES, "retour des modes");

    /* match a deux, face a face puis duo */
    select_main(MAIN_MODES);
    cursor = 1; press(K_X);
    CHECK(screen == SCREEN_MODE_SETUP, "reglages du match a deux");
    for (int r = 0; r < 9; r++) { presses(K_RIGHT, 2); press(K_DOWN); }
    options.exhibition.duration_min = 2;
    press(K_START);
    CHECK(screen == SCREEN_MATCH && game.human2 >= 0 && game.players[game.human2].team == 1, "face a face lance");
    play_out_coop();
    CHECK(screen == SCREEN_RESULT, "fin du face a face (ecran %d)", screen);
    cursor = 0; press(K_X);                          /* rejouer */
    CHECK(screen == SCREEN_MATCH, "rejouer le match a deux");
    press(K_START); cursor = 0; press(K_UP); press(K_X);   /* quitter */
    CHECK(screen == SCREEN_MODES, "quitter le match a deux (%d)", screen);
    cursor = 1; press(K_X);
    cursor = 0; press(K_RIGHT);                      /* duo contre l'IA */
    press(K_START);
    CHECK(screen == SCREEN_MATCH && game.human2 >= 0 && game.players[game.human2].team == 0, "duo lance");
    play_out_coop();
    press(K_DOWN); press(K_X);
    CHECK(screen == SCREEN_MODE_SETUP, "retour aux reglages apres le duo (%d)", screen);
    press(K_O);

    /* ad hoc : indisponible sur PC, la salle d'attente le dit */
    cursor = 2; press(K_X);
    CHECK(screen == SCREEN_MODE_SETUP, "reglages ad hoc");
    press(K_X);                                       /* role : rejoindre */
    press(K_START);
    CHECK(screen == SCREEN_NET_LOBBY, "salle d'attente ad hoc");
    wait(30);
    press(K_O);
    CHECK(screen == SCREEN_MODE_SETUP, "annuler l'ad hoc");
    press(K_O);

    /* tournoi complet */
    cursor = 3; press(K_X);
    CHECK(screen == SCREEN_MODE_SETUP, "reglages du tournoi");
    options.exhibition.duration_min = 2;
    press(K_START);
    CHECK(screen == SCREEN_TOURNEY, "tableau du tournoi");
    for (int round = 0; round < 8 && screen == SCREEN_TOURNEY; round++) {
        press(K_X);
        if (screen == SCREEN_MATCH) {
            play_out();
            CHECK(screen == SCREEN_RESULT, "fin d'un match de tournoi");
            press(K_X);
        }
        if (screen == SCREEN_MODES_TROPHY) { trophies++; for (int k = 0; k < 2000 && screen == SCREEN_MODES_TROPHY; k++) frame(k % 60 == 0 ? K_X : K_NONE, 0, 0, 0); }
    }
    CHECK(screen == SCREEN_MODES || screen == SCREEN_TOURNEY, "tournoi termine (%d)", screen);
    go_main();

    /* roi du terrain : deux matchs puis abandon */
    select_main(MAIN_MODES);
    cursor = 4; press(K_X);
    press(K_START);
    CHECK(screen == SCREEN_KOTH, "roi du terrain");
    for (int k = 0; k < 2 && screen == SCREEN_KOTH; k++) {
        press(K_X);
        play_out();
        press(K_X);
    }
    CHECK(screen == SCREEN_KOTH, "retour au roi du terrain (%d)", screen);
    press(K_O);

    /* defis du jour */
    ui_set_date(2026, 12, 5);
    cursor = 5; press(K_X);
    CHECK(screen == SCREEN_CHALLENGES, "defis du jour");
    press(K_DOWN); press(K_DOWN); press(K_DOWN);
    press(K_X);
    CHECK(screen == SCREEN_MATCH, "defi lance");
    play_out();
    press(K_X);
    CHECK(screen == SCREEN_CHALLENGES, "retour aux defis (%d)", screen);
    press(K_O);

    /* match a theme, tous les themes */
    cursor = 6; press(K_X);
    for (int r = 0; r < 11; r++) { press(K_RIGHT); press(K_DOWN); }
    options.exhibition.duration_min = 2;
    press(K_START);
    CHECK(screen == SCREEN_MATCH && game.settings.modifiers == 15, "match a theme (themes %d)", game.settings.modifiers);
    play_out();
    press(K_DOWN); press(K_X);
    go_main();
    options.exhibition.modifiers = 0;
    options.exhibition.weather = 0;

    /* divisions : choix du club, un match, un abandon, puis une fin de saison avec promotion */
    select_main(MAIN_MODES);
    cursor = 0; press(K_X);
    CHECK(screen == SCREEN_MODE_SETUP, "reglages des divisions (%d)", screen);
    options.exhibition.duration_min = 2;
    press(K_START);
    CHECK(screen == SCREEN_DIVISIONS && options.div_club >= 0 && options.div_level == 10, "tableau des divisions");
    press(K_X);
    CHECK(screen == SCREEN_MATCH, "match de division lance");
    play_out();
    press(K_X);
    CHECK(screen == SCREEN_DIVISIONS && options.div_played == 1, "match de division compte (%d, %d)", screen, options.div_played);
    press(K_X);
    press(K_START); cursor = 0; press(K_UP); press(K_X);   /* abandon */
    CHECK(screen == SCREEN_DIVISIONS && options.div_played == 2 && options.div_l >= 1, "abandon compte en defaite (%d)", options.div_played);
    press(K_TRI);
    CHECK(screen == SCREEN_DIVISIONS, "club bloque en cours de saison");
    options.div_played = 9; options.div_w = 6; options.div_d = 0; options.div_l = 3; options.div_pts = 18;
    press(K_X);
    press(K_START); cursor = 0; press(K_UP); press(K_X);   /* abandon : saison finie, montee deja acquise */
    CHECK(screen == SCREEN_DIVISIONS && options.div_level == 9 && options.div_played == 0 && options.div_seasons == 1 &&
          options.div_best == 9, "promotion en division 9 (niveau %d, saisons %d)", options.div_level, options.div_seasons);
    press(K_O);
    CHECK(screen == SCREEN_MODES, "retour des divisions");

    /* tirs au but seuls */
    cursor = 7; press(K_X);
    CHECK(screen == SCREEN_MODE_SETUP, "reglages des tirs au but");
    press(K_START);
    CHECK(screen == SCREEN_MATCH && game.shootout && game.so_live, "seance de tirs au but lancee");
    play_out();
    CHECK(screen == SCREEN_RESULT && match_winner(&game) >= 0, "tirs au but termines (%d)", screen);
    press(K_DOWN); press(K_X);
    press(K_O);

    /* entrainement libre : le chrono ne tourne pas */
    cursor = 8; press(K_X);
    press(K_START);
    CHECK(screen == SCREEN_MATCH && game.training, "entrainement lance");
    float t0 = game.time_left;
    wait(600);
    CHECK(game.time_left == t0 && screen == SCREEN_MATCH, "chrono arrete a l'entrainement");
    press(K_START); cursor = 0; press(K_UP); press(K_X);
    CHECK(screen == SCREEN_MODES, "quitter l'entrainement (%d)", screen);

    /* coupe des clubs (7.0) : jusqu'au bout, elimine ou vainqueur */
    int matches_before = options.stat_matches;
    cursor = 9; press(K_X);
    CHECK(screen == SCREEN_MODE_SETUP, "reglages de la coupe (%d)", screen);
    options.exhibition.duration_min = 2;
    press(K_START);
    CHECK(screen == SCREEN_CUP, "tableau de la coupe (%d)", screen);
    for (int round = 0; round < 10 && screen == SCREEN_CUP; round++) {
        press(K_X);
        if (screen == SCREEN_MATCH) {
            play_out();
            CHECK(screen == SCREEN_RESULT, "fin d'un match de coupe");
            press(K_X);
        }
        if (screen == SCREEN_MODES_TROPHY) { trophies++; for (int k = 0; k < 2000 && screen == SCREEN_MODES_TROPHY; k++) frame(k % 60 == 0 ? K_X : K_NONE, 0, 0, 0); }
    }
    CHECK(screen == SCREEN_MODES || screen == SCREEN_CUP, "coupe terminee (%d)", screen);
    {
        int sum = game.score[0] + game.score[1];
        CHECK(game.goal_count <= sum && (sum == 0 || game.goal_count > 0), "journal des buts (%d buts, %d notes)", sum, game.goal_count);
        for (int g = 0; g < game.goal_count; g++)
            CHECK(game.goal_log[g].team <= 1 && game.goal_log[g].sec <= 15 * 60 + 60, "but %d bien date", g);
    }
    CHECK(options.stat_matches > matches_before && (options.achievements & 0x1FFFFu) == options.achievements,
          "statistiques globales comptees (%d)", options.stat_matches);
    go_main();

    /* palmares et succes */
    select_main(MAIN_MODES);
    cursor = 10; press(K_X);
    CHECK(screen == SCREEN_RECORDS, "palmares et succes (%d)", screen);
    for (int k = 0; k < 20; k++) press(K_DOWN);
    press(K_O);
    CHECK(screen == SCREEN_MODES, "retour du palmares");

    /* divisions : vues classement et buteurs */
    cursor = 0; press(K_X);
    CHECK(screen == SCREEN_DIVISIONS, "divisions (%d)", screen);
    press(K_SQ); wait(5); press(K_SQ); wait(5); press(K_SQ);
    press(K_O);
    go_main();
}

static void test_chants(void)
{
    /* chants selon le score (7.0) : public de l'equipe 0 */
    static Match m;
    MatchSettings st;
    settings_default(&st);
    st.duration_min = 3;
    match_init(&m, &st, NULL, NULL, 5u);
    m.time_left = 150.0f;
    m.score[0] = 3; m.score[1] = 0;
    int vict = 0, whist = 0, drums = 0;
    for (unsigned k = 0; k < 6; k++) vict += crowd_chant_choice(&m, 0, k) == SFX_CHANT_VICTORY;
    m.score[0] = 0; m.score[1] = 2;
    for (unsigned k = 0; k < 6; k++) whist += crowd_chant_choice(&m, 0, k) == SFX_CHANT_WHISTLES;
    m.score[0] = 1; m.score[1] = 1; m.time_left = 20.0f;
    for (unsigned k = 0; k < 6; k++) drums += crowd_chant_choice(&m, 0, k) == SFX_CHANT_DRUMS;
    m.time_left = 150.0f;
    int calm = crowd_chant_choice(&m, 0, 1) == SFX_CHANT_CLAP;
    CHECK(vict > 0 && whist > 0 && drums > 0 && calm, "chants selon le score (%d %d %d %d)", vict, whist, drums, calm);
    m.score[0] = 2; m.score[1] = 1; m.last_scorer_team = 0;
    CHECK(crowd_chant_choice(&m, 1, 0) == SFX_CHANT_SING, "chant apres un but");
}

int main(void)
{
    test_chants();
    ui_init(1234);
    CHECK(screen == SCREEN_MAIN, "ecran de depart");
    for (int i = 0; i < 10; i++) { press(K_DOWN); }   /* parcours du menu */
    test_home_navigation();

    /* options : tous les reglages, puis commandes et credits */
    select_main(MAIN_OPTIONS);
    for (int r = 0; r < 11; r++) { presses(K_RIGHT, 3); presses(K_LEFT, 1); press(K_DOWN); }
    CHECK(options.switch_mode == 0, "mode de changement de joueur regle (%d)", options.switch_mode);
    CHECK(options.show_radar == 1 && options.replays == 1, "radar et ralenti (bascules paires)");
    press(K_O);
    select_main(MAIN_CONTROLS); press(K_RIGHT); press(K_X);
    select_main(MAIN_CREDITS); press(K_X);

    /* editeur : creer un club, renommer au clavier, modifier un joueur, enregistrer */
    select_main(MAIN_EDITOR);
    CHECK(screen == SCREEN_EDITOR_MENU, "editeur");
    press(K_X);                       /* creer un club */
    CHECK(screen == SCREEN_EDIT_CLUB, "editeur de club");
    press(K_X);                       /* nom */
    CHECK(screen == SCREEN_KEYBOARD, "clavier");
    presses(K_SQ, 30);                /* tout effacer */
    press(K_X); press(K_RIGHT); press(K_X); press(K_DOWN); press(K_DOWN); presses(K_RIGHT, 6); press(K_X);   /* A B É */
    press(K_TRI); presses(K_DOWN, 4); presses(K_X, 40);   /* depasse la longueur maximale */
    press(K_START);
    CHECK(screen == SCREEN_EDIT_CLUB, "retour du clavier");
    for (int r = 1; r < 11; r++) { presses(K_DOWN, 1); presses(K_RIGHT, 5); }
    press(K_DOWN);                    /* effectif */
    press(K_X); CHECK(screen == SCREEN_EDIT_SQUAD, "effectif du club");
    press(K_DOWN); press(K_X); CHECK(screen == SCREEN_EDIT_PLAYER, "editeur de joueur");
    for (int r = 0; r < 7; r++) { press(K_DOWN); presses(K_RIGHT, 3); }
    press(K_DOWN); press(K_X); presses(K_RIGHT, 20); press(K_DOWN); presses(K_LEFT, 99); press(K_O);   /* attributs */
    press(K_DOWN); press(K_X);        /* valider */
    CHECK(screen == SCREEN_EDIT_SQUAD, "retour a l'effectif");
    press(K_O);
    presses(K_DOWN, 1); press(K_X);   /* enregistrer */
    CHECK(screen == SCREEN_EDITOR_MENU && custom.count == 1, "club enregistre (%d)", custom.count);
    printf("Club cree : %s (%s)\n", custom.clubs[0].name, custom.clubs[0].abbr);

    /* exhibition avec le club cree, sorties et fautes, tous les terrains, match complet */
    select_main(MAIN_EXHIBITION);
    CHECK(screen == SCREEN_EXHIBITION, "exhibition");
    press(K_LEFT);                    /* domicile : dernier club = club cree */
    press(K_DOWN); presses(K_RIGHT, 7);
    presses(K_DOWN, 4); press(K_LEFT); /* duree 2 min */
    presses(K_DOWN, 2); press(K_RIGHT); /* sorties */
    press(K_START);
    CHECK(screen == SCREEN_MATCH && game.settings.bounds == BOUNDS_OUTS, "match exhibition lance");
    CHECK(tv_active(), "avant-match tele");
    CHECK(strcmp(game.teams[0].name, custom.clubs[0].name) == 0, "club cree a domicile");
    wait(200);
    press(K_START); CHECK(screen == SCREEN_PAUSE, "pause");
    presses(K_DOWN, 2); press(K_X);   /* remplacements */
    CHECK(screen == SCREEN_SUBS, "ecran des remplacements");
    press(K_DOWN); press(K_X); press(K_X);
    CHECK(game.teams[0].subs_left == 2, "remplacement effectue");
    press(K_O); press(K_START);
    play_out();
    CHECK(screen == SCREEN_RESULT, "resultat d'exhibition (%d)", screen);
    printf("Exhibition : %s %d - %d %s\n", game.teams[0].name, game.score[0], game.score[1], game.teams[1].name);
    CHECK(tv_frames > 0, "mi-temps ou fin de match tele (%d images)", tv_frames);
    press(K_X);                       /* rejouer */
    CHECK(screen == SCREEN_MATCH, "rejouer");
    wait(2);
    CHECK(tv_active(), "avant-match du match rejoue");
    press(K_X);
    CHECK(!tv_active() && screen == SCREEN_MATCH, "avant-match passe avec X");
    press(K_START); cursor = 0; press(K_UP); press(K_X);   /* quitter */
    CHECK(screen == SCREEN_MAIN, "quitter au menu");

    /* tutoriel : quelques etapes */
    select_main(MAIN_TUTORIAL);
    CHECK(screen == SCREEN_MATCH && match_ctx == CTX_TUTORIAL, "tutoriel");
    for (int f = 0; f < 600; f++) frame(K_NONE, 1.0f, 0.0f, f > 200);
    press(K_START); cursor = 0; press(K_UP); press(K_X);
    CHECK(screen == SCREEN_MAIN, "sortie du tutoriel");

    /* carriere equipe : emplacements, choix du club, tous les ecrans du tableau de bord, saisons */
    select_main(MAIN_TEAM_CAREER);
    CHECK(screen == SCREEN_CAREER_MENU, "menu carriere equipe");
    press(K_X);                       /* emplacement 1 libre : nouvelle carriere */
    CHECK(screen == SCREEN_CAREER_PICK, "choix du club");
    press(K_LEFT); press(K_X);
    CHECK(screen == SCREEN_CAREER_HUB, "tableau de bord");
    visit_hub();
    for (int m = 0; m < 40 && career.season < 2; m++) season_step(m < 2);
    CHECK(career.season >= 2, "deux saisons jouees (saison %d)", career.season);
    visit_hub();
    to_hub();
    cursor = 0; press(K_UP); press(K_X);           /* sauvegarder et quitter */
    CHECK(screen == SCREEN_MAIN && n_car[0] > 0, "carriere sauvegardee");
    select_main(MAIN_TEAM_CAREER); press(K_X);                   /* continuer */
    CHECK(screen == SCREEN_CAREER_HUB, "continuer la carriere");
    go_main();
    select_main(MAIN_TEAM_CAREER); press(K_TRI); press(K_TRI);   /* remplacer : nouvelle carriere */
    CHECK(screen == SCREEN_CAREER_PICK, "remplacer une carriere");
    press(K_O);
    CHECK(screen == SCREEN_CAREER_MENU, "retour aux emplacements");
    go_main();

    /* carriere joueur : creation de l'avatar, ateliers, matchs, progression, retraite */
    select_main(MAIN_PLAYER_CAREER);
    press(K_X);
    CHECK(screen == SCREEN_EDIT_PLAYER, "creation de l'avatar");
    presses(K_DOWN, 2); presses(K_RIGHT, 5);      /* poste : jamais gardien */
    presses(K_DOWN, 6); press(K_X);               /* valider */
    CHECK(screen == SCREEN_CAREER_HUB, "hub carriere joueur (%d)", screen);
    visit_hub();
    cursor = 6; press(K_X);                       /* entrainement : atelier joue (apres Ambitions) */
    CHECK(screen == SCREEN_CAREER_TRAINING, "ateliers");
    press(K_X);
    CHECK(screen == SCREEN_MATCH && career_in_drill(), "atelier lance");
    play_out();
    CHECK(screen == SCREEN_RESULT, "fin de l'atelier");
    press(K_X);
    CHECK(screen == SCREEN_CAREER_TRAINING && career.drill_done, "retour aux ateliers");
    press(K_O);
    for (int m = 0; m < 40 && career.season < 1; m++) {
        if (screen == SCREEN_CAREER_HUB && m < 3) {
            cursor = 0; press(K_X);
            if (screen == SCREEN_CAREER_PREMATCH) {
                cursor = 0; press(K_X);
                if (screen == SCREEN_MATCH) {
                    CHECK(game.lock_human && game.players[game.human].role == ROLE_FIELD, "avatar controle");
                    play_out();
                    press(K_X);
                    CHECK(screen == SCREEN_CAREER_POSTMATCH, "apres-match joueur (%d)", screen);
                }
            }
            to_hub();
        } else season_step(0);
    }
    CHECK(career.season >= 1, "saison joueur terminee");
    to_hub();
    cursor = 4; press(K_X);
    CHECK(screen == SCREEN_CAREER_PROGRESS, "progression");
    presses(K_X, 5); press(K_DOWN); presses(K_X, 5); presses(K_DOWN, 8); press(K_X); press(K_O);
    /* retraite : l'avatar vieillit, raccroche, puis devient entraineur */
    to_hub();
    career.clubs[career.club].squad[career.avatar].age = 34;
    cursor = 0; press(K_UP); press(K_UP); press(K_X); press(K_X);
    CHECK(screen == SCREEN_CAREER_LEGEND, "ecran de legende (%d)", screen);
    cursor = 0; press(K_X);
    CHECK(screen == SCREEN_CAREER_HUB && career.mode == CAREER_TEAM && n_car[1] > 0, "devenir entraineur");
    visit_hub();
    to_hub();
    cursor = 0; press(K_UP); press(K_X);
    CHECK(screen == SCREEN_MAIN && n_car[3] > 0, "carriere joueur sauvegardee");

    test_modes();

    /* les options sauvegardees se relisent */
    Options o;
    CHECK(save_load_options(&o) == SAVE_OK, "options sauvegardees");

    printf("Ceremonies du trophee : %d\n", trophies);
    printf("Textes hors ecran : %d\n", overflow_count);
    if (failures) { printf("%d echec(s)\n", failures); return 1; }
    printf("OK\n");
    return 0;
}
