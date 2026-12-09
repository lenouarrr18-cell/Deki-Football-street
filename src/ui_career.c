/*
 * Carrieres (§3.2, §3.3), interface version 3 : emplacements de sauvegarde, creation,
 * tableau de bord, avant-match, apres-match, classements, messages, evenements,
 * fin de saison, palmares, retraite et lancement des matchs (joues ou simules).
 * Les ecrans de gestion sont dans ui_career_team.c et ui_career_player.c.
 */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "ui_career_internal.h"

Career career;
int sub_cursor = 0;
int list_scroll = 0;

static int open_mode = CAREER_TEAM;
static int career_slot = 0;                  /* 0..2 equipe, 3..5 joueur */
static char slot_info[CAREER_SLOTS][2][64];  /* resume de chaque emplacement (vide si libre) */
static int slot_used[CAREER_SLOTS];
static int confirm_action = -1;              /* emplacement a confirmer (nouvelle carriere / effacement) */
static int confirm_kind = 0;                 /* 1 nouvelle carriere, 2 effacement */
static int pick = 0;
static int table_tab = 0, table_div = 0;
static int history_tab = 0;
static int retire_confirm = 0;

/* match en cours ou dernier match */
static Fixture cur_fix;
static ClubData m_me, m_opp;                 /* equipes du match (doivent survivre au match) */
static uint8_t m_map[SQUAD_SIZE], m_avail[SQUAD_SIZE];
static int m_live = 0;                       /* un match de carriere est en cours */
static int m_first_half[2];                  /* score de la premiere mi-temps simulee (entree a la mi-temps) */
static WeekSummary last_ws;
static MatchReport last_rep;
static SimEvent last_ev[SIM_EVENTS];
static int last_nev = 0, last_simulated = 0;
static char last_opp_name[CLUB_NAME_LEN];
static int last_opp_world = -1;
static Fixture last_fix;
static int last_slot_map[SQUAD_SIZE];        /* place d'origine des joueurs du club du joueur */

static const Surface tier_surface[TIER_COUNT] = {
    SURFACE_DIRT, SURFACE_CONCRETE, SURFACE_URBAN, SURFACE_SYNTHETIC, SURFACE_SYNTHETIC
};

/* ---------- outils ---------- */

int career_is_player_mode(void) { return career.mode == CAREER_PLAYER; }
int cplayer_mode(void) { return career.mode == CAREER_PLAYER; }
const ClubData *uclub(void) { return &career.clubs[career.club]; }
int udiv(void) { return career.cs[career.club].division; }

void csave(void)
{
    if (save_write_career(career_slot, &career) != SAVE_OK) toast(TR(S_SAVE_ERROR));
}

void ctoast(const char *fmt, ...)
{
    static char buf[4][96];
    static int k = 0;
    k = (k + 1) & 3;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf[k], sizeof buf[k], fmt, ap); // NOLINT(clang-analyzer-valist.Uninitialized)
    va_end(ap);
    toast(buf[k]);
}

const char *money_str(int32_t v, char *buf, int n)
{
    long a = v < 0 ? -(long)v : (long)v;
    if (a >= 1000) snprintf(buf, (size_t)n, "%s%ld %03ld F", v < 0 ? "-" : "", a / 1000, a % 1000);
    else snprintf(buf, (size_t)n, "%s%ld F", v < 0 ? "-" : "", a);
    return buf;
}

void back_to_hub(void)
{
    csave();
    go(SCREEN_CAREER_HUB);
    cursor = 0;
}

void textf(int x, int y, unsigned col, const char *fmt, ...)
{
    char buf[128];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap); // NOLINT(clang-analyzer-valist.Uninitialized)
    va_end(ap);
    render_text(x, y, 1, col, buf);
}

void textr(int xr, int y, unsigned col, const char *fmt, ...)
{
    char buf[128];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap); // NOLINT(clang-analyzer-valist.Uninitialized)
    va_end(ap);
    render_text(xr - render_text_width(buf, 1), y, 1, col, buf);
}

void draw_side_list(const char *const *items, int count, int x, int y, int w, int spacing, int sel)
{
    for (int i = 0; i < count; i++) {
        int yy = y + i * spacing;
        if (i == sel) draw_select(x - 4, yy - 3, w, spacing - 1);
        render_text(x, yy, 1, i == sel ? ACCENT : WHITE, items[i]);
    }
}

void scroll_fit(int sel, int count, int visible)
{
    if (sel < list_scroll) list_scroll = sel;
    if (sel >= list_scroll + visible) list_scroll = sel - visible + 1;
    if (list_scroll > count - visible) list_scroll = count - visible;
    if (list_scroll < 0) list_scroll = 0;
}

void draw_club_badge(const ClubData *c, int x, int y, int size)
{
    render_logo(x, y, size, c->logo_shape, kit_rgb(c->logo_c1), kit_rgb(c->logo_c2));
}

void draw_form5(int x, int y, uint16_t form5)
{
    for (int i = 0; i < 5; i++) {
        int r = (form5 >> (i * 2)) & 3;
        if (!r) continue;
        unsigned col = r == 1 ? GOOD : r == 2 ? GREY : BAD;
        const char *l = r == 1 ? "V" : r == 2 ? "N" : "D";
        render_rect(x + i * 13, y - 1, 12, 11, col);
        render_text(x + i * 13 + (12 - render_text_width(l, 1)) / 2, y, 1, RGBA(0, 0, 0, 255), l);
    }
}

void draw_player_card(const PlayerData *p, const PlayerCareer *pc, int x, int y, int show_caps)
{
    char buf[64];
    render_text(x, y, 1, ACCENT, p->name);
    snprintf(buf, sizeof buf, "%s, %d ans, note %d", position_names[p->position], p->age, player_overall(p));
    render_text(x, y + 12, 1, GREY, buf);
    if (pc) {
        snprintf(buf, sizeof buf, "Pot. %d  Forme %d/5  Moral %d", career_potential(p), pc->form, pc->morale);
        render_text(x, y + 23, 1, GREY, buf);
        if (pc->injury) snprintf(buf, sizeof buf, "Blessé : %d sem.", pc->injury);
        else if (pc->suspension) snprintf(buf, sizeof buf, "Suspendu : %d match%s", pc->suspension, pc->suspension > 1 ? "s" : "");
        else snprintf(buf, sizeof buf, "Fraîcheur %d%%  Contrat %d an%s", pc->fitness, pc->contract, pc->contract > 1 ? "s" : "");
        render_text(x, y + 34, 1, pc->injury || pc->suspension ? BAD : GREY, buf);
        snprintf(buf, sizeof buf, "%d m  %d b  %d pd  moy %.1f", pc->s_matches, pc->s_goals, pc->s_assists,
                 career_avg_rating(pc));
        render_text(x, y + 45, 1, DIM, buf);
    } else {
        render_text(x, y + 23, 1, GREY, personality_names[p->personality % PERS_COUNT]);
    }
    int y0 = y + (pc ? 59 : 37);
    for (int a = 0; a < ATTR_COUNT; a++) {
        int yy = y0 + a * 11;
        render_text(x, yy, 1, GREY, attr_names[a]);
        draw_bar(x + 92, yy + 1, 64, 6, p->attr[a] / 99.0f, p->attr[a] >= 70 ? GOOD : p->attr[a] >= 50 ? ACCENT : BAD);
        textr(x + 178, yy, WHITE, "%d", p->attr[a]);
        if (show_caps) textf(x + 182, yy, DIM, "/%d", career_attr_cap(&career, a));
    }
}

/* Texte sur plusieurs lignes ; renvoie le nombre de lignes. */
static int draw_wrapped(int x, int y, int w, int lh, unsigned col, const char *text)
{
    char line[96];
    int n = 0, lines = 0;
    const char *p = text;
    while (*p) {
        const char *word = p;
        while (*p && *p != ' ') p++;
        int wl = (int)(p - word);
        char trial[192];
        snprintf(trial, sizeof trial, "%.*s%s%.*s", n, line, n ? " " : "", wl, word);
        if (n && render_text_width(trial, 1) > w) {
            render_text(x, y + lines * lh, 1, col, line);
            lines++;
            n = snprintf(line, sizeof line, "%.*s", wl, word);
        } else {
            n = snprintf(line, sizeof line, "%s", trial);
        }
        if (n >= (int)sizeof line) n = (int)sizeof line - 1;
        while (*p == ' ') p++;
    }
    if (n) { render_text(x, y + lines * lh, 1, col, line); lines++; }
    return lines;
}

static const char *comp_label(const Fixture *f, char *buf, int n)
{
    static const char *ko[3] = { "quart de finale", "demi-finale", "finale" };
    if (f->comp == COMP_LEAGUE) snprintf(buf, (size_t)n, "Championnat, journée %d/%d", f->round + 1, LEAGUE_ROUNDS);
    else if (f->comp == COMP_CUP) snprintf(buf, (size_t)n, "%s, %s", cup_names[udiv()], ko[f->round % 3]);
    else if (f->knockout) snprintf(buf, (size_t)n, "Coupe des nations, %s", ko[f->round % 3]);
    else snprintf(buf, (size_t)n, "Match amical de la sélection");
    return buf;
}

static const char *fixture_opp_name(const Fixture *f)
{
    static ClubData tmp;
    if (f->opp >= 0) return career.clubs[f->opp].name;
    career_national_club(&career, -1 - f->opp, &tmp);
    return tmp.name;
}

/* ---------- emplacements ---------- */

static int slot_base(void) { return open_mode == CAREER_TEAM ? 0 : CAREER_SLOTS; }

static void scan_slots(void)
{
    for (int i = 0; i < CAREER_SLOTS; i++) {
        slot_used[i] = save_load_career(slot_base() + i, &career) == SAVE_OK && career.mode == open_mode;
        slot_info[i][0][0] = slot_info[i][1][0] = 0;
        if (!slot_used[i]) continue;
        const ClubData *c = uclub();
        if (career.mode == CAREER_PLAYER) {
            const PlayerData *a = &c->squad[career.avatar];
            snprintf(slot_info[i][0], 64, "%s (%d) - %s", a->name, player_overall(a), c->name);
        } else {
            snprintf(slot_info[i][0], 64, "%s", c->name);
        }
        snprintf(slot_info[i][1], 64, "Saison %d, %s%s", career.season + 1, tier_names[udiv()],
                 career.phase == PHASE_RETIRED ? " (retraité)" : "");
    }
}

void career_open(int mode)
{
    open_mode = mode;
    scan_slots();
    confirm_action = -1;
    go(SCREEN_CAREER_MENU);
    cursor = 0;
}

static int pick_count(void) { return DIV_CLUBS + custom.count; }
static const ClubData *pick_club(int i) { return i < DIV_CLUBS ? &db[i] : &custom.clubs[i - DIV_CLUBS]; }

static void after_creation(void)
{
    csave();
    go(SCREEN_CAREER_HUB);
    cursor = 0;
}

static void avatar_done(const PlayerData *p)
{
    career_new_player(&career, p, options.exhibition.difficulty, ++seed_counter * 2654435761u);
    after_creation();
    ctoast("Vous signez au %s", uclub()->name);
}

static void avatar_cancel(void) { career_open(open_mode); }

static void new_career(int slot)
{
    career_slot = slot_base() + slot;
    if (open_mode == CAREER_TEAM) { pick = 0; go(SCREEN_CAREER_PICK); }
    else editor_open_avatar(avatar_done, avatar_cancel);
}

static void update_menu(const InputState *in)
{
    cursor = clampi(cursor, 0, CAREER_SLOTS);
    int prev = cursor;
    menu_move(in, CAREER_SLOTS + 1);
    if (cursor != prev) confirm_action = -1;
    if (in->back) { go(SCREEN_MAIN); cursor = open_mode == CAREER_TEAM ? MAIN_TEAM_CAREER : MAIN_PLAYER_CAREER; return; }
    if (cursor == CAREER_SLOTS) {
        if (in->confirm) { sfx(SFX_MENU_OK); go(SCREEN_MAIN); cursor = open_mode == CAREER_TEAM ? MAIN_TEAM_CAREER : MAIN_PLAYER_CAREER; }
        return;
    }
    int s = cursor;
    if (in->confirm) {
        sfx(SFX_MENU_OK);
        if (!slot_used[s]) { new_career(s); return; }
        career_slot = slot_base() + s;
        if (save_load_career(career_slot, &career) != SAVE_OK) { toast(TR(S_SAVE_ERROR)); return; }
        go(career.phase == PHASE_RETIRED ? SCREEN_CAREER_LEGEND : SCREEN_CAREER_HUB);
        cursor = 0;
        return;
    }
    if ((in->triangle || in->square) && slot_used[s]) {
        int kind = in->triangle ? 1 : 2;
        if (confirm_action == s && confirm_kind == kind) {
            confirm_action = -1;
            if (kind == 1) { new_career(s); return; }
            save_delete_career(slot_base() + s);
            scan_slots();
            toast("Carrière effacée");
        } else {
            confirm_action = s;
            confirm_kind = kind;
            toast(kind == 1 ? "Triangle encore : la carrière sera remplacée" : "Carré encore : la carrière sera effacée");
        }
    }
}

static void draw_menu(void)
{
    char buf[64];
    draw_window(40, 30, 400, 206, TR(open_mode == CAREER_TEAM ? S_TEAM_CAREER : S_PLAYER_CAREER));
    render_text_centered(58, 1, GREY, open_mode == CAREER_TEAM ? "Menez un club du quartier au sommet de l'Afrique."
                                                               : "Créez votre joueur et devenez une légende.");
    for (int i = 0; i < CAREER_SLOTS; i++) {
        int y = 78 + i * 38, sel = i == cursor;
        if (sel) draw_select(56, y - 4, 368, 34);
        snprintf(buf, sizeof buf, "Emplacement %d", i + 1);
        render_text(64, y, 1, sel ? ACCENT : DIM, buf);
        if (slot_used[i]) {
            render_text(160, y, 1, WHITE, slot_info[i][0]);
            render_text(160, y + 13, 1, GREY, slot_info[i][1]);
        } else {
            render_text(160, y, 1, GREY, "Libre : nouvelle carrière");
        }
    }
    int y = 78 + CAREER_SLOTS * 38;
    if (cursor == CAREER_SLOTS) draw_select(56, y - 4, 368, 16);
    render_text(64, y, 1, cursor == CAREER_SLOTS ? ACCENT : WHITE, TR(S_BACK));
    draw_help("X : jouer   Triangle : nouvelle   Carré : effacer   Rond : retour");
}

/* ---------- choix du club ---------- */

static void update_pick(const InputState *in)
{
    if (in->left) { pick = wrap(pick - 1, pick_count()); sfx(SFX_MENU_MOVE); }
    if (in->right) { pick = wrap(pick + 1, pick_count()); sfx(SFX_MENU_MOVE); }
    if (in->confirm || in->start) {
        sfx(SFX_MENU_OK);
        career_new_team(&career, pick_club(pick), options.exhibition.difficulty, ++seed_counter * 2654435761u);
        after_creation();
    }
    if (in->back) career_open(open_mode);
}

static void draw_pick(void)
{
    char buf[64];
    const ClubData *c = pick_club(pick);
    draw_panel(8, 8, 464, 252);
    draw_heading(14, TR(S_PICK_CLUB));
    draw_club_badge(c, 20, 36, 32);
    snprintf(buf, sizeof buf, "< %s >", c->name);
    render_text(60, 40, 1, WHITE, buf);
    snprintf(buf, sizeof buf, "%s, note %d%s", style_names[c->style], club_overall(c), c->custom ? ", club créé" : "");
    render_text(60, 54, 1, GREY, buf);
    render_rect(400, 40, 24, 24, render_rgb(kit_rgb(c->shirt_home)));
    render_rect(426, 40, 24, 24, render_rgb(kit_rgb(c->shirt_away)));
    for (int i = 0; i < SQUAD_SIZE; i++) {
        const PlayerData *p = &c->squad[i];
        snprintf(buf, sizeof buf, "%2d %-14.14s %.3s %2d", p->number, p->name, position_names[p->position], player_overall(p));
        render_text(20, 84 + i * 15 + (i >= STARTERS ? 6 : 0), 1, i < STARTERS ? WHITE : GREY, buf);
    }
    static const char *lines[] = {
        "Monde vivant : 40 clubs, 5 divisions.", "Départ en Ligue de quartier.", "Championnat + coupe chaque saison,",
        "2 montées, 2 descentes.", "Transferts, contrats, finances,", "installations, staff, jeunes.",
        "Le président fixe un objectif :", "ne le décevez pas !",
    };
    for (int i = 0; i < 8; i++) render_text(250, 84 + i * 14, 1, i == 6 || i == 7 ? ACCENT : GREY, lines[i]);
    draw_help("Gauche/Droite : club   X : commencer   Rond : retour");
}

/* ---------- lancement des matchs ---------- */

static int find_index(const uint8_t map[SQUAD_SIZE], int slot)
{
    for (int k = 0; k < SQUAD_SIZE; k++) if (map[k] == slot) return k;
    return -1;
}

static void filter_bench(TeamSetup *t, const uint8_t avail[SQUAD_SIZE])
{
    int n = 0;
    for (int i = 0; i < t->bench_count; i++) if (avail[t->bench[i]]) t->bench[n++] = t->bench[i];
    t->bench_count = n;
}

static void launch_match(void)
{
    Fixture f;
    if (!career_next_fixture(&career, &f)) return;
    cur_fix = f;
    MatchSettings s;
    settings_default(&s);
    s.team_size = 5;
    s.goal_type = GOAL_HANDBALL;
    s.surface = f.comp == COMP_INTL ? SURFACE_SYNTHETIC : tier_surface[udiv()];
    s.duration_min = options.exhibition.duration_min;
    s.difficulty = (Difficulty)career.difficulty;
    s.bounds = options.exhibition.bounds;
    s.fouls = 1;
    s.knockout = f.knockout;
    uint8_t omap[SQUAD_SIZE], oavail[SQUAD_SIZE];
    int av = -1;
    if (f.comp == COMP_INTL) {
        career_national_club(&career, -1, &m_me);
        career_national_club(&career, -1 - f.opp, &m_opp);
        for (int k = 0; k < SQUAD_SIZE; k++) { m_map[k] = (uint8_t)k; m_avail[k] = 1; oavail[k] = 1; }
        const PlayerData *a = &uclub()->squad[career.avatar];
        av = a->position == POS_GK ? 0 : a->position == POS_DEF ? 1 : a->position == POS_MID ? 3 : 4;
    } else {
        career_match_club(&career, career.club, &m_me, m_map, m_avail);
        career_match_club(&career, f.opp, &m_opp, omap, oavail);
        if (cplayer_mode()) av = find_index(m_map, career.avatar);
    }
    TeamSetup h, a;
    team_setup_from_club(&h, &m_me, 5, 1);
    team_setup_from_club(&a, &m_opp, 5, 1);
    filter_bench(&h, m_avail);
    filter_bench(&a, oavail);
    a.ai_subs = 1;
    a.away_kit = 1;
    h.ai_subs = cplayer_mode();
    h.mentality = cplayer_mode() ? 0 : (int)career.mentality - 1;
    h.formation = cplayer_mode() ? 0 : career.formation;
    if (!cplayer_mode()) {
        for (int t = 0; t < TAKER_COUNT; t++) {
            int k = career.takers[t] ? find_index(m_map, career.takers[t] - 1) : -1;
            h.takers[t] = k >= 0 && m_avail[k] ? k + 1 : 0;
        }
    }
    if (av >= 0) {
        h.traits[av] = career.traits;
        int found = 0;
        for (int k = 0; k < 5; k++) if (h.lineup[k] == av) found = 1;
        if (!found) {
            int repl = 4;
            for (int k = 1; k < 5; k++) if (m_me.squad[h.lineup[k]].position == m_me.squad[av].position) repl = k;
            for (int b = 0; b < h.bench_count; b++) if (h.bench[b] == av) h.bench[b] = h.lineup[repl];
            h.lineup[repl] = av;
        }
    }
    start_game(&s, &h, &a, CTX_CAREER);
    {
        char tb[40], tt[56];
        comp_label(&f, tb, sizeof tb);
        if (f.comp != COMP_INTL && career.cs[career.club].rival % WORLD_CLUBS == f.opp) snprintf(tt, sizeof tt, "Derby - %s", tb);
        else snprintf(tt, sizeof tt, "%s", tb);
        tv_set_title(tt);
    }
    m_live = 1;
    drill_active = 0;
    m_first_half[0] = m_first_half[1] = 0;
    if (av >= 0) {
        game.lock_human = 1;
        for (int k = 0; k < game.team_size; k++) if (game.players[k].squad_index == av) game.human = k;
    }
    if (f.avatar_sub) {
        int g1, g2;
        career_simulate(&career.seed, &m_me, &m_opp, &g1, &g2);
        m_first_half[0] = g1 / 2 + (g1 & 1 && (career.seed & 1));
        m_first_half[1] = g2 / 2 + (g2 & 1 && (career.seed & 2));
        game.score[0] = m_first_half[0];
        game.score[1] = m_first_half[1];
        game.time_left *= 0.5f;
        match_begin_second_half(&game);
        game.events &= ~(EV_HALFTIME | EV_KICKOFF);
        ctoast("Vous entrez à la mi-temps : %d - %d", game.score[0], game.score[1]);
    }
}

static void remember_fixture(void)
{
    last_fix = cur_fix;
    last_opp_world = cur_fix.opp;
    snprintf(last_opp_name, sizeof last_opp_name, "%s", fixture_opp_name(&cur_fix));
}

static void simulate_week(void)
{
    if (!career_next_fixture(&career, &cur_fix)) return;
    remember_fixture();
    career_simulate_match(&career, &last_rep, last_ev, &last_nev);
    for (int k = 0; k < SQUAD_SIZE; k++) last_slot_map[k] = k;
    career_play_week(&career, &last_rep, &last_ws);
    last_simulated = 1;
    csave();
    go(SCREEN_CAREER_POSTMATCH);
    cursor = 0;
}

void career_match_finished(void)
{
    if (drill_active) { drill_finished(); return; }
    if (!m_live) return;
    m_live = 0;
    remember_fixture();
    MatchReport *r = &last_rep;
    memset(r, 0, sizeof *r);
    r->gf = game.score[0];
    r->ga = game.score[1];
    r->winner = match_winner(&game);
    r->pens = game.shootout;
    r->motm = -1;
    float best = 0.0f;
    for (int k = 0; k < SQUAD_SIZE; k++) {
        int slot = m_map[k];
        last_slot_map[k] = slot;
        const PlayerStats *st = &game.teams[0].stats[k];
        r->played[slot] = game.teams[0].played[k];
        r->goals[slot] = st->goals;
        r->assists[slot] = st->assists;
        r->cards[slot] = st->cards;
        r->red[slot] = st->reds;
        r->tackles[slot] = st->tackles;
        r->passes_ok[slot] = st->passes_ok;
        r->shots_on[slot] = st->shots_on;
        r->saves[slot] = st->saves;
        r->rating[slot] = game.teams[0].played[k] ? match_rating(&game, 0, k) : 0.0f;
        if (r->played[slot] && r->rating[slot] > best) { best = r->rating[slot]; r->motm = slot; }
    }
    last_nev = 0;
    last_simulated = 0;
    career_play_week(&career, r, &last_ws);
    csave();
}

void career_after_result(void)
{
    if (drill_active) { drill_active = 0; go(SCREEN_CAREER_TRAINING); cursor = 0; return; }
    go(SCREEN_CAREER_POSTMATCH);
    cursor = 0;
}

void career_forfeit(void)
{
    if (drill_active) { drill_active = 0; go(SCREEN_CAREER_TRAINING); cursor = 0; return; }
    if (!m_live) { go(SCREEN_CAREER_HUB); return; }
    m_live = 0;
    remember_fixture();
    memset(&last_rep, 0, sizeof last_rep);
    last_rep.gf = 0;
    last_rep.ga = 3;
    last_rep.winner = 1;
    last_rep.motm = -1;
    last_nev = 0;
    last_simulated = 0;
    career_play_week(&career, &last_rep, &last_ws);
    csave();
    go(SCREEN_CAREER_POSTMATCH);
    cursor = 0;
}

int career_in_drill(void) { return drill_active; }

/* ---------- mi-temps (10.0) ---------- */
static int ht_cursor, ht_done;

int career_ht_mode(void)
{
    if (match_ctx != CTX_CAREER || drill_active || game.human < 0) return 0;
    return cplayer_mode() ? 2 : 1;
}

void career_ht_reset(void) { ht_cursor = 0; ht_done = 0; }

static int ht_team(void) { return game.human >= 0 ? game.players[game.human].team : 0; }

int career_ht_update(const InputState *in)
{
    int mode = career_ht_mode();
    if (mode == 0 || ht_done) return 1;
    if (mode == 2) {
        if (in->confirm || in->back) { sfx(SFX_MENU_OK); ht_done = 1; return 1; }
        return 0;
    }
    if (in->up) { ht_cursor = (ht_cursor + HT_TALK_COUNT - 1) % HT_TALK_COUNT; sfx(SFX_MENU_MOVE); }
    if (in->down) { ht_cursor = (ht_cursor + 1) % HT_TALK_COUNT; sfx(SFX_MENU_MOVE); }
    if (in->back) { ht_done = 1; return 1; }   /* pas de causerie */
    if (!in->confirm) return 0;
    sfx(SFX_MENU_OK);
    int t = ht_team();
    const char *re = NULL;
    int e = career_halftime_effect(&career, game.score[t] - game.score[1 - t], ht_cursor, &re);
    static const int attrs[6] = { ATTR_PASS, ATTR_CONTROL, ATTR_SHOT, ATTR_ACCURACY, ATTR_DEFENSE, ATTR_TECHNIQUE };
    for (int i = 0; i < game.num_players; i++) {
        Player *p = &game.players[i];
        if (p->team != t) continue;
        for (int a = 0; a < 6; a++)
            p->data.attr[attrs[a]] = (uint8_t)clampi(p->data.attr[attrs[a]] + 2 * e, 1, 99);
    }
    ctoast("%s", re ? re : "");
    ht_done = 1;
    return 1;
}

void career_ht_draw(int x, int y, int w, int h)
{
    int mode = career_ht_mode();
    if (mode == 0) return;
    ui_grad(x, y, w, h, RGBA(6, 10, 28, 225), RGBA(2, 4, 12, 235));
    render_rect(x, y, w, 2, ACCENT);
    if (mode == 2) {
        int s = game.human;
        const Player *p = &game.players[s];
        float r = match_rating(&game, p->team, p->squad_index);
        char buf[48];
        render_text(x + 8, y + 8, 1, ACCENT, "Vestiaire");
        snprintf(buf, sizeof buf, "Votre note : %.1f", r);
        render_text(x + 8, y + 24, 1, WHITE, buf);
        const char *line = career_halftime_coach(r, 1);
        /* deux lignes : le guillemet ouvre la seconde */
        const char *q = strchr(line, ':');
        if (q && q[1]) {
            render_text(x + 8, y + 42, 1, GREY, "Le coach :");
            render_text(x + 8, y + 56, 1, WHITE, q + 2);
        } else render_text(x + 8, y + 42, 1, WHITE, line);
        return;
    }
    render_text(x + 8, y + 6, 1, ACCENT, "Causerie de mi-temps");
    for (int i = 0; i < HT_TALK_COUNT; i++) {
        int yy = y + 22 + i * 14;
        if (i == ht_cursor) draw_select(x + 4, yy - 3, w - 8, 13);
        render_text(x + 10, yy, 1, i == ht_cursor ? ACCENT : GREY, ht_talk_names[i]);
    }
    render_text(x + 8, y + h - 14, 1, DIM, ht_talk_desc[ht_cursor]);
}

void career_tactics_changed(int mentality, int style)
{
    if (cplayer_mode() || drill_active) return;
    career.mentality = (uint8_t)clampi(mentality + 1, 0, 2);
    career.clubs[career.club].style = (uint8_t)clampi(style, 0, STYLE_COUNT - 1);
}

/* ---------- tableau de bord ---------- */

typedef enum {
    H_NEXT, H_SEASON_END, H_INBOX, H_TABLE, H_SQUAD, H_TACTICS, H_MARKET, H_OFFERS, H_CLUB, H_SCOUT, H_TRAINING,
    H_PROGRESS, H_AMBITION, H_SHOP, H_HISTORY, H_RETIRE, H_QUIT, H_COUNT
} HubItem;
static HubItem hub_items[H_COUNT];
static int hub_count;

static void build_hub(void)
{
    hub_count = 0;
    if (career.phase == PHASE_SACKED) {
        hub_items[hub_count++] = H_OFFERS;
    } else {
        hub_items[hub_count++] = career.phase == PHASE_SEASON_END ? H_SEASON_END : H_NEXT;
    }
    hub_items[hub_count++] = H_INBOX;
    hub_items[hub_count++] = H_TABLE;
    if (career.phase != PHASE_SACKED) {
        hub_items[hub_count++] = H_SQUAD;
        if (!cplayer_mode()) {
            hub_items[hub_count++] = H_TACTICS;
            hub_items[hub_count++] = H_MARKET;
            hub_items[hub_count++] = H_OFFERS;
            hub_items[hub_count++] = H_CLUB;
            hub_items[hub_count++] = H_SCOUT;
            hub_items[hub_count++] = H_TRAINING;
        } else {
            hub_items[hub_count++] = H_PROGRESS;
            hub_items[hub_count++] = H_AMBITION;
            hub_items[hub_count++] = H_TRAINING;
            hub_items[hub_count++] = H_SHOP;
            hub_items[hub_count++] = H_OFFERS;
        }
    }
    hub_items[hub_count++] = H_HISTORY;
    if (career_can_retire(&career)) hub_items[hub_count++] = H_RETIRE;
    hub_items[hub_count++] = H_QUIT;
}

int career_hub_count(void) { build_hub(); return hub_count; }

static const char *hub_label(HubItem h)
{
    static char buf[6][40];
    static int k = 0;
    k = (k + 1) % 6;
    switch (h) {
    case H_NEXT:       return career.phase == PHASE_INTL ? "Match de la sélection" : "Prochain match";
    case H_SEASON_END: return "Bilan de la saison";
    case H_INBOX: {
        int u = career_unread(&career);
        if (u) { snprintf(buf[k], sizeof buf[k], "Messages (%d)", u); return buf[k]; }
        return "Messages";
    }
    case H_TABLE:      return "Classements";
    case H_SQUAD:      return cplayer_mode() ? "Mon club" : TR(S_SQUAD);
    case H_TACTICS:    return "Tactique";
    case H_MARKET:     return career_window_open(&career) ? "Transferts (ouvert)" : "Transferts";
    case H_OFFERS:
        if (career.offer_count) { snprintf(buf[k], sizeof buf[k], "Offres (%d)", career.offer_count); return buf[k]; }
        return career.phase == PHASE_SACKED ? "Offres d'emploi" : "Offres";
    case H_CLUB:       return "Club et finances";
    case H_SCOUT:      return "Recrutement, jeunes";
    case H_TRAINING:   return TR(S_TRAINING);
    case H_PROGRESS:
        if (career.attr_points) { snprintf(buf[k], sizeof buf[k], "%s (%d pts)", TR(S_PROGRESSION), career.attr_points); return buf[k]; }
        return TR(S_PROGRESSION);
    case H_AMBITION:   return career_ambition_open(&career) ? "Ambitions et coach (!)" : "Ambitions et coach";
    case H_SHOP:       return "Boutique";
    case H_HISTORY:    return "Palmarès";
    case H_RETIRE:     return "Prendre sa retraite";
    default:           return TR(S_SAVE_QUIT);
    }
}

/* Ceremonie du trophee avant le bilan, une fois par saison gagnee (titre, coupe ou coupe des nations). */
static int trophy_season = -1;

static void to_season_end(void) { go(SCREEN_CAREER_SEASON_END); cursor = 0; }

static void open_season_end(void)
{
    const SeasonRecord *r = career.history_count ? &career.history[career.history_count - 1] : NULL;
    int league = career.cs[career.club].last_pos == 1, cup = r && r->cup == 3, intl = r && r->intl == 2;
    if (!options.tv || trophy_season == career.season || !(league || cup || intl)) { to_season_end(); return; }
    trophy_season = career.season;
    char sub[64];
    if (intl) {
        static ClubData nat;
        career_national_club(&career, -1, &nat);
        snprintf(sub, sizeof sub, "%s - Coupe des nations, saison %d", nat.name, career.season + 1);
        tv_trophy_open(&nat, 1, "CHAMPIONS D'AFRIQUE !", sub, to_season_end);
        return;
    }
    static ClubData me;
    uint8_t map[SQUAD_SIZE], avail[SQUAD_SIZE];
    career_match_club(&career, career.club, &me, map, avail);
    if (league && cup) snprintf(sub, sizeof sub, "%s - %s et %s, saison %d", me.name, tier_names[udiv()], cup_names[udiv()], career.season + 1);
    else if (league) snprintf(sub, sizeof sub, "%s - %s, saison %d", me.name, tier_names[udiv()], career.season + 1);
    else snprintf(sub, sizeof sub, "%s - %s, saison %d", me.name, cup_names[udiv()], career.season + 1);
    tv_trophy_open(&me, league ? 2 : 1, league && cup ? "LE DOUBLÉ !" : league ? "CHAMPIONS !" : "VAINQUEURS DE LA COUPE !",
                   sub, to_season_end);
}

static void hub_select(HubItem h)
{
    retire_confirm = h == H_RETIRE ? retire_confirm : 0;
    switch (h) {
    case H_NEXT:       go(SCREEN_CAREER_PREMATCH); cursor = 0; break;
    case H_SEASON_END: open_season_end(); break;
    case H_INBOX:      go(SCREEN_CAREER_INBOX); cursor = 0; list_scroll = 0; career_inbox_read(&career, 0); break;
    case H_TABLE:      go(SCREEN_CAREER_TABLE); table_tab = 0; table_div = udiv(); break;
    case H_SQUAD:      go(SCREEN_CAREER_SQUAD); cursor = 0; sub_cursor = -1; break;
    case H_TACTICS:    go(SCREEN_CAREER_TACTICS); cursor = 0; sub_cursor = 0; break;
    case H_MARKET:     market_open(); break;
    case H_OFFERS:     go(SCREEN_CAREER_OFFERS); cursor = 0; break;
    case H_CLUB:       go(SCREEN_CAREER_CLUB); cursor = 0; break;
    case H_SCOUT:      go(SCREEN_CAREER_SCOUT); cursor = 0; sub_cursor = -1; break;
    case H_TRAINING:   go(SCREEN_CAREER_TRAINING); cursor = 0; sub_cursor = -1; break;
    case H_PROGRESS:   go(SCREEN_CAREER_PROGRESS); cursor = 0; break;
    case H_SHOP:       go(SCREEN_CAREER_SHOP); cursor = 0; break;
    case H_AMBITION:   go(SCREEN_CAREER_AMBITION); cursor = 0; break;
    case H_HISTORY:    go(SCREEN_CAREER_HISTORY); history_tab = 0; list_scroll = 0; break;
    case H_RETIRE:
        if (!retire_confirm) { retire_confirm = 1; toast("X encore : vous raccrochez les crampons"); break; }
        retire_confirm = 0;
        career_retire(&career);
        csave();
        go(SCREEN_CAREER_LEGEND);
        cursor = 0;
        break;
    default:
        csave();
        go(SCREEN_MAIN);
        cursor = cplayer_mode() ? MAIN_PLAYER_CAREER : MAIN_TEAM_CAREER;
        break;
    }
}

static void update_hub(const InputState *in)
{
    EventView ev;
    if (career.phase == PHASE_RETIRED) { go(SCREEN_CAREER_LEGEND); cursor = 0; return; }
    if (career_event_view(&career, &ev)) { go(SCREEN_CAREER_EVENT); cursor = 0; return; }
    build_hub();
    cursor = clampi(cursor, 0, hub_count - 1);
    int prev = cursor;
    menu_move(in, hub_count);
    if (cursor != prev) retire_confirm = 0;
    if (in->confirm) { sfx(SFX_MENU_OK); hub_select(hub_items[cursor]); }
    else if (in->back) {
        csave();
        go(SCREEN_MAIN);
        cursor = cplayer_mode() ? MAIN_PLAYER_CAREER : MAIN_TEAM_CAREER;
    }
}

static void draw_hub(void)
{
    char buf[80], m[32];
    const ClubData *c = uclub();
    build_hub();
    draw_panel(8, 8, 464, 252);
    draw_club_badge(c, 18, 14, 26);
    render_text(52, 14, 2, WHITE, c->name);
    snprintf(buf, sizeof buf, "%s - saison %d - semaine %d/%d", tier_names[udiv()], career.season + 1,
             career.week < SEASON_WEEKS ? career.week + 1 : SEASON_WEEKS, SEASON_WEEKS);
    render_text(52, 32, 1, ACCENT, buf);

    const char *items[H_COUNT] = { 0 };
    for (int i = 0; i < hub_count; i++) items[i] = hub_label(hub_items[i]);
    render_rect(14, 46, 170, 1, ui_alpha(ACCENT, 120));
    draw_side_list(items, hub_count, 22, 54, 160, 14, cursor);

    /* colonne d'informations */
    int x = 198, y = 54;
    render_rect(190, 46, 1, 196, ui_alpha(WHITE, 40));
    Fixture f;
    if (career.phase == PHASE_SACKED) {
        render_text(x, y, 1, BAD, "Vous êtes sans club.");
        render_text(x, y + 14, 1, GREY, "Choisissez une offre d'emploi.");
        y += 34;
    } else if (career.phase == PHASE_SEASON_END) {
        render_text(x, y, 1, ACCENT, "Saison terminée !");
        snprintf(buf, sizeof buf, "Classement final : %de", career.cs[career.club].last_pos);
        render_text(x, y + 14, 1, WHITE, buf);
        y += 34;
    } else if (career_next_fixture(&career, &f)) {
        render_text(x, y, 1, DIM, comp_label(&f, buf, sizeof buf));
        snprintf(buf, sizeof buf, "%s %s", f.home ? "contre" : "chez", fixture_opp_name(&f));
        render_text(x, y + 12, 1, WHITE, buf);
        if (f.derby) render_text(x + 200, y, 1, BAD, "DERBY");
        y += 30;
    }
    if (career.phase != PHASE_SACKED) {
        int pos = career_league_position(&career, career.club);
        const ClubState *s = &career.cs[career.club];
        snprintf(buf, sizeof buf, "%de du championnat, %d pts (%d m)", pos, s->pts, s->played);
        render_text(x, y, 1, GREY, buf);
        draw_form5(x + 200, y - 1, s->form5);
        y += 14;
    }
    if (!cplayer_mode()) {
        snprintf(buf, sizeof buf, "Budget : %s", money_str(career.money, m, sizeof m));
        render_text(x, y, 1, career.money < 0 ? BAD : WHITE, buf);
        snprintf(buf, sizeof buf, "Objectif : %s", career_objective(&career));
        render_text(x, y + 13, 1, GREY, buf);
        render_text(x, y + 28, 1, DIM, "Président");
        draw_bar(x + 70, y + 29, 90, 7, career.president / 100.0f, career.president >= 50 ? GOOD : career.president >= 25 ? ACCENT : BAD);
        render_text(x, y + 41, 1, DIM, "Supporters");
        draw_bar(x + 70, y + 42, 90, 7, career.fans / 100.0f, TEAL);
        render_text(x, y + 54, 1, DIM, "Cohésion");
        draw_bar(x + 70, y + 55, 90, 7, career.cohesion / 100.0f, ACCENT);
        snprintf(buf, sizeof buf, "Note de l'équipe : %d   Masse salariale : %d F/sem", club_overall(c),
                 career_weekly_wages(&career));
        render_text(x, y + 70, 1, GREY, buf);
    } else {
        const PlayerData *a = &c->squad[career.avatar];
        const PlayerCareer *pc = &career.pc[career.club][career.avatar];
        snprintf(buf, sizeof buf, "%s (%d)  %s", a->name, player_overall(a), status_names[career.status]);
        render_text(x, y, 1, ACCENT, buf);
        snprintf(buf, sizeof buf, "Saison : %d m  %d b  %d pd  moy %.1f", pc->s_matches, pc->s_goals, pc->s_assists,
                 career_avg_rating(pc));
        render_text(x, y + 13, 1, WHITE, buf);
        render_text(x, y + 28, 1, DIM, "Entraîneur");
        draw_bar(x + 70, y + 29, 90, 7, career.coach / 100.0f, career.coach >= 50 ? GOOD : career.coach >= 25 ? ACCENT : BAD);
        render_text(x, y + 41, 1, DIM, "Popularité");
        draw_bar(x + 70, y + 42, 90, 7, career.popularity / 100.0f, TEAL);
        snprintf(buf, sizeof buf, "%s  XP %d  Contrat %d an%s", money_str(career.money, m, sizeof m), career.xp,
                 pc->contract, pc->contract > 1 ? "s" : "");
        render_text(x, y + 55, 1, GREY, buf);
        if (career.phase == PHASE_SEASON) {
            for (int i = 0; i < 2; i++) {
                if (career.obj_kind[i] == OBJ_NONE) continue;
                career_objective_text(career.obj_kind[i], career.obj_value[i], m, sizeof m);
                snprintf(buf, sizeof buf, "Objectif : %s", m);
                render_text(x, y + 70 + i * 12, 1, GOOD, buf);
            }
        }
    }
    /* dernier message */
    const Message *msg = career_inbox_at(&career, 0);
    if (msg) {
        render_rect(196, 214, 268, 1, ui_alpha(WHITE, 40));
        char line[64];
        snprintf(line, sizeof line, "%.46s%s", msg->text, strlen(msg->text) > 46 ? "..." : "");
        render_text(x, 220, 1, msg->read ? DIM : WHITE, line);
    }
    draw_help(TR(S_HELP_MENU));
}

/* ---------- avant-match ---------- */

/* avant-match du manager (9.0) : causerie et rapport d'observation */
static int pm_report = 0;
enum { PM_TALK, PM_REPORT, PM_PLAY, PM_SIM, PM_BACK, PM_COUNT };

static int manager_prematch(const Fixture *f) { return !cplayer_mode() && f->comp != COMP_INTL; }

static void update_prematch(const InputState *in)
{
    Fixture f;
    if (!career_next_fixture(&career, &f)) { go(SCREEN_CAREER_HUB); return; }
    if (manager_prematch(&f)) {
        if (pm_report) {
            if (in->confirm || in->back) { pm_report = 0; sfx(SFX_MENU_MOVE); }
            return;
        }
        menu_move(in, PM_COUNT);
        if (in->back) { go(SCREEN_CAREER_HUB); cursor = 0; return; }
        if (cursor == PM_TALK && (in->left || in->right)) {
            int t = career_talk(&career) + (in->right ? 1 : -1);
            career_set_talk(&career, &f, (t + TALK_COUNT) % TALK_COUNT);
            sfx(SFX_MENU_MOVE);
            return;
        }
        if (!in->confirm) return;
        sfx(SFX_MENU_OK);
        switch (cursor) {
        case PM_TALK: career_set_talk(&career, &f, (career_talk(&career) + 1) % TALK_COUNT); break;
        case PM_REPORT: pm_report = 1; break;
        case PM_PLAY: launch_match(); break;
        case PM_SIM: simulate_week(); break;
        default: go(SCREEN_CAREER_HUB); cursor = 0; break;
        }
        return;
    }
    int can_play = !(cplayer_mode() && f.avatar_out);
    int n = can_play ? 3 : 2;
    menu_move(in, n);
    if (in->back) { go(SCREEN_CAREER_HUB); cursor = 0; return; }
    if (!in->confirm) return;
    sfx(SFX_MENU_OK);
    int item = can_play ? cursor : cursor + 1;
    if (item == 0) launch_match();
    else if (item == 1) simulate_week();
    else { go(SCREEN_CAREER_HUB); cursor = 0; }
}

static void draw_side(const ClubData *c, int x, int pos, uint16_t form5, int ov)
{
    char buf[48];
    draw_club_badge(c, x + 56, 56, 40);
    int w = render_text_width(c->name, 1);
    render_text(x + 76 - w / 2, 104, 1, WHITE, c->name);
    snprintf(buf, sizeof buf, "Note %d", ov);
    w = render_text_width(buf, 1);
    render_text(x + 76 - w / 2, 118, 1, GREY, buf);
    if (pos) {
        snprintf(buf, sizeof buf, "%de", pos);
        w = render_text_width(buf, 1);
        render_text(x + 76 - w / 2, 130, 1, GREY, buf);
    }
    if (form5) draw_form5(x + 46, 144, form5);
}

static void draw_scout_report(const Fixture *f)
{
    static const char *const lines3[3] = { "l'attaque", "le milieu", "la défense" };
    static const char *const pos_names[POS_COUNT] = { "gardien", "défenseur", "milieu", "attaquant" };
    char buf[112];
    ScoutReport r;
    career_scout_report(&career, f, &r);
    render_rect(0, 0, SCR_WIDTH, SCR_HEIGHT, RGBA(4, 8, 18, 230));
    draw_window(24, 18, 432, 236, "Rapport d'observation");
    const ClubData *op = &career.clubs[f->opp];
    draw_club_badge(op, 52, 52, 28);
    render_text(84, 42, 1, WHITE, op->name);
    snprintf(buf, sizeof buf, "Note %d contre %d pour vous", r.opp_ov, r.my_ov);
    render_text(84, 56, 1, r.opp_ov > r.my_ov ? BAD : r.opp_ov < r.my_ov ? GOOD : GREY, buf);
    int y = 82;
    if (r.form_n) snprintf(buf, sizeof buf, "Forme : %d points sur les %d derniers matchs", r.form_pts, r.form_n);
    else snprintf(buf, sizeof buf, "Forme : pas encore de match cette saison");
    render_text(40, y, 1, GREY, buf); y += 15;
    snprintf(buf, sizeof buf, "Style : %s", style_names[r.opp_style]);
    render_text(40, y, 1, GREY, buf); y += 15;
    if (r.key_name[0]) {
        snprintf(buf, sizeof buf, "Joueur clé : %s (%s, %d)", r.key_name, pos_names[r.key_pos % POS_COUNT], r.key_ov);
        render_text(40, y, 1, ACCENT, buf); y += 15;
    }
    snprintf(buf, sizeof buf, "Point fort : %s   Point faible : %s", lines3[r.strength], lines3[r.weakness]);
    render_text(40, y, 1, GREY, buf); y += 15;
    if (r.opp_missing) {
        snprintf(buf, sizeof buf, "%d joueur%s absent%s chez eux", r.opp_missing, r.opp_missing > 1 ? "s" : "",
                 r.opp_missing > 1 ? "s" : "");
        render_text(40, y, 1, GOOD, buf); y += 15;
    }
    y += 6;
    render_rect(40, y, 400, 1, ui_alpha(WHITE, 60));
    y += 8;
    snprintf(buf, sizeof buf, "Lecture tactique : %s contre %s", style_names[r.my_style], style_names[r.opp_style]);
    render_text(40, y, 1, r.matchup > 0 ? GOOD : r.matchup < 0 ? BAD : WHITE, buf); y += 15;
    render_text(40, y, 1, WHITE, r.advice); y += 15;
    if (r.matchup <= 0 && r.counter != STYLE_BALANCED) {
        snprintf(buf, sizeof buf, "Le style %s contre le leur (réglable dans Tactique).", style_names[r.counter]);
        render_text(40, y, 1, DIM, buf);
    }
    draw_help("X / Rond : fermer");
}

static void draw_manager_prematch(const Fixture *f)
{
    char buf[96];
    snprintf(buf, sizeof buf, "%s, %s, %s", formation_names[career.formation], mentality_names[career.mentality],
             style_names[uclub()->style]);
    int out = 0;
    for (int k = 0; k < SQUAD_SIZE; k++) out += !career_slot_available(&career, k);
    if (out) {
        size_t l = strlen(buf);
        snprintf(buf + l, sizeof buf - l, "  -  %d absent%s", out, out > 1 ? "s" : "");
    }
    if (cursor == PM_TALK && career_talk(&career)) render_text_centered(158, 1, DIM, talk_desc[career_talk(&career)]);
    else render_text_centered(158, 1, out ? BAD : GREY, buf);
    /* causerie : effet annonce par l'adjoint, d'apres son experience du groupe */
    int talk = career_talk(&career);
    const char *re;
    int e = career_talk_effect(&career, &re);
    static const char *items[PM_COUNT];
    static char talk_item[48];
    snprintf(talk_item, sizeof talk_item, cursor == PM_TALK ? "Causerie : < %s >" : "Causerie : %s", talk_names[talk]);
    items[PM_TALK] = talk_item;
    items[PM_REPORT] = "Rapport d'observation";
    items[PM_PLAY] = "Jouer le match";
    items[PM_SIM] = "Simuler";
    items[PM_BACK] = "Retour";
    draw_menu_list(items, PM_COUNT, 176, 220, 14);
    if (talk) {
        snprintf(buf, sizeof buf, "Adjoint : %s", re);
        render_text_centered(176 + PM_COUNT * 14 + 2, 1, e > 0 ? GOOD : e < 0 ? BAD : DIM, buf);
    } else if (cursor == PM_TALK) {
        render_text_centered(176 + PM_COUNT * 14 + 2, 1, DIM, "Gauche/Droite : choisir le discours d'avant-match");
    }
    if (pm_report) draw_scout_report(f);
    else draw_help("X : valider   G/D : causerie   Rond : retour");
}

static void draw_prematch(void)
{
    char buf[80], o[48];
    Fixture f;
    if (!career_next_fixture(&career, &f)) return;
    draw_window(16, 10, 448, 248, comp_label(&f, buf, sizeof buf));
    ClubData me, op;
    if (f.comp == COMP_INTL) {
        career_national_club(&career, -1, &me);
        career_national_club(&career, -1 - f.opp, &op);
        draw_side(&me, 40, 0, 0, club_overall(&me));
        draw_side(&op, 288, 0, 0, club_overall(&op));
    } else {
        const ClubData *u = uclub(), *p = &career.clubs[f.opp];
        draw_side(u, 40, career_league_position(&career, career.club), career.cs[career.club].form5, club_overall(u));
        draw_side(p, 288, career_league_position(&career, f.opp), career.cs[f.opp].form5, club_overall(p));
    }
    render_text_centered(80, 3, ACCENT, "VS");
    render_text_centered(110, 1, GREY, f.home ? "à domicile" : "à l'extérieur");
    if (f.derby) {
        render_rect(170, 124, 140, 14, ui_alpha(BAD, 160));
        render_text_centered(127, 1, WHITE, "DERBY ! Ambiance électrique");
    }
    if (f.knockout) render_text_centered(142, 1, DIM, "Élimination directe");
    int y = 162;
    if (cplayer_mode()) {
        if (f.avatar_out) {
            render_text_centered(y, 1, BAD, "Vous êtes indisponible : le match sera simulé.");
            y += 14;
        } else if (f.avatar_sub) {
            render_text_centered(y, 1, ACCENT, "Sur le banc : vous entrez à la mi-temps.");
            y += 14;
        }
        if (f.comp != COMP_INTL) {
            for (int i = 0; i < 2; i++) {
                if (career.obj_kind[i] == OBJ_NONE) continue;
                career_objective_text(career.obj_kind[i], career.obj_value[i], o, sizeof o);
                snprintf(buf, sizeof buf, "Objectif %d : %s", i + 1, o);
                render_text_centered(y, 1, GOOD, buf);
                y += 12;
            }
        }
    } else if (manager_prematch(&f)) {
        draw_manager_prematch(&f);
        return;
    } else {
        int out = 0;
        for (int k = 0; k < SQUAD_SIZE; k++) out += !career_slot_available(&career, k);
        snprintf(buf, sizeof buf, "%s, %s, %s%s", formation_names[career.formation], mentality_names[career.mentality],
                 style_names[uclub()->style], out ? "" : "");
        render_text_centered(y, 1, GREY, buf);
        if (out) {
            snprintf(buf, sizeof buf, "%d joueur%s indisponible%s", out, out > 1 ? "s" : "", out > 1 ? "s" : "");
            render_text_centered(y + 12, 1, BAD, buf);
        }
    }
    static const char *items3[3] = { "Jouer le match", "Simuler", "Retour" };
    static const char *items2[2] = { "Simuler", "Retour" };
    int can_play = !(cplayer_mode() && f.avatar_out);
    draw_menu_list(can_play ? items3 : items2, can_play ? 3 : 2, 200, 200, 15);
    draw_help("X : valider   Rond : retour");
}

/* ---------- apres-match ---------- */

/* conference de presse d'apres-match (9.1) */
static PressConf press;
static int press_done;
static char press_out[96];

static void update_postmatch(const InputState *in)
{
    if (in->confirm || in->back || in->start) {
        sfx(SFX_MENU_OK);
        cursor = 0;
        press_done = 0;
        press_out[0] = 0;
        if (career_press_begin(&career, &last_rep, &last_fix, last_opp_name, &press)) go(SCREEN_CAREER_PRESS);
        else go(SCREEN_CAREER_HUB);
    }
}

static void update_press(const InputState *in)
{
    if (press_done) {
        if (in->confirm || in->back || in->start) { sfx(SFX_MENU_OK); csave(); go(SCREEN_CAREER_HUB); cursor = 0; }
        return;
    }
    if (in->back) { sfx(SFX_MENU_MOVE); go(SCREEN_CAREER_HUB); cursor = 0; return; }   /* pas de commentaire */
    cursor = clampi(cursor, 0, PRESS_TONES - 1);
    menu_move(in, PRESS_TONES);
    if (in->confirm) {
        sfx(SFX_MENU_OK);
        career_press_answer(&career, &press, cursor, press_out, sizeof press_out);
        press_done = 1;
    }
}

static void draw_press(void)
{
    static const char *const tone_hint[PRESS_TONES] = {
        "collectif : rassure le groupe", "confiant : plaît au public, engage", "critique : secoue, divise" };
    draw_window(16, 10, 448, 248, "Conférence de presse");
    /* micros et journaliste */
    for (int k = 0; k < 5; k++) {
        int x = 196 + k * 18;
        render_rect(x, 40, 3, 16, RGBA(40, 40, 46, 255));
        render_rect(x - 3, 34, 9, 8, k % 2 ? ACCENT : RGBA(200, 60, 50, 255));
    }
    render_text(36, 64, 1, GREY, career.mode == CAREER_PLAYER ? "Un journaliste vous interpelle en zone mixte :" : "Un journaliste lève la main :");
    render_text(36, 80, 1, WHITE, press.question);
    if (press.note[0]) render_text(36, 96, 1, ACCENT, press.note);
    for (int i = 0; i < PRESS_TONES; i++) {
        int y = 118 + i * 30;
        int sel = i == cursor;
        if (sel) draw_select(30, y - 4, 420, 26);
        render_text(40, y, 1, sel ? ACCENT : GREY, press_tone_names[i]);
        render_text(140, y, 1, (press_done && !sel) ? DIM : WHITE, press.answers[i] ? press.answers[i] : "");
        render_text(140, y + 11, 1, DIM, tone_hint[i]);
    }
    if (press_done) {
        render_text_centered(214, 1, WHITE, press_out);
        draw_help("X : continuer");
    } else {
        draw_help("Haut/Bas : ton   X : répondre   Rond : pas de commentaire");
    }
}

static const char *slot_name(int slot)
{
    if (last_fix.comp == COMP_INTL) {
        static ClubData nat;
        career_national_club(&career, -1, &nat);
        return nat.squad[slot % SQUAD_SIZE].name;
    }
    return uclub()->squad[slot % SQUAD_SIZE].name;
}

static void draw_postmatch(void)
{
    char buf[80], o[48];
    const MatchReport *r = &last_rep;
    const WeekSummary *ws = &last_ws;
    const char *title = r->winner == 0 ? TR(S_WIN) : r->winner == 1 ? TR(S_LOSS) : TR(S_DRAW);
    draw_window(16, 10, 448, 248, last_simulated ? "Match simulé" : "Après-match");
    render_text_centered(34, 2, r->winner == 0 ? GOOD : r->winner == 1 ? BAD : WHITE, title);
    snprintf(buf, sizeof buf, "%s %d - %d %s%s", last_fix.comp == COMP_INTL ? nation_names[0] : uclub()->name, r->gf, r->ga,
             last_opp_name, r->pens ? " (t.a.b.)" : "");
    render_text_centered(54, 1, WHITE, buf);
    int y = 70;
    if (last_simulated && last_nev) {
        for (int i = 0; i < last_nev && i < 6; i++) {
            const SimEvent *e = &last_ev[i];
            const char *nm = e->team == 0 ? slot_name(e->slot)
                           : last_opp_world >= 0 ? career.clubs[last_opp_world].squad[e->slot % SQUAD_SIZE].name : last_opp_name;
            snprintf(buf, sizeof buf, "%2d'  %s %s", e->minute, e->kind == 0 ? "But :" : e->kind == 1 ? "Carton :" : "Blessure :", nm);
            render_text(40 + (i % 2) * 210, y + (i / 2) * 12, 1, e->team == 0 ? (e->kind == 0 ? GOOD : ACCENT) : GREY, buf);
        }
        y += 40;
    } else if (r->motm >= 0) {
        snprintf(buf, sizeof buf, "%s : %s (%.1f)", TR(S_MAN_OF_MATCH), slot_name(r->motm), r->rating[r->motm]);
        render_text_centered(y, 1, GOOD, buf);
        y += 16;
    }
    if (cplayer_mode() && last_fix.comp != COMP_INTL) {
        int s = career.avatar;
        if (r->played[s]) {
            snprintf(buf, sizeof buf, "Votre note : %.1f   %d but%s, %d passe%s déc.", r->rating[s], r->goals[s],
                     r->goals[s] > 1 ? "s" : "", r->assists[s], r->assists[s] > 1 ? "s" : "");
            render_text(40, y, 1, ACCENT, buf);
            y += 13;
        } else {
            render_text(40, y, 1, BAD, "Vous n'avez pas joué.");
            y += 13;
        }
        for (int i = 0; i < 2; i++) {
            if (!ws->obj_done[i]) continue;
            career_objective_text(career.obj_kind[i] ? 0 : 0, 0, o, sizeof o);
            snprintf(buf, sizeof buf, "Objectif %d : %s", i + 1, ws->obj_done[i] > 0 ? "réussi (+25 XP)" : "manqué");
            render_text(40, y, 1, ws->obj_done[i] > 0 ? GOOD : BAD, buf);
            y += 12;
        }
        snprintf(buf, sizeof buf, "+%d XP%s   Confiance de l'entraîneur %+d (%s)", ws->xp_gain,
                 ws->points_gain ? "" : "", ws->coach_delta, status_names[career.status]);
        render_text(40, y, 1, WHITE, buf);
        y += 12;
        if (ws->points_gain) {
            snprintf(buf, sizeof buf, "+%d points d'attribut à répartir (Progression)", ws->points_gain);
            render_text(40, y, 1, GOOD, buf);
            y += 12;
        }
    } else if (cplayer_mode()) {
        snprintf(buf, sizeof buf, "Sélections : %d   Buts en sélection : %d", career.caps, career.intl_goals);
        render_text(40, y, 1, ACCENT, buf);
        y += 13;
    } else {
        snprintf(buf, sizeof buf, "%de du championnat, %d pts", career_league_position(&career, career.club),
                 career.cs[career.club].pts);
        render_text(40, y, 1, WHITE, buf);
        y += 13;
        /* notes de l'equipe */
        int line = 0;
        for (int k = 0; k < SQUAD_SIZE && line < 6; k++) {
            if (!r->played[k]) continue;
            const PlayerData *p = &uclub()->squad[k];
            snprintf(buf, sizeof buf, "%-14.14s %.1f%s", p->name, r->rating[k], r->goals[k] ? " (but)" : "");
            render_text(40 + (line % 2) * 210, y + (line / 2) * 12, 1, r->rating[k] >= 7.0f ? GOOD : r->rating[k] < 5.5f ? BAD : GREY, buf);
            line++;
        }
        y += 38;
    }
    for (int i = 0; i < ws->n_injured; i++) {
        snprintf(buf, sizeof buf, "Blessure : %s, %d sem.", uclub()->squad[ws->injured[i] % SQUAD_SIZE].name,
                 ws->injured_weeks[i]);
        render_text(40, y, 1, BAD, buf);
        y += 12;
    }
    if (ws->new_messages) {
        snprintf(buf, sizeof buf, "%d nouveau%s message%s", ws->new_messages, ws->new_messages > 1 ? "x" : "",
                 ws->new_messages > 1 ? "s" : "");
        render_text(40, y, 1, TEAL, buf);
    }
    if (career.phase != PHASE_SEASON && last_fix.comp != COMP_INTL)
        render_text_centered(214, 1, ACCENT, "La saison est terminée : place au bilan !");
    else if (career.phase == PHASE_SEASON_END && last_fix.comp == COMP_INTL)
        render_text_centered(214, 1, ACCENT, "Fin de la coupe des nations.");
    static const char *items[1];
    items[0] = TR(S_CONTINUE);
    draw_menu_list(items, 1, 232, 200, 15);
}

/* ---------- classements ---------- */

static void update_table(const InputState *in)
{
    if (in->left) { table_tab = wrap(table_tab - 1, 4); sfx(SFX_MENU_MOVE); }
    if (in->right) { table_tab = wrap(table_tab + 1, 4); sfx(SFX_MENU_MOVE); }
    if (in->up) { table_div = clampi(table_div + 1, 0, DIVISIONS - 1); sfx(SFX_MENU_MOVE); }
    if (in->down) { table_div = clampi(table_div - 1, 0, DIVISIONS - 1); sfx(SFX_MENU_MOVE); }
    if (in->back || in->confirm) { go(SCREEN_CAREER_HUB); cursor = 0; }
}

static void draw_tabs(const char *const *names, int n, int sel, int y)
{
    int x = 24;
    for (int i = 0; i < n; i++) {
        int w = render_text_width(names[i], 1) + 16;
        if (i == sel) ui_slant(x, y - 3, w, 15, 4, ACCENT, ui_shade(ACCENT, -60));
        render_text(x + 8, y, 1, i == sel ? RGBA(0, 0, 0, 255) : GREY, names[i]);
        x += w + 6;
    }
}

static void draw_table(void)
{
    static const char *tabs[4] = { "Championnat", "Coupe", "Buteurs", "Résultats" };
    char buf[80];
    draw_panel(8, 8, 464, 252);
    draw_tabs(tabs, 4, table_tab, 16);
    if (table_tab == 0 || table_tab == 2) {
        snprintf(buf, sizeof buf, "%s (haut/bas : division)", tier_names[table_div]);
        render_text(24, 36, 1, ACCENT, buf);
    }
    if (table_tab == 0) {
        int order[DIV_CLUBS];
        career_division_table(&career, table_div, order);
        static const int cx[6] = { 222, 246, 270, 294, 330, 366 };
        static const char *ch[6] = { "J", "G", "N", "P", "+/-", "Pts" };
        render_text(48, 52, 1, DIM, "Club");
        for (int k = 0; k < 6; k++) textr(cx[k], 52, DIM, "%s", ch[k]);
        render_text(384, 52, 1, DIM, "Forme");
        for (int i = 0; i < DIV_CLUBS; i++) {
            const ClubState *s = &career.cs[order[i]];
            int y = 66 + i * 16;
            if (i < 2 && table_div < DIVISIONS - 1) render_rect(26, y - 3, 428, 14, RGBA(90, 230, 110, 36));
            if (i >= DIV_CLUBS - 2 && table_div > 0) render_rect(26, y - 3, 428, 14, RGBA(240, 80, 60, 36));
            unsigned col = order[i] == career.club ? ACCENT : WHITE;
            textr(42, y, col, "%d.", i + 1);
            draw_club_badge(&career.clubs[order[i]], 47, y - 1, 10);
            textf(62, y, col, "%.22s", career.clubs[order[i]].name);
            int v[6] = { s->played, s->won, s->drawn, s->lost, (int)s->gf - (int)s->ga, s->pts };
            for (int k = 0; k < 6; k++) textr(cx[k], y, k == 5 ? col : GREY, k == 4 ? "%+d" : "%d", v[k]);
            draw_form5(384, y, s->form5);
        }
        render_text(30, 200, 1, DIM, "Vert : montée   Rouge : descente");
    } else if (table_tab == 1) {
        render_text(24, 36, 1, ACCENT, cup_names[udiv()]);
        for (int i = 0; i < DIV_CLUBS; i++) {
            int w = career.cup_teams[i];
            int x = 30 + (i % 2) * 214, y = 56 + (i / 2) * 18;
            snprintf(buf, sizeof buf, "%-22.22s", career.clubs[w].name);
            render_text(x, y, 1, w == career.club ? ACCENT : career.cs[w].cup_alive ? WHITE : DIM, buf);
            if (!career.cs[w].cup_alive) render_rect(x, y + 3, 150, 1, DIM);
        }
        render_text(30, 136, 1, DIM, "Élimination directe : but en or puis tirs au but.");
    } else if (table_tab == 2) {
        uint16_t codes[10];
        int n = career_top_scorers(&career, table_div, codes, 10);
        render_text(48, 52, 1, DIM, "Joueur");
        render_text(190, 52, 1, DIM, "Club");
        textr(400, 52, DIM, "Buts");
        textr(440, 52, DIM, "PD");
        for (int i = 0; i < n; i++) {
            const PlayerData *p = career_player_c(&career, codes[i]);
            const PlayerCareer *pc = career_pcareer_c(&career, codes[i]);
            int club = codes[i] / SQUAD_SIZE, y = 66 + i * 14;
            unsigned col = club == career.club ? ACCENT : WHITE;
            textr(42, y, col, "%d.", i + 1);
            textf(48, y, col, "%.20s", p->name);
            textf(190, y, GREY, "%.24s", career.clubs[club].name);
            textr(400, y, col, "%d", pc->s_goals);
            textr(440, y, GREY, "%d", pc->s_assists);
        }
        if (!n) render_text(30, 70, 1, GREY, "Aucun but marqué pour l'instant.");
    } else {
        render_text(24, 36, 1, ACCENT, "Vos matchs de la saison");
        for (int i = 0; i < career.result_count; i++) {
            const MatchRecord *h = &career.results[i];
            snprintf(buf, sizeof buf, "%s %d - %d %s %s%s", h->comp == COMP_CUP ? "Coupe" : "Champ.", h->gf, h->ga,
                     h->home ? "contre" : "chez", career.clubs[h->opp].name,
                     h->pens == 1 ? " (tab gagnés)" : h->pens == 2 ? " (tab perdus)" : "");
            int win = h->gf > h->ga || h->pens == 1, loss = h->gf < h->ga || h->pens == 2;
            render_text(30, 56 + i * 14, 1, win ? GOOD : loss ? BAD : WHITE, buf);
        }
        if (!career.result_count) render_text(30, 60, 1, GREY, "Aucun match joué cette saison.");
    }
    draw_help("Gauche/Droite : onglet   Rond : retour");
}

/* ---------- messages ---------- */

static void update_inbox(const InputState *in)
{
    int n = career.inbox_count;
    if (n > 0) {
        int prev = cursor;
        menu_move(in, n);
        if (cursor != prev) career_inbox_read(&career, cursor);
    }
    if (in->back || in->confirm) { back_to_hub(); }
}

static void draw_inbox(void)
{
    static const char *kinds[MSG_KIND_COUNT] = { "Info", "Résultat", "Transfert", "Blessure", "Offre", "Trophée",
                                                 "Presse", "Agent", "Direction" };
    char buf[96];
    draw_window(8, 8, 464, 252, "Messages");
    int n = career.inbox_count;
    if (!n) { render_text(24, 40, 1, GREY, "Aucun message."); draw_help("Rond : retour"); return; }
    scroll_fit(cursor, n, 9);
    for (int i = list_scroll; i < n && i < list_scroll + 9; i++) {
        const Message *m = career_inbox_at(&career, i);
        int y = 36 + (i - list_scroll) * 15;
        if (i == cursor) draw_select(18, y - 3, 444, 14);
        snprintf(buf, sizeof buf, "S%d J%d", m->season + 1, m->week + 1);
        render_text(24, y, 1, DIM, buf);
        render_text(78, y, 1, m->kind == MSG_AWARD ? ACCENT : m->kind == MSG_INJURY ? BAD : TEAL,
                    kinds[m->kind % MSG_KIND_COUNT]);
        snprintf(buf, sizeof buf, "%.40s%s", m->text, strlen(m->text) > 40 ? "..." : "");
        render_text(150, y, 1, m->read ? GREY : WHITE, buf);
    }
    const Message *m = career_inbox_at(&career, cursor);
    render_rect(18, 176, 444, 1, ui_alpha(ACCENT, 120));
    if (m) draw_wrapped(24, 184, 432, 13, WHITE, m->text);
    draw_help("Haut/Bas : message   Rond : retour");
}

/* ---------- evenement ---------- */

static void update_event(const InputState *in)
{
    EventView v;
    if (!career_event_view(&career, &v)) { go(SCREEN_CAREER_HUB); cursor = 0; return; }
    menu_move(in, v.n_choices);
    if (in->confirm) {
        sfx(SFX_MENU_OK);
        career_event_choose(&career, cursor);
        csave();
        go(SCREEN_CAREER_HUB);
        cursor = 0;
    }
}

static void draw_event(void)
{
    EventView v;
    if (!career_event_view(&career, &v)) return;
    draw_window(40, 30, 400, 212, v.title);
    int lines = draw_wrapped(60, 64, 360, 14, WHITE, v.text);
    int y = 72 + lines * 14 + 10;
    for (int i = 0; i < v.n_choices; i++) {
        int yy = y + i * 18;
        if (i == cursor) draw_select(56, yy - 4, 368, 17);
        render_text(64, yy, 1, i == cursor ? ACCENT : WHITE, v.choices[i]);
    }
    draw_help("Haut/Bas : choix   X : décider");
}

/* ---------- fin de saison ---------- */

static void update_season_end(const InputState *in)
{
    int n = career.offer_count ? 3 : 2;
    menu_move(in, n);
    if (in->back) { go(SCREEN_CAREER_HUB); cursor = 0; return; }
    if (!in->confirm) return;
    sfx(SFX_MENU_OK);
    int item = career.offer_count ? cursor : (cursor == 0 ? 0 : 2);
    if (item == 0) {
        int div0 = udiv();
        career_new_season(&career);
        csave();
        if (career.phase == PHASE_RETIRED) { go(SCREEN_CAREER_LEGEND); cursor = 0; return; }
        if (udiv() > div0) ctoast("Montée en %s !", tier_names[udiv()]);
        else if (udiv() < div0) ctoast("Descente en %s", tier_names[udiv()]);
        else ctoast("Saison %d : %s", career.season + 1, tier_names[udiv()]);
        go(SCREEN_CAREER_HUB);
        cursor = 0;
    } else if (item == 1) {
        go(SCREEN_CAREER_OFFERS);
        cursor = 0;
    } else {
        go(SCREEN_CAREER_HUB);
        cursor = 0;
    }
}

static void draw_season_end(void)
{
    static const char *cup_res[4] = { "éliminé en quart", "éliminé en demi", "finaliste", "VAINQUEUR" };
    char buf[96], m[32];
    const SeasonRecord *h = career.history_count ? &career.history[career.history_count - 1] : NULL;
    snprintf(buf, sizeof buf, "Bilan de la saison %d", career.season + 1);
    draw_window(16, 10, 448, 248, buf);
    int pos = career.cs[career.club].last_pos, d = udiv();
    if (pos == 1) render_text_centered(34, 2, ACCENT, "CHAMPIONS !");
    else if (pos <= 2 && d < DIVISIONS - 1) render_text_centered(34, 2, GOOD, "PROMUS !");
    else if (pos >= DIV_CLUBS - 1 && d > 0) render_text_centered(34, 2, BAD, "Relégués...");
    else {
        snprintf(buf, sizeof buf, "%de place", pos);
        render_text_centered(34, 2, WHITE, buf);
    }
    int y = 58;
    snprintf(buf, sizeof buf, "%s : %de   %s : %s", tier_names[d], pos, cup_names[d], h ? cup_res[h->cup % 4] : "-");
    render_text_centered(y, 1, WHITE, buf);
    y += 16;
    int best, scorer, young;
    career_awards(&career, d, &best, &scorer, &young);
    const char *aw[3] = { "Meilleur joueur", "Meilleur buteur", "Révélation" };
    int codes[3] = { best, scorer, young };
    for (int i = 0; i < 3; i++) {
        if (codes[i] < 0) continue;
        const PlayerData *p = career_player_c(&career, codes[i]);
        int club = codes[i] / SQUAD_SIZE;
        snprintf(buf, sizeof buf, "%s : %s (%s)", aw[i], p->name, career.clubs[club].name);
        render_text(40, y, 1, club == career.club ? ACCENT : GREY, buf);
        y += 12;
    }
    y += 6;
    if (!cplayer_mode()) {
        int32_t in = career.ledger_in[0] + career.ledger_in[1] + career.ledger_in[2] + career.ledger_in[3];
        int32_t out = career.ledger_out[0] + career.ledger_out[1] + career.ledger_out[2];
        char a[24], b[24];
        snprintf(buf, sizeof buf, "Recettes %s   Dépenses %s   Budget %s", money_str(in, a, sizeof a),
                 money_str(out, b, sizeof b), money_str(career.money, m, sizeof m));
        render_text(40, y, 1, WHITE, buf);
        y += 13;
        snprintf(buf, sizeof buf, "Confiance du président : %d/100   Objectif : %s", career.president, career_objective(&career));
        render_text(40, y, 1, career.president >= 40 ? GOOD : BAD, buf);
        y += 13;
    } else if (h) {
        snprintf(buf, sizeof buf, "Votre saison : %d matchs, %d buts, %d passes, moyenne %.1f", h->matches, h->goals,
                 h->assists, h->matches ? h->rating_sum / 10.0f / h->matches : 0.0f);
        render_text(40, y, 1, WHITE, buf);
        y += 13;
        if (h->award) {
            snprintf(buf, sizeof buf, "Récompense : %s%s%s", h->award & 1 ? "meilleur joueur " : "",
                     h->award & 2 ? "meilleur buteur " : "", h->award & 4 ? "révélation" : "");
            render_text(40, y, 1, ACCENT, buf);
            y += 13;
        }
        if (h->intl) {
            render_text(40, y, 1, GOOD, h->intl == 2 ? "Champion d'Afrique avec la sélection !" : "Appelé en sélection nationale.");
            y += 13;
        }
        snprintf(buf, sizeof buf, "Statut : %s   Popularité : %d", status_names[career.status], career.popularity);
        render_text(40, y, 1, GREY, buf);
        y += 13;
    }
    if (career.offer_count) {
        snprintf(buf, sizeof buf, "%d offre%s en attente.", career.offer_count, career.offer_count > 1 ? "s" : "");
        render_text(40, y + 4, 1, TEAL, buf);
    }
    static const char *items3[3] = { "Saison suivante", "Voir les offres", "Retour" };
    static const char *items2[2] = { "Saison suivante", "Retour" };
    draw_menu_list(career.offer_count ? items3 : items2, career.offer_count ? 3 : 2, 200, 220, 15);
    draw_help("X : valider   Rond : retour");
}

/* ---------- palmares ---------- */

static void update_history(const InputState *in)
{
    if (in->left || in->right) { history_tab ^= 1; list_scroll = 0; sfx(SFX_MENU_MOVE); }
    int n = history_tab ? ACHIEVEMENT_COUNT / 2 : career.history_count;
    if (in->up && list_scroll > 0) list_scroll--;
    if (in->down && list_scroll < n - 8) list_scroll++;
    if (in->back || in->confirm) { go(career.phase == PHASE_RETIRED ? SCREEN_CAREER_LEGEND : SCREEN_CAREER_HUB); cursor = 0; }
}

static void draw_history(void)
{
    static const char *tabs[2] = { "Saisons", "Succès" };
    static const char *cup_s[4] = { "1/4", "1/2", "fin.", "VAIN." };
    char buf[96];
    draw_panel(8, 8, 464, 252);
    draw_tabs(tabs, 2, history_tab, 16);
    snprintf(buf, sizeof buf, "Championnats %d   Coupes %d   Coupe des nations %d   Récompenses %d", career.won_league,
             career.won_cup, career.won_intl, career.awards);
    render_text(24, 36, 1, ACCENT, buf);
    if (!history_tab) {
        render_text(24, 52, 1, DIM, "Saison");
        render_text(76, 52, 1, DIM, "Club");
        render_text(220, 52, 1, DIM, "Division");
        textr(392, 52, DIM, "Pl.");
        render_text(404, 52, 1, DIM, "Coupe");
        for (int i = list_scroll; i < career.history_count && i < list_scroll + 9; i++) {
            const SeasonRecord *h = &career.history[i];
            int y = 66 + (i - list_scroll) * 16;
            unsigned col = h->league_pos == 1 || h->cup == 3 ? ACCENT : WHITE;
            textr(56, y, col, "%d", h->season + 1);
            textf(76, y, col, "%.22s", career.clubs[h->club].name);
            textf(220, y, GREY, "%s", tier_names[h->division % DIVISIONS]);
            textr(392, y, col, "%de", h->league_pos);
            textf(404, y, h->cup == 3 ? ACCENT : GREY, "%s", cup_s[h->cup % 4]);
        }
        if (!career.history_count) render_text(24, 70, 1, GREY, "Aucune saison terminée.");
        if (cplayer_mode()) {
            snprintf(buf, sizeof buf, "Carrière : %d matchs, %d buts, %d passes, %d HdM, %d sélections",
                     career.c_matches, career.c_goals, career.c_assists, career.c_motm, career.caps);
            render_text(24, 216, 1, GREY, buf);
        }
    } else {
        int done = 0;
        for (int i = 0; i < ACHIEVEMENT_COUNT; i++) done += career_achievement_done(&career, i);
        snprintf(buf, sizeof buf, "Succès : %d / %d", done, ACHIEVEMENT_COUNT);
        render_text(24, 52, 1, WHITE, buf);
        for (int i = 0; i < ACHIEVEMENT_COUNT; i++) {
            int x = 24 + (i % 2) * 222, y = 68 + (i / 2) * 14;
            int ok = career_achievement_done(&career, i);
            render_rect(x, y + 1, 7, 7, ok ? GOOD : ui_alpha(WHITE, 50));
            render_text(x + 12, y, 1, ok ? WHITE : DIM, achievement_names[i]);
        }
    }
    draw_help("Gauche/Droite : onglet   Haut/Bas : défiler   Rond : retour");
}

/* ---------- retraite, legende ---------- */

static void update_legend(const InputState *in)
{
    menu_move(in, 3);
    if (in->back) { go(SCREEN_MAIN); cursor = MAIN_PLAYER_CAREER; return; }
    if (!in->confirm) return;
    sfx(SFX_MENU_OK);
    if (cursor == 0) {
        /* l'ancien joueur prend le banc de son dernier club : premier emplacement equipe libre */
        int dst = -1;
        static Career probe;
        for (int i = 0; i < CAREER_SLOTS && dst < 0; i++)
            if (save_load_career(i, &probe) != SAVE_OK || probe.mode != CAREER_TEAM) dst = i;
        if (dst < 0) { toast("Libérez un emplacement de carrière équipe"); return; }
        career_become_manager(&career);
        career_slot = dst;
        open_mode = CAREER_TEAM;
        csave();
        ctoast("Carrière équipe : emplacement %d", dst + 1);
        go(SCREEN_CAREER_HUB);
        cursor = 0;
    } else if (cursor == 1) {
        go(SCREEN_CAREER_HISTORY);
        history_tab = 0;
        list_scroll = 0;
    } else {
        go(SCREEN_MAIN);
        cursor = MAIN_PLAYER_CAREER;
    }
}

static void draw_legend(void)
{
    char buf[96];
    const PlayerData *a = &uclub()->squad[career.avatar];
    draw_window(30, 14, 420, 244, "Fin de carrière");
    render_text_centered(40, 2, ACCENT, a->name);
    render_text_centered(62, 1, WHITE, career_legend_title(&career));
    snprintf(buf, sizeof buf, "Score de légende : %d", career_legend_score(&career));
    render_text_centered(76, 1, GOOD, buf);
    snprintf(buf, sizeof buf, "%d saisons, %d matchs, %d buts, %d passes décisives", career.history_count, career.c_matches,
             career.c_goals, career.c_assists);
    render_text_centered(96, 1, GREY, buf);
    snprintf(buf, sizeof buf, "Moyenne %.1f, %d fois homme du match", career.c_matches ? career.c_rating_sum / 10.0f / career.c_matches : 0.0f,
             career.c_motm);
    render_text_centered(108, 1, GREY, buf);
    snprintf(buf, sizeof buf, "Titres : %d championnat%s, %d coupe%s, %d coupe%s des nations", career.won_league,
             career.won_league > 1 ? "s" : "", career.won_cup, career.won_cup > 1 ? "s" : "", career.won_intl,
             career.won_intl > 1 ? "s" : "");
    render_text_centered(120, 1, ACCENT, buf);
    snprintf(buf, sizeof buf, "%d sélections, %d buts en sélection, %d récompenses", career.caps, career.intl_goals, career.awards);
    render_text_centered(132, 1, GREY, buf);
    static const char *items[3] = { "Devenir entraîneur", "Palmarès", "Menu principal" };
    draw_menu_list(items, 3, 170, 240, 18);
    draw_help("X : valider   Rond : menu principal");
}

/* ---------- boucle ---------- */

void career_update(const InputState *in, float dt)
{
    switch (screen) {
    case SCREEN_CAREER_MENU:       update_menu(in); break;
    case SCREEN_CAREER_PICK:       update_pick(in); break;
    case SCREEN_CAREER_HUB:        update_hub(in); break;
    case SCREEN_CAREER_PREMATCH:   update_prematch(in); break;
    case SCREEN_CAREER_POSTMATCH:  update_postmatch(in); break;
    case SCREEN_CAREER_PRESS:      update_press(in); break;
    case SCREEN_CAREER_TABLE:      update_table(in); break;
    case SCREEN_CAREER_SQUAD:      squad_update(in); break;
    case SCREEN_CAREER_TACTICS:    tactics_update(in); break;
    case SCREEN_CAREER_MARKET:     market_update(in); break;
    case SCREEN_CAREER_OFFERS:     offers_update(in); break;
    case SCREEN_CAREER_CLUB:       club_update(in); break;
    case SCREEN_CAREER_SCOUT:      scout_update(in); break;
    case SCREEN_CAREER_TRAINING:   if (cplayer_mode()) drills_update(in); else training_update(in); break;
    case SCREEN_CAREER_PROGRESS:   progress_update(in); break;
    case SCREEN_CAREER_SHOP:       shop_update(in); break;
    case SCREEN_CAREER_INBOX:      update_inbox(in); break;
    case SCREEN_CAREER_EVENT:      update_event(in); break;
    case SCREEN_CAREER_SEASON_END: update_season_end(in); break;
    case SCREEN_CAREER_HISTORY:    update_history(in); break;
    case SCREEN_CAREER_TROPHY:     tv_trophy_update(in, dt); break;
    case SCREEN_CAREER_AMBITION:   ambition_update(in); break;
    case SCREEN_CAREER_LEGEND:     update_legend(in); break;
    default: break;
    }
}

void career_draw(float dt)
{
    if (screen == SCREEN_CAREER_TROPHY) { tv_trophy_draw(dt); return; }
    draw_backdrop(dt);
    switch (screen) {
    case SCREEN_CAREER_MENU:       draw_menu(); break;
    case SCREEN_CAREER_PICK:       draw_pick(); break;
    case SCREEN_CAREER_HUB:        draw_hub(); break;
    case SCREEN_CAREER_PREMATCH:   draw_prematch(); break;
    case SCREEN_CAREER_POSTMATCH:  draw_postmatch(); break;
    case SCREEN_CAREER_PRESS:      draw_press(); break;
    case SCREEN_CAREER_TABLE:      draw_table(); break;
    case SCREEN_CAREER_SQUAD:      squad_draw(); break;
    case SCREEN_CAREER_TACTICS:    tactics_draw(); break;
    case SCREEN_CAREER_MARKET:     market_draw(); break;
    case SCREEN_CAREER_OFFERS:     offers_draw(); break;
    case SCREEN_CAREER_CLUB:       club_draw(); break;
    case SCREEN_CAREER_SCOUT:      scout_draw(); break;
    case SCREEN_CAREER_TRAINING:   if (cplayer_mode()) drills_draw(); else training_draw(); break;
    case SCREEN_CAREER_PROGRESS:   progress_draw(); break;
    case SCREEN_CAREER_SHOP:       shop_draw(); break;
    case SCREEN_CAREER_INBOX:      draw_inbox(); break;
    case SCREEN_CAREER_EVENT:      draw_event(); break;
    case SCREEN_CAREER_SEASON_END: draw_season_end(); break;
    case SCREEN_CAREER_HISTORY:    draw_history(); break;
    case SCREEN_CAREER_AMBITION:   ambition_draw(); break;
    case SCREEN_CAREER_LEGEND:     draw_legend(); break;
    default: break;
    }
}
