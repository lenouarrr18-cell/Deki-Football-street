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
    { 12, 40, 135, 62, RGBA(200, 90, 20, 210), 0, PREVIEW_RUN, "Contre l'IA",
      { "De 2v2 à 6v6,", "4 terrains, murets", "ou sorties." } },
    { 153, 40, 135, 62, RGBA(190, 40, 120, 210), -1, PREVIEW_CELEBRATE, "À deux, ad hoc...",
      { "À deux sur la PSP,", "ad hoc, tournoi, roi", "du terrain, défis." } },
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
    "L+R (préréglage A) : super annulation, le joueur arrête le ballon",
    "Triangle maintenu en défense : votre gardien sort sur le porteur",
    "Coup franc : le stick fait tourner le tireur autour du ballon, puis passe, lob ou tir",
    "Penalty adverse : pousse le stick vers un côté au moment du tir pour plonger",
    "Coupe à élimination : en cas d'égalité après le but en or, tirs au but",
};
#define TICKER_COUNT (int)(sizeof ticker_lines / sizeof ticker_lines[0])

static float home_time;
static float enter_t;              /* temps depuis l'arrivee sur le menu (entree des tuiles) */

void home_reset_anim(void) { enter_t = 0.0f; }

/* Courbe d'entree : depart rapide, arrivee amortie avec un leger depassement. */
static float ease_back(float t)
{
    if (t <= 0.0f) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    float u = t - 1.0f;
    return 1.0f + 2.2f * u * u * u + 1.2f * u * u;
}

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

static void draw_tile(int i, const char *title)
{
    const Tile *t = &tiles[i];
    int sel = i == cursor;
    int lift = sel ? 2 : 0;
    /* entree en cascade depuis la gauche */
    float e = ease_back((enter_t - i * 0.045f) / 0.4f);
    int slide = (int)((1.0f - e) * -320.0f);
    int x = t->x + slide, y = t->y - lift, w = t->w, h = t->h;
    unsigned int base = t->color | 0xFF000000u;
    render_rect(x + 3, t->y + 3, w, h, RGBA(0, 0, 0, 120));                 /* ombre portee */
    if (x + w < 0) return;
    /* verre teinte : le stade en 3D reste visible derriere les tuiles non choisies */
    ui_grad(x, y, w, h, ui_alpha(ui_shade(base, sel ? 60 : 25), sel ? 240 : 175), ui_alpha(ui_shade(base, sel ? -15 : -55), sel ? 245 : 200));
    ui_grad(x, y, w, h / 2, RGBA(255, 255, 255, sel ? 46 : 30), RGBA(255, 255, 255, 0));   /* reflet */
    /* bandes obliques decoratives */
    int sk = h / 2 < 30 ? h / 2 : 30;
    ui_slant(x + w - 30 - sk, y, 14, h, sk, RGBA(255, 255, 255, 16), RGBA(255, 255, 255, 6));
    ui_slant(x + w - 12 - sk, y, 6, h, sk, RGBA(255, 255, 255, 12), RGBA(255, 255, 255, 4));
    render_rect(x, y + h - 2, w, 2, RGBA(0, 0, 0, 110));
    ui_slant(x, y, 34, 3, 3, sel ? ACCENT : RGBA(255, 255, 255, 120), sel ? ACCENT : RGBA(255, 255, 255, 120));
    if (sel) {
        /* cadre lumineux qui pulse */
        int a = 150 + (int)(100 * sinf(home_time * 6.0f));
        unsigned int c = RGBA(255, 210, 60, a);
        render_rect(x - 2, y - 2, w + 4, 2, c);
        render_rect(x - 2, y + h, w + 4, 2, c);
        render_rect(x - 2, y, 2, h, c);
        render_rect(x + w, y, 2, h, c);
        render_rect(x, y, w, 1, RGBA(255, 255, 255, 120));
        /* reflet qui balaie la tuile toutes les 2,5 s */
        float sw = fmodf(home_time, 2.5f) / 0.6f;
        if (sw < 1.0f) {
            int bw = 16, bsk = h / 2 < 24 ? h / 2 : 24;
            int bx = x + (int)(sw * (float)(w - bw - bsk));
            ui_slant(bx, y, bw, h, bsk, RGBA(255, 255, 255, 70), RGBA(255, 255, 255, 18));
        }
    }
    int big = h >= 50;
    int wide = w > 200;
    int tx = x + 10;
    if (t->icon >= 0 && wide) {
        render_logo(x + w - 24, y + h - 22, 16, t->icon, 0xFFFFFF, 0x202020);
    }
    if (big) {
        render_text(tx, y + (wide ? 12 : 14), wide ? 2 : 1, WHITE, title);
        if (t->sub) render_text(tx, y + (wide ? 36 : 30), 1, sel ? ACCENT : RGBA(225, 225, 230, 255), t->sub);
    } else {
        render_text(x + (w - render_text_width(title, 1)) / 2, y + h / 2 - 4, 1, sel ? WHITE : RGBA(225, 225, 230, 255), title);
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
        int gw = render_text_width(glyph, 1);
        if (x >= x0 && x + gw <= x1) render_text(x, y, 1, color, glyph);
        x += gw;
        s += n;
        if (x > x1) break;
    }
}

static void draw_ticker(void)
{
    ui_grad(0, 248, SCR_WIDTH, 24, RGBA(8, 14, 32, 225), RGBA(2, 4, 12, 240));
    render_rect(0, 248, SCR_WIDTH, 1, TEAL);
    ui_slant(-10, 249, 70, 23, 8, ACCENT, ui_shade(ACCENT, -50));
    render_text(8, 257, 1, RGBA(18, 18, 24, 255), "INFO");
    int line = (int)(home_time / 9.0f) % TICKER_COUNT;
    float t = fmodf(home_time, 9.0f);
    const char *s = ticker_lines[line];
    int w = render_text_width(s, 1);
    int x = SCR_WIDTH - (int)(t * (w + SCR_WIDTH - 60) / 9.0f);
    draw_clipped(x, 257, 70, SCR_WIDTH - 6, WHITE, s);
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
    enter_t += dt;
    draw_backdrop(dt);

    /* bandeau du haut : bloc DEKI incline facon habillage TV */
    ui_grad(0, 0, SCR_WIDTH, 32, RGBA(10, 18, 42, 230), RGBA(2, 6, 18, 240));
    render_rect(0, 32, SCR_WIDTH, 1, TEAL);
    ui_slant(-12, 0, 120, 33, 12, ACCENT, ui_shade(ACCENT, -60));
    ui_slant(110, 0, 5, 33, 12, TEAL, TEAL);
    render_text(10, 5, 3, RGBA(14, 20, 40, 255), "DEKI");
    render_text(130, 6, 1, WHITE, "FOOTBALL STREET");
    render_text(130, 18, 1, TEAL, "football de rue africain");
    const ClubData *club = featured_club();
    render_logo(SCR_WIDTH - 30, 5, 22, club->logo_shape, kit_rgb(club->logo_c1), kit_rgb(club->logo_c2));
    char abbr[8];
    snprintf(abbr, sizeof abbr, "%s", club->abbr);
    render_text(SCR_WIDTH - 38 - render_text_width(abbr, 1), 12, 1, WHITE, abbr);

    for (int i = 0; i < MAIN_COUNT; i++) draw_tile(i, titles[i]);
    if (!options.tutorial_done) {
        const Tile *t = &tiles[MAIN_TUTORIAL];
        render_rect(t->x + t->w - 58, t->y - 6, 56, 11, GOOD);
        render_text(t->x + t->w - 54, t->y - 5, 1, RGBA(10, 40, 10, 255), "nouveau");
    }

    /* fenetre de presentation */
    const Tile *sel = &tiles[cursor];
    int wx = 296 + (int)((1.0f - ease_back((enter_t - 0.15f) / 0.45f)) * 200.0f), wy = 40, ww = 172, wh = 196;
    /* fenetre vitree : on voit le stade ; halo de projecteur derriere le joueur */
    render_rect(wx + 3, wy + 3, ww, wh, RGBA(0, 0, 0, 60));
    ui_grad(wx, wy, ww, wh, RGBA(8, 16, 40, 110), RGBA(4, 8, 22, 170));
    render_rect(wx, wy, ww, 2, ACCENT);
    ui_grad(wx + 1, wy + 2, ww - 2, wh - 40, ui_alpha(sel->color, 0), ui_alpha(sel->color, 110));
    ui_slant(wx, wy + 2, render_text_width(titles[cursor], 1) + 26, 16, 8, ui_shade(ACCENT, 20), ui_shade(ACCENT, -40));
    render_text(wx + 8, wy + 6, 1, RGBA(18, 18, 24, 255), titles[cursor]);
    const PlayerData *star = featured_player(club);
    float angle = sel->pose == PREVIEW_IDLE ? home_time * 0.8f : 0.35f + 0.25f * sinf(home_time * 0.5f);
    render_set_preview_kit(club->kit_pattern, kit_rgb(club->shorts_home));
    render_player_preview_pose(star, kit_rgb(club->shirt_home), kit_rgb(club->shorts_home), angle, sel->pose,
                               1.75f);
    ui_grad(wx, wy + wh - 40, ww, 40, RGBA(0, 0, 0, 120), RGBA(0, 0, 0, 210));
    render_rect(wx, wy + wh - 40, ww, 1, ui_alpha(TEAL, 160));
    for (int k = 0; k < 3; k++)
        if (sel->desc[k][0]) render_text(wx + 6, wy + wh - 34 + k * 11, 1, k == 0 ? WHITE : GREY, sel->desc[k]);

    draw_ticker();
}
