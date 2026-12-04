/*
 * Interface : menus, pause, resultat et HUD du match.
 * Derriere les menus tourne un match de demonstration IA contre IA qui sert d'apercu des reglages.
 */
#include <stdio.h>
#include "ui.h"
#include "match.h"
#include "render.h"

typedef enum {
    SCREEN_MAIN,
    SCREEN_EXHIBITION,
    SCREEN_CONTROLS,
    SCREEN_SOON,
    SCREEN_MATCH,
    SCREEN_PAUSE,
    SCREEN_RESULT
} Screen;

#define WHITE   RGBA(255, 255, 255, 255)
#define GREY    RGBA(190, 190, 190, 255)
#define DIM     RGBA(130, 130, 130, 255)
#define ACCENT  RGBA(255, 200, 40, 255)
#define PANEL   RGBA(0, 0, 0, 150)
#define HILITE  RGBA(255, 200, 40, 70)

static Screen screen = SCREEN_MAIN;
static Screen controls_return = SCREEN_MAIN;
static int cursor = 0;
static MatchSettings settings;
static Match game;      /* match joue */
static Match demo;      /* match de fond des menus */
static unsigned int seed_counter;

static const char *team_names[2] = { "VERTS", "JAUNES" };

/* ---------- reglages ---------- */

enum { ROW_FORMAT, ROW_GOALS, ROW_SURFACE, ROW_DURATION, ROW_DIFFICULTY, ROW_START, ROW_COUNT };
static const int durations[] = { 2, 3, 5, 8 };
#define DURATION_COUNT 4

static void restart_demo(void)
{
    match_init(&demo, &settings, ++seed_counter);
    demo.human = -1;
}

static int duration_index(void)
{
    for (int i = 0; i < DURATION_COUNT; i++)
        if (durations[i] == settings.duration_min) return i;
    return 1;
}

static int wrap(int v, int n) { return (v % n + n) % n; }

static void change_setting(int row, int delta)
{
    switch (row) {
    case ROW_FORMAT:
        settings.team_size = MIN_TEAM_SIZE + wrap(settings.team_size - MIN_TEAM_SIZE + delta,
                                                  MAX_TEAM_SIZE - MIN_TEAM_SIZE + 1);
        break;
    case ROW_GOALS:      settings.goal_type = (GoalType)wrap(settings.goal_type + delta, 2); break;
    case ROW_SURFACE:    settings.surface = (Surface)wrap(settings.surface + delta, SURFACE_COUNT); break;
    case ROW_DURATION:   settings.duration_min = durations[wrap(duration_index() + delta, DURATION_COUNT)]; break;
    case ROW_DIFFICULTY: settings.difficulty = (Difficulty)wrap(settings.difficulty + delta, 3); break;
    default: return;
    }
    restart_demo();
}

static const char *setting_label(int row, char *buf, int n)
{
    static const char *goals[2] = { "Handball, avec gardien", "Petit poteau, sans gardien" };
    static const char *surfaces[SURFACE_COUNT] = { "Béton de quartier", "Terre battue", "Synthétique" };
    static const char *diffs[3] = { "Facile", "Normal", "Difficile" };
    switch (row) {
    case ROW_FORMAT:     snprintf(buf, n, "%d contre %d", settings.team_size, settings.team_size); return buf;
    case ROW_GOALS:      return goals[settings.goal_type];
    case ROW_SURFACE:    return surfaces[settings.surface];
    case ROW_DURATION:   snprintf(buf, n, "%d minutes", settings.duration_min); return buf;
    case ROW_DIFFICULTY: return diffs[settings.difficulty];
    default:             return "";
    }
}

/* ---------- transitions ---------- */

static void go(Screen s)
{
    screen = s;
    cursor = 0;
}

static void start_match(void)
{
    match_init(&game, &settings, ++seed_counter * 7919u);
    go(SCREEN_MATCH);
}

void ui_init(unsigned int seed)
{
    seed_counter = seed;
    settings_default(&settings);
    restart_demo();
    go(SCREEN_MAIN);
}

static int menu_move(const InputState *in, int count)
{
    if (in->up) cursor = wrap(cursor - 1, count);
    if (in->down) cursor = wrap(cursor + 1, count);
    return cursor;
}

void ui_update(const InputState *in, float dt)
{
    switch (screen) {
    case SCREEN_MAIN:
        match_update(&demo, NULL, dt);
        if (demo.state == STATE_ENDED) restart_demo();
        menu_move(in, 4);
        if (in->confirm || in->start) {
            if (cursor == 0) go(SCREEN_EXHIBITION);
            else if (cursor == 3) { controls_return = SCREEN_MAIN; go(SCREEN_CONTROLS); }
            else go(SCREEN_SOON);
        }
        break;

    case SCREEN_EXHIBITION:
        match_update(&demo, NULL, dt);
        if (demo.state == STATE_ENDED) restart_demo();
        menu_move(in, ROW_COUNT);
        if (in->left) change_setting(cursor, -1);
        if (in->right) change_setting(cursor, +1);
        if ((in->confirm && cursor == ROW_START) || in->start) start_match();
        else if (in->back) go(SCREEN_MAIN);
        break;

    case SCREEN_CONTROLS:
        if (in->back || in->confirm || in->start) {
            go(controls_return);
            if (controls_return == SCREEN_PAUSE) cursor = 2;
            else cursor = 3;
        }
        break;

    case SCREEN_SOON:
        match_update(&demo, NULL, dt);
        if (in->back || in->confirm || in->start) { go(SCREEN_MAIN); cursor = 1; }
        break;

    case SCREEN_MATCH:
        if (in->start) { go(SCREEN_PAUSE); break; }
        match_update(&game, in, dt);
        if (game.state == STATE_ENDED) go(SCREEN_RESULT);
        break;

    case SCREEN_PAUSE:
        menu_move(in, 4);
        if (in->start || in->back) { screen = SCREEN_MATCH; break; }
        if (in->confirm) {
            if (cursor == 0) screen = SCREEN_MATCH;
            else if (cursor == 1) start_match();
            else if (cursor == 2) { controls_return = SCREEN_PAUSE; go(SCREEN_CONTROLS); }
            else { restart_demo(); go(SCREEN_MAIN); }
        }
        break;

    case SCREEN_RESULT:
        menu_move(in, 2);
        if (in->confirm || in->start) {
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
    render_text_centered(22, 4, ACCENT, "DEKI");
    render_text_centered(58, 2, WHITE, "FOOTBALL STREET");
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

    snprintf(buf, sizeof buf, "%2.0f fps", fps);
    render_text(SCR_WIDTH - 60, SCR_HEIGHT - 12, 1, RGBA(140, 255, 140, 255), buf);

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
        { "R (maintenu)", "sprint" },
        { "X", "passe vers le coéquipier visé" },
        { "Carré", "tir, ou tacle sans le ballon" },
        { "Rond", "passe lobée" },
        { "L", "changer de joueur" },
        { "START", "pause" },
    };
    render_rect(40, 30, 400, 212, PANEL);
    render_text_centered(42, 2, ACCENT, "COMMANDES");
    for (int i = 0; i < 7; i++) {
        render_text(70, 80 + i * 18, 1, ACCENT, lines[i][0]);
        render_text(190, 80 + i * 18, 1, WHITE, lines[i][1]);
    }
    render_text_centered(222, 1, GREY, "X ou Rond : retour");
}

void ui_draw(float dt, float fps)
{
    render_begin();

    switch (screen) {
    case SCREEN_MAIN: {
        static const char *items[4] = { "Match exhibition", "Carrière équipe", "Carrière joueur", "Commandes" };
        render_scene(&demo, dt);
        render_rect(0, 0, SCR_WIDTH, SCR_HEIGHT, RGBA(0, 0, 0, 90));
        draw_title();
        render_rect(100, 112, 280, 100, PANEL);
        draw_menu_list(items, 4, 124, 270);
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

    render_end();
}
