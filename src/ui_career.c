/*
 * Ecrans des carrieres (§3.2, §3.3) : choix du club ou creation de l'avatar, tableau de bord,
 * classement, effectif, recrutement, entrainement, progression de l'avatar.
 */
#include <stdio.h>
#include <string.h>
#include "ui_internal.h"

static Career career;
static int open_mode = CAREER_TEAM;
static int has_save = 0;
static int confirm_new = 0;
static int pick = 0;
static int squad_sel = -1;
static int market_phase = 0, market_pick = 0;
static char msg[64];

static const Surface tier_surface[TIER_COUNT] = {
    SURFACE_DIRT, SURFACE_CONCRETE, SURFACE_URBAN, SURFACE_SYNTHETIC, SURFACE_SYNTHETIC
};

int career_is_player_mode(void) { return career.mode == CAREER_PLAYER; }

static void save_career(void)
{
    if (save_write_career(career.mode, &career) != SAVE_OK) toast(TR(S_SAVE_ERROR));
}

void career_open(int mode)
{
    open_mode = mode;
    has_save = save_load_career(mode, &career) == SAVE_OK && career.mode == mode;
    confirm_new = 0;
    go(SCREEN_CAREER_MENU);
}

/* ---------- creation ---------- */

static int pick_count(void) { return 8 + custom.count; }

static const ClubData *pick_club(int i)
{
    return i < 8 ? &db[i] : &custom.clubs[i - 8];
}

static void avatar_done(const PlayerData *p)
{
    career_new_player(&career, p, options.exhibition.difficulty, ++seed_counter * 2654435761u);
    save_career();
    go(SCREEN_CAREER_HUB);
    snprintf(msg, sizeof msg, "Vous signez à %s", career.clubs[0].name);
    toast(msg);
}

static void avatar_cancel(void) { go(SCREEN_CAREER_MENU); }

static void new_career(void)
{
    if (open_mode == CAREER_TEAM) { pick = 0; go(SCREEN_CAREER_PICK); }
    else editor_open_avatar(avatar_done, avatar_cancel);
}

/* ---------- match ---------- */

static void play_next(void)
{
    int opp = career_next_opponent(&career);
    if (opp < 0) return;
    MatchSettings s;
    settings_default(&s);
    s.team_size = 5;
    s.goal_type = GOAL_HANDBALL;
    s.surface = tier_surface[career.tier];
    s.duration_min = options.exhibition.duration_min;
    s.difficulty = (Difficulty)career.difficulty;
    s.bounds = options.exhibition.bounds;
    s.fouls = 1;
    s.knockout = career_next_is_knockout(&career);
    TeamSetup h, a;
    team_setup_from_club(&h, &career.clubs[0], 5, 1);
    team_setup_from_club(&a, &career.clubs[opp], 5, 1);
    a.ai_subs = 1;
    h.ai_subs = career.mode == CAREER_PLAYER;
    if (career.mode == CAREER_PLAYER) {
        /* l'avatar est toujours titulaire */
        int found = 0;
        for (int k = 0; k < 5; k++) if (h.lineup[k] == career.avatar) found = 1;
        if (!found) h.lineup[4] = career.avatar;
    }
    start_game(&s, &h, &a, CTX_CAREER);
    if (career.mode == CAREER_PLAYER) {
        game.lock_human = 1;
        for (int k = 0; k < game.team_size; k++)
            if (game.players[k].squad_index == career.avatar) game.human = k;
    }
}

void career_match_finished(void)
{
    int w = match_winner(&game);
    if (career.mode == CAREER_PLAYER) {
        const PlayerStats *st = &game.teams[0].stats[career.avatar];
        float r = match_rating(&game, 0, career.avatar);
        int pts = career_player_match(&career, st->goals, st->assists, r, game.teams[0].played[career.avatar]);
        if (pts > 0) {
            snprintf(msg, sizeof msg, "+%d points d'attribut à répartir", pts);
            toast(msg);
        }
    }
    career_record_result(&career, game.score[0], game.score[1], w, game.shootout);
    save_career();
}

void career_forfeit(void)
{
    career_record_result(&career, 0, 3, 1, 0);
    save_career();
    go(SCREEN_CAREER_HUB);
}

/* ---------- textes ---------- */

static const char *round_label(char *buf, int n)
{
    static const char *ko[3] = { "Quart de finale", "Demi-finale", "Finale" };
    if (career.format == FORMAT_KNOCKOUT) return ko[career.round < 3 ? career.round : 2];
    snprintf(buf, n, "Journée %d/%d", career.round + 1, career.num_rounds);
    return buf;
}

static const char *result_label(char *buf, int n)
{
    switch (career.result) {
    case STAGE_CHAMPION:  return TR(S_CHAMPION);
    case STAGE_QUALIFIED: return TR(S_QUALIFIED);
    case STAGE_ELIMINATED: return TR(S_ELIMINATED);
    default: {
        int order[CAREER_TEAMS], pos = 0;
        career_sorted_table(&career, order);
        for (int i = 0; i < career.num_teams; i++) if (order[i] == 0) pos = i + 1;
        snprintf(buf, n, "Terminé à la %de place", pos);
        return buf;
    }
    }
}

/* ---------- tableau de bord ---------- */

typedef enum { H_PLAY, H_TABLE, H_SQUAD, H_MARKET, H_TRAINING, H_PROGRESS, H_QUIT } HubItem;
static HubItem hub_items[7];
static int hub_count;

static void build_hub(void)
{
    hub_count = 0;
    hub_items[hub_count++] = H_PLAY;
    hub_items[hub_count++] = H_TABLE;
    hub_items[hub_count++] = H_SQUAD;
    if (career.mode == CAREER_TEAM) {
        hub_items[hub_count++] = H_MARKET;
        hub_items[hub_count++] = H_TRAINING;
    } else {
        hub_items[hub_count++] = H_PROGRESS;
    }
    hub_items[hub_count++] = H_QUIT;
}

static const char *hub_label(HubItem h)
{
    static char buf[48];
    switch (h) {
    case H_PLAY:     return TR(career.result == STAGE_RUNNING ? S_PLAY_MATCH : S_NEXT_COMPETITION);
    case H_TABLE:    return TR(S_TABLE);
    case H_SQUAD:    return TR(S_SQUAD);
    case H_MARKET:   return TR(S_MARKET);
    case H_TRAINING: return TR(S_TRAINING);
    case H_PROGRESS:
        if (career.attr_points) { snprintf(buf, sizeof buf, "%s (%d pts)", TR(S_PROGRESSION), career.attr_points); return buf; }
        return TR(S_PROGRESSION);
    default:         return TR(S_SAVE_QUIT);
    }
}

static void hub_select(HubItem h)
{
    switch (h) {
    case H_PLAY:
        if (career.result == STAGE_RUNNING) { play_next(); return; }
        {
            int tier = career.tier;
            career_next_stage(&career);
            save_career();
            if (career.mode == CAREER_PLAYER && career.tier > tier)
                snprintf(msg, sizeof msg, "Transféré à %s", career.clubs[0].name);
            else
                snprintf(msg, sizeof msg, "%s", tier_names[career.tier]);
            toast(msg);
            build_hub();
        }
        break;
    case H_TABLE:    go(SCREEN_CAREER_TABLE); break;
    case H_SQUAD:    squad_sel = -1; go(SCREEN_CAREER_SQUAD); break;
    case H_MARKET:   market_phase = 0; go(SCREEN_CAREER_MARKET); break;
    case H_TRAINING: go(SCREEN_CAREER_TRAINING); cursor = career.training; break;
    case H_PROGRESS: go(SCREEN_CAREER_PROGRESS); break;
    case H_QUIT:     save_career(); go(SCREEN_MAIN); cursor = career.mode == CAREER_TEAM ? 1 : 2; break;
    }
}

static void draw_club_header(const ClubData *c, int x, int y)
{
    render_logo(x, y, 28, c->logo_shape, kit_rgb(c->logo_c1), kit_rgb(c->logo_c2));
    render_text(x + 36, y + 2, 2, WHITE, c->name);
}

static void draw_hub(void)
{
    char buf[64], b2[32];
    const ClubData *c = &career.clubs[0];
    draw_panel(16, 10, 448, 248);
    draw_club_header(c, 28, 18);
    snprintf(buf, sizeof buf, "%s - saison %d", tier_names[career.tier], career.season + 1);
    render_text(64, 38, 1, ACCENT, buf);
    if (career.mode == CAREER_TEAM) {
        snprintf(buf, sizeof buf, "Budget : %ld F   Trophées : %d   Équipe : %d", (long)career.money,
                 career.trophies, club_overall(c));
    } else {
        const PlayerData *a = &c->squad[career.avatar];
        float avg = career.matches ? career.rating_sum / 10.0f / career.matches : 0.0f;
        snprintf(buf, sizeof buf, "%s (%d)  %d m  %d b  %d pd  moy %.1f", a->name, player_overall(a),
                 career.matches, career.goals, career.assists, avg);
    }
    render_text(28, 56, 1, GREY, buf);
    snprintf(buf, sizeof buf, "Objectif : %s", career_objective(&career));
    render_text(28, 70, 1, WHITE, buf);

    if (career.result == STAGE_RUNNING) {
        int opp = career_next_opponent(&career);
        if (opp > 0) {
            const ClubData *o = &career.clubs[opp];
            render_text(28, 88, 1, ACCENT, round_label(b2, sizeof b2));
            render_logo(28, 100, 20, o->logo_shape, kit_rgb(o->logo_c1), kit_rgb(o->logo_c2));
            snprintf(buf, sizeof buf, "contre %s (%d, %s)", o->name, club_overall(o), style_names[o->style]);
            render_text(54, 106, 1, WHITE, buf);
        }
    } else {
        render_rect(28, 88, 424, 32, RGBA(255, 200, 40, 40));
        render_text_centered(98, 2, career.result == STAGE_ELIMINATED || career.result == STAGE_FINISHED ? WHITE : ACCENT,
                             result_label(b2, sizeof b2));
    }

    const char *items[7];
    for (int i = 0; i < hub_count; i++) items[i] = hub_label(hub_items[i]);
    draw_menu_list(items, hub_count, 134, 300, 17);
    draw_help(TR(S_HELP_MENU));
}

/* ---------- classement ---------- */

static void draw_table(void)
{
    char buf[80];
    draw_panel(16, 10, 448, 248);
    render_text_centered(18, 2, ACCENT, tier_names[career.tier]);
    if (career.format == FORMAT_LEAGUE) {
        int order[CAREER_TEAMS];
        career_sorted_table(&career, order);
        render_text(30, 44, 1, DIM, "   Club                     J  G  N  P   +/-  Pts");
        for (int i = 0; i < career.num_teams; i++) {
            const Standing *s = &career.table[order[i]];
            snprintf(buf, sizeof buf, "%d. %-22.22s %2d %2d %2d %2d  %+3d  %3d", i + 1, career.clubs[order[i]].name,
                     s->played, s->won, s->drawn, s->lost, s->gf - s->ga, s->pts);
            if (i < 2) render_rect(26, 56 + i * 16, 428, 14, RGBA(90, 230, 110, 40));
            render_text(30, 59 + i * 16, 1, order[i] == 0 ? ACCENT : WHITE, buf);
        }
        render_text(30, 196, 1, DIM, "Les 2 premiers montent au niveau supérieur.");
    } else {
        for (int i = 0; i < career.num_teams; i++) {
            int x = 30 + (i % 2) * 214, y = 48 + (i / 2) * 18;
            snprintf(buf, sizeof buf, "%-20.20s", career.clubs[i].name);
            render_text(x, y, 1, i == 0 ? ACCENT : career.table[i].alive ? WHITE : DIM, buf);
            if (!career.table[i].alive) render_rect(x, y + 3, 160, 1, DIM);
        }
        render_text(30, 128, 1, DIM, "Élimination directe : but en or puis tirs au but.");
    }
    /* derniers resultats du club */
    int y0 = career.format == FORMAT_LEAGUE ? 210 : 146;
    render_text(30, y0, 1, ACCENT, "Vos résultats :");
    for (int i = 0; i < career.history_count && i < (career.format == FORMAT_LEAGUE ? 2 : 6); i++) {
        const MatchRecord *h = &career.history[career.history_count - 1 - i];
        snprintf(buf, sizeof buf, "%d - %d contre %s%s", h->gf, h->ga, career.clubs[h->opp].name,
                 h->pens == 1 ? " (tab gagnés)" : h->pens == 2 ? " (tab perdus)" : "");
        render_text(30, y0 + 14 + i * 13, 1, h->gf > h->ga || h->pens == 1 ? GOOD : h->gf < h->ga || h->pens == 2 ? BAD : WHITE, buf);
    }
    draw_help("Rond : retour");
}

/* ---------- effectif ---------- */

static void draw_player_detail(const PlayerData *p, int x, int y, const Career *cap_from)
{
    char buf[48];
    render_text(x, y, 1, ACCENT, p->name);
    snprintf(buf, sizeof buf, "%s, %d ans, note %d", position_names[p->position], p->age, player_overall(p));
    render_text(x, y + 12, 1, GREY, buf);
    render_text(x, y + 22, 1, GREY, personality_names[p->personality]);
    for (int a = 0; a < ATTR_COUNT; a++) {
        int yy = y + 36 + a * 13;
        render_text(x, yy, 1, GREY, attr_names[a]);
        draw_bar(x + 104, yy, 70, 8, p->attr[a] / 99.0f, p->attr[a] >= 70 ? GOOD : p->attr[a] >= 50 ? ACCENT : BAD);
        snprintf(buf, sizeof buf, "%d", p->attr[a]);
        render_text(x + 180, yy, 1, WHITE, buf);
        if (cap_from) {
            snprintf(buf, sizeof buf, "/%d", career_attr_cap(cap_from, a));
            render_text(x + 200, yy, 1, DIM, buf);
        }
    }
}

static void draw_squad_list(const ClubData *c, int x, int y, int sel, int marked)
{
    char buf[48];
    for (int i = 0; i < SQUAD_SIZE; i++) {
        const PlayerData *p = &c->squad[i];
        int yy = y + i * 16 + (i >= STARTERS ? 10 : 0);
        if (i == STARTERS) render_text(x, yy - 12, 1, DIM, "Remplaçants");
        if (i == sel) render_rect(x - 4, yy - 3, 222, 14, HILITE);
        if (i == marked) render_rect(x - 4, yy - 3, 4, 14, GOOD);
        snprintf(buf, sizeof buf, "%2d %-14.14s %.3s %2d", p->number, p->name, position_names[p->position], player_overall(p));
        int avatar = career.mode == CAREER_PLAYER && i == career.avatar;
        render_text(x, yy, 1, avatar ? ACCENT : i == sel ? WHITE : GREY, buf);
    }
}

static void draw_squad(void)
{
    draw_panel(8, 8, 464, 252);
    render_text(20, 16, 2, ACCENT, TR(S_SQUAD));
    render_text(20, 36, 1, DIM, "Titulaires");
    draw_squad_list(&career.clubs[0], 20, 50, cursor, squad_sel);
    draw_player_detail(&career.clubs[0].squad[cursor], 250, 18, NULL);
    draw_help(career.mode == CAREER_TEAM ? "X puis X : échanger deux joueurs   Rond : retour" : "Rond : retour");
}

static void update_squad(const InputState *in)
{
    menu_move(in, SQUAD_SIZE);
    if (in->confirm && career.mode == CAREER_TEAM) {
        if (squad_sel < 0) squad_sel = cursor;
        else {
            if (squad_sel != cursor) {
                PlayerData t = career.clubs[0].squad[squad_sel];
                career.clubs[0].squad[squad_sel] = career.clubs[0].squad[cursor];
                career.clubs[0].squad[cursor] = t;
            }
            squad_sel = -1;
        }
        sfx(SFX_MENU_OK);
    }
    if (in->back) {
        if (squad_sel >= 0) squad_sel = -1;
        else { save_career(); go(SCREEN_CAREER_HUB); cursor = 2; }
    }
}

/* ---------- recrutement ---------- */

static void draw_market(void)
{
    char buf[64];
    draw_panel(8, 8, 464, 252);
    render_text(20, 16, 2, ACCENT, TR(S_MARKET));
    snprintf(buf, sizeof buf, "Budget : %ld F", (long)career.money);
    render_text(20, 36, 1, WHITE, buf);
    if (market_phase == 0) {
        for (int i = 0; i < MARKET_SIZE; i++) {
            const PlayerData *p = &career.market[i];
            int y = 54 + i * 18;
            if (i == cursor) render_rect(16, y - 3, 226, 15, HILITE);
            if (career.market_taken[i]) snprintf(buf, sizeof buf, "%-14.14s  recruté", p->name);
            else snprintf(buf, sizeof buf, "%-12.12s %.3s %2d %5dF", p->name, position_names[p->position],
                          player_overall(p), career_player_price(p));
            render_text(20, y, 1, career.market_taken[i] ? DIM :
                        career_player_price(p) > career.money ? BAD : (i == cursor ? WHITE : GREY), buf);
        }
        draw_player_detail(&career.market[cursor], 250, 18, NULL);
        draw_help("X : recruter   Rond : retour");
    } else {
        snprintf(buf, sizeof buf, "%s remplace :", career.market[market_pick].name);
        render_text(20, 36, 1, ACCENT, buf);
        draw_squad_list(&career.clubs[0], 20, 54, cursor, -1);
        draw_player_detail(&career.clubs[0].squad[cursor], 250, 18, NULL);
        draw_help("X : confirmer   Rond : annuler");
    }
}

static void update_market(const InputState *in)
{
    if (market_phase == 0) {
        menu_move(in, MARKET_SIZE);
        if (in->confirm) {
            if (career.market_taken[cursor]) return;
            if (career_player_price(&career.market[cursor]) > career.money) { toast("Budget insuffisant"); return; }
            market_pick = cursor;
            market_phase = 1;
            cursor = SQUAD_SIZE - 1;
            sfx(SFX_MENU_OK);
        }
        if (in->back) { go(SCREEN_CAREER_HUB); cursor = 3; }
    } else {
        menu_move(in, SQUAD_SIZE);
        if (in->confirm) {
            if (career_recruit(&career, market_pick, cursor)) {
                sfx(SFX_MENU_OK);
                snprintf(msg, sizeof msg, "%s rejoint le club", career.clubs[0].squad[cursor].name);
                toast(msg);
                save_career();
            }
            market_phase = 0;
            cursor = market_pick;
        }
        if (in->back) { market_phase = 0; cursor = market_pick; }
    }
}

/* ---------- entrainement ---------- */

static void draw_training(void)
{
    static const char *desc[TRAIN_COUNT] = {
        "Tous les attributs progressent un peu.",
        "Tir, précision, puissance, contrôle.",
        "Défense, équilibre, endurance, contrôle.",
        "Vitesse, accélération, endurance, équilibre.",
        "Technique, contrôle, passe, précision.",
    };
    draw_panel(60, 30, 360, 212);
    render_text_centered(40, 2, ACCENT, TR(S_TRAINING));
    for (int i = 0; i < TRAIN_COUNT; i++) {
        int y = 72 + i * 30, sel = i == cursor;
        if (sel) render_rect(70, y - 4, 340, 28, HILITE);
        render_text(82, y, 1, i == career.training ? GOOD : sel ? ACCENT : WHITE, training_names[i]);
        render_text(82, y + 12, 1, GREY, desc[i]);
    }
    render_text_centered(226, 1, DIM, "Progression après chaque match, plafonnée par le niveau.");
    draw_help("X : choisir   Rond : retour");
}

/* ---------- progression de l'avatar ---------- */

static void draw_progress(void)
{
    char buf[64];
    const PlayerData *a = &career.clubs[0].squad[career.avatar];
    draw_panel(8, 8, 464, 252);
    render_text(20, 16, 2, ACCENT, TR(S_PROGRESSION));
    snprintf(buf, sizeof buf, "Points : %d   XP : %d", career.attr_points, career.xp);
    render_text(20, 38, 1, WHITE, buf);
    render_text(20, 52, 1, DIM, "Chaque match rapporte de l'expérience.");
    render_text(20, 64, 1, DIM, "Les plafonds montent avec le niveau.");
    for (int i = 0; i < ATTR_COUNT; i++) {
        int y = 82 + i * 15;
        if (i == cursor) render_rect(16, y - 3, 220, 14, HILITE);
        int cap = career_attr_cap(&career, i);
        snprintf(buf, sizeof buf, "%-13s %2d / %d", attr_names[i], a->attr[i], cap);
        render_text(20, y, 1, a->attr[i] >= cap ? DIM : i == cursor ? ACCENT : WHITE, buf);
    }
    draw_player_detail(a, 250, 18, &career);
    draw_help("X : +1 dans l'attribut   Rond : retour");
}

/* ---------- choix du club ---------- */

static void draw_pick(void)
{
    char buf[64];
    const ClubData *c = pick_club(pick);
    draw_panel(8, 8, 464, 252);
    render_text_centered(14, 2, ACCENT, TR(S_PICK_CLUB));
    render_logo(20, 36, 32, c->logo_shape, kit_rgb(c->logo_c1), kit_rgb(c->logo_c2));
    snprintf(buf, sizeof buf, "< %s >", c->name);
    render_text(60, 40, 1, WHITE, buf);
    snprintf(buf, sizeof buf, "%s, note %d%s", style_names[c->style], club_overall(c), c->custom ? ", club créé" : "");
    render_text(60, 54, 1, GREY, buf);
    render_rect(400, 40, 24, 24, render_rgb(kit_rgb(c->shirt_home)));
    render_rect(426, 40, 24, 24, render_rgb(kit_rgb(c->shirt_away)));
    draw_squad_list(c, 20, 90, -1, -1);
    render_text(250, 90, 1, DIM, "Départ : tournoi de");
    render_text(250, 102, 1, DIM, "quartier. Gagnez pour");
    render_text(250, 114, 1, DIM, "monter jusqu'à la");
    render_text(250, 126, 1, DIM, "coupe africaine.");
    render_text(250, 150, 1, GREY, "Difficulté : celle");
    render_text(250, 162, 1, GREY, "de l'exhibition.");
    draw_help("Gauche/Droite : club   X : commencer   Rond : retour");
}

/* ---------- boucle ---------- */

void career_update(const InputState *in, float dt)
{
    (void)dt;
    switch (screen) {
    case SCREEN_CAREER_MENU: {
        int n = has_save ? 3 : 2;
        menu_move(in, n);
        if (in->back) { go(SCREEN_MAIN); cursor = open_mode == CAREER_TEAM ? 1 : 2; return; }
        if (!in->confirm) return;
        sfx(SFX_MENU_OK);
        int item = has_save ? cursor : cursor + 1;
        if (item == 0) { build_hub(); go(SCREEN_CAREER_HUB); }
        else if (item == 1) {
            if (has_save && !confirm_new) { confirm_new = 1; toast("X encore : l'ancienne carrière sera remplacée"); }
            else new_career();
        } else { go(SCREEN_MAIN); cursor = open_mode == CAREER_TEAM ? 1 : 2; }
        break;
    }
    case SCREEN_CAREER_PICK:
        if (in->left) { pick = wrap(pick - 1, pick_count()); sfx(SFX_MENU_MOVE); }
        if (in->right) { pick = wrap(pick + 1, pick_count()); sfx(SFX_MENU_MOVE); }
        if (in->confirm || in->start) {
            sfx(SFX_MENU_OK);
            career_new_team(&career, pick_club(pick), options.exhibition.difficulty, ++seed_counter * 2654435761u);
            save_career();
            build_hub();
            go(SCREEN_CAREER_HUB);
        }
        if (in->back) go(SCREEN_CAREER_MENU);
        break;
    case SCREEN_CAREER_HUB:
        build_hub();
        menu_move(in, hub_count);
        if (in->confirm) { sfx(SFX_MENU_OK); hub_select(hub_items[cursor]); }
        else if (in->back) { save_career(); go(SCREEN_MAIN); cursor = career.mode == CAREER_TEAM ? 1 : 2; }
        break;
    case SCREEN_CAREER_TABLE:
        if (in->back || in->confirm) { go(SCREEN_CAREER_HUB); cursor = 1; }
        break;
    case SCREEN_CAREER_SQUAD:
        update_squad(in);
        break;
    case SCREEN_CAREER_MARKET:
        update_market(in);
        break;
    case SCREEN_CAREER_TRAINING:
        menu_move(in, TRAIN_COUNT);
        if (in->confirm) { career.training = (uint8_t)cursor; sfx(SFX_MENU_OK); save_career(); }
        if (in->back) { go(SCREEN_CAREER_HUB); cursor = 4; }
        break;
    case SCREEN_CAREER_PROGRESS:
        menu_move(in, ATTR_COUNT);
        if (in->confirm) {
            if (career_spend_point(&career, cursor)) sfx(SFX_MENU_OK);
            else toast(career.attr_points ? "Plafond atteint pour ce niveau" : "Aucun point disponible");
        }
        if (in->back) { save_career(); build_hub(); go(SCREEN_CAREER_HUB); cursor = 3; }
        break;
    default:
        break;
    }
}

void career_draw(float dt)
{
    draw_backdrop(dt);
    switch (screen) {
    case SCREEN_CAREER_MENU: {
        char buf[64];
        const char *items[3];
        int n = 0;
        if (has_save) {
            snprintf(buf, sizeof buf, "%s (%s)", TR(S_CONTINUE_CAREER), career.clubs[0].abbr);
            items[n++] = buf;
        }
        items[n++] = TR(S_NEW_CAREER);
        items[n++] = TR(S_BACK);
        draw_panel(80, 70, 320, 130);
        render_text_centered(80, 2, ACCENT, TR(open_mode == CAREER_TEAM ? S_TEAM_CAREER : S_PLAYER_CAREER));
        if (has_save) {
            char info[64];
            snprintf(info, sizeof info, "%s - %s", career.clubs[0].name, tier_names[career.tier]);
            render_text_centered(102, 1, GREY, info);
        } else {
            render_text_centered(102, 1, GREY, open_mode == CAREER_TEAM ? "Menez un club du quartier au sommet."
                                                                         : "Créez votre joueur et faites-vous un nom.");
        }
        draw_menu_list(items, n, 126, 300, 20);
        draw_help(TR(S_HELP_MENU));
        break;
    }
    case SCREEN_CAREER_PICK:     draw_pick(); break;
    case SCREEN_CAREER_HUB:      build_hub(); draw_hub(); break;
    case SCREEN_CAREER_TABLE:    draw_table(); break;
    case SCREEN_CAREER_SQUAD:    draw_squad(); break;
    case SCREEN_CAREER_MARKET:   draw_market(); break;
    case SCREEN_CAREER_TRAINING: draw_training(); break;
    case SCREEN_CAREER_PROGRESS: draw_progress(); break;
    default: break;
    }
}
