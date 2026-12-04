/*
 * Interface principale (§10) : menu, exhibition, options, commandes, credits,
 * match (HUD, sons), pause, remplacements, resultat et tutoriel.
 * Derriere les menus tourne un match de demonstration IA contre IA.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "ui_internal.h"

Screen screen = SCREEN_MAIN;
int cursor = 0;
Options options;
Match game;
MatchContext match_ctx = CTX_EXHIBITION;
ClubData db[DB_CLUBS];
CustomClubs custom;
unsigned int seed_counter;

static Match demo;
static Screen controls_return = SCREEN_MAIN;
static float toast_timer = 0.0f;
static const char *toast_text = "";
static MatchSettings last_settings;
static TeamSetup last_home, last_away;
static int sub_phase = 0, sub_slot = 0;

/* ---------- outils ---------- */

int wrap(int v, int n) { return n <= 0 ? 0 : (v % n + n) % n; }
int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

void sfx(SfxId id) { synth_play(id, 1.0f, 0.0f); }

void toast(const char *text)
{
    toast_text = text;
    toast_timer = 2.5f;
}

static void apply_settings(void)
{
    synth_set_volumes(options.vol_master, options.vol_music, options.vol_sfx);
    render_set_camera(options.cam_distance, options.cam_height, options.cam_speed);
    input_set_preset(options.control_preset);
}

void persist_options(void)
{
    if (save_write_options(&options) != SAVE_OK) toast(TR(S_SAVE_ERROR));
}

int menu_move(const InputState *in, int count)
{
    int before = cursor;
    if (in->up) cursor = wrap(cursor - 1, count);
    if (in->down) cursor = wrap(cursor + 1, count);
    if (cursor != before) sfx(SFX_MENU_MOVE);
    return cursor;
}

const ClubData *club_by_index(int idx)
{
    if (idx < 0) return NULL;
    if (idx < DB_CLUBS) return &db[idx];
    idx -= DB_CLUBS;
    return idx < custom.count ? &custom.clubs[idx] : NULL;
}

int club_index_count(void) { return 1 + DB_CLUBS + custom.count; }

static int in_menus(Screen s)
{
    return s != SCREEN_MATCH && s != SCREEN_PAUSE && s != SCREEN_SUBS;
}

void go(Screen s)
{
    screen = s;
    cursor = 0;
    synth_set_music(in_menus(s) && s != SCREEN_RESULT ? 1 : 0);
    if (s == SCREEN_RESULT) synth_set_music(1);
    if (s == SCREEN_PAUSE || s == SCREEN_SUBS) synth_set_crowd(0.05f);
    else if (s != SCREEN_MATCH) synth_set_crowd(0.0f);
}

/* ---------- son du match ---------- */

static void play_match_sounds(const Match *m)
{
    unsigned int ev = m->events;
    if (!ev) return;
    float pan = m->ev_x / m->hl;
    if (ev & EV_KICK)    synth_play(SFX_KICK, m->ev_power, pan);
    if (ev & EV_TOUCH)   synth_play(SFX_TOUCH, 0.5f, pan);
    if (ev & EV_BOUNCE)  synth_play(SFX_BOUNCE, m->ev_power, pan);
    if (ev & EV_CATCH)   synth_play(SFX_TOUCH, 1.0f, pan);
    if (ev & EV_TACKLE)  synth_play(SFX_BOUNCE, 0.4f, pan);
    if (ev & EV_SKILL)   synth_play(SFX_SKILL, 1.0f, pan);
    if (ev & EV_WHISTLE) synth_play(SFX_WHISTLE, 0.7f, 0.0f);
    if (ev & EV_SUB)     synth_play(SFX_MENU_OK, 0.6f, 0.0f);
    if (ev & EV_GOAL)    { synth_play(SFX_CHEER, 1.0f, 0.0f); synth_play(SFX_WHISTLE, 1.0f, 0.0f); }
    if (ev & EV_KICKOFF) synth_play(SFX_WHISTLE, 1.0f, 0.0f);
    if (ev & EV_END)     synth_play(SFX_WHISTLE_END, 1.0f, 0.0f);
}

static void update_crowd(const Match *m)
{
    float d = m->hl - fabsf(m->ball.x);
    float close = 1.0f - d / (m->hl * 0.6f);
    if (close < 0.0f) close = 0.0f;
    synth_set_crowd(0.10f + 0.25f * close);
}

/* ---------- match de demonstration ---------- */

static void restart_demo(void)
{
    TeamSetup h, a;
    MatchSettings s = options.exhibition;
    s.knockout = 0;
    const ClubData *ch = club_by_index(options.home_club), *ca = club_by_index(options.away_club);
    team_setup_from_club(&h, ch, s.team_size, s.goal_type == GOAL_HANDBALL);
    team_setup_from_club(&a, ca, s.team_size, s.goal_type == GOAL_HANDBALL);
    match_init(&demo, &s, &h, &a, ++seed_counter);
    demo.human = -1;
}

static void run_demo(float dt)
{
    match_update(&demo, NULL, dt);
    if (demo.state == STATE_ENDED) restart_demo();
}

void draw_backdrop(float dt)
{
    render_scene(&demo, dt);
    render_rect(0, 0, SCR_WIDTH, SCR_HEIGHT, RGBA(0, 0, 0, 70));
}

/* ---------- dessin commun ---------- */

void draw_panel(int x, int y, int w, int h)
{
    render_rect(x, y, w, h, PANEL);
    render_rect(x, y, w, 2, ACCENT);
}

void draw_menu_list(const char *const *items, int count, int y, int width, int spacing)
{
    int x = (SCR_WIDTH - width) / 2;
    for (int i = 0; i < count; i++) {
        int iy = y + i * spacing;
        if (i == cursor) render_rect(x, iy - 4, width, 16, HILITE);
        render_text_centered(iy, 1, i == cursor ? ACCENT : WHITE, items[i]);
    }
}

void draw_bar(int x, int y, int w, int h, float frac, unsigned int color)
{
    if (frac < 0.0f) frac = 0.0f;
    if (frac > 1.0f) frac = 1.0f;
    render_rect(x, y, w, h, RGBA(0, 0, 0, 180));
    render_rect(x + 1, y + 1, (int)((w - 2) * frac), h - 2, color);
}

void draw_row(int y, int sel, const char *label, const char *value, int x0, int x1)
{
    char line[64];
    if (sel) render_rect(x0 - 8, y - 4, x1 - x0 + 16, 15, HILITE);
    render_text(x0, y, 1, sel ? ACCENT : GREY, label);
    if (value) {
        snprintf(line, sizeof line, sel ? "< %s >" : "%s", value);
        render_text(x1 - render_text_width(line, 1), y, 1, WHITE, line);
    }
}

void draw_help(const char *text)
{
    render_text_centered(SCR_HEIGHT - 13, 1, GREY, text);
}

/* ---------- lancement d'un match ---------- */

void start_game(const MatchSettings *s, const TeamSetup *home, const TeamSetup *away, MatchContext ctx)
{
    last_settings = *s;
    if (home) last_home = *home; else memset(&last_home, 0, sizeof last_home);
    if (away) last_away = *away; else memset(&last_away, 0, sizeof last_away);
    match_ctx = ctx;
    match_init(&game, s, home, away, ++seed_counter * 7919u);
    go(SCREEN_MATCH);
    update_crowd(&game);
    sfx(SFX_WHISTLE);
}

static void restart_game(void)
{
    TeamSetup h = last_home, a = last_away;
    start_game(&last_settings, &h, &a, match_ctx);
}

static void start_exhibition(void)
{
    persist_options();
    MatchSettings s = options.exhibition;
    s.knockout = 0;
    int keeper = s.goal_type == GOAL_HANDBALL;
    TeamSetup h, a;
    team_setup_from_club(&h, club_by_index(options.home_club), s.team_size, keeper);
    team_setup_from_club(&a, club_by_index(options.away_club), s.team_size, keeper);
    a.away_kit = options.home_club == options.away_club && options.home_club >= 0;
    a.ai_subs = 1;
    start_game(&s, &h, &a, CTX_EXHIBITION);
}

/* ---------- reglages d'exhibition ---------- */

enum { ROW_HOME, ROW_AWAY, ROW_FORMAT, ROW_GOALS, ROW_SURFACE, ROW_DURATION, ROW_DIFFICULTY,
       ROW_BOUNDS, ROW_FOULS, ROW_START, ROW_COUNT };
static const int durations[] = { 2, 3, 5, 8 };
#define DURATION_COUNT 4

static int duration_index(void)
{
    for (int i = 0; i < DURATION_COUNT; i++)
        if (durations[i] == options.exhibition.duration_min) return i;
    return 1;
}

static int next_club(int idx, int delta)
{
    int n = club_index_count();
    return wrap(idx + 1 + delta, n) - 1;
}

static void change_setting(int row, int delta)
{
    MatchSettings *s = &options.exhibition;
    switch (row) {
    case ROW_HOME: options.home_club = next_club(options.home_club, delta); break;
    case ROW_AWAY: options.away_club = next_club(options.away_club, delta); break;
    case ROW_FORMAT:
        s->team_size = MIN_TEAM_SIZE + wrap(s->team_size - MIN_TEAM_SIZE + delta, MAX_TEAM_SIZE - MIN_TEAM_SIZE + 1);
        break;
    case ROW_GOALS:      s->goal_type = (GoalType)wrap(s->goal_type + delta, 2); break;
    case ROW_SURFACE:    s->surface = (Surface)wrap(s->surface + delta, SURFACE_COUNT); break;
    case ROW_DURATION:   s->duration_min = durations[wrap(duration_index() + delta, DURATION_COUNT)]; break;
    case ROW_DIFFICULTY: s->difficulty = (Difficulty)wrap(s->difficulty + delta, 3); break;
    case ROW_BOUNDS:     s->bounds = (Bounds)wrap(s->bounds + delta, 2); break;
    case ROW_FOULS:      s->fouls = !s->fouls; break;
    default: return;
    }
    sfx(SFX_MENU_MOVE);
    restart_demo();
}

static const char *club_label(int idx, char *buf, int n)
{
    const ClubData *c = club_by_index(idx);
    if (!c) return TR(S_GENERIC_TEAM);
    snprintf(buf, n, "%s (%d)", c->name, club_overall(c));
    return buf;
}

static const char *setting_label(int row, char *buf, int n)
{
    static const StrId surfaces[SURFACE_COUNT] = { S_SURF_CONCRETE, S_SURF_DIRT, S_SURF_SYNTH, S_SURF_URBAN };
    static const StrId diffs[3] = { S_EASY, S_NORMAL, S_HARD };
    const MatchSettings *s = &options.exhibition;
    switch (row) {
    case ROW_HOME:       return club_label(options.home_club, buf, n);
    case ROW_AWAY:       return club_label(options.away_club, buf, n);
    case ROW_FORMAT:     snprintf(buf, n, "%d contre %d", s->team_size, s->team_size); return buf;
    case ROW_GOALS:      return TR(s->goal_type == GOAL_HANDBALL ? S_GOALS_HANDBALL : S_GOALS_SMALL);
    case ROW_SURFACE:    return TR(surfaces[s->surface]);
    case ROW_DURATION:   snprintf(buf, n, "%d minutes", s->duration_min); return buf;
    case ROW_DIFFICULTY: return TR(diffs[s->difficulty]);
    case ROW_BOUNDS:     return TR(s->bounds == BOUNDS_WALLS ? S_WALLS : S_OUTS);
    case ROW_FOULS:      return TR(s->fouls ? S_YES : S_NO);
    default:             return "";
    }
}

/* ---------- options ---------- */

enum { OPT_MASTER, OPT_MUSIC, OPT_SFX, OPT_FPS, OPT_CAM_DIST, OPT_CAM_HEIGHT, OPT_CAM_SPEED, OPT_PRESET,
       OPT_BACK, OPT_COUNT };

static void change_option(int row, int delta)
{
    switch (row) {
    case OPT_MASTER:     options.vol_master = clampi(options.vol_master + delta, 0, 10); break;
    case OPT_MUSIC:      options.vol_music = clampi(options.vol_music + delta, 0, 10); break;
    case OPT_SFX:        options.vol_sfx = clampi(options.vol_sfx + delta, 0, 10); break;
    case OPT_FPS:        options.show_fps = !options.show_fps; break;
    case OPT_CAM_DIST:   options.cam_distance = clampi(options.cam_distance + delta, 0, 4); break;
    case OPT_CAM_HEIGHT: options.cam_height = clampi(options.cam_height + delta, 0, 4); break;
    case OPT_CAM_SPEED:  options.cam_speed = clampi(options.cam_speed + delta, 0, 4); break;
    case OPT_PRESET:     options.control_preset = !options.control_preset; break;
    default: return;
    }
    apply_settings();
    sfx(SFX_MENU_MOVE);
}

static void draw_options(void)
{
    static const StrId names[OPT_COUNT - 1] = { S_VOL_MASTER, S_VOL_MUSIC, S_VOL_SFX, S_SHOW_FPS, S_CAM_DISTANCE,
                                                S_CAM_HEIGHT, S_CAM_SPEED, S_PRESET };
    const int vals[OPT_COUNT] = { options.vol_master, options.vol_music, options.vol_sfx, 0,
                                  options.cam_distance, options.cam_height, options.cam_speed, 0, 0 };
    char buf[16];
    draw_panel(40, 22, 400, 228);
    render_text_centered(30, 2, ACCENT, TR(S_OPTIONS));
    for (int i = 0; i < OPT_COUNT; i++) {
        int y = 60 + i * 19;
        int sel = i == cursor;
        if (sel) render_rect(50, y - 4, 380, 15, HILITE);
        if (i == OPT_BACK) { render_text_centered(y, 1, sel ? ACCENT : WHITE, TR(S_BACK)); continue; }
        render_text(62, y, 1, sel ? ACCENT : GREY, TR(names[i]));
        if (i == OPT_FPS) {
            render_text(330, y, 1, WHITE, TR(options.show_fps ? S_YES : S_NO));
        } else if (i == OPT_PRESET) {
            render_text(330, y, 1, WHITE, options.control_preset ? "Préréglage B" : "Préréglage A");
        } else {
            int max = i <= OPT_SFX ? 10 : 4;
            draw_bar(250, y, 120, 9, vals[i] / (float)max, sel ? ACCENT : WHITE);
            snprintf(buf, sizeof buf, "%d", vals[i]);
            render_text(384, y, 1, WHITE, buf);
        }
    }
    draw_help("Gauche/Droite : régler   Rond : retour");
}

static void draw_controls(void)
{
    static const char *a[][2] = {
        { "Stick / croix", "se déplacer" },
        { "R (maintenu)", "sprint ; immobile : protéger" },
        { "X", "passe vers le coéquipier visé" },
        { "Carré", "tir ; sans le ballon : tacle" },
        { "Rond", "passe en profondeur (R + Rond : lobée)" },
        { "Triangle", "geste ; après un but : célébrer" },
        { "L", "changer de joueur / appel" },
        { "START", "pause, remplacements" },
    };
    static const char *b[][2] = {
        { "Stick / croix", "se déplacer" },
        { "R (maintenu)", "sprint ; immobile : protéger" },
        { "Carré", "passe vers le coéquipier visé" },
        { "X", "tir ; sans le ballon : tacle" },
        { "Triangle", "passe en profondeur (R + Tri. : lobée)" },
        { "Rond", "geste ; après un but : célébrer" },
        { "L", "changer de joueur / appel" },
        { "START", "pause, remplacements" },
    };
    const char *(*lines)[2] = options.control_preset ? b : a;
    draw_panel(14, 18, 452, 236);
    render_text_centered(26, 2, ACCENT, TR(S_CONTROLS));
    render_text_centered(46, 1, GREY, options.control_preset ? "Préréglage B" : "Préréglage A");
    for (int i = 0; i < 8; i++) {
        render_text(26, 66 + i * 18, 1, ACCENT, lines[i][0]);
        render_text(140, 66 + i * 18, 1, WHITE, lines[i][1]);
    }
    render_text_centered(214, 1, GREY, "Gauche/Droite : changer de préréglage");
    render_text_centered(230, 1, GREY, "Menus : X valider, Rond retour");
}

static void draw_credits(void)
{
    static const char *lines[] = {
        "DEKI FOOTBALL STREET - version 1.1",
        "",
        "Conception : cahier des charges DEKI",
        "Programmation, sons et musique : générés pour le projet",
        "Outils : PSPSDK / pspdev (licences libres)",
        "",
        "Musique et effets entièrement synthétisés par le jeu.",
        "Clubs, joueurs, villes et compétitions : fictifs.",
        "Aucune marque, aucun joueur réel.",
        "",
        "Détails : docs/credits-licences.md",
    };
    draw_panel(30, 30, 420, 212);
    render_text_centered(40, 2, ACCENT, TR(S_CREDITS));
    for (int i = 0; i < 11; i++) render_text_centered(70 + i * 14, 1, i == 0 ? ACCENT : WHITE, lines[i]);
    draw_help("X : retour");
}

/* ---------- tutoriel (§10.2) ---------- */

typedef struct { const char *title, *text; } TutoStep;
static const TutoStep tuto_steps[] = {
    { "Se déplacer", "Utilisez le stick ou la croix pour courir." },
    { "Sprinter", "Maintenez R en courant (l'endurance baisse)." },
    { "Passer", "Avec le ballon, visez un coéquipier et faites une passe." },
    { "Geste technique", "Avec le ballon, déclenchez un crochet (geste)." },
    { "Tirer", "Approchez du but adverse et tirez. Marquez !" },
    { "Tacler", "Récupérez le ballon : tacle sans le ballon." },
    { "Changer de joueur", "Appuyez sur L pour contrôler un autre joueur." },
};
#define TUTO_COUNT 7
static int tuto_step;
static float tuto_progress, tuto_done_timer;
static int tuto_prev_human, tuto_prev_score;
static unsigned tuto_prev_passes, tuto_prev_tackles;

static unsigned team_stat_sum(const Match *m, int team, int which)
{
    unsigned s = 0;
    for (int k = 0; k < SQUAD_SIZE; k++) {
        const PlayerStats *st = &m->teams[team].stats[k];
        s += which == 0 ? st->passes_ok : st->tackles;
    }
    return s;
}

static void tuto_begin_step(void)
{
    tuto_progress = 0.0f;
    tuto_prev_human = game.human;
    tuto_prev_score = game.score[0];
    tuto_prev_passes = team_stat_sum(&game, 0, 0);
    tuto_prev_tackles = team_stat_sum(&game, 0, 1);
    if (tuto_step == 5) {
        /* le ballon est donne a un adversaire qui avance doucement */
        Player *o = &game.players[game.team_size + 2];
        Player *h = &game.players[game.human];
        o->x = h->x + 4.0f; o->z = h->z;
        game.ball.x = o->x - 0.5f; game.ball.z = o->z; game.ball.y = BALL_RADIUS;
        game.ball.vx = game.ball.vz = 0.0f;
        game.ball.last_team = 1;
        game.ball.held_by = -1;
    }
}

static void start_tutorial(void)
{
    MatchSettings s;
    settings_default(&s);
    s.team_size = 4;
    s.fouls = 0;
    s.duration_min = 99;
    s.difficulty = DIFF_EASY;
    start_game(&s, NULL, NULL, CTX_TUTORIAL);
    game.passive_team = 1;
    tuto_step = 0;
    tuto_done_timer = 0.0f;
    tuto_begin_step();
}

static void update_tutorial(const InputState *in, float dt)
{
    if (tuto_step >= TUTO_COUNT) {
        tuto_done_timer += dt;
        if (tuto_done_timer > 3.0f || in->confirm) {
            options.tutorial_done = 1;
            persist_options();
            restart_demo();
            go(SCREEN_MAIN);
        }
        return;
    }
    const Player *h = &game.players[game.human];
    float v = sqrtf(h->vx * h->vx + h->vz * h->vz);
    int done = 0;
    switch (tuto_step) {
    case 0: tuto_progress += v * dt / 12.0f; done = tuto_progress >= 1.0f; break;
    case 1: if (in->sprint && v > 6.5f) tuto_progress += dt / 1.5f; done = tuto_progress >= 1.0f; break;
    case 2: done = team_stat_sum(&game, 0, 0) > tuto_prev_passes; break;
    case 3: done = (game.events & EV_SKILL) != 0; break;
    case 4: done = game.score[0] > tuto_prev_score; break;
    case 5: tuto_progress += dt;
            done = team_stat_sum(&game, 0, 1) > tuto_prev_tackles ||
                   (tuto_progress > 0.5f && game.ball.controller >= 0 && game.players[game.ball.controller].team == 0);
            break;
    case 6: done = game.human != tuto_prev_human; break;
    }
    if (done && game.state != STATE_GOAL) {
        sfx(SFX_MENU_OK);
        tuto_step++;
        if (tuto_step < TUTO_COUNT) tuto_begin_step();
    }
}

static void draw_tutorial(void)
{
    char buf[48];
    draw_panel(40, 6, 400, 50);
    if (tuto_step >= TUTO_COUNT) {
        render_text_centered(14, 2, ACCENT, "TUTORIEL TERMINÉ !");
        render_text_centered(36, 1, WHITE, "Vous êtes prêt pour la rue.");
        return;
    }
    snprintf(buf, sizeof buf, "Étape %d/%d : %s", tuto_step + 1, TUTO_COUNT, tuto_steps[tuto_step].title);
    render_text_centered(12, 1, ACCENT, buf);
    render_text_centered(28, 1, WHITE, tuto_steps[tuto_step].text);
    if (tuto_step <= 1) draw_bar(160, 42, 160, 7, tuto_progress, GOOD);
    else render_text_centered(42, 1, GREY, options.control_preset ? "Préréglage B : voir Commandes" : "X passe  Carré tir/tacle  Triangle geste");
}

/* ---------- HUD ---------- */

static void draw_hud(const Match *m, float fps)
{
    char buf[64];
    if (match_ctx == CTX_TUTORIAL) {
        draw_tutorial();
    } else {
        int secs = (int)(m->time_left + 0.999f);
        unsigned int c0 = render_rgb(m->teams[0].shirt), c1 = render_rgb(m->teams[1].shirt);
        render_rect(110, 4, 260, 32, PANEL);
        render_rect(110, 4, 6, 32, c0);
        render_rect(364, 4, 6, 32, c1);
        render_text(122, 8, 1, WHITE, m->teams[0].abbr);
        render_text(358 - render_text_width(m->teams[1].abbr, 1), 8, 1, WHITE, m->teams[1].abbr);
        snprintf(buf, sizeof buf, "%d - %d", m->score[0], m->score[1]);
        render_text_centered(7, 2, WHITE, buf);
        if (m->golden_goal) snprintf(buf, sizeof buf, "%s %d:%02d", TR(S_GOLDEN_GOAL), secs / 60, secs % 60);
        else snprintf(buf, sizeof buf, "%d:%02d", secs / 60, secs % 60);
        render_text_centered(25, 1, secs <= 10 || m->golden_goal ? ACCENT : GREY, buf);
    }

    if (m->human >= 0) {
        const Player *h = &m->players[m->human];
        float st = h->stamina;
        unsigned int c = st > 0.5f ? GOOD : st > 0.25f ? ACCENT : BAD;
        snprintf(buf, sizeof buf, "%d %s", h->data.number, h->data.name);
        render_text(8, SCR_HEIGHT - 24, 1, GREY, buf);
        draw_bar(8, SCR_HEIGHT - 13, 90, 7, st, c);
        if (m->lock_human) render_text(104, SCR_HEIGHT - 13, 1, DIM, "L : demander la passe");
    }

    if (options.show_fps) {
        snprintf(buf, sizeof buf, "%2.0f fps", fps);
        render_text(SCR_WIDTH - 60, SCR_HEIGHT - 12, 1, RGBA(140, 255, 140, 255), buf);
    }

    if (m->state == STATE_RESTART) {
        static const StrId labels[] = { S_GOAL, S_THROWIN, S_CORNER, S_GOALKICK, S_FREEKICK, S_PENALTY };
        const char *t = TR(labels[m->restart_type]);
        int w = render_text_width(t, 2) + 20;
        render_rect((SCR_WIDTH - w) / 2, 44, w, 22, PANEL);
        render_text_centered(47, 2, m->restart_type >= RESTART_FREEKICK ? ACCENT : WHITE, t);
    }

    if (m->state == STATE_GOAL) {
        render_rect(0, 100, SCR_WIDTH, 60, PANEL);
        render_text_centered(108, 4, render_rgb(m->teams[m->last_scorer_team].shirt), TR(S_GOAL));
        if (m->scorer >= 0) snprintf(buf, sizeof buf, "%s - %s", m->players[m->scorer].data.name, m->teams[m->last_scorer_team].name);
        else snprintf(buf, sizeof buf, "%s", m->teams[m->last_scorer_team].name);
        render_text_centered(144, 1, WHITE, buf);
    }
}

/* ---------- pause ---------- */

typedef enum { P_RESUME, P_RESTART, P_SUBS, P_CONTROLS, P_QUIT } PauseAction;
static PauseAction pause_items[5];
static int pause_count;

static int subs_available(void)
{
    if (match_ctx == CTX_TUTORIAL || !game.teams[0].club) return 0;
    if (match_ctx == CTX_CAREER && career_is_player_mode()) return 0;
    return 1;
}

static void build_pause(void)
{
    pause_count = 0;
    pause_items[pause_count++] = P_RESUME;
    if (match_ctx == CTX_EXHIBITION) pause_items[pause_count++] = P_RESTART;
    if (subs_available()) pause_items[pause_count++] = P_SUBS;
    pause_items[pause_count++] = P_CONTROLS;
    pause_items[pause_count++] = P_QUIT;
}

static const char *pause_label(PauseAction a)
{
    switch (a) {
    case P_RESUME:   return TR(S_RESUME);
    case P_RESTART:  return TR(S_RESTART);
    case P_SUBS:     return TR(S_SUBSTITUTIONS);
    case P_CONTROLS: return TR(S_CONTROLS);
    default:         return match_ctx == CTX_CAREER ? TR(S_QUIT_FORFEIT) : TR(S_QUIT);
    }
}

/* ---------- resultat ---------- */

static void finish_match(void)
{
    if (match_ctx == CTX_CAREER) career_match_finished();
    go(SCREEN_RESULT);
}

static void draw_result(void)
{
    char buf[64];
    int w = match_winner(&game);
    const char *title = w == 0 ? TR(S_WIN) : w == 1 ? TR(S_LOSS) : TR(S_DRAW);
    draw_panel(30, 14, 420, 244);
    render_text_centered(22, 3, ACCENT, title);
    snprintf(buf, sizeof buf, "%s %d - %d %s", game.teams[0].name, game.score[0], game.score[1], game.teams[1].name);
    render_text_centered(52, 1, WHITE, buf);
    if (game.shootout) {
        snprintf(buf, sizeof buf, "Tirs au but : %d - %d", game.pens[0], game.pens[1]);
        render_text_centered(64, 1, ACCENT, buf);
    }

    /* homme du match : meilleure note des deux equipes */
    float best = 0.0f;
    const char *best_name = NULL;
    for (int t = 0; t < 2; t++) {
        for (int k = 0; k < SQUAD_SIZE; k++) {
            float r = match_rating(&game, t, k);
            if (r <= best) continue;
            const char *nm = NULL;
            if (game.teams[t].club) nm = game.teams[t].club->squad[k].name;
            else for (int i = 0; i < game.num_players; i++)
                if (game.players[i].team == t && game.players[i].squad_index == k) nm = game.players[i].data.name;
            if (nm) { best = r; best_name = nm; }
        }
    }
    if (best_name) {
        snprintf(buf, sizeof buf, "%s : %s (%.1f)", TR(S_MAN_OF_MATCH), best_name, best);
        render_text_centered(78, 1, GOOD, buf);
    }

    /* notes de l'equipe du joueur (§3.3) */
    render_text(60, 96, 1, DIM, "Joueur");
    render_text(270, 96, 1, DIM, "B   P   Tac  Note");
    int line = 0;
    for (int k = 0; k < SQUAD_SIZE && line < 8; k++) {
        float r = match_rating(&game, 0, k);
        if (r <= 0.0f) continue;
        const PlayerStats *s = &game.teams[0].stats[k];
        const char *nm = "";
        int num = 0;
        if (game.teams[0].club) { nm = game.teams[0].club->squad[k].name; num = game.teams[0].club->squad[k].number; }
        else for (int i = 0; i < game.team_size; i++)
            if (game.players[i].squad_index == k) { nm = game.players[i].data.name; num = game.players[i].data.number; }
        int y = 110 + line * 12;
        snprintf(buf, sizeof buf, "%2d %s", num, nm);
        int avatar = match_ctx == CTX_CAREER && game.lock_human && game.players[game.human].squad_index == k;
        render_text(60, y, 1, avatar ? ACCENT : WHITE, buf);
        snprintf(buf, sizeof buf, "%d   %d   %d", s->goals, s->assists, s->tackles);
        render_text(270, y, 1, GREY, buf);
        snprintf(buf, sizeof buf, "%.1f", r);
        render_text(398, y, 1, r >= 7.0f ? GOOD : r < 5.5f ? BAD : WHITE, buf);
        line++;
    }

    if (match_ctx == CTX_CAREER) {
        static const char *items[1];
        items[0] = TR(S_CONTINUE);
        draw_menu_list(items, 1, 222, 260, 18);
    } else {
        static const char *items[2];
        items[0] = TR(S_REPLAY);
        items[1] = TR(S_MAIN_MENU);
        draw_menu_list(items, 2, 214, 260, 18);
    }
}

/* ---------- remplacements ---------- */

static void draw_subs(void)
{
    char buf[64];
    const MatchTeam *t = &game.teams[0];
    draw_panel(40, 18, 400, 236);
    render_text_centered(26, 2, ACCENT, TR(S_SUBSTITUTIONS));
    snprintf(buf, sizeof buf, "Remplacements restants : %d", t->subs_left);
    render_text_centered(46, 1, GREY, buf);
    if (sub_phase == 0) {
        render_text(56, 62, 1, DIM, "Qui sort ?");
        for (int k = 0; k < game.team_size; k++) {
            const Player *p = &game.players[k];
            int y = 76 + k * 16, sel = k == cursor;
            if (sel) render_rect(50, y - 4, 380, 15, HILITE);
            snprintf(buf, sizeof buf, "%2d %-15s %s", p->data.number, p->data.name, position_names[p->data.position]);
            render_text(56, y, 1, sel ? ACCENT : WHITE, buf);
            draw_bar(340, y, 80, 8, p->stamina, p->stamina > 0.5f ? GOOD : p->stamina > 0.25f ? ACCENT : BAD);
        }
    } else {
        snprintf(buf, sizeof buf, "Qui entre à la place de %s ?", game.players[sub_slot].data.name);
        render_text(56, 62, 1, DIM, buf);
        for (int b = 0; b < t->bench_count; b++) {
            const PlayerData *p = &t->club->squad[t->bench[b]];
            int y = 76 + b * 16, sel = b == cursor;
            if (sel) render_rect(50, y - 4, 380, 15, HILITE);
            snprintf(buf, sizeof buf, "%2d %-15s %-10s %d", p->number, p->name, position_names[p->position], player_overall(p));
            render_text(56, y, 1, sel ? ACCENT : WHITE, buf);
        }
        if (t->bench_count == 0) render_text(56, 76, 1, GREY, "Plus personne sur le banc");
    }
    draw_help("X : choisir   Rond : retour");
}

static void update_subs(const InputState *in)
{
    MatchTeam *t = &game.teams[0];
    if (sub_phase == 0) {
        menu_move(in, game.team_size);
        if (in->confirm) {
            if (t->subs_left <= 0 || t->bench_count == 0) { toast("Aucun remplacement possible"); return; }
            sub_slot = cursor;
            sub_phase = 1;
            cursor = 0;
            sfx(SFX_MENU_OK);
        }
        if (in->back || in->start) { go(SCREEN_PAUSE); build_pause(); }
    } else {
        menu_move(in, t->bench_count > 0 ? t->bench_count : 1);
        if (in->confirm && t->bench_count > 0) {
            if (match_substitute(&game, 0, sub_slot, cursor)) sfx(SFX_MENU_OK);
            sub_phase = 0;
            cursor = sub_slot;
        }
        if (in->back) { sub_phase = 0; cursor = sub_slot; }
    }
}

/* ---------- boucle ---------- */

void ui_init(unsigned int seed)
{
    seed_counter = seed;
    database_generate(db);
    SaveResult r = save_load_options(&options);
    if (r == SAVE_INVALID) toast(TR(S_SAVE_INVALID));
    save_load_clubs(&custom);
    if (options.home_club >= club_index_count() - 1) options.home_club = -1;
    if (options.away_club >= club_index_count() - 1) options.away_club = -1;
    lang_set(0);
    apply_settings();
    restart_demo();
    go(SCREEN_MAIN);
}

enum { MAIN_EXHIBITION, MAIN_TEAM_CAREER, MAIN_PLAYER_CAREER, MAIN_TUTORIAL, MAIN_EDITOR, MAIN_OPTIONS,
       MAIN_CONTROLS, MAIN_CREDITS, MAIN_COUNT };

static int is_career_screen(Screen s) { return s >= SCREEN_CAREER_MENU && s <= SCREEN_CAREER_PROGRESS; }
static int is_editor_screen(Screen s) { return s >= SCREEN_EDITOR_MENU && s <= SCREEN_KEYBOARD; }

void ui_update(const InputState *in, float dt)
{
    if (toast_timer > 0.0f) toast_timer -= dt;

    if (is_career_screen(screen)) { run_demo(dt); career_update(in, dt); return; }
    if (is_editor_screen(screen)) { run_demo(dt); editor_update(in, dt); return; }

    switch (screen) {
    case SCREEN_MAIN:
        run_demo(dt);
        menu_move(in, MAIN_COUNT);
        if (in->confirm || in->start) {
            sfx(SFX_MENU_OK);
            switch (cursor) {
            case MAIN_EXHIBITION:    go(SCREEN_EXHIBITION); break;
            case MAIN_TEAM_CAREER:   career_open(CAREER_TEAM); break;
            case MAIN_PLAYER_CAREER: career_open(CAREER_PLAYER); break;
            case MAIN_TUTORIAL:      start_tutorial(); break;
            case MAIN_EDITOR:        editor_open(); break;
            case MAIN_OPTIONS:       go(SCREEN_OPTIONS); break;
            case MAIN_CONTROLS:      controls_return = SCREEN_MAIN; go(SCREEN_CONTROLS); break;
            default:                 go(SCREEN_CREDITS); break;
            }
        }
        break;

    case SCREEN_EXHIBITION:
        run_demo(dt);
        menu_move(in, ROW_COUNT);
        if (in->left) change_setting(cursor, -1);
        if (in->right) change_setting(cursor, +1);
        if ((in->confirm && cursor == ROW_START) || in->start) start_exhibition();
        else if (in->back) { sfx(SFX_MENU_OK); persist_options(); go(SCREEN_MAIN); }
        break;

    case SCREEN_OPTIONS:
        run_demo(dt);
        menu_move(in, OPT_COUNT);
        if (in->left) change_option(cursor, -1);
        if (in->right) change_option(cursor, +1);
        if (in->confirm && (cursor == OPT_FPS || cursor == OPT_PRESET)) change_option(cursor, 1);
        if (in->back || in->start || (in->confirm && cursor == OPT_BACK)) {
            sfx(SFX_MENU_OK);
            persist_options();
            go(SCREEN_MAIN);
            cursor = MAIN_OPTIONS;
        }
        break;

    case SCREEN_CONTROLS:
        if (controls_return == SCREEN_MAIN) run_demo(dt);
        if (in->left || in->right) {
            options.control_preset = !options.control_preset;
            apply_settings();
            sfx(SFX_MENU_MOVE);
        }
        if (in->back || in->confirm || in->start) {
            sfx(SFX_MENU_OK);
            persist_options();
            go(controls_return);
            if (controls_return == SCREEN_PAUSE) { build_pause(); synth_set_music(0); }
            else cursor = MAIN_CONTROLS;
        }
        break;

    case SCREEN_CREDITS:
        run_demo(dt);
        if (in->back || in->confirm || in->start) { sfx(SFX_MENU_OK); go(SCREEN_MAIN); cursor = MAIN_CREDITS; }
        break;

    case SCREEN_MATCH:
        if (in->start) { sfx(SFX_MENU_OK); go(SCREEN_PAUSE); build_pause(); break; }
        match_update(&game, in, dt);
        play_match_sounds(&game);
        update_crowd(&game);
        if (match_ctx == CTX_TUTORIAL) update_tutorial(in, dt);
        else if (game.state == STATE_ENDED) finish_match();
        break;

    case SCREEN_PAUSE:
        menu_move(in, pause_count);
        if (in->start || in->back) { go(SCREEN_MATCH); break; }
        if (in->confirm) {
            sfx(SFX_MENU_OK);
            switch (pause_items[cursor]) {
            case P_RESUME:   go(SCREEN_MATCH); break;
            case P_RESTART:  restart_game(); break;
            case P_SUBS:     go(SCREEN_SUBS); sub_phase = 0; break;
            case P_CONTROLS: controls_return = SCREEN_PAUSE; go(SCREEN_CONTROLS); break;
            case P_QUIT:
                if (match_ctx == CTX_CAREER) career_forfeit();
                else { restart_demo(); go(SCREEN_MAIN); }
                break;
            }
        }
        break;

    case SCREEN_SUBS:
        update_subs(in);
        break;

    case SCREEN_RESULT:
        if (match_ctx == CTX_CAREER) {
            if (in->confirm || in->start) { sfx(SFX_MENU_OK); restart_demo(); go(SCREEN_CAREER_HUB); }
            break;
        }
        menu_move(in, 2);
        if (in->confirm || in->start) {
            sfx(SFX_MENU_OK);
            if (cursor == 0) restart_game();
            else { restart_demo(); go(SCREEN_MAIN); }
        }
        break;

    default:
        break;
    }
}

void ui_draw(float dt, float fps)
{
    render_begin();

    if (is_career_screen(screen)) career_draw(dt);
    else if (is_editor_screen(screen)) editor_draw(dt);
    else switch (screen) {
    case SCREEN_MAIN: {
        const char *items[MAIN_COUNT] = { TR(S_EXHIBITION), TR(S_TEAM_CAREER), TR(S_PLAYER_CAREER), TR(S_TUTORIAL),
                                          TR(S_EDITOR), TR(S_OPTIONS), TR(S_CONTROLS), TR(S_CREDITS) };
        draw_backdrop(dt);
        render_text_centered(10, 4, ACCENT, "DEKI");
        render_text_centered(44, 2, WHITE, "FOOTBALL STREET");
        draw_panel(110, 66, 260, 176);
        draw_menu_list(items, MAIN_COUNT, 78, 250, 20);
        if (!options.tutorial_done) render_text(372, 78 + MAIN_TUTORIAL * 20, 1, GOOD, "nouveau");
        draw_help(TR(S_HELP_MENU));
        break;
    }

    case SCREEN_EXHIBITION: {
        static const StrId names[ROW_COUNT] = { S_HOME, S_AWAY, S_FORMAT, S_GOALS, S_SURFACE, S_DURATION,
                                                S_DIFFICULTY, S_BOUNDS, S_FOULS, S_START_MATCH };
        char buf[48];
        draw_backdrop(dt);
        draw_panel(24, 12, 432, 244);
        render_text_centered(20, 2, ACCENT, TR(S_EXHIBITION));
        for (int i = 0; i < ROW_COUNT; i++) {
            int y = 46 + i * 19;
            int sel = i == cursor;
            if (i == ROW_START) {
                if (sel) render_rect(34, y - 2, 412, 20, HILITE);
                render_text_centered(y, 2, sel ? ACCENT : WHITE, TR(names[i]));
            } else {
                draw_row(y, sel, TR(names[i]), setting_label(i, buf, sizeof buf), 40, 440);
            }
        }
        draw_help(TR(S_HELP_SETTINGS));
        break;
    }

    case SCREEN_OPTIONS:
        draw_backdrop(dt);
        draw_options();
        break;

    case SCREEN_CONTROLS:
        if (controls_return == SCREEN_PAUSE) render_scene(&game, 0.0f);
        else draw_backdrop(dt);
        draw_controls();
        break;

    case SCREEN_CREDITS:
        draw_backdrop(dt);
        draw_credits();
        break;

    case SCREEN_MATCH:
        render_scene(&game, dt);
        draw_hud(&game, fps);
        break;

    case SCREEN_PAUSE: {
        const char *items[5];
        for (int i = 0; i < pause_count; i++) items[i] = pause_label(pause_items[i]);
        render_scene(&game, 0.0f);
        draw_hud(&game, fps);
        draw_panel(100, 64, 280, 40 + pause_count * 20);
        render_text_centered(74, 2, ACCENT, TR(S_PAUSE));
        draw_menu_list(items, pause_count, 100, 270, 20);
        break;
    }

    case SCREEN_SUBS:
        render_scene(&game, 0.0f);
        draw_subs();
        break;

    case SCREEN_RESULT:
        render_scene(&game, 0.0f);
        draw_result();
        break;

    default:
        break;
    }

    if (toast_timer > 0.0f) {
        int w = render_text_width(toast_text, 1) + 16;
        render_rect((SCR_WIDTH - w) / 2, 236, w, 16, RGBA(150, 30, 20, 220));
        render_text_centered(240, 1, WHITE, toast_text);
    }

    render_end();
}
