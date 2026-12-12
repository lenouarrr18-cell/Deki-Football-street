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

/* ---------- ambitions et coach (9.0) ---------- */

static int amb_list(int out[AMB_COUNT])
{
    int n = 0;
    if (!career_ambition_open(&career)) return 0;
    for (int a = 1; a < AMB_COUNT; a++) if (career_ambition_allowed(&career, a)) out[n++] = a;
    return n;
}

void ambition_update(const InputState *in)
{
    int list[AMB_COUNT], na = amb_list(list);
    menu_move(in, na + REQUEST_COUNT);
    if (in->back) { back_to_hub(); return; }
    if (!in->confirm) return;
    if (cursor < na) {
        if (career_set_ambition(&career, list[cursor])) {
            ctoast("Ambition : %s", ambition_names[list[cursor]]);
            sfx(SFX_MENU_OK);
            cursor = 0;
            csave();
        }
        return;
    }
    char out[96];
    int r = career_request(&career, cursor - na, out, sizeof out);
    sfx(r > 0 ? SFX_MENU_OK : SFX_MENU_MOVE);
    ctoast("%s", out);
    if (r >= 0) csave();
}

void ambition_draw(void)
{
    char buf[112];
    int list[AMB_COUNT], na = amb_list(list);
    draw_panel(8, 8, 464, 252);
    render_text(20, 14, 2, ACCENT, "Ambitions et coach");
    int y = 40;
    if (na) {
        render_text(20, y, 1, WHITE, "Choisissez l'ambition de la saison (avant la 3e semaine) :");
        y += 16;
        for (int i = 0; i < na; i++) {
            int sel = i == cursor;
            if (sel) draw_select(16, y - 3, 448, 13);
            render_text(24, y, 1, sel ? ACCENT : WHITE, ambition_names[list[i]]);
            career_ambition_text(&career, list[i], buf, sizeof buf);
            render_text(170, y, 1, sel ? WHITE : DIM, buf);
            y += 13;
        }
    } else {
        int a = career.ext.ambition;
        render_text(20, y, 1, DIM, "Ambition de la saison");
        y += 14;
        if (a) {
            static const char *const res[3] = { "en cours", "accomplie !", "manquée" };
            static const unsigned int rescol[3] = { ACCENT, GOOD, BAD };
            int rr = career.ext.amb_result % 3;
            snprintf(buf, sizeof buf, "%s (%s)", ambition_names[a], res[rr]);
            render_text(24, y, 1, rescol[rr], buf);
            y += 13;
            career_ambition_text(&career, a, buf, sizeof buf);
            render_text(24, y, 1, GREY, buf);
        } else {
            render_text(24, y, 1, GREY, "Aucune cette saison : elles se choisissent en début de saison.");
        }
        y += 18;
    }
    y += 6;
    render_text(20, y, 1, DIM, career.ext.request_cd ? "Bureau du coach (fermé quelques semaines)" : "Bureau du coach");
    y += 14;
    for (int i = 0; i < REQUEST_COUNT; i++) {
        int row = na + i, sel = row == cursor;
        if (sel) draw_select(16, y - 3, 220, 13);
        render_text(24, y, 1, career.ext.request_cd ? DIM : sel ? ACCENT : WHITE, request_names[i]);
        y += 13;
    }
    /* relations et Ballon d'Or (colonne de droite) */
    int x = 250, ry = y - REQUEST_COUNT * 13 - 14;
    render_text(x, ry, 1, DIM, "Confiance du coach");
    draw_bar(x + 120, ry + 1, 90, 7, career.coach / 100.0f, career.coach >= 60 ? GOOD : career.coach >= 35 ? ACCENT : BAD);
    render_text(x, ry + 13, 1, DIM, "Popularité");
    draw_bar(x + 120, ry + 14, 90, 7, career.popularity / 100.0f, ACCENT);
    const PlayerCareer *pc = &career.pc[career.club][career.avatar];
    render_text(x, ry + 26, 1, DIM, "Moral");
    draw_bar(x + 120, ry + 27, 90, 7, pc->morale / 100.0f, pc->morale >= 60 ? GOOD : pc->morale >= 35 ? ACCENT : BAD);
    /* concurrent au poste (11.0) : barre centree, a droite = avantage avatar */
    int rv = career_rival(&career);
    if (rv >= 0) {
        const PlayerData *rp = &career.clubs[career.club].squad[rv];
        int duel = career_rival_duel(&career);
        snprintf(buf, sizeof buf, "Concurrent : %s (%d)", rp->name, player_overall(rp));
        render_text(x, ry + 42, 1, WHITE, buf);
        int bx = x + 120, bw = 90, mid = bx + bw / 2, len = duel * (bw / 2) / 9;
        render_rect(bx, ry + 56, bw, 7, ui_alpha(WHITE, 40));
        if (len > 0) render_rect(mid, ry + 56, len, 7, GOOD);
        else if (len < 0) render_rect(mid + len, ry + 56, -len, 7, BAD);
        render_rect(mid, ry + 54, 1, 11, WHITE);
        render_text(x, ry + 55, 1, duel >= 3 ? GOOD : duel <= -3 ? BAD : DIM,
                    duel >= 3 ? "Vous menez" : duel <= -3 ? "Il mène" : "Duel serré");
    }
    int lead, tot, rank = career_bdo_rank(&career, &lead, &tot);
    int by = y + 12 + (rv >= 0 ? 14 : 0);
    render_rect(20, by - 6, 440, 1, ui_alpha(WHITE, 50));
    render_text(20, by, 1, ACCENT, "Ballon d'Or africain");
    if (rank) snprintf(buf, sizeof buf, "Classement provisoire : %de sur %d joueurs", rank, tot);
    else snprintf(buf, sizeof buf, "Pas encore classé (3 matchs minimum)");
    render_text(20, by + 14, 1, rank && rank <= 10 ? GOOD : WHITE, buf);
    if (lead >= 0) {
        const PlayerData *lp = career_player_c(&career, lead);
        snprintf(buf, sizeof buf, "En tête : %s (%s)", lp->name, career.clubs[lead / SQUAD_SIZE].name);
        render_text(20, by + 27, 1, GREY, buf);
    }
    if (career.ext.bdo_best) snprintf(buf, sizeof buf, "Record : %de   Trophées : %d", career.ext.bdo_best, career.ext.bdo_wins);
    else snprintf(buf, sizeof buf, "Record : aucun   Trophées : %d", career.ext.bdo_wins);
    render_text(250, by, 1, DIM, buf);
    draw_help("X : choisir / demander   Rond : retour");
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
