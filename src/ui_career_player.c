/*
 * Carriere joueur (§3.3) : progression (points d'attribut, traits speciaux), boutique
 * et ateliers d'entrainement joues (petits matchs de 90 secondes a 3 contre 3).
 */
#include <stdio.h>
#include <string.h>
#include "ui_career_internal.h"

int drill_active = 0;
static int drill_kind = 0;
static ClubData d_me, d_opp;

static const PlayerData *avatar(void) { return &uclub()->squad[career.avatar]; }

/* ---------- progression ---------- */

void progress_update(const InputState *in)
{
    menu_move(in, ATTR_COUNT + TRAIT_COUNT);
    if (in->back) { back_to_hub(); return; }
    if (!in->confirm) return;
    if (cursor < ATTR_COUNT) {
        if (career_spend_point(&career, cursor)) sfx(SFX_MENU_OK);
        else toast(career.attr_points ? "Plafond atteint pour ce niveau" : "Aucun point disponible");
    } else {
        int t = cursor - ATTR_COUNT;
        if ((career.traits >> t) & 1) { toast("Trait déjà acquis"); return; }
        if (career_buy_trait(&career, t)) { ctoast("Nouveau trait : %s", trait_names[t]); sfx(SFX_MENU_OK); csave(); }
        else ctoast("Il faut %d points", TRAIT_COST);
    }
}

void progress_draw(void)
{
    char buf[64];
    const PlayerData *a = avatar();
    draw_panel(8, 8, 464, 252);
    render_text(20, 14, 2, ACCENT, TR(S_PROGRESSION));
    snprintf(buf, sizeof buf, "Points : %d   XP : %d (prochain palier %d)", career.attr_points, career.xp,
             (career.xp / 100 + 1) * 100);
    render_text(20, 34, 1, WHITE, buf);
    for (int i = 0; i < ATTR_COUNT; i++) {
        int y = 50 + i * 12;
        if (i == cursor) draw_select(16, y - 3, 220, 12);
        int cap = career_attr_cap(&career, i);
        unsigned col = a->attr[i] >= cap ? DIM : i == cursor ? ACCENT : WHITE;
        render_text(22, y, 1, col, attr_names[i]);
        textr(150, y, col, "%d", a->attr[i]);
        textf(156, y, DIM, "/ %d", cap);
    }
    int y0 = 50 + ATTR_COUNT * 12 + 2;
    snprintf(buf, sizeof buf, "Traits spéciaux (%d points)", TRAIT_COST);
    render_text(22, y0, 1, DIM, buf);
    for (int t = 0; t < TRAIT_COUNT; t++) {
        int row = ATTR_COUNT + t;
        int x = 22 + (t % 2) * 110, y = y0 + 13 + (t / 2) * 12;
        if (row == cursor) draw_select(x - 4, y - 2, 108, 11);
        int own = (career.traits >> t) & 1;
        render_text(x, y, 1, own ? GOOD : row == cursor ? ACCENT : GREY, trait_names[t]);
    }
    if (cursor < ATTR_COUNT) {
        draw_player_card(a, &career.pc[career.club][career.avatar], 250, 14, 1);
        render_text(250, 230, 1, DIM, "Les plafonds montent avec la division.");
    } else {
        int t = cursor - ATTR_COUNT;
        render_text(250, 40, 1, ACCENT, trait_names[t]);
        render_text(250, 56, 1, WHITE, trait_desc[t]);
        render_text(250, 76, 1, (career.traits >> t) & 1 ? GOOD : GREY,
                    (career.traits >> t) & 1 ? "Acquis : effet actif en match." : "Effet réel dans le moteur de match.");
    }
    draw_help("X : améliorer / acheter   Rond : retour");
}

/* ---------- boutique ---------- */

void shop_update(const InputState *in)
{
    menu_move(in, SHOP_COUNT);
    if (in->back) { back_to_hub(); return; }
    if (!in->confirm) return;
    if ((career.shop >> cursor) & 1) { toast("Déjà acheté"); return; }
    if (career_buy_shop(&career, cursor)) { ctoast("Acheté : %s", shop_names[cursor]); sfx(SFX_MENU_OK); csave(); }
    else toast("Pas assez d'argent");
}

void shop_draw(void)
{
    char buf[64], mb[32];
    draw_window(40, 24, 400, 224, "Boutique");
    snprintf(buf, sizeof buf, "Économies : %s   Salaire : %ld F/sem", money_str(career.money, mb, sizeof mb), (long)career.wage);
    render_text_centered(50, 1, WHITE, buf);
    for (int i = 0; i < SHOP_COUNT; i++) {
        int y = 72 + i * 30, sel = i == cursor, own = (career.shop >> i) & 1;
        if (sel) draw_select(52, y - 4, 376, 28);
        render_text(62, y, 1, own ? GOOD : sel ? ACCENT : WHITE, shop_names[i]);
        render_text(62, y + 12, 1, GREY, shop_desc[i]);
        if (own) snprintf(buf, sizeof buf, "acheté");
        else money_str(shop_prices[i], buf, sizeof buf);
        render_text(410 - render_text_width(buf, 1), y, 1, own ? GOOD : shop_prices[i] > career.money ? BAD : WHITE, buf);
    }
    draw_help("X : acheter   Rond : retour");
}

/* ---------- ateliers joues ---------- */

void drills_update(const InputState *in)
{
    menu_move(in, DRILL_COUNT);
    if (in->back) { back_to_hub(); return; }
    if (in->confirm) {
        if (career.drill_done) { toast("Atelier déjà fait cette semaine"); return; }
        if (career.phase != PHASE_SEASON) { toast("Les ateliers reprennent avec la saison"); return; }
        sfx(SFX_MENU_OK);
        drill_start(cursor);
    }
}

void drills_draw(void)
{
    static const char *goal[DRILL_COUNT] = { "But : marquer 3 buts en 90 secondes.", "But : 60 % de possession au moins.",
                                             "But : ne pas encaisser de but." };
    draw_window(40, 24, 400, 224, TR(S_TRAINING));
    render_text_centered(48, 1, career.drill_done ? DIM : GOOD,
                         career.drill_done ? "Atelier de la semaine terminé." : "Un atelier par semaine, 3 contre 3.");
    for (int i = 0; i < DRILL_COUNT; i++) {
        int y = 70 + i * 44, sel = i == cursor;
        if (sel) draw_select(52, y - 4, 376, 42);
        render_text(62, y, 1, sel ? ACCENT : WHITE, drill_names[i]);
        render_text(62, y + 12, 1, GREY, drill_desc[i]);
        render_text(62, y + 24, 1, DIM, goal[i]);
    }
    render_text_centered(206, 1, DIM, "Réussite : XP, confiance et +1 dans un attribut.");
    draw_help("X : commencer   Rond : retour");
}

void drill_start(int drill)
{
    uint8_t map[SQUAD_SIZE], avail[SQUAD_SIZE];
    career_match_club(&career, career.club, &d_me, map, avail);
    int opp = career.cs[career.club].rival % WORLD_CLUBS;
    uint8_t omap[SQUAD_SIZE], oavail[SQUAD_SIZE];
    career_match_club(&career, opp, &d_opp, omap, oavail);
    /* l'equipe adverse de l'atelier : des coequipiers (memes attributs, couleurs exterieures) */
    snprintf(d_opp.name, CLUB_NAME_LEN, "Partenaires");
    memcpy(d_opp.abbr, "ENT", 4);
    MatchSettings s;
    settings_default(&s);
    s.team_size = 3;
    s.goal_type = GOAL_HANDBALL;
    s.surface = SURFACE_SYNTHETIC;
    s.duration_min = 2;
    s.difficulty = (Difficulty)career.difficulty;
    s.bounds = options.exhibition.bounds;
    s.fouls = 0;
    s.knockout = 0;
    TeamSetup h, a;
    team_setup_from_club(&h, &d_me, 3, 1);
    team_setup_from_club(&a, &d_opp, 3, 1);
    int av = -1;
    for (int k = 0; k < SQUAD_SIZE; k++) if (map[k] == career.avatar) av = k;
    if (av < 0) av = career.avatar;
    if (d_me.squad[av].position == POS_GK) h.lineup[0] = av;
    else {
        int found = 0;
        for (int k = 0; k < 3; k++) if (h.lineup[k] == av) found = 1;
        if (!found) h.lineup[2] = av;
    }
    h.traits[av] = career.traits;
    h.bench_count = 0;
    a.bench_count = 0;
    a.away_kit = 1;
    start_game(&s, &h, &a, CTX_CAREER);
    game.time_left = 90.0f;
    game.lock_human = 1;
    for (int k = 0; k < game.team_size; k++) if (game.players[k].squad_index == av) game.human = k;
    drill_active = 1;
    drill_kind = drill;
    ctoast("%s : 90 secondes !", drill_names[drill]);
}

void drill_finished(void)
{
    int score;
    if (drill_kind == 0) score = game.score[0];
    else if (drill_kind == 1) {
        float t = game.possession[0] + game.possession[1];
        score = t > 0.0f ? (int)(100.0f * game.possession[0] / t + 0.5f) : 50;
    } else score = game.score[1];
    char out[96];
    career_drill_result(&career, drill_kind, score, out, sizeof out);
    ctoast("%s", out);
    csave();
}
