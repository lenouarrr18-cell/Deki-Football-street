/*
 * Interface : menus, options, pause, resultat, HUD du match et declenchement des sons.
 * Derriere les menus tourne un match de demonstration IA contre IA qui sert d'apercu des reglages.
 */
#include <math.h>
#include <stdio.h>
#include "ui.h"
#include "match.h"
#include "render.h"
#include "save.h"
#include "synth.h"

typedef enum {
    SCREEN_MAIN,
    SCREEN_EXHIBITION,
    SCREEN_OPTIONS,
    SCREEN_CONTROLS,
    SCREEN_SOON,
    SCREEN_MATCH,
    SCREEN_PAUSE,
    SCREEN_RESULT
} Screen;

#define WHITE   RGBA(255, 255, 255, 255)
#define GREY    RGBA(190, 190, 190, 255)
#define ACCENT  RGBA(255, 200, 40, 255)
#define PANEL   RGBA(0, 0, 0, 150)
#define HILITE  RGBA(255, 200, 40, 70)

static Screen screen = SCREEN_MAIN;
static Screen controls_return = SCREEN_MAIN;
static int cursor = 0;
static Options options;
static Match game;      /* match joue */
static Match demo;      /* match de fond des menus */
static unsigned int seed_counter;
static float toast_timer = 0.0f;
static const char *toast_text = "";

static const char *team_names[2] = { "VERTS", "JAUNES" };

/* ---------- son ---------- */

static void apply_volumes(void)
{
    synth_set_volumes(options.vol_master, options.vol_music, options.vol_sfx);
}

static void sfx(SfxId id) { synth_play(id, 1.0f, 0.0f); }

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
    if (ev & EV_GOAL)    { synth_play(SFX_CHEER, 1.0f, 0.0f); synth_play(SFX_WHISTLE, 1.0f, 0.0f); }
    if (ev & EV_KICKOFF) synth_play(SFX_WHISTLE, 1.0f, 0.0f);
    if (ev & EV_END)     synth_play(SFX_WHISTLE_END, 1.0f, 0.0f);
}

/* Le public s'anime quand le ballon approche d'un but. */
static void update_crowd(const Match *m)
{
    float d = m->hl - fabsf(m->ball.x);
    float close = 1.0f - d / (m->hl * 0.6f);
    if (close < 0.0f) close = 0.0f;
    synth_set_crowd(0.10f + 0.25f * close);
}

/* ---------- reglages d'exhibition ---------- */

enum { ROW_FORMAT, ROW_GOALS, ROW_SURFACE, ROW_DURATION, ROW_DIFFICULTY, ROW_START, ROW_COUNT };
static const int durations[] = { 2, 3, 5, 8 };
#define DURATION_COUNT 4

static void restart_demo(void)
{
    match_init(&demo, &options.exhibition, ++seed_counter);
    demo.human = -1;
}

static int duration_index(void)
{
    for (int i = 0; i < DURATION_COUNT; i++)
        if (durations[i] == options.exhibition.duration_min) return i;
    return 1;
}

static int wrap(int v, int n) { return (v % n + n) % n; }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

static void change_setting(int row, int delta)
{
    MatchSettings *s = &options.exhibition;
    switch (row) {
    case ROW_FORMAT:
        s->team_size = MIN_TEAM_SIZE + wrap(s->team_size - MIN_TEAM_SIZE + delta, MAX_TEAM_SIZE - MIN_TEAM_SIZE + 1);
        break;
    case ROW_GOALS:      s->goal_type = (GoalType)wrap(s->goal_type + delta, 2); break;
    case ROW_SURFACE:    s->surface = (Surface)wrap(s->surface + delta, SURFACE_COUNT); break;
    case ROW_DURATION:   s->duration_min = durations[wrap(duration_index() + delta, DURATION_COUNT)]; break;
    case ROW_DIFFICULTY: s->difficulty = (Difficulty)wrap(s->difficulty + delta, 3); break;
    default: return;
    }
    sfx(SFX_MENU_MOVE);
    restart_demo();
}

static const char *setting_label(int row, char *buf, int n)
{
    static const char *goals[2] = { "Handball, avec gardien", "Petit poteau, sans gardien" };
    static const char *surfaces[SURFACE_COUNT] = { "Béton de quartier", "Terre battue", "Synthétique" };
    static const char *diffs[3] = { "Facile", "Normal", "Difficile" };
    const MatchSettings *s = &options.exhibition;
    switch (row) {
    case ROW_FORMAT:     snprintf(buf, n, "%d contre %d", s->team_size, s->team_size); return buf;
    case ROW_GOALS:      return goals[s->goal_type];
    case ROW_SURFACE:    return surfaces[s->surface];
    case ROW_DURATION:   snprintf(buf, n, "%d minutes", s->duration_min); return buf;
    case ROW_DIFFICULTY: return diffs[s->difficulty];
    default:             return "";
    }
}

/* ---------- options ---------- */

enum { OPT_MASTER, OPT_MUSIC, OPT_SFX, OPT_FPS, OPT_BACK, OPT_COUNT };

static void change_option(int row, int delta)
{
    switch (row) {
    case OPT_MASTER: options.vol_master = clampi(options.vol_master + delta, 0, 10); break;
    case OPT_MUSIC:  options.vol_music = clampi(options.vol_music + delta, 0, 10); break;
    case OPT_SFX:    options.vol_sfx = clampi(options.vol_sfx + delta, 0, 10); break;
    case OPT_FPS:    options.show_fps = !options.show_fps; break;
    default: return;
    }
    apply_volumes();
    sfx(SFX_MENU_MOVE);
}

static void toast(const char *text)
{
    toast_text = text;
    toast_timer = 2.5f;
}

static void persist_options(void)
{
    if (save_write_options(&options) != SAVE_OK)
        toast("Sauvegarde impossible (carte mémoire pleine ?)");
}

/* ---------- transitions ---------- */

static void go(Screen s)
{
    screen = s;
    cursor = 0;
    int menu_music = s == SCREEN_MAIN || s == SCREEN_EXHIBITION || s == SCREEN_OPTIONS ||
                     s == SCREEN_SOON || s == SCREEN_RESULT ||
                     (s == SCREEN_CONTROLS && controls_return == SCREEN_MAIN);
    synth_set_music(menu_music);
    if (s == SCREEN_MATCH) update_crowd(&game);
    else if (s == SCREEN_PAUSE) synth_set_crowd(0.05f);
    else synth_set_crowd(0.0f);
}

static void start_match(void)
{
    persist_options();
    match_init(&game, &options.exhibition, ++seed_counter * 7919u);
    go(SCREEN_MATCH);
    sfx(SFX_WHISTLE);
}

void ui_init(unsigned int seed)
{
    seed_counter = seed;
    SaveResult r = save_load_options(&options);
    if (r == SAVE_INVALID) toast("Sauvegarde invalide : options par défaut");
    apply_volumes();
    restart_demo();
    go(SCREEN_MAIN);
}

static int menu_move(const InputState *in, int count)
{
    int before = cursor;
    if (in->up) cursor = wrap(cursor - 1, count);
    if (in->down) cursor = wrap(cursor + 1, count);
    if (cursor != before) sfx(SFX_MENU_MOVE);
    return cursor;
}

static void run_demo(float dt)
{
    match_update(&demo, NULL, dt);
    if (demo.state == STATE_ENDED) restart_demo();
}

enum { MAIN_EXHIBITION, MAIN_TEAM_CAREER, MAIN_PLAYER_CAREER, MAIN_OPTIONS, MAIN_CONTROLS, MAIN_COUNT };

void ui_update(const InputState *in, float dt)
{
    if (toast_timer > 0.0f) toast_timer -= dt;

    switch (screen) {
    case SCREEN_MAIN:
        run_demo(dt);
        menu_move(in, MAIN_COUNT);
        if (in->confirm || in->start) {
            sfx(SFX_MENU_OK);
            switch (cursor) {
            case MAIN_EXHIBITION: go(SCREEN_EXHIBITION); break;
            case MAIN_OPTIONS:    go(SCREEN_OPTIONS); break;
            case MAIN_CONTROLS:   controls_return = SCREEN_MAIN; go(SCREEN_CONTROLS); break;
            default:              go(SCREEN_SOON); break;
            }
        }
        break;

    case SCREEN_EXHIBITION:
        run_demo(dt);
        menu_move(in, ROW_COUNT);
        if (in->left) change_setting(cursor, -1);
        if (in->right) change_setting(cursor, +1);
        if ((in->confirm && cursor == ROW_START) || in->start) start_match();
        else if (in->back) { sfx(SFX_MENU_OK); go(SCREEN_MAIN); }
        break;

    case SCREEN_OPTIONS:
        run_demo(dt);
        menu_move(in, OPT_COUNT);
        if (in->left) change_option(cursor, -1);
        if (in->right) change_option(cursor, +1);
        if (in->confirm && cursor == OPT_FPS) change_option(cursor, 1);
        if (in->back || in->start || (in->confirm && cursor == OPT_BACK)) {
            sfx(SFX_MENU_OK);
            persist_options();
            go(SCREEN_MAIN);
            cursor = MAIN_OPTIONS;
        }
        break;

    case SCREEN_CONTROLS:
        if (controls_return == SCREEN_MAIN) run_demo(dt);
        if (in->back || in->confirm || in->start) {
            sfx(SFX_MENU_OK);
            go(controls_return);
            cursor = controls_return == SCREEN_PAUSE ? 2 : MAIN_CONTROLS;
        }
        break;

    case SCREEN_SOON:
        run_demo(dt);
        if (in->back || in->confirm || in->start) { sfx(SFX_MENU_OK); go(SCREEN_MAIN); cursor = MAIN_TEAM_CAREER; }
        break;

    case SCREEN_MATCH:
        if (in->start) { sfx(SFX_MENU_OK); go(SCREEN_PAUSE); break; }
        match_update(&game, in, dt);
        play_match_sounds(&game);
        update_crowd(&game);
        if (game.state == STATE_ENDED) go(SCREEN_RESULT);
        break;

    case SCREEN_PAUSE:
        menu_move(in, 4);
        if (in->start || in->back) { go(SCREEN_MATCH); break; }
        if (in->confirm) {
            sfx(SFX_MENU_OK);
            if (cursor == 0) go(SCREEN_MATCH);
            else if (cursor == 1) start_match();
            else if (cursor == 2) { controls_return = SCREEN_PAUSE; go(SCREEN_CONTROLS); }
            else { restart_demo(); go(SCREEN_MAIN); }
        }
        break;

    case SCREEN_RESULT:
        menu_move(in, 2);
        if (in->confirm || in->start) {
            sfx(SFX_MENU_OK);
            if (cursor == 0) start_match();
            else { restart_demo(); go(SCREEN_MAIN); }
        }
        break;
    }
}

/* ---------- dessin ---------- */

static void draw_menu_list(const char *const *items, int count, int y, int width)
{
    int x = (SCR_WIDTH - width) / 2;
    for (int i = 0; i < count; i++) {
        int iy = y + i * 22;
        if (i == cursor) render_rect(x, iy - 4, width, 18, HILITE);
        render_text_centered(iy, 1 + (i == cursor), i == cursor ? ACCENT : WHITE, items[i]);
    }
}

static void draw_title(void)
{
    render_text_centered(14, 4, ACCENT, "DEKI");
    render_text_centered(50, 2, WHITE, "FOOTBALL STREET");
}

static void draw_bar(int x, int y, int w, int h, float frac, unsigned int color)
{
    render_rect(x, y, w, h, RGBA(0, 0, 0, 180));
    render_rect(x + 1, y + 1, (int)((w - 2) * frac), h - 2, color);
}

static void draw_hud(const Match *m, float fps)
{
    char buf[48];
    int secs = (int)(m->time_left + 0.999f);

    render_rect(110, 4, 260, 32, PANEL);
    render_rect(110, 4, 6, 32, render_team_color(0));
    render_rect(364, 4, 6, 32, render_team_color(1));
    render_text(122, 8, 1, render_team_color(0), team_names[0]);
    render_text(358 - render_text_width(team_names[1], 1), 8, 1, render_team_color(1), team_names[1]);
    snprintf(buf, sizeof buf, "%d - %d", m->score[0], m->score[1]);
    render_text_centered(7, 2, WHITE, buf);
    snprintf(buf, sizeof buf, "%d:%02d", secs / 60, secs % 60);
    render_text_centered(25, 1, secs <= 10 ? ACCENT : GREY, buf);

    /* endurance du joueur controle */
    if (m->human >= 0) {
        float st = m->players[m->human].stamina;
        unsigned int c = st > 0.5f ? RGBA(80, 220, 90, 255) : st > 0.25f ? ACCENT : RGBA(230, 60, 40, 255);
        render_text(8, SCR_HEIGHT - 24, 1, GREY, "Endurance");
        draw_bar(8, SCR_HEIGHT - 13, 90, 7, st, c);
    }

    if (options.show_fps) {
        snprintf(buf, sizeof buf, "%2.0f fps", fps);
        render_text(SCR_WIDTH - 60, SCR_HEIGHT - 12, 1, RGBA(140, 255, 140, 255), buf);
    }

    if (m->state == STATE_GOAL) {
        render_rect(0, 100, SCR_WIDTH, 60, PANEL);
        render_text_centered(108, 4, render_team_color(m->last_scorer_team), "BUT !");
        render_text_centered(144, 1, WHITE, team_names[m->last_scorer_team]);
    }
}

static void draw_controls(void)
{
    static const char *lines[][2] = {
        { "Stick / croix", "se déplacer" },
        { "R (maintenu)", "sprint (consomme l'endurance)" },
        { "X", "passe vers le coéquipier visé" },
        { "Carré", "tir, ou tacle sans le ballon" },
        { "Rond", "passe lobée" },
        { "Triangle", "geste technique (crochet)" },
        { "L", "changer de joueur" },
        { "START", "pause" },
    };
    render_rect(30, 22, 420, 228, PANEL);
    render_text_centered(32, 2, ACCENT, "COMMANDES");
    for (int i = 0; i < 8; i++) {
        render_text(54, 66 + i * 18, 1, ACCENT, lines[i][0]);
        render_text(176, 66 + i * 18, 1, WHITE, lines[i][1]);
    }
    render_text_centered(218, 1, GREY, "Triangle + direction : crochet dans cette direction");
    render_text_centered(234, 1, GREY, "X ou Rond : retour");
}

static void draw_options(void)
{
    static const char *names[OPT_COUNT] = { "Volume général", "Musique", "Effets sonores", "Afficher les fps", "" };
    const int vals[3] = { options.vol_master, options.vol_music, options.vol_sfx };
    char buf[16];
    render_rect(40, 30, 400, 212, PANEL);
    render_text_centered(40, 2, ACCENT, "OPTIONS");
    for (int i = 0; i < OPT_COUNT; i++) {
        int y = 80 + i * 28;
        int sel = i == cursor;
        if (sel) render_rect(50, y - 5, 380, 18, HILITE);
        if (i == OPT_BACK) {
            render_text_centered(y, 1 + sel, sel ? ACCENT : WHITE, "Retour");
            continue;
        }
        render_text(62, y, 1, sel ? ACCENT : GREY, names[i]);
        if (i == OPT_FPS) {
            render_text(330, y, 1, WHITE, options.show_fps ? "Oui" : "Non");
        } else {
            draw_bar(250, y, 120, 9, vals[i] / 10.0f, sel ? ACCENT : WHITE);
            snprintf(buf, sizeof buf, "%d", vals[i]);
            render_text(384, y, 1, WHITE, buf);
        }
    }
    render_text_centered(224, 1, GREY, "Gauche/Droite : régler   Rond : retour");
}

void ui_draw(float dt, float fps)
{
    render_begin();

    switch (screen) {
    case SCREEN_MAIN: {
        static const char *items[MAIN_COUNT] = { "Match exhibition", "Carrière équipe", "Carrière joueur",
                                                 "Options", "Commandes" };
        render_scene(&demo, dt);
        render_rect(0, 0, SCR_WIDTH, SCR_HEIGHT, RGBA(0, 0, 0, 90));
        draw_title();
        render_rect(100, 92, 280, 122, PANEL);
        draw_menu_list(items, MAIN_COUNT, 104, 270);
        render_text_centered(SCR_HEIGHT - 14, 1, GREY, "X : valider   Haut/Bas : choisir");
        break;
    }

    case SCREEN_EXHIBITION: {
        static const char *names[ROW_COUNT] = { "Format", "Buts", "Terrain", "Durée", "Difficulté", "" };
        char buf[40];
        render_scene(&demo, dt);
        render_rect(30, 18, 420, 236, PANEL);
        render_text_centered(28, 2, ACCENT, "MATCH EXHIBITION");
        for (int i = 0; i < ROW_COUNT; i++) {
            int y = 66 + i * 26;
            int sel = i == cursor;
            if (sel) render_rect(40, y - 5, 400, 18, HILITE);
            if (i == ROW_START) {
                render_text_centered(y + 4, 2, sel ? ACCENT : WHITE, "LANCER LE MATCH");
            } else {
                render_text(52, y, 1, sel ? ACCENT : GREY, names[i]);
                const char *v = setting_label(i, buf, sizeof buf);
                char line[64];
                snprintf(line, sizeof line, sel ? "< %s >" : "%s", v);
                render_text(428 - render_text_width(line, 1), y, 1, WHITE, line);
            }
        }
        render_text_centered(SCR_HEIGHT - 14, 1, GREY, "Gauche/Droite : modifier   Rond : retour");
        break;
    }

    case SCREEN_OPTIONS:
        render_scene(&demo, dt);
        draw_options();
        break;

    case SCREEN_CONTROLS:
        if (controls_return == SCREEN_PAUSE) render_scene(&game, 0.0f);
        else render_scene(&demo, dt);
        draw_controls();
        break;

    case SCREEN_SOON:
        render_scene(&demo, dt);
        render_rect(60, 90, 360, 90, PANEL);
        render_text_centered(104, 2, ACCENT, "BIENTÔT DISPONIBLE");
        render_text_centered(132, 1, WHITE, "Les carrières arrivent en Phase 5,");
        render_text_centered(146, 1, WHITE, "après la validation du match.");
        render_text_centered(164, 1, GREY, "X : retour");
        break;

    case SCREEN_MATCH:
        render_scene(&game, dt);
        draw_hud(&game, fps);
        break;

    case SCREEN_PAUSE: {
        static const char *items[4] = { "Reprendre", "Recommencer", "Commandes", "Quitter au menu" };
        render_scene(&game, 0.0f);
        draw_hud(&game, fps);
        render_rect(100, 70, 280, 140, PANEL);
        render_text_centered(82, 2, ACCENT, "PAUSE");
        draw_menu_list(items, 4, 116, 270);
        break;
    }

    case SCREEN_RESULT: {
        static const char *items[2] = { "Rejouer", "Menu principal" };
        char buf[40];
        const char *title = game.score[0] > game.score[1] ? "VICTOIRE !"
                          : game.score[0] < game.score[1] ? "DÉFAITE" : "MATCH NUL";
        render_scene(&game, 0.0f);
        render_rect(90, 50, 300, 170, PANEL);
        render_text_centered(64, 3, ACCENT, title);
        snprintf(buf, sizeof buf, "%s %d - %d %s", team_names[0], game.score[0], game.score[1], team_names[1]);
        render_text_centered(104, 1, WHITE, buf);
        render_text_centered(122, 1, GREY, "Fin du match");
        draw_menu_list(items, 2, 156, 260);
        break;
    }
    }

    if (toast_timer > 0.0f) {
        int w = render_text_width(toast_text, 1) + 16;
        render_rect((SCR_WIDTH - w) / 2, 236, w, 16, RGBA(150, 30, 20, 220));
        render_text_centered(240, 1, WHITE, toast_text);
    }

    render_end();
}
