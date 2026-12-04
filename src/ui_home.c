/*
 * Menu principal en tuiles et fenetres (facon jeux de football sur PSP) :
 * bandeau du haut, grille de tuiles a gauche, fenetre de presentation a droite avec un joueur
 * en 3D qui illustre le mode choisi, bandeau d'informations defilant en bas.
 * Navigation spatiale : les fleches vont vers la tuile la plus proche dans leur direction.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "ui_internal.h"

typedef struct {
    int x, y, w, h;
    unsigned int color;     /* teinte de la tuile */
    int icon;               /* forme de logo (render_logo), -1 aucune */
    int pose;               /* animation du joueur de la fenetre */
    const char *sub;        /* sous-titre (grandes tuiles) */
    const char *desc[3];    /* description dans la fenetre */
} Tile;

static const Tile tiles[MAIN_COUNT] = {
    { 12, 40, 276, 62, RGBA(200, 90, 20, 210), 0, PREVIEW_RUN, "Match rapide contre l'IA",
      { "De 2v2 à 6v6,", "4 terrains, murets", "ou sorties." } },
    { 12, 108, 135, 50, RGBA(30, 120, 60, 210), 1, PREVIEW_CELEBRATE, "Gère ton club",
      { "Du tournoi de", "quartier à la coupe", "africaine." } },
    { 153, 108, 135, 50, RGBA(30, 80, 160, 210), 2, PREVIEW_AIRPLANE, "Ta légende",
      { "Crée ton joueur et", "grimpe jusqu'aux", "plus grands clubs." } },
    { 12, 164, 135, 34, RGBA(120, 60, 140, 210), -1, PREVIEW_KICK, NULL,
      { "Apprends les gestes", "en 7 étapes.", "" } },
    { 153, 164, 135, 34, RGBA(150, 40, 60, 210), 3, PREVIEW_IDLE, NULL,
      { "Clubs, maillots,", "logos et joueurs", "à ton image." } },
    { 12, 204, 88, 30, RGBA(60, 60, 70, 210), -1, PREVIEW_SKILL, NULL,
      { "Son, caméra et", "changement de", "joueur." } },
    { 106, 204, 88, 30, RGBA(60, 60, 70, 210), -1, PREVIEW_KICK, NULL,
      { "Préréglages A et B,", "liste des boutons.", "" } },
    { 200, 204, 88, 30, RGBA(60, 60, 70, 210), -1, PREVIEW_CELEBRATE, NULL,
      { "L'équipe du jeu", "et les licences.", "" } },
};

static const char *const ticker_lines[] = {
    "Maintiens le bouton de tir pour doser la puissance, relâche pour frapper",
    "L : prendre le joueur indiqué par le repère blanc",
    "Options : changement de joueur manuel, semi-assisté ou assisté",
    "Les gardiens plongent sur les tirs puissants : vise les coins",
    "Rejoins le tournoi de quartier et monte jusqu'à la coupe africaine",
    "R immobile avec le ballon : protéger",
    "Triangle après un but : choisir sa célébration",
};
#define TICKER_COUNT (int)(sizeof ticker_lines / sizeof ticker_lines[0])

static float home_time;

/* Va vers la tuile la plus proche dans la direction demandee : d'abord l'ecart entre les bords
 * (la rangee ou colonne voisine), puis le decalage lateral des centres. */
static int nav(int from, int dx, int dy)
{
    const Tile *a = &tiles[from];
    float ac = dx ? a->y + a->h * 0.5f : a->x + a->w * 0.5f;
    int best = from;
    float best_s = 1e9f;
    for (int i = 0; i < MAIN_COUNT; i++) {
        if (i == from) continue;
        const Tile *b = &tiles[i];
        float gap;
        if (dy > 0) gap = b->y - (a->y + a->h);
        else if (dy < 0) gap = a->y - (b->y + b->h);
        else if (dx > 0) gap = b->x - (a->x + a->w);
        else gap = a->x - (b->x + b->w);
        if (gap < -2.0f) continue;
        float bc = dx ? b->y + b->h * 0.5f : b->x + b->w * 0.5f;
        float s = gap * 4.0f + fabsf(bc - ac);
        if (s < best_s) { best_s = s; best = i; }
    }
    return best;
}

void home_navigate(const InputState *in)
{
    int before = cursor;
    if (in->up) cursor = nav(cursor, 0, -1);
    if (in->down) cursor = nav(cursor, 0, 1);
    if (in->left) cursor = nav(cursor, -1, 0);
    if (in->right) cursor = nav(cursor, 1, 0);
    if (cursor != before) sfx(SFX_MENU_MOVE);
}

static unsigned int brighten(unsigned int c, int add)
{
    int r = (int)(c & 255) + add, g = (int)((c >> 8) & 255) + add, b = (int)((c >> 16) & 255) + add;
    r = r > 255 ? 255 : r; g = g > 255 ? 255 : g; b = b > 255 ? 255 : b;
    return (c & 0xFF000000u) | ((unsigned)b << 16) | ((unsigned)g << 8) | (unsigned)r;
}

static void draw_tile(int i, const char *title)
{
    const Tile *t = &tiles[i];
    int sel = i == cursor;
    int lift = sel ? 2 : 0;
    int x = t->x, y = t->y - lift;
    render_rect(x + 3, t->y + 3, t->w, t->h, RGBA(0, 0, 0, 110));            /* ombre portee */
    render_rect(x, y, t->w, t->h, sel ? brighten(t->color, 45) : t->color);
    render_rect(x, y + t->h - 3, t->w, 3, RGBA(0, 0, 0, 90));
    if (sel) {
        /* cadre lumineux qui pulse */
        int a = 170 + (int)(85 * sinf(home_time * 6.0f));
        unsigned int c = RGBA(255, 200, 40, a);
        render_rect(x - 2, y - 2, t->w + 4, 2, c);
        render_rect(x - 2, y + t->h, t->w + 4, 2, c);
        render_rect(x - 2, y, 2, t->h, c);
        render_rect(x + t->w, y, 2, t->h, c);
    }
    int big = t->h >= 50;
    int wide = t->w > 200;
    int tx = x + 8;
    if (t->icon >= 0 && wide) {
        render_logo(x + t->w - 20, y + t->h - 18, 16, t->icon, 0xFFFFFF, 0x202020);
    }
    if (big) {
        render_text(tx, y + (wide ? 10 : 12), wide ? 2 : 1, sel ? ACCENT : WHITE, title);
        if (t->sub) render_text(tx, y + (wide ? 34 : 28), 1, sel ? WHITE : GREY, t->sub);
    } else {
        render_text(x + (t->w - render_text_width(title, 1)) / 2, y + t->h / 2 - 4, 1, sel ? ACCENT : WHITE, title);
    }
}

/* Texte defilant limite a [x0, x1] : on ne dessine que les caracteres entierement visibles. */
static void draw_clipped(int x, int y, int x0, int x1, unsigned int color, const char *s)
{
    char glyph[5];
    while (*s) {
        int n = 1;
        unsigned char c = (unsigned char)*s;
        if (c >= 0xF0) n = 4; else if (c >= 0xE0) n = 3; else if (c >= 0xC0) n = 2;
        memcpy(glyph, s, (size_t)n);
        glyph[n] = 0;
        if (x >= x0 && x + 8 <= x1) render_text(x, y, 1, color, glyph);
        x += 8;
        s += n;
        if (x > x1) break;
    }
}

static void draw_ticker(void)
{
    render_rect(0, 248, SCR_WIDTH, 24, RGBA(0, 0, 0, 200));
    render_rect(0, 248, SCR_WIDTH, 2, ACCENT);
    render_rect(0, 250, 54, 22, ACCENT);
    render_text(7, 257, 1, RGBA(20, 20, 20, 255), "INFO");
    int line = (int)(home_time / 9.0f) % TICKER_COUNT;
    float t = fmodf(home_time, 9.0f);
    const char *s = ticker_lines[line];
    int w = render_text_width(s, 1);
    int x = SCR_WIDTH - (int)(t * (w + SCR_WIDTH - 60) / 9.0f);
    draw_clipped(x, 257, 62, SCR_WIDTH - 6, WHITE, s);
}

/* Joueur vedette du club choisi pour l'exhibition (ou du premier club de la base). */
static const ClubData *featured_club(void)
{
    const ClubData *c = club_by_index(options.home_club);
    return c ? c : &db[0];
}

static const PlayerData *featured_player(const ClubData *c)
{
    int best = 1, bo = -1;
    for (int k = 0; k < SQUAD_SIZE; k++) {
        if (c->squad[k].position == POS_GK) continue;
        int o = player_overall(&c->squad[k]);
        if (o > bo) { bo = o; best = k; }
    }
    return &c->squad[best];
}

void home_draw(float dt, const char *const *titles)
{
    home_time += dt;
    draw_backdrop(dt);

    /* bandeau du haut */
    render_rect(0, 0, SCR_WIDTH, 32, RGBA(0, 0, 0, 200));
    render_rect(0, 32, SCR_WIDTH, 2, ACCENT);
    render_text(12, 5, 3, ACCENT, "DEKI");
    render_text(118, 6, 1, WHITE, "FOOTBALL STREET");
    render_text(118, 18, 1, GREY, "football de rue africain");
    const ClubData *club = featured_club();
    render_logo(SCR_WIDTH - 22, 16, 22, club->logo_shape, kit_rgb(club->logo_c1), kit_rgb(club->logo_c2));
    char abbr[8];
    snprintf(abbr, sizeof abbr, "%s", club->abbr);
    render_text(SCR_WIDTH - 44 - render_text_width(abbr, 1), 12, 1, WHITE, abbr);

    for (int i = 0; i < MAIN_COUNT; i++) draw_tile(i, titles[i]);
    if (!options.tutorial_done) {
        const Tile *t = &tiles[MAIN_TUTORIAL];
        render_rect(t->x + t->w - 58, t->y - 6, 56, 11, GOOD);
        render_text(t->x + t->w - 54, t->y - 5, 1, RGBA(10, 40, 10, 255), "nouveau");
    }

    /* fenetre de presentation */
    const Tile *sel = &tiles[cursor];
    int wx = 296, wy = 40, ww = 172, wh = 196;
    render_rect(wx, wy, ww, wh, RGBA(0, 0, 0, 150));
    render_rect(wx, wy, ww, 20, sel->color);
    render_rect(wx, wy + 20, ww, 2, ACCENT);
    render_text(wx + 6, wy + 6, 1, WHITE, titles[cursor]);
    const PlayerData *star = featured_player(club);
    float angle = sel->pose == PREVIEW_IDLE ? home_time * 0.8f : 0.35f + 0.25f * sinf(home_time * 0.5f);
    render_player_preview_pose(star, kit_rgb(club->shirt_home), kit_rgb(club->shorts_home), angle, sel->pose,
                               1.75f);
    render_rect(wx, wy + wh - 38, ww, 38, RGBA(0, 0, 0, 170));
    for (int k = 0; k < 3; k++)
        if (sel->desc[k][0]) render_text(wx + 6, wy + wh - 34 + k * 11, 1, k == 0 ? WHITE : GREY, sel->desc[k]);

    draw_ticker();
}
