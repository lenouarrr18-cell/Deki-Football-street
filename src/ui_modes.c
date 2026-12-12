/*
 * Modes de jeu (4.0) : match a deux sur la meme PSP (duo contre l'IA ou face a face), match ad hoc
 * entre deux PSP, tournoi de quartier, roi du terrain, defis du jour et matchs a theme.
 * La logique des modes est dans modes.c, le partage de la manette dans coop.c, le reseau dans net.c.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "ui_internal.h"
#include "coop.h"
#include "modes.h"
#include "netlink.h"

enum { MODE_DIVISIONS, MODE_LOCAL, MODE_NET, MODE_TOURNEY, MODE_KOTH, MODE_CHALLENGE, MODE_THEME, MODE_PENALTIES,
       MODE_TRAINING, MODE_CUP, MODE_RECORDS, MODE_COUNT };

static const char *const mode_names[MODE_COUNT] = {
    "Divisions", "Match à deux", "Ad hoc : deux PSP", "Tournoi de quartier", "Roi du terrain", "Défis du jour",
    "Match à thème", "Tirs au but", "Entraînement libre", "Coupe des clubs", "Palmarès et succès"
};
static const char *const mode_desc[MODE_COUNT][3] = {
    { "Grimpe de la division 10 à l'élite.", "Saisons de 10 matchs : montée,", "maintien ou descente. Sois le n°1 !" },
    { "Deux joueurs sur la même PSP :", "en duo contre l'IA ou face à face.", "J1 : stick + L   J2 : boutons + R" },
    { "Affronte un ami sur sa propre PSP", "en Wi-Fi local (ad hoc).", "Fonctionne aussi avec PPSSPP." },
    { "8 équipes, 2 poules de 4,", "demi-finales et finale.", "Ramène la coupe du quartier !" },
    { "Le gagnant reste sur le terrain.", "Les challengers sont de plus en", "plus forts : tiens le plus longtemps." },
    { "3 défis nouveaux chaque jour :", "remontada, large victoire,", "mur infranchissable..." },
    { "Sans gardien, buts de loin doublés,", "mort subite, ballon fou,", "pluie, poussière ou soirée." },
    { "Une séance de tirs au but", "directe : 5 tirs chacun,", "puis mort subite." },
    { "Le terrain pour toi : gestes,", "frappes et passes face à un", "gardien. Pas de chrono." },
    { "16 clubs de tous niveaux,", "élimination directe : tirs au but", "en cas d'égalité. Va au bout !" },
    { "Tes statistiques, 17 succès", "à débloquer et les récompenses :", "ballons, maillots, stade." },
};

static const char *const weather_names[WEATHER_COUNT] = { "Temps clair", "Pluie", "Vent de poussière", "Soirée" };

static int active_mode = -1;        /* mode du match en cours */
static int local_versus = 1;        /* match a deux : 0 duo contre l'IA, 1 face a face */
static CoopPad coop;
static int quit_dialog;

/* date du jour (main.c) */
static int today_day = 9470;        /* 2025-12-05 par defaut */
void ui_set_date(int year, int month, int day) { today_day = modes_day_number(year, month, day); }

/* ---------- reseau ---------- */
static NetSession ns;
static int net_on, net_host = 1, net_begun;
static float net_acc, net_status_t;
static InputState net_pending;
static ClubData net_clubs[2];
static char net_msg[64];

int modes_net_active(void) { return match_ctx == CTX_MODE && active_mode == MODE_NET && net_on; }

/* ---------- tournoi, roi du terrain, defis ---------- */
static Tourney tour;
static int tour_on, tour_club;
static MatchSettings tour_set;
static uint32_t tour_seed;
static int koth_streak, koth_over, koth_club;
static uint32_t koth_seed;
static Challenge challenges[CHALLENGES_PER_DAY];
static Cup cup;
static int cup_on;
static MatchSettings cup_set;
static uint32_t cup_seed;
static void ach_refresh(const MatchFacts *f);
static int ch_sel, ch_played = -1;
static char result_note[64];

/* ---------- reglages ---------- */
enum { R_VERSUS, R_ROLE, R_HOME, R_AWAY, R_FORMAT, R_GOALS, R_SURFACE, R_DURATION, R_DIFF, R_WEATHER,
       R_NOKEEPER, R_LONG, R_SUDDEN, R_CRAZY, R_START };
static const int rows_local[] = { R_VERSUS, R_HOME, R_AWAY, R_FORMAT, R_GOALS, R_SURFACE, R_DURATION, R_DIFF, R_WEATHER, R_START };
static const int rows_net[] = { R_ROLE, R_HOME, R_FORMAT, R_GOALS, R_SURFACE, R_DURATION, R_WEATHER, R_START };
static const int rows_tourney[] = { R_HOME, R_FORMAT, R_GOALS, R_SURFACE, R_DURATION, R_DIFF, R_START };
static const int rows_koth[] = { R_HOME, R_FORMAT, R_GOALS, R_SURFACE, R_START };
static const int rows_div[] = { R_HOME, R_FORMAT, R_GOALS, R_SURFACE, R_DURATION, R_START };
static const int rows_pens[] = { R_HOME, R_AWAY, R_DIFF, R_START };
static const int rows_train[] = { R_HOME, R_FORMAT, R_GOALS, R_SURFACE, R_START };
static const int rows_cup[] = { R_HOME, R_FORMAT, R_GOALS, R_SURFACE, R_DURATION, R_DIFF, R_START };
static const int rows_theme[] = { R_HOME, R_AWAY, R_FORMAT, R_GOALS, R_DURATION, R_DIFF, R_WEATHER,
                                  R_NOKEEPER, R_LONG, R_SUDDEN, R_CRAZY, R_START };
static int setup_mode;

static const int *setup_rows(int *n)
{
    switch (setup_mode) {
    case MODE_LOCAL:   *n = (int)(sizeof rows_local / sizeof rows_local[0]); return rows_local;
    case MODE_NET:     *n = (int)(sizeof rows_net / sizeof rows_net[0]); return rows_net;
    case MODE_TOURNEY: *n = (int)(sizeof rows_tourney / sizeof rows_tourney[0]); return rows_tourney;
    case MODE_KOTH:    *n = (int)(sizeof rows_koth / sizeof rows_koth[0]); return rows_koth;
    case MODE_DIVISIONS: *n = (int)(sizeof rows_div / sizeof rows_div[0]); return rows_div;
    case MODE_PENALTIES: *n = (int)(sizeof rows_pens / sizeof rows_pens[0]); return rows_pens;
    case MODE_TRAINING: *n = (int)(sizeof rows_train / sizeof rows_train[0]); return rows_train;
    case MODE_CUP:     *n = (int)(sizeof rows_cup / sizeof rows_cup[0]); return rows_cup;
    default:           *n = (int)(sizeof rows_theme / sizeof rows_theme[0]); return rows_theme;
    }
}

static const int durations[] = { 2, 3, 5, 8 };

/* Club du joueur : les modes avec simulation demandent un vrai club (pas l'equipe generique). */
static int real_club(int idx) { return idx < 0 ? 0 : idx; }

static void change_row(int row, int delta)
{
    MatchSettings *s = &options.exhibition;
    int n = club_index_count();
    int need_real = setup_mode == MODE_TOURNEY || setup_mode == MODE_KOTH || setup_mode == MODE_DIVISIONS ||
                    setup_mode == MODE_CUP;
    switch (row) {
    case R_VERSUS: local_versus = !local_versus; break;
    case R_ROLE:   net_host = !net_host; break;
    case R_HOME:
        options.home_club = wrap(options.home_club + 1 + delta, n) - 1;
        if (need_real && options.home_club < 0) options.home_club = delta > 0 ? 0 : n - 2;
        break;
    case R_AWAY:   options.away_club = wrap(options.away_club + 1 + delta, n) - 1; break;
    case R_FORMAT: s->team_size = MIN_TEAM_SIZE + wrap(s->team_size - MIN_TEAM_SIZE + delta, MAX_TEAM_SIZE - MIN_TEAM_SIZE + 1); break;
    case R_GOALS:  s->goal_type = (GoalType)wrap(s->goal_type + delta, 2); break;
    case R_SURFACE: s->surface = (Surface)wrap(s->surface + delta, SURFACE_COUNT); break;
    case R_DURATION: {
        int k = 1;
        for (int i = 0; i < 4; i++) if (durations[i] == s->duration_min) k = i;
        s->duration_min = durations[wrap(k + delta, 4)];
        break;
    }
    case R_DIFF:     s->difficulty = (Difficulty)wrap(s->difficulty + delta, DIFF_COUNT); break;
    case R_WEATHER:  s->weather = wrap(s->weather + delta, WEATHER_COUNT); break;
    case R_NOKEEPER: s->modifiers ^= MOD_NO_KEEPER; break;
    case R_LONG:     s->modifiers ^= MOD_LONG_DOUBLE; break;
    case R_SUDDEN:   s->modifiers ^= MOD_SUDDEN; break;
    case R_CRAZY:    s->modifiers ^= MOD_CRAZY_BALL; break;
    default: return;
    }
    sfx(SFX_MENU_MOVE);
}

static const char *club_name(int idx)
{
    const ClubData *c = club_by_index(idx);
    return c ? c->name : TR(S_GENERIC_TEAM);
}

static const char *row_label(int row)
{
    static const char *const labels[] = {
        "Formule", "Rôle", "Ton club", "Adversaire", "Format", "Buts", "Terrain", "Durée", "Difficulté", "Météo",
        "Sans gardien", "But de loin x2", "Mort subite", "Ballon fou", ""
    };
    if (row == R_HOME && setup_mode == MODE_LOCAL) return local_versus ? "Club du J1" : "Club du duo";
    if (row == R_AWAY && setup_mode == MODE_LOCAL) return local_versus ? "Club du J2" : "Adversaire (IA)";
    return labels[row];
}

static const char *row_value(int row, char *buf, int n)
{
    static const StrId surfaces[SURFACE_COUNT] = { S_SURF_CONCRETE, S_SURF_DIRT, S_SURF_SYNTH, S_SURF_URBAN };
    static const StrId diffs[DIFF_COUNT] = { S_EASY, S_NORMAL, S_HARD, S_LEGEND };
    const MatchSettings *s = &options.exhibition;
    switch (row) {
    case R_VERSUS:   return local_versus ? "Face à face (J1 contre J2)" : "Duo contre l'IA";
    case R_ROLE:     return net_host ? "Créer la partie" : "Rejoindre une partie";
    case R_HOME:     return club_name(options.home_club);
    case R_AWAY:     return club_name(options.away_club);
    case R_FORMAT:   snprintf(buf, n, "%d contre %d", s->team_size, s->team_size); return buf;
    case R_GOALS:    return TR(s->goal_type == GOAL_HANDBALL ? S_GOALS_HANDBALL : S_GOALS_SMALL);
    case R_SURFACE:  return TR(surfaces[s->surface]);
    case R_DURATION: snprintf(buf, n, "%d minutes", s->duration_min); return buf;
    case R_DIFF:     return TR(diffs[s->difficulty]);
    case R_WEATHER:  return weather_names[s->weather];
    case R_NOKEEPER: return s->modifiers & MOD_NO_KEEPER ? "Oui" : "Non";
    case R_LONG:     return s->modifiers & MOD_LONG_DOUBLE ? "Oui" : "Non";
    case R_SUDDEN:   return s->modifiers & MOD_SUDDEN ? "Oui" : "Non";
    case R_CRAZY:    return s->modifiers & MOD_CRAZY_BALL ? "Oui" : "Non";
    default:         return "";
    }
}

/* ---------- lancement des matchs ---------- */

static void setup_team(TeamSetup *t, const ClubData *club, const MatchSettings *s)
{
    int keeper = s->goal_type == GOAL_HANDBALL && !(s->modifiers & MOD_NO_KEEPER);
    team_setup_from_club(t, club, s->team_size, keeper);
}

static void launch(int mode, const MatchSettings *s, const ClubData *home, const ClubData *away, uint32_t seed)
{
    TeamSetup h, a;
    setup_team(&h, home, s);
    setup_team(&a, away, s);
    a.away_kit = home == away && home != NULL;
    a.ai_subs = mode != MODE_NET && !(mode == MODE_LOCAL && local_versus);
    h.ai_subs = mode == MODE_NET || mode == MODE_LOCAL;
    active_mode = mode;
    quit_dialog = 0;
    result_note[0] = 0;
    persist_options();
    start_game_seeded(s, &h, &a, CTX_MODE, seed);
    if (mode == MODE_LOCAL || mode == MODE_NET) {
        game.switch_mode = SWITCH_ASSISTED;     /* pas de bouton de changement a deux */
        game.assist_pass = game.assist_shot = 0; /* a deux et en ad hoc : memes regles des deux cotes */
        match_set_second_human(&game, mode == MODE_NET ? 1 : (local_versus ? 1 : 0));
        coop_reset(&coop);
    }
    static const char *const titles[MODE_COUNT] = {
        "Divisions", "Match à deux", "Match ad hoc", "Tournoi de quartier", "Roi du terrain", "Défi du jour",
        "Match à thème", "Tirs au but", "Entraînement", "Coupe des clubs", ""
    };
    tv_set_title(titles[mode]);
}

static void start_local(void)
{
    MatchSettings s = options.exhibition;
    s.knockout = 0;
    s.modifiers = 0;
    launch(MODE_LOCAL, &s, club_by_index(options.home_club), club_by_index(options.away_club), 0);
}

static void start_theme(void)
{
    MatchSettings s = options.exhibition;
    s.knockout = 0;
    launch(MODE_THEME, &s, club_by_index(options.home_club), club_by_index(options.away_club), 0);
}

/* clubs du tournoi : le club du joueur et 7 clubs de son niveau */
static void sim_clubs(void *ctx, int a, int b, int knockout, int *ga, int *gb)
{
    (void)ctx;
    career_simulate(&tour_seed, club_by_index(tour.clubs[a]), club_by_index(tour.clubs[b]), ga, gb);
    if (knockout && *ga == *gb) {
        tour_seed = tour_seed * 1664525u + 1013904223u;
        if ((tour_seed >> 16) & 1) (*ga)++; else (*gb)++;
    }
}

static void new_tourney(void)
{
    tour_club = real_club(options.home_club);
    const ClubData *me = club_by_index(tour_club);
    int tier = me ? me->tier : 0;
    if (tier > TIER_AFRICAN) tier = 0;
    int clubs[TOURNEY_TEAMS], n = 1;
    clubs[0] = tour_club;
    tour_seed = seed_counter * 7919u + 12345u;
    int start = (int)(tour_seed % 8u);
    for (int k = 0; k < 8 && n < TOURNEY_TEAMS; k++) {
        int idx = tier * 8 + (start + k) % 8;
        if (idx != tour_club) clubs[n++] = idx;
    }
    /* poules melangees : le joueur reste en tete de la poule A */
    for (int k = TOURNEY_TEAMS - 1; k > 1; k--) {
        tour_seed = tour_seed * 1664525u + 1013904223u;
        int j = 1 + (int)((tour_seed >> 8) % (uint32_t)k);
        int t = clubs[k]; clubs[k] = clubs[j]; clubs[j] = t;
    }
    tourney_new(&tour, clubs);
    tour_set = options.exhibition;
    tour_set.modifiers = 0;
    tour_set.weather = WEATHER_CLEAR;
    tour_on = 1;
}

static void play_tourney(void)
{
    int opp = tourney_opponent(&tour);
    if (opp < 0) return;
    MatchSettings s = tour_set;
    s.knockout = tourney_is_knockout(&tour);
    if (tour.phase == TP_FINAL) s.weather = WEATHER_EVENING;     /* la finale se joue en soiree */
    launch(MODE_TOURNEY, &s, club_by_index(tour.clubs[0]), club_by_index(tour.clubs[opp]), 0);
    static const char *const stage[] = { "Tournoi : 1re journée", "Tournoi : 2e journée", "Tournoi : 3e journée",
                                         "Tournoi : demi-finale", "Tournoi : FINALE" };
    tv_set_title(stage[tour.phase]);
}

static void koth_new_run(void)
{
    koth_streak = 0;
    koth_over = 0;
    koth_club = real_club(options.home_club);
    koth_seed = seed_counter * 2654435761u + 99u;
}

static int koth_opponent_club(void)
{
    KothChallenger c;
    koth_challenger(koth_streak, koth_seed, &c);
    int idx = c.tier * 8 + c.pick;
    if (idx == koth_club) idx = c.tier * 8 + (c.pick + 1) % 8;
    return idx;
}

static void play_koth(void)
{
    KothChallenger c;
    koth_challenger(koth_streak, koth_seed, &c);
    MatchSettings s = options.exhibition;
    s.duration_min = 2;
    s.knockout = 1;                 /* pas de nul : but en or puis tirs au but */
    s.modifiers = 0;
    s.difficulty = (Difficulty)c.difficulty;
    s.weather = koth_streak >= 6 ? WEATHER_EVENING : WEATHER_CLEAR;
    launch(MODE_KOTH, &s, club_by_index(koth_club), club_by_index(koth_opponent_club()), 0);
}

static void refresh_challenges(void)
{
    if (options.challenge_day != today_day) {
        options.challenge_day = today_day;
        options.challenge_done = 0;
    }
    for (int i = 0; i < CHALLENGES_PER_DAY; i++) challenge_generate(today_day, i, &challenges[i]);
}

static void play_challenge(int i)
{
    const Challenge *c = &challenges[i];
    ch_played = i;
    launch(MODE_CHALLENGE, &c->settings, club_by_index(c->home_tier * 8 + c->home_pick),
           club_by_index(c->away_tier * 8 + c->away_pick), 0);
    game.score[1] = c->start_deficit;
    game.max_deficit[0] = c->start_deficit;
    tv_set_title(c->title);
}

/* ---------- divisions (6.0) ---------- */

static char div_banner[64];
static unsigned int div_banner_col;

static void div_load(DivSeason *d)
{
    div_new_season(d, options.div_level);
    d->played = options.div_played;
    d->pts = options.div_pts;
    d->w = options.div_w; d->d = options.div_d; d->l = options.div_l;
    d->gf = options.div_gf; d->ga = options.div_ga;
}

static void div_store(const DivSeason *d)
{
    options.div_level = d->level;
    options.div_played = d->played;
    options.div_pts = d->pts;
    options.div_w = d->w; options.div_d = d->d; options.div_l = d->l;
    options.div_gf = d->gf; options.div_ga = d->ga;
}

static uint32_t div_seed(void) { return (uint32_t)options.div_seasons * 7919u + (uint32_t)options.div_club * 31u + 17u; }

static int div_view;     /* ecran des divisions : 0 saison, 1 classement, 2 buteurs et passeurs */

/* Les 9 rivaux de la division : les clubs du niveau, completes par le niveau voisin. */
static void div_rivals(int level, int out[DIV_RIVALS])
{
    DivSeason tmp;
    DivOpponent o;
    div_new_season(&tmp, level);
    div_opponent(&tmp, 0, &o);
    int n = 0;
    for (int k = 0; k < 8 && n < DIV_RIVALS; k++)
        if (o.tier * 8 + k != options.div_club) out[n++] = o.tier * 8 + k;
    int other = o.tier < TIER_COUNT - 1 && o.tier < 4 ? o.tier + 1 : o.tier - 1;
    for (int k = 0; k < 8 && n < DIV_RIVALS; k++)
        if (other * 8 + k != options.div_club) out[n++] = other * 8 + k;
}

/* Club adverse de la prochaine journee : un rival du classement (le leader pour le match decisif). */
static int div_opp_club(const DivOpponent *o)
{
    (void)o;
    int rivals[DIV_RIVALS];
    div_rivals(options.div_level, rivals);
    int r = div_round_rival(div_seed(), options.div_played, options.div_results);
    return rivals[(r - 1 + DIV_RIVALS) % DIV_RIVALS];
}

static void play_div(void)
{
    DivSeason d;
    DivOpponent o;
    div_load(&d);
    div_opponent(&d, div_seed(), &o);
    MatchSettings s = options.exhibition;
    s.knockout = 0;
    s.modifiers = 0;
    s.difficulty = (Difficulty)o.difficulty;
    uint32_t w = div_seed() + (uint32_t)d.played * 2246822519u;
    s.weather = o.rival ? WEATHER_EVENING : ((w >> 7) % 7u == 0 ? WEATHER_RAIN : (w >> 11) % 5u == 0 ? WEATHER_EVENING : WEATHER_CLEAR);
    div_banner[0] = 0;
    launch(MODE_DIVISIONS, &s, club_by_index(options.div_club), club_by_index(div_opp_club(&o)), 0);
    char t[48];
    if (o.rival) snprintf(t, sizeof t, "Division %d : MATCH DÉCISIF", d.level);
    else snprintf(t, sizeof t, "Division %d : journée %d / %d", d.level, d.played + 1, DIV_SEASON_MATCHES);
    tv_set_title(t);
}

/* Enregistre un resultat ; renvoie l'issue de la saison. */
static int div_apply_result(int gf, int ga)
{
    DivSeason d;
    div_load(&d);
    if (d.played >= DIV_SEASON_MATCHES) return div_outcome(&d);
    int slot = d.played;
    int out = div_record(&d, gf, ga);
    int code = gf > ga ? 1 : gf == ga ? 2 : 3;
    options.div_results = (options.div_results & ~(3 << (2 * slot))) | code << (2 * slot);
    div_store(&d);
    switch (out) {
    case DIV_PROMOTED:  snprintf(result_note, sizeof result_note, "PROMOTION EN DIVISION %d !", d.level - 1); break;
    case DIV_CHAMPION:  snprintf(result_note, sizeof result_note, "CHAMPION DE L'ÉLITE !"); break;
    case DIV_STAYED:    snprintf(result_note, sizeof result_note, "Maintien en division %d", d.level); break;
    case DIV_RELEGATED: snprintf(result_note, sizeof result_note, "Relégation en division %d...", d.level + 1); break;
    default:
        snprintf(result_note, sizeof result_note, "Division %d : %d pts en %d match%s (montée : %d)", d.level, d.pts,
                 d.played, d.played > 1 ? "s" : "", div_promote_pts(d.level));
        break;
    }
    persist_options();
    return out;
}

/* Fin de saison : nouvelle division, palmares, nouvelle saison. */
static void div_finish_season(int out)
{
    int lv = options.div_level;
    int next = div_next_level(lv, out);
    options.div_seasons++;
    if (out == DIV_CHAMPION) options.div_titles++;
    if (next < options.div_best) options.div_best = next;
    static const char *const fmt[] = { "", "Promus ! Bienvenue en division %d", "Maintien : on repart en division %d",
                                       "Relégués en division %d : il faut réagir", "Champions ! Défense du titre en division %d" };
    snprintf(div_banner, sizeof div_banner, fmt[out], next);
    div_banner_col = out == DIV_RELEGATED ? BAD : out == DIV_STAYED ? WHITE : GOOD;
    DivSeason d;
    div_new_season(&d, next);
    div_store(&d);
    options.div_results = 0;
    ach_refresh(NULL);
    persist_options();
}

static void div_trophy_done(void) { go(SCREEN_DIVISIONS); }

static void start_penalties(void)
{
    MatchSettings s = options.exhibition;
    s.goal_type = GOAL_HANDBALL;
    s.team_size = 5;
    s.modifiers = 0;
    s.knockout = 1;
    s.weather = WEATHER_EVENING;
    launch(MODE_PENALTIES, &s, club_by_index(options.home_club), club_by_index(options.away_club), 0);
    match_begin_shootout(&game);
    tv_cancel_intro();
}

static void start_training(void)
{
    MatchSettings s = options.exhibition;
    s.modifiers = 0;
    s.knockout = 0;
    s.fouls = 0;
    s.weather = WEATHER_CLEAR;
    int home = options.home_club;
    int away = home == 0 ? 1 : 0;
    launch(MODE_TRAINING, &s, club_by_index(home), club_by_index(away), 0);
    match_set_training(&game);
    tv_cancel_intro();
}

/* ---------- coupe des clubs (7.0) ---------- */

static void sim_cup(void *ctx, int a, int b, int knockout, int *ga, int *gb)
{
    (void)ctx;
    career_simulate(&cup_seed, club_by_index(cup.clubs[a]), club_by_index(cup.clubs[b]), ga, gb);
    if (knockout && *ga == *gb) {
        cup_seed = cup_seed * 1664525u + 1013904223u;
        if ((cup_seed >> 16) & 1) (*ga)++; else (*gb)++;
    }
}

static void new_cup(void)
{
    int me = real_club(options.home_club);
    int pool[DB_CLUBS], n = 0;
    cup_seed = seed_counter * 2246822519u + 4242u;
    for (int k = 0; k < DB_CLUBS; k++) if (k != me) pool[n++] = k;
    /* 15 adversaires tires au sort : 3 par niveau */
    int pick[CLUBCUP_TEAMS - 1], np = 0;
    for (int tier = 0; tier < 5 && np < CLUBCUP_TEAMS - 1; tier++) {
        int got = 0;
        for (int tries = 0; tries < 64 && got < 3; tries++) {
            cup_seed = cup_seed * 1664525u + 1013904223u;
            int k = tier * 8 + (int)((cup_seed >> 12) % 8u);
            int dup = k == me;
            for (int j = 0; j < np; j++) dup |= pick[j] == k;
            if (!dup) { pick[np++] = k; got++; }
        }
    }
    for (int k = 0; k < n && np < CLUBCUP_TEAMS - 1; k++) {
        int dup = 0;
        for (int j = 0; j < np; j++) dup |= pick[j] == pool[k];
        if (!dup) pick[np++] = pool[k];
    }
    /* tableau progressif : les plus faibles d'abord, les meilleurs dans l'autre moitie */
    for (int i = 1; i < np; i++)
        for (int j = i; j > 0 && pick[j] / 8 < pick[j - 1] / 8; j--) { int t = pick[j]; pick[j] = pick[j - 1]; pick[j - 1] = t; }
    int clubs[CLUBCUP_TEAMS];
    clubs[0] = me;
    for (int i = 0; i < CLUBCUP_TEAMS - 1; i++) clubs[i + 1] = pick[i];
    cup_new(&cup, clubs);
    cup_set = options.exhibition;
    cup_set.modifiers = 0;
    cup_set.weather = WEATHER_CLEAR;
    cup_on = 1;
}

static void play_cup(void)
{
    int opp = cup_opponent(&cup);
    if (opp < 0) return;
    MatchSettings s = cup_set;
    s.knockout = 1;
    s.difficulty = (Difficulty)cup_difficulty(cup.round, cup_set.difficulty);
    if (cup.round == CLUBCUP_FINAL) s.weather = WEATHER_EVENING;
    launch(MODE_CUP, &s, club_by_index(cup.clubs[0]), club_by_index(cup.clubs[opp]), 0);
    static const char *const stage[] = { "Coupe : huitièmes de finale", "Coupe : quarts de finale",
                                         "Coupe : demi-finale", "Coupe : FINALE" };
    tv_set_title(stage[cup.round]);
}

/* ---------- palmares et succes (7.0) ---------- */

static int rec_sel;

static void ach_refresh(const MatchFacts *f)
{
    Records r;
    r.matches = options.stat_matches;
    r.goals = options.stat_gf;
    r.div_best = options.div_best;
    r.div_titles = options.div_titles;
    r.cup_wins = options.cup_wins;
    r.tourney_wins = options.tourney_wins;
    r.koth_best = options.koth_best;
    r.stars = options.challenge_total;
    uint32_t before = options.achievements;
    uint32_t now = ach_update(before, f, &r);
    if (now == before) return;
    options.achievements = now;
    int first = -1, count = 0;
    for (int a = 0; a < ACH_COUNT; a++)
        if ((now >> a) & 1u && !((before >> a) & 1u)) { if (first < 0) first = a; count++; }
    static char buf[64];    /* toast() garde le pointeur */
    if (count > 1) snprintf(buf, sizeof buf, "Succès : %s (+%d)", ach_name(first), count - 1);
    else snprintf(buf, sizeof buf, "Succès débloqué : %s", ach_name(first));
    toast(buf);
    sfx(SFX_MENU_OK);
}

void records_match_end(int count_stats)
{
    if (game.human < 0) return;
    int t = game.players[game.human].team;
    int gf = game.score[t], ga = game.score[1 - t];
    int winner = match_winner(&game);
    MatchFacts f;
    memset(&f, 0, sizeof f);
    f.gf = gf;
    f.ga = ga;
    f.won = winner == t;
    f.legend = game.settings.difficulty == DIFF_LEGEND;
    for (int k = 0; k < SQUAD_SIZE; k++) f.hat_trick |= game.teams[t].stats[k].goals >= 3;
    f.acro = game.acro_goals[t] > 0;
    f.comeback = game.max_deficit[t] >= 2;
    f.shootout_won = game.shootout && f.won;
    if (count_stats) {
        options.stat_matches++;
        if (f.won) options.stat_w++;
        else if (winner < 0) options.stat_d++;
        else options.stat_l++;
        options.stat_gf += gf;
        options.stat_ga += ga;
        if (gf - ga > options.stat_best_win) options.stat_best_win = gf - ga;
    } else {
        /* tirs au but, entrainement : seule la seance de tirs au but compte */
        MatchFacts g;
        memset(&g, 0, sizeof g);
        g.shootout_won = f.shootout_won;
        f = g;
    }
    ach_refresh(&f);
    persist_options();
}

/* ---------- ad hoc ---------- */

static void net_stop(const char *why)
{
    if (net_begun) net_quit(&ns);
    netlink_stop();
    net_on = net_begun = 0;
    if (why) snprintf(net_msg, sizeof net_msg, "%s", why);
}

static void open_lobby(void)
{
    net_stop(NULL);
    net_msg[0] = 0;
    net_status_t = 0.0f;
    persist_options();
    if (netlink_start() != 0) snprintf(net_msg, sizeof net_msg, "Ad hoc indisponible sur cet appareil");
    go(SCREEN_NET_LOBBY);
}

static void lobby_update(const InputState *in, float dt)
{
    net_status_t += dt;
    if (in->back) { sfx(SFX_MENU_OK); net_stop(NULL); go(SCREEN_MODE_SETUP); return; }
    if (net_msg[0]) return;
    int st = netlink_poll();
    if (st == NL_ERROR) { net_stop("La connexion ad hoc a échoué"); return; }
    if (st != NL_CONNECTED) return;
    if (!net_begun) {
        NetHello h;
        memset(&h, 0, sizeof h);
        h.settings = options.exhibition;
        h.settings.knockout = 0;
        h.seed = ++seed_counter * 7919u + (uint32_t)(net_status_t * 1000.0f);
        const ClubData *mine = club_by_index(options.home_club);
        h.has_club = mine != NULL;
        if (mine) h.club = *mine;
        net_begin(&ns, netlink_transport(), net_host, &h);
        net_begun = 1;
    }
    net_service(&ns, dt);
    if (!net_ready(&ns)) return;
    /* les deux consoles ont les reglages : l'hote fixe le match, son club joue a domicile */
    const NetHello *host = net_host ? &ns.mine : &ns.theirs;
    const NetHello *guest = net_host ? &ns.theirs : &ns.mine;
    net_clubs[0] = host->club;
    net_clubs[1] = guest->club;
    MatchSettings s = host->settings;
    s.modifiers &= (1 << MOD_COUNT_BITS) - 1;
    if (s.team_size < MIN_TEAM_SIZE || s.team_size > MAX_TEAM_SIZE) s.team_size = 3;
    net_on = 1;
    net_acc = 0.0f;
    memset(&net_pending, 0, sizeof net_pending);
    launch(MODE_NET, &s, host->has_club ? &net_clubs[0] : NULL, guest->has_club ? &net_clubs[1] : NULL, host->seed);
}

/* ---------- pendant le match ---------- */

static int team_has_ball(const Match *m, int human)
{
    if (human < 0) return 0;
    int t = m->players[human].team;
    if (m->ball.controller >= 0) return m->players[m->ball.controller].team == t;
    if (m->ball.held_by >= 0) return m->players[m->ball.held_by].team == t;
    return 0;
}

int modes_match_input(const InputState *in)
{
    if (match_ctx != CTX_MODE) return 0;
    if (active_mode != MODE_NET) return 0;
    /* en reseau, Start ouvre la fenetre d'abandon : le match continue */
    if (quit_dialog) {
        if (in->confirm) {
            sfx(SFX_MENU_OK);
            net_stop("Tu as quitté le match");
            active_mode = -1;
            go(SCREEN_MODES);
            toast("Match ad hoc abandonné");
            return 1;
        }
        if (in->back || in->start) { quit_dialog = 0; sfx(SFX_MENU_MOVE); }
        return 0;
    }
    if (in->start) { quit_dialog = 1; sfx(SFX_MENU_OK); }
    return 0;
}

static void net_match_update(const InputState *in, float dt)
{
    const float step = 1.0f / 60.0f;
    InputState local = quit_dialog ? (InputState){ 0 } : *in;
    /* les appuis restent en attente jusqu'a leur envoi */
    net_pending.move_x = local.move_x; net_pending.move_z = local.move_z;
    net_pending.sprint = local.sprint; net_pending.shoot_held = local.shoot_held;
    net_pending.pass_held = local.pass_held; net_pending.lob_held = local.lob_held;
    net_pending.switch_held = local.switch_held;
    net_pending.keeper_rush = local.keeper_rush; net_pending.team_press = local.team_press;
    net_pending.cancel = local.cancel;
    net_pending.cross |= local.cross; net_pending.slide |= local.slide;
    net_pending.pass |= local.pass; net_pending.shoot |= local.shoot; net_pending.lob |= local.lob;
    net_pending.skill |= local.skill; net_pending.switch_player |= local.switch_player;

    net_service(&ns, dt);
    if (ns.state == NETS_LOST || ns.state == NETS_DESYNC) {
        const char *why = ns.state == NETS_LOST ? "Liaison perdue avec l'autre PSP" : "Désynchronisation des deux PSP";
        net_stop(why);
        active_mode = -1;
        go(SCREEN_MODES);
        toast(why);
        return;
    }
    net_acc += dt;
    if (net_acc > 0.1f) net_acc = 0.1f;
    unsigned int events = 0;
    int hl = HL_NONE, hlp = -1, steps = 0;
    while (net_acc >= step && steps < 4 && game.state != STATE_ENDED) {
        uint32_t before = ns.local_next;
        InputState home, away;
        if (!net_step(&ns, &net_pending, &home, &away)) {
            if (ns.local_next != before) net_pending.pass = net_pending.shoot = net_pending.lob = net_pending.skill = net_pending.switch_player = net_pending.cross = net_pending.slide = 0;
            break;
        }
        if (ns.local_next != before) net_pending.pass = net_pending.shoot = net_pending.lob = net_pending.skill = net_pending.switch_player = net_pending.cross = net_pending.slide = 0;
        match_update2(&game, &home, &away, step);
        events |= game.events;
        if (hl == HL_NONE && game.highlight != HL_NONE) { hl = game.highlight; hlp = game.highlight_player; }
        if (ns.frame % 60 == 0) net_report_checksum(&ns, ns.frame, net_match_checksum(&game));
        net_acc -= step;
        steps++;
    }
    game.events = events;
    game.highlight = hl;
    if (hl != HL_NONE) game.highlight_player = hlp;
}

void modes_match_update(const InputState *in, float dt)
{
    if (active_mode == MODE_NET) { net_match_update(in, dt); return; }
    if (active_mode == MODE_LOCAL) {
        InputState p1, p2;
        coop_split(&coop, in, team_has_ball(&game, game.human), team_has_ball(&game, game.human2), dt, &p1, &p2);
        match_update2(&game, &p1, &p2, dt);
        return;
    }
    match_update(&game, in, dt);
}

void modes_draw_hud(void)
{
    char buf[64];
    if (active_mode == MODE_NET) {
        if (ns.stall > 0.0f || (net_on && net_acc >= 0.09f)) {
            ui_slant(SCR_WIDTH / 2 - 110, 40, 220, 16, 5, RGBA(10, 16, 36, 220), RGBA(4, 6, 16, 230));
            render_text_centered(44, 1, ACCENT, "En attente de l'autre PSP...");
        }
        render_text(8, SCR_HEIGHT - 13, 1, DIM, net_host ? "Ad hoc : domicile" : "Ad hoc : extérieur");
        if (quit_dialog) {
            draw_window(110, 90, 260, 76, "QUITTER LE MATCH ?");
            render_text_centered(118, 1, WHITE, "Le match continue en attendant.");
            render_text_centered(140, 1, GREY, "X : quitter     Rond : reprendre");
        }
    } else if (active_mode == MODE_LOCAL) {
        render_text(8, SCR_HEIGHT - 25, 1, RGBA(0, 230, 255, 220), "J1 : stick + L");
        render_text(8, SCR_HEIGHT - 13, 1, RGBA(255, 140, 30, 220), "J2 : boutons + R");
    } else if (active_mode == MODE_KOTH) {
        snprintf(buf, sizeof buf, "Série : %d", koth_streak);
        render_text(8, SCR_HEIGHT - 13, 1, ACCENT, buf);
    } else if (active_mode == MODE_TRAINING) {
        render_text(8, SCR_HEIGHT - 13, 1, ACCENT, "Entraînement libre : START puis Quitter pour sortir");
    } else if (active_mode == MODE_DIVISIONS) {
        snprintf(buf, sizeof buf, "Division %d  |  %d pts  |  J%d", options.div_level, options.div_pts, options.div_played + 1);
        render_text(8, SCR_HEIGHT - 13, 1, ACCENT, buf);
    } else if (active_mode == MODE_CHALLENGE && ch_played >= 0) {
        render_text(8, SCR_HEIGHT - 13, 1, ACCENT, challenges[ch_played].desc);
    }
}

void modes_quit_match(void)
{
    if (active_mode == MODE_NET) net_stop(NULL);
    if (active_mode == MODE_TOURNEY) { active_mode = -1; go(SCREEN_TOURNEY); return; }
    if (active_mode == MODE_KOTH) { koth_over = 1; active_mode = -1; go(SCREEN_KOTH); return; }
    if (active_mode == MODE_CHALLENGE) { active_mode = -1; go(SCREEN_CHALLENGES); return; }
    if (active_mode == MODE_CUP) { active_mode = -1; go(SCREEN_CUP); return; }
    if (active_mode == MODE_DIVISIONS) {
        /* abandon : defaite sur tapis vert, comme en ligne */
        active_mode = -1;
        int out = div_apply_result(0, 3);
        if (out != DIV_RUNNING) div_finish_season(out);
        else snprintf(div_banner, sizeof div_banner, "Abandon : défaite 0-3 sur tapis vert");
        if (out == DIV_RUNNING) div_banner_col = BAD;
        go(SCREEN_DIVISIONS);
        return;
    }
    active_mode = -1;
    go(SCREEN_MODES);
}

const char *modes_result_title(int winner)
{
    if (active_mode == MODE_LOCAL && local_versus)
        return winner == 0 ? "VICTOIRE DU J1 !" : winner == 1 ? "VICTOIRE DU J2 !" : NULL;
    if (active_mode == MODE_NET && !net_host)
        return winner == 1 ? "VICTOIRE !" : winner == 0 ? "DÉFAITE" : NULL;
    return NULL;
}

const char *modes_result_note(void) { return result_note[0] ? result_note : NULL; }

void modes_match_finished(void)
{
    int gf = game.score[0], ga = game.score[1];
    int winner = match_winner(&game);
    result_note[0] = 0;
    switch (active_mode) {
    case MODE_NET:
        net_stop(NULL);
        break;
    case MODE_TOURNEY:
        tourney_record(&tour, gf, ga, winner == 0, sim_clubs, NULL);
        if (tour.out && tour.phase != TP_DONE) snprintf(result_note, sizeof result_note, "Éliminé du tournoi...");
        else if (tour.champion == 0) snprintf(result_note, sizeof result_note, "Champion du quartier !");
        break;
    case MODE_KOTH:
        if (winner == 0) {
            koth_streak++;
            if (koth_streak > options.koth_best) {
                options.koth_best = koth_streak;
                snprintf(result_note, sizeof result_note, "Nouveau record : %d victoires d'affilée !", koth_streak);
            } else snprintf(result_note, sizeof result_note, "Tu restes sur le terrain : série de %d", koth_streak);
        } else {
            koth_over = 1;
            snprintf(result_note, sizeof result_note, "Détrôné après %d victoire%s", koth_streak, koth_streak > 1 ? "s" : "");
        }
        persist_options();
        break;
    case MODE_DIVISIONS:
        div_apply_result(gf, ga);
        for (int k = 0; k < SQUAD_SIZE; k++) {
            options.div_goals[k] += game.teams[0].stats[k].goals;
            options.div_assists[k] += game.teams[0].stats[k].assists;
        }
        break;
    case MODE_CUP:
        cup_record(&cup, gf, ga, winner == 0, sim_cup, NULL);
        if (cup.out) snprintf(result_note, sizeof result_note, "Éliminé de la coupe...");
        else if (cup.champion == 0) snprintf(result_note, sizeof result_note, "La coupe est à nous !");
        else snprintf(result_note, sizeof result_note, "Qualifié pour le tour suivant !");
        break;
    case MODE_CHALLENGE:
        if (ch_played >= 0 && challenge_check(&challenges[ch_played], gf, ga)) {
            if (!(options.challenge_done & (1 << ch_played))) {
                options.challenge_done |= 1 << ch_played;
                options.challenge_total++;
                persist_options();
            }
            snprintf(result_note, sizeof result_note, "Défi réussi : +1 étoile !");
        } else {
            snprintf(result_note, sizeof result_note, "Défi raté : retente ta chance");
        }
        break;
    default:
        break;
    }
    /* statistiques globales : matchs contre l'IA (pas a deux, ni en ad hoc, ni a l'entrainement) */
    int counts = active_mode != MODE_NET && !(active_mode == MODE_LOCAL && local_versus) &&
                 active_mode != MODE_TRAINING && active_mode != MODE_PENALTIES;
    if (active_mode != MODE_NET && !(active_mode == MODE_LOCAL && local_versus)) records_match_end(counts);
}

static void tourney_trophy_done(void) { go(SCREEN_TOURNEY); }
static void cup_trophy_done(void) { go(SCREEN_CUP); }

void modes_after_result(void)
{
    int mode = active_mode;
    active_mode = -1;
    switch (mode) {
    case MODE_TOURNEY:
        if (tour.out && tour.phase != TP_DONE) tourney_finish(&tour, sim_clubs, NULL);
        if (tour.phase == TP_DONE && tour.champion == 0) {
            options.tourney_wins++;
            ach_refresh(NULL);
            persist_options();
            tv_trophy_open(club_by_index(tour.clubs[0]), 1, "CHAMPIONS DU QUARTIER !", "Tournoi de quartier", tourney_trophy_done);
            go(SCREEN_MODES_TROPHY);
            return;
        }
        go(SCREEN_TOURNEY);
        break;
    case MODE_KOTH:      go(SCREEN_KOTH); break;
    case MODE_CHALLENGE: go(SCREEN_CHALLENGES); break;
    case MODE_CUP:
        if (cup.out && cup.round != CLUBCUP_DONE) cup_finish(&cup, sim_cup, NULL);
        if (cup.round == CLUBCUP_DONE && cup.champion == 0) {
            options.cup_wins++;
            ach_refresh(NULL);
            persist_options();
            tv_trophy_open(club_by_index(cup.clubs[0]), 0, "VAINQUEURS DE LA COUPE !", "Coupe des clubs", cup_trophy_done);
            go(SCREEN_MODES_TROPHY);
            return;
        }
        go(SCREEN_CUP);
        break;
    case MODE_DIVISIONS: {
        DivSeason d;
        div_load(&d);
        int out = div_outcome(&d);
        if (out != DIV_RUNNING) {
            div_finish_season(out);
            if (out == DIV_CHAMPION || out == DIV_PROMOTED) {
                char sub[32];
                snprintf(sub, sizeof sub, "Divisions : division %d", d.level);
                tv_trophy_open(club_by_index(options.div_club), out == DIV_CHAMPION ? 0 : 1,
                               out == DIV_CHAMPION ? "CHAMPIONS DE L'ÉLITE !" : "PROMOTION !", sub, div_trophy_done);
                go(SCREEN_MODES_TROPHY);
                return;
            }
        }
        go(SCREEN_DIVISIONS);
        break;
    }
    case MODE_LOCAL: case MODE_THEME: case MODE_NET: case MODE_PENALTIES: case MODE_TRAINING:
        setup_mode = mode;
        go(mode == MODE_NET ? SCREEN_MODE_SETUP : SCREEN_MODE_SETUP);
        break;
    default:             go(SCREEN_MODES); break;
    }
}

/* Rejouer depuis l'ecran de resultat (match a deux, theme) */
int modes_can_replay(void) { return active_mode == MODE_LOCAL || active_mode == MODE_THEME || active_mode == MODE_PENALTIES; }

void modes_replay(void)
{
    if (active_mode == MODE_LOCAL) start_local();
    else if (active_mode == MODE_THEME) start_theme();
    else if (active_mode == MODE_PENALTIES) start_penalties();
}

/* ---------- ecrans ---------- */

void modes_open(void)
{
    cursor = 0;
    go(SCREEN_MODES);
}

static void open_mode(int m)
{
    sfx(SFX_MENU_OK);
    switch (m) {
    case MODE_TOURNEY:
        if (tour_on) { go(SCREEN_TOURNEY); return; }
        break;
    case MODE_KOTH:
        break;
    case MODE_DIVISIONS:
        if (options.div_club >= 0 && club_by_index(options.div_club)) { div_view = 0; go(SCREEN_DIVISIONS); return; }
        break;
    case MODE_CUP:
        if (cup_on) { go(SCREEN_CUP); return; }
        break;
    case MODE_RECORDS:
        rec_sel = 0;
        go(SCREEN_RECORDS);
        return;
    case MODE_CHALLENGE:
        refresh_challenges();
        ch_sel = 0;
        go(SCREEN_CHALLENGES);
        return;
    default:
        break;
    }
    setup_mode = m;
    if ((m == MODE_TOURNEY || m == MODE_KOTH || m == MODE_DIVISIONS || m == MODE_CUP) && options.home_club < 0)
        options.home_club = 0;
    cursor = 0;
    go(SCREEN_MODE_SETUP);
}

static void setup_confirm(void)
{
    switch (setup_mode) {
    case MODE_LOCAL:   start_local(); break;
    case MODE_NET:     open_lobby(); break;
    case MODE_TOURNEY: new_tourney(); go(SCREEN_TOURNEY); break;
    case MODE_KOTH:    koth_new_run(); go(SCREEN_KOTH); break;
    case MODE_DIVISIONS:
        if (options.div_club != real_club(options.home_club)) {
            /* nouveau club : nouveaux buteurs et passeurs */
            memset(options.div_goals, 0, sizeof options.div_goals);
            memset(options.div_assists, 0, sizeof options.div_assists);
        }
        options.div_club = real_club(options.home_club);
        persist_options();
        go(SCREEN_DIVISIONS);
        break;
    case MODE_PENALTIES: start_penalties(); break;
    case MODE_TRAINING: start_training(); break;
    case MODE_CUP:     new_cup(); go(SCREEN_CUP); break;
    default:           start_theme(); break;
    }
}

void modes_update(const InputState *in, float dt)
{
    switch (screen) {
    case SCREEN_MODES:
        menu_move(in, MODE_COUNT);
        if (in->confirm || in->start) open_mode(cursor);
        else if (in->back) { sfx(SFX_MENU_OK); go(SCREEN_MAIN); cursor = MAIN_MODES; }
        break;

    case SCREEN_MODE_SETUP: {
        int n;
        const int *rows = setup_rows(&n);
        menu_move(in, n);
        int row = rows[cursor < n ? cursor : n - 1];
        if (in->left) change_row(row, -1);
        if (in->right) change_row(row, 1);
        if (in->confirm && row != R_START && row != R_HOME && row != R_AWAY && row != R_FORMAT && row != R_DURATION &&
            row != R_SURFACE && row != R_DIFF && row != R_WEATHER) change_row(row, 1);
        if ((in->confirm && row == R_START) || in->start) { sfx(SFX_MENU_OK); setup_confirm(); }
        else if (in->back) {
            sfx(SFX_MENU_OK);
            persist_options();
            if (setup_mode == MODE_DIVISIONS && options.div_club >= 0) go(SCREEN_DIVISIONS);
            else { go(SCREEN_MODES); cursor = setup_mode; }
        }
        break;
    }

    case SCREEN_NET_LOBBY:
        lobby_update(in, dt);
        break;

    case SCREEN_TOURNEY:
        if (in->back) { sfx(SFX_MENU_OK); go(SCREEN_MODES); cursor = MODE_TOURNEY; break; }
        if (in->triangle) { sfx(SFX_MENU_OK); tour_on = 0; go(SCREEN_MODES); cursor = MODE_TOURNEY; toast("Tournoi abandonné"); break; }
        if (in->confirm || in->start) {
            sfx(SFX_MENU_OK);
            if (tourney_opponent(&tour) >= 0) play_tourney();
            else {
                if (tour.phase != TP_DONE) tourney_finish(&tour, sim_clubs, NULL);
                else { tour_on = 0; go(SCREEN_MODES); cursor = MODE_TOURNEY; }
            }
        }
        break;

    case SCREEN_KOTH:
        if (in->back) {
            sfx(SFX_MENU_OK);
            koth_over = 1;
            go(SCREEN_MODES);
            cursor = MODE_KOTH;
            break;
        }
        if (in->confirm || in->start) {
            sfx(SFX_MENU_OK);
            if (koth_over) koth_new_run();
            play_koth();
        }
        break;

    case SCREEN_CHALLENGES:
        if (in->up) { ch_sel = wrap(ch_sel - 1, CHALLENGES_PER_DAY); sfx(SFX_MENU_MOVE); }
        if (in->down) { ch_sel = wrap(ch_sel + 1, CHALLENGES_PER_DAY); sfx(SFX_MENU_MOVE); }
        if (in->confirm || in->start) { sfx(SFX_MENU_OK); play_challenge(ch_sel); }
        else if (in->back) { sfx(SFX_MENU_OK); go(SCREEN_MODES); cursor = MODE_CHALLENGE; }
        break;

    case SCREEN_CUP:
        if (in->back) { sfx(SFX_MENU_OK); go(SCREEN_MODES); cursor = MODE_CUP; break; }
        if (in->triangle) { sfx(SFX_MENU_OK); cup_on = 0; go(SCREEN_MODES); cursor = MODE_CUP; toast("Coupe abandonnée"); break; }
        if (in->confirm || in->start) {
            sfx(SFX_MENU_OK);
            if (cup_opponent(&cup) >= 0) play_cup();
            else if (cup.round != CLUBCUP_DONE) cup_finish(&cup, sim_cup, NULL);
            else { cup_on = 0; go(SCREEN_MODES); cursor = MODE_CUP; }
        }
        break;

    case SCREEN_RECORDS:
        if (in->up) { rec_sel = wrap(rec_sel - 1, ACH_COUNT); sfx(SFX_MENU_MOVE); }
        if (in->down) { rec_sel = wrap(rec_sel + 1, ACH_COUNT); sfx(SFX_MENU_MOVE); }
        if (in->back || in->confirm) { sfx(SFX_MENU_OK); go(SCREEN_MODES); cursor = MODE_RECORDS; }
        break;

    case SCREEN_DIVISIONS:
        if (in->back) { sfx(SFX_MENU_OK); div_banner[0] = 0; go(SCREEN_MODES); cursor = MODE_DIVISIONS; break; }
        if (in->square) { sfx(SFX_MENU_MOVE); div_view = (div_view + 1) % 3; break; }
        if (in->triangle) {
            sfx(SFX_MENU_OK);
            if (options.div_played == 0) {
                setup_mode = MODE_DIVISIONS;
                options.home_club = options.div_club;
                cursor = 0;
                go(SCREEN_MODE_SETUP);
            } else toast("Club et format : à changer entre deux saisons");
            break;
        }
        if (in->confirm || in->start) { sfx(SFX_MENU_OK); play_div(); }
        break;

    case SCREEN_MODES_TROPHY:
        tv_trophy_update(in, dt);
        break;

    default:
        break;
    }
}

/* ---------- dessin ---------- */

static void draw_modes_menu(float dt)
{
    char buf[64];
    draw_backdrop(dt);
    draw_screen_title("MODES DE JEU", "Nouveautés 12.0");
    draw_panel(12, 44, 200, 196);
    for (int i = 0; i < MODE_COUNT; i++) {
        int y = 52 + i * 17;
        /* entree en cascade des lignes (7.0) */
        float k = fmaxf(0.0f, fminf(1.0f, ui_screen_age() * 6.0f - (float)i * 0.25f));
        int ox = (int)((1.0f - k) * (1.0f - k) * -40.0f);
        if (i == cursor) draw_select(18, y - 4, 188, 16);
        render_text(28 + ox, y, 1, ui_alpha(i == cursor ? WHITE : GREY, (int)(255.0f * k)), mode_names[i]);
    }
    draw_window(222, 44, 246, 196, mode_names[cursor]);
    for (int k = 0; k < 3; k++) render_text(234, 72 + k * 14, 1, WHITE, mode_desc[cursor][k]);
    int y = 130;
    render_rect(234, y - 6, 222, 1, RGBA(255, 255, 255, 40));
    switch (cursor) {
    case MODE_TOURNEY:
        snprintf(buf, sizeof buf, "Tournois gagnés : %d", options.tourney_wins);
        render_text(234, y, 1, ACCENT, buf);
        if (tour_on) render_text(234, y + 16, 1, GOOD, "Un tournoi est en cours");
        break;
    case MODE_KOTH:
        snprintf(buf, sizeof buf, "Meilleure série : %d", options.koth_best);
        render_text(234, y, 1, ACCENT, buf);
        break;
    case MODE_CHALLENGE: {
        int done = options.challenge_day == today_day ? options.challenge_done : 0, n = 0;
        for (int k = 0; k < CHALLENGES_PER_DAY; k++) n += (done >> k) & 1;
        snprintf(buf, sizeof buf, "Aujourd'hui : %d / %d défis", n, CHALLENGES_PER_DAY);
        render_text(234, y, 1, ACCENT, buf);
        snprintf(buf, sizeof buf, "Étoiles gagnées : %d", options.challenge_total);
        render_text(234, y + 16, 1, GREY, buf);
        break;
    }
    case MODE_DIVISIONS:
        snprintf(buf, sizeof buf, "Division actuelle : %d", options.div_level);
        render_text(234, y, 1, ACCENT, buf);
        snprintf(buf, sizeof buf, "Meilleure : %d   Titres : %d", options.div_best, options.div_titles);
        render_text(234, y + 16, 1, GREY, buf);
        snprintf(buf, sizeof buf, "Saison en cours : %d pts en %d matchs", options.div_pts, options.div_played);
        render_text(234, y + 32, 1, GREY, buf);
        break;
    case MODE_CUP:
        snprintf(buf, sizeof buf, "Coupes gagnées : %d", options.cup_wins);
        render_text(234, y, 1, ACCENT, buf);
        render_text(234, y + 16, 1, GREY, "IA de plus en plus dure à chaque tour");
        if (cup_on) render_text(234, y + 32, 1, GOOD, "Une coupe est en cours");
        break;
    case MODE_RECORDS: {
        int n = 0;
        for (int a = 0; a < ACH_COUNT; a++) n += (int)((options.achievements >> a) & 1u);
        snprintf(buf, sizeof buf, "Succès : %d / %d", n, ACH_COUNT);
        render_text(234, y, 1, ACCENT, buf);
        snprintf(buf, sizeof buf, "Matchs : %d   %dV %dN %dD", options.stat_matches, options.stat_w, options.stat_d, options.stat_l);
        render_text(234, y + 16, 1, GREY, buf);
        break;
    }
    case MODE_PENALTIES:
        render_text(234, y, 1, ACCENT, "Tireur : viser au stick, Carré.");
        render_text(234, y + 14, 1, GREY, "Gardien : stick vers un côté");
        render_text(234, y + 28, 1, GREY, "au moment de la frappe.");
        break;
    case MODE_TRAINING:
        render_text(234, y, 1, ACCENT, "Adversaires immobiles,");
        render_text(234, y + 14, 1, GREY, "gardien adverse actif.");
        render_text(234, y + 28, 1, GREY, "Idéal pour les gestes et les tirs.");
        break;
    case MODE_LOCAL:
        render_text(234, y, 1, ACCENT, "Action : appui bref = passe");
        render_text(234, y + 14, 1, GREY, "appui long = tir chargé");
        render_text(234, y + 28, 1, GREY, "sans ballon : tacle / pressing");
        render_text(234, y + 42, 1, GREY, "Sprint : direction maintenue");
        break;
    case MODE_NET:
        render_text(234, y, 1, ACCENT, "Les deux PSP : même version du jeu.");
        render_text(234, y + 14, 1, GREY, "L'une crée la partie, l'autre la");
        render_text(234, y + 28, 1, GREY, "rejoint. Interrupteur Wi-Fi activé.");
        break;
    default:
        render_text(234, y, 1, ACCENT, "Combine les thèmes comme tu veux.");
        break;
    }
    draw_help("X : choisir   Rond : retour");
}

static void draw_setup(float dt)
{
    char buf[48];
    int n;
    const int *rows = setup_rows(&n);
    draw_backdrop(dt);
    draw_screen_title(mode_names[setup_mode], NULL);
    int spacing = n > 10 ? 15 : 18;
    draw_panel(16, 40, 448, 26 + n * spacing);
    for (int i = 0; i < n; i++) {
        int y = 52 + i * spacing;
        int sel = i == cursor;
        if (rows[i] == R_START) {
            const char *label = setup_mode == MODE_NET ? (net_host ? "CRÉER LA PARTIE" : "CHERCHER UNE PARTIE") :
                                setup_mode == MODE_TOURNEY ? "LANCER LE TOURNOI" :
                                setup_mode == MODE_KOTH ? "ENTRER SUR LE TERRAIN" :
                                setup_mode == MODE_DIVISIONS ? "VALIDER LE CLUB" :
                                setup_mode == MODE_PENALTIES ? "PLACE AUX TIRS AU BUT" :
                                setup_mode == MODE_TRAINING ? "ENTRER SUR LE TERRAIN" :
                                setup_mode == MODE_CUP ? "LANCER LA COUPE" : TR(S_START_MATCH);
            if (sel) draw_select(24, y - 4, 432, spacing);
            render_text_centered(y, 1, sel ? ACCENT : WHITE, label);
        } else {
            draw_row(y, sel, row_label(rows[i]), row_value(rows[i], buf, sizeof buf), 32, 448);
        }
    }
    if (setup_mode == MODE_NET && !net_host)
        render_text_centered(SCR_HEIGHT - 28, 1, GREY, "L'invité joue avec les réglages de l'hôte.");
    draw_help(TR(S_HELP_SETTINGS));
}

static void draw_lobby(float dt)
{
    draw_backdrop(dt);
    draw_screen_title("AD HOC", net_host ? "Hôte" : "Invité");
    draw_window(60, 70, 360, 120, net_host ? "CRÉER LA PARTIE" : "REJOINDRE UNE PARTIE");
    const char *line;
    unsigned int col = WHITE;
    if (net_msg[0]) { line = net_msg; col = BAD; }
    else {
        int st = netlink_poll();
        line = st == NL_CONNECTING ? "Connexion au réseau ad hoc..." :
               st == NL_SEARCHING ? "Recherche de l'autre PSP..." :
               net_begun ? "PSP trouvée : échange des réglages..." : "Connexion...";
    }
    render_text_centered(104, 1, col, line);
    if (!net_msg[0]) {
        int dots = (int)(net_status_t * 3.0f) % 4;
        for (int k = 0; k < 3; k++) render_rect(228 + k * 10, 126, 6, 6, k < dots ? ACCENT : RGBA(80, 80, 80, 200));
    }
    render_text_centered(150, 1, GREY, "Active le Wi-Fi des deux PSP (ou le réseau de PPSSPP).");
    draw_help("Rond : annuler");
}

static void draw_group(int x, int y, int g)
{
    char buf[48];
    int order[4];
    tourney_group_order(&tour, g, order);
    draw_window(x, y, 214, 86, g == 0 ? "POULE A" : "POULE B");
    render_text(x + 120, y + 22, 1, DIM, "J   Diff  Pts");
    for (int k = 0; k < 4; k++) {
        int t = order[k];
        const ClubData *c = club_by_index(tour.clubs[t]);
        int yy = y + 36 + k * 12;
        unsigned int col = t == 0 ? ACCENT : (k < 2 ? WHITE : GREY);
        snprintf(buf, sizeof buf, "%d. %.12s", k + 1, c ? c->name : "?");
        render_text(x + 8, yy, 1, col, buf);
        snprintf(buf, sizeof buf, "%d   %+3d  %2d", tour.played[t], tour.gf[t] - tour.ga[t], tour.pts[t]);
        render_text(x + 120, yy, 1, col, buf);
    }
}

static const char *tclub(int place)
{
    const ClubData *c = club_by_index(tour.clubs[place]);
    return c ? c->abbr : "?";
}

static void draw_tourney(float dt)
{
    char buf[64];
    draw_backdrop(dt);
    static const char *const phase_names[] = { "1re journée", "2e journée", "3e journée", "Demi-finales", "Finale", "Terminé" };
    draw_screen_title("TOURNOI", phase_names[tour.phase]);
    draw_group(16, 40, 0);
    draw_group(250, 40, 1);
    draw_window(16, 132, 448, 108, "PHASE FINALE");
    if (tour.phase >= TP_SEMI) {
        for (int s = 0; s < 2; s++) {
            if (tour.phase > TP_SEMI)
                snprintf(buf, sizeof buf, "Demi %d : %s %d - %d %s", s + 1, tclub(tour.semi[s][0]), tour.semi_goals[s][0],
                         tour.semi_goals[s][1], tclub(tour.semi[s][1]));
            else snprintf(buf, sizeof buf, "Demi %d : %s - %s", s + 1, tclub(tour.semi[s][0]), tclub(tour.semi[s][1]));
            render_text(28, 156 + s * 14, 1, (tour.semi[s][0] == 0 || tour.semi[s][1] == 0) ? ACCENT : WHITE, buf);
        }
        if (tour.phase >= TP_FINAL) {
            if (tour.phase == TP_DONE)
                snprintf(buf, sizeof buf, "Finale : %s %d - %d %s", tclub(tour.final_team[0]), tour.final_goals[0],
                         tour.final_goals[1], tclub(tour.final_team[1]));
            else snprintf(buf, sizeof buf, "Finale : %s - %s", tclub(tour.final_team[0]), tclub(tour.final_team[1]));
            render_text(250, 156, 1, ACCENT, buf);
        }
    } else {
        render_text(28, 156, 1, GREY, "Les deux premiers de chaque poule");
        render_text(28, 170, 1, GREY, "jouent les demi-finales (A1-B2, B1-A2).");
    }
    if (tour.last_count) {
        render_text(28, 190, 1, DIM, "Dernier tour :");
        for (int k = 0; k < tour.last_count && k < 4; k++) {
            snprintf(buf, sizeof buf, "%s %d-%d %s", tclub(tour.last_a[k]), tour.last_ga[k], tour.last_gb[k], tclub(tour.last_b[k]));
            render_text(120 + (k % 2) * 160, 190 + (k / 2) * 12, 1, GREY, buf);
        }
    }
    int opp = tourney_opponent(&tour);
    if (opp >= 0) {
        const ClubData *c = club_by_index(tour.clubs[opp]);
        snprintf(buf, sizeof buf, "Prochain match : contre %s", c ? c->name : "?");
        render_text_centered(222, 1, ACCENT, buf);
        draw_help("X : jouer   Triangle : abandonner   Rond : retour");
    } else if (tour.phase == TP_DONE) {
        const ClubData *c = club_by_index(tour.clubs[tour.champion]);
        snprintf(buf, sizeof buf, tour.champion == 0 ? "CHAMPIONS : %s !" : "Vainqueur : %s", c ? c->name : "?");
        render_text_centered(222, 1, tour.champion == 0 ? GOOD : WHITE, buf);
        draw_help("X : terminer   Rond : retour");
    } else {
        render_text_centered(222, 1, BAD, "Éliminé : X pour voir la suite du tournoi");
        draw_help("X : simuler la suite   Rond : retour");
    }
}

static void draw_koth(float dt)
{
    char buf[64];
    static const StrId diffs[DIFF_COUNT] = { S_EASY, S_NORMAL, S_HARD, S_LEGEND };
    draw_backdrop(dt);
    draw_screen_title("ROI DU TERRAIN", NULL);
    draw_window(30, 44, 200, 190, koth_over ? "SÉRIE TERMINÉE" : "TA SÉRIE");
    snprintf(buf, sizeof buf, "%d", koth_streak);
    render_text(130 - render_text_width(buf, 3) / 2, 84, 3, koth_over ? GREY : ACCENT, buf);
    render_text(130 - render_text_width("victoires d'affilée", 1) / 2, 116, 1, WHITE, "victoires d'affilée");
    snprintf(buf, sizeof buf, "Record : %d", options.koth_best);
    render_text(130 - render_text_width(buf, 1) / 2, 140, 1, GOOD, buf);
    const ClubData *me = club_by_index(koth_club);
    snprintf(buf, sizeof buf, "%.20s", me ? me->name : "?");
    render_text(130 - render_text_width(buf, 1) / 2, 170, 1, GREY, buf);

    draw_window(250, 44, 200, 190, "PROCHAIN CHALLENGER");
    if (!koth_over) {
        KothChallenger c;
        koth_challenger(koth_streak, koth_seed, &c);
        const ClubData *o = club_by_index(koth_opponent_club());
        if (o) {
            render_logo(350, 96, 34, o->logo_shape, kit_rgb(o->logo_c1), kit_rgb(o->logo_c2));
            snprintf(buf, sizeof buf, "%.20s", o->name);
            render_text(350 - render_text_width(buf, 1) / 2, 128, 1, WHITE, buf);
            snprintf(buf, sizeof buf, "Niveau : %s", tier_names[c.tier]);
            render_text(350 - render_text_width(buf, 1) / 2, 146, 1, GREY, buf);
            snprintf(buf, sizeof buf, "IA : %s", TR(diffs[c.difficulty]));
            render_text(350 - render_text_width(buf, 1) / 2, 160, 1, GREY, buf);
        }
        render_text(350 - render_text_width("2 minutes, pas de nul", 1) / 2, 190, 1, DIM, "2 minutes, pas de nul");
        draw_help("X : jouer   Rond : arrêter");
    } else {
        render_text(350 - render_text_width("Tu as été détrôné.", 1) / 2, 110, 1, WHITE, "Tu as été détrôné.");
        render_text(350 - render_text_width("X : nouvelle série", 1) / 2, 130, 1, ACCENT, "X : nouvelle série");
        draw_help("X : rejouer   Rond : retour");
    }
}

static void draw_challenges(float dt)
{
    char buf[64];
    static const StrId diffs[DIFF_COUNT] = { S_EASY, S_NORMAL, S_HARD, S_LEGEND };
    draw_backdrop(dt);
    snprintf(buf, sizeof buf, "Étoiles : %d", options.challenge_total);
    draw_screen_title("DÉFIS DU JOUR", buf);
    for (int i = 0; i < CHALLENGES_PER_DAY; i++) {
        const Challenge *c = &challenges[i];
        int y = 42 + i * 66;
        int sel = i == ch_sel, done = (options.challenge_done >> i) & 1;
        draw_panel(20, y, 440, 60);
        if (sel) draw_select(24, y + 4, 432, 52);
        render_text(34, y + 8, 2, done ? GOOD : (sel ? ACCENT : WHITE), c->title);
        render_text(34, y + 28, 1, WHITE, c->desc);
        const ClubData *h = club_by_index(c->home_tier * 8 + c->home_pick);
        const ClubData *a = club_by_index(c->away_tier * 8 + c->away_pick);
        snprintf(buf, sizeof buf, "%s - %s, %dv%d, %s, %s", h ? h->abbr : "?", a ? a->abbr : "?", c->settings.team_size,
                 c->settings.team_size, weather_names[c->settings.weather], TR(diffs[c->settings.difficulty]));
        render_text(34, y + 42, 1, GREY, buf);
        /* etoile */
        unsigned int sc = done ? ACCENT : RGBA(70, 70, 80, 220);
        float cx = 430.0f, cy = (float)y + 28.0f;
        float st[8] = { cx, cy - 11, cx + 9, cy + 8, cx, cy + 3, cx - 9, cy + 8 };
        unsigned int cc[4] = { sc, sc, sc, sc };
        render_quad(st, cc);
        float st2[8] = { cx - 11, cy - 3, cx + 11, cy - 3, cx + 4, cy + 3, cx - 4, cy + 3 };
        render_quad(st2, cc);
    }
    draw_help("X : relever le défi   Rond : retour");
}

static const char *cclub(int place)
{
    const ClubData *c = club_by_index(cup.clubs[place]);
    return c ? c->abbr : "?";
}

static void draw_cup(float dt)
{
    char buf[64];
    static const char *const round_names[] = { "Huitièmes", "Quarts", "Demies", "Finale", "Terminée" };
    static const StrId diffs[DIFF_COUNT] = { S_EASY, S_NORMAL, S_HARD, S_LEGEND };
    draw_backdrop(dt);
    draw_screen_title("COUPE DES CLUBS", round_names[cup.round]);
    draw_panel(8, 38, 464, 176);
    /* tableau : 4 colonnes (16, 8, 4, 2 equipes) puis le vainqueur */
    static const int colx[CLUBCUP_ROUNDS + 1] = { 14, 112, 210, 308, 400 };
    for (int r = 0; r <= CLUBCUP_ROUNDS; r++) {
        int n = CLUBCUP_TEAMS >> r;
        float step = 168.0f / (float)(n < 1 ? 1 : n);
        for (int i = 0; i < n; i++) {
            int yy = 42 + (int)(step * (float)i + step * 0.5f) - 4;
            if (r > cup.round) {
                /* tours a venir */
                render_text(colx[r], yy, 1, RGBA(255, 255, 255, 60), r == CLUBCUP_ROUNDS ? "?" : "- - -");
                if (r < CLUBCUP_ROUNDS && (i & 1) == 0) {
                    int y2 = 42 + (int)(step * (float)(i + 1) + step * 0.5f) - 4;
                    render_rect(colx[r] + 60, yy + 4, 1, y2 - yy, RGBA(255, 255, 255, 30));
                    render_rect(colx[r] + 60, (yy + y2) / 2 + 4, 30, 1, RGBA(255, 255, 255, 30));
                }
                continue;
            }
            int place = cup.slot[r][i];
            int me = place == 0;
            unsigned int col = me ? ACCENT : WHITE;
            if (r < cup.round) {
                int win = cup.slot[r + 1][i / 2] == place;
                if (!win) col = me ? BAD : DIM;
                snprintf(buf, sizeof buf, "%s %d", cclub(place), cup.goals[r][i]);
            } else snprintf(buf, sizeof buf, "%s", cclub(place));
            if (r == CLUBCUP_ROUNDS) { col = me ? GOOD : ACCENT; snprintf(buf, sizeof buf, "%s", cclub(place)); }
            render_text(colx[r], yy, 1, col, buf);
            if (r < CLUBCUP_ROUNDS && (i & 1) == 0) {
                int y2 = 42 + (int)(step * (float)(i + 1) + step * 0.5f) - 4;
                render_rect(colx[r] + 60, yy + 4, 1, y2 - yy, RGBA(255, 255, 255, 50));
                render_rect(colx[r] + 60, (yy + y2) / 2 + 4, 30, 1, RGBA(255, 255, 255, 50));
            }
        }
    }
    int opp = cup_opponent(&cup);
    if (opp >= 0) {
        const ClubData *c = club_by_index(cup.clubs[opp]);
        snprintf(buf, sizeof buf, "%s : contre %.18s  (IA %s)", round_names[cup.round], c ? c->name : "?",
                 TR(diffs[cup_difficulty(cup.round, cup_set.difficulty)]));
        render_text_centered(222, 1, ACCENT, buf);
        draw_help("X : jouer   Triangle : abandonner   Rond : retour");
    } else if (cup.round == CLUBCUP_DONE) {
        const ClubData *c = club_by_index(cup.clubs[cup.champion]);
        snprintf(buf, sizeof buf, cup.champion == 0 ? "VAINQUEURS : %s !" : "Vainqueur : %s", c ? c->name : "?");
        render_text_centered(222, 1, cup.champion == 0 ? GOOD : WHITE, buf);
        draw_help("X : terminer   Rond : retour");
    } else {
        render_text_centered(222, 1, BAD, "Éliminé : X pour voir la suite de la coupe");
        draw_help("X : simuler la suite   Rond : retour");
    }
}

static void draw_records(float dt)
{
    char buf[64];
    draw_backdrop(dt);
    int got = 0;
    for (int a = 0; a < ACH_COUNT; a++) got += (int)((options.achievements >> a) & 1u);
    snprintf(buf, sizeof buf, "%d / %d succès", got, ACH_COUNT);
    draw_screen_title("PALMARÈS", buf);

    /* --- gauche : statistiques --- */
    draw_window(10, 40, 196, 196, "STATISTIQUES");
    int y = 64;
    const char *lab[] = { "Matchs joués", "Victoires", "Nuls", "Défaites", "Buts marqués", "Buts encaissés",
                          "Plus large victoire", "Coupes", "Tournois", "Roi du terrain", "Étoiles", "Divisions" };
    char val[12][24];
    snprintf(val[0], 24, "%d", options.stat_matches);
    snprintf(val[1], 24, "%d", options.stat_w);
    snprintf(val[2], 24, "%d", options.stat_d);
    snprintf(val[3], 24, "%d", options.stat_l);
    snprintf(val[4], 24, "%d", options.stat_gf);
    snprintf(val[5], 24, "%d", options.stat_ga);
    snprintf(val[6], 24, "+%d", options.stat_best_win);
    snprintf(val[7], 24, "%d", options.cup_wins);
    snprintf(val[8], 24, "%d", options.tourney_wins);
    snprintf(val[9], 24, "série %d", options.koth_best);
    snprintf(val[10], 24, "%d", options.challenge_total);
    snprintf(val[11], 24, "div. %d, %d titre%s", options.div_best, options.div_titles, options.div_titles > 1 ? "s" : "");
    for (int k = 0; k < 12; k++, y += 13) {
        render_text(20, y, 1, GREY, lab[k]);
        render_text(196 - render_text_width(val[k], 1), y, 1, k == 1 ? GOOD : WHITE, val[k]);
    }

    /* --- droite : succes --- */
    draw_window(214, 40, 256, 196, "SUCCÈS");
    int first = rec_sel - 4;
    if (first < 0) first = 0;
    if (first > ACH_COUNT - 9) first = ACH_COUNT - 9;
    for (int i = 0; i < 9; i++) {
        int a = first + i, yy = 62 + i * 13;
        int have = (int)((options.achievements >> a) & 1u);
        if (a == rec_sel) draw_select(218, yy - 3, 248, 13);
        render_rect(224, yy, 7, 7, have ? GOOD : RGBA(255, 255, 255, 40));
        render_text(238, yy, 1, have ? WHITE : (a == rec_sel ? GREY : DIM), ach_name(a));
    }
    render_rect(222, 182, 240, 1, RGBA(255, 255, 255, 40));
    render_text(224, 188, 1, ACCENT, ach_desc(rec_sel));
    int rw = -1;
    for (int r = 0; r < RW_COUNT; r++) if (reward_achievement(r) == rec_sel) rw = r;
    if (rw >= 0) {
        int have = (int)((options.achievements >> rec_sel) & 1u);
        snprintf(buf, sizeof buf, "%s : %s", have ? "Débloqué" : "Récompense", reward_name(rw));
        render_text(224, 204, 1, have ? GOOD : GREY, buf);
        if (have) render_text(224, 218, 1, DIM, rw <= RW_BALL_GOLD ? "Options > Ballon" : rw == RW_STADIUM_CHAMPIONS ?
                              "Options > Décor du stade" : "Éditeur > Motif du maillot");
    }
    draw_help("Haut/Bas : parcourir   Rond : retour");
}

static void draw_div_table(void)
{
    char buf[64];
    DivSeason d;
    div_load(&d);
    DivRow rows[DIV_RIVALS + 1];
    int order[DIV_RIVALS + 1], rivals[DIV_RIVALS];
    div_table(&d, div_seed(), options.div_results, rows);
    div_table_order(rows, order);
    div_rivals(d.level, rivals);
    snprintf(buf, sizeof buf, "CLASSEMENT : DIVISION %d", d.level);
    draw_window(16, 40, 448, 182, buf);
    render_text(250, 60, 1, DIM, "J    V  N  D   Diff  Pts");
    for (int k = 0; k <= DIV_RIVALS; k++) {
        int t = order[k], yy = 74 + k * 14;
        const ClubData *c = club_by_index(t == 0 ? options.div_club : rivals[t - 1]);
        unsigned int col = t == 0 ? ACCENT : k < 2 ? WHITE : GREY;
        if (t == 0) draw_select(22, yy - 3, 436, 14);
        snprintf(buf, sizeof buf, "%2d. %.20s", k + 1, c ? c->name : "?");
        render_text(30, yy, 1, col, buf);
        const DivRow *r = &rows[t];
        snprintf(buf, sizeof buf, "%-2d  %2d %2d %2d   %+3d  %3d", r->played, r->w, r->d, r->l, r->gf - r->ga, r->pts);
        render_text(250, yy, 1, col, buf);
    }
}

static void draw_div_scorers(void)
{
    char buf[64];
    const ClubData *me = club_by_index(options.div_club);
    snprintf(buf, sizeof buf, "BUTEURS ET PASSEURS : %.16s", me ? me->name : "?");
    draw_window(16, 40, 448, 182, buf);
    int idx[SQUAD_SIZE];
    for (int k = 0; k < SQUAD_SIZE; k++) idx[k] = k;
    for (int i = 1; i < SQUAD_SIZE; i++)
        for (int j = i; j > 0; j--) {
            int a = idx[j - 1], b = idx[j];
            if (options.div_goals[b] * 2 + options.div_assists[b] <= options.div_goals[a] * 2 + options.div_assists[a]) break;
            idx[j] = a; idx[j - 1] = b;
        }
    render_text(300, 62, 1, DIM, "Buts   Passes déc.");
    for (int k = 0; k < SQUAD_SIZE; k++) {
        int p = idx[k], yy = 78 + k * 16;
        unsigned int col = k == 0 && options.div_goals[p] > 0 ? ACCENT : WHITE;
        snprintf(buf, sizeof buf, "%d. %.20s", k + 1, me ? me->squad[p].name : "?");
        render_text(30, yy, 1, col, buf);
        snprintf(buf, sizeof buf, "%3d      %3d", options.div_goals[p], options.div_assists[p]);
        render_text(300, yy, 1, col, buf);
    }
    render_text(30, 206, 1, DIM, "Tous les matchs de Divisions avec ce club.");
}

static void draw_divisions(float dt)
{
    char buf[64];
    static const StrId diffs[DIFF_COUNT] = { S_EASY, S_NORMAL, S_HARD, S_LEGEND };
    DivSeason d;
    div_load(&d);
    draw_backdrop(dt);
    snprintf(buf, sizeof buf, "Saison %d", options.div_seasons + 1);
    draw_screen_title("DIVISIONS", buf);
    if (div_view != 0) {
        if (div_view == 1) draw_div_table(); else draw_div_scorers();
        draw_help("X : jouer   Carré : vue suivante   Rond : retour");
        return;
    }

    /* --- gauche : division, points, forme --- */
    draw_window(16, 40, 222, 182, d.level == 1 ? "ÉLITE" : "TA DIVISION");
    snprintf(buf, sizeof buf, "%d", d.level);
    unsigned int lvc = d.level <= 2 ? ACCENT : d.level <= 5 ? TEAL : WHITE;
    render_text(60 - render_text_width(buf, 3) / 2, 66, 3, lvc, buf);
    render_text(96, 66, 1, GREY, "DIVISION");
    const ClubData *me = club_by_index(options.div_club);
    snprintf(buf, sizeof buf, "%.18s", me ? me->name : "?");
    render_text(96, 80, 1, WHITE, buf);
    {
        DivRow rows[DIV_RIVALS + 1];
        int order[DIV_RIVALS + 1], rank = 1;
        div_table(&d, div_seed(), options.div_results, rows);
        div_table_order(rows, order);
        for (int k = 0; k <= DIV_RIVALS; k++) if (order[k] == 0) rank = k + 1;
        snprintf(buf, sizeof buf, "%d pts   %d%s / 10", d.pts, rank, rank == 1 ? "er" : "e");
    }
    render_text(96, 94, 1, ACCENT, buf);

    /* barre de points : maintien et montee */
    int bx = 28, by = 118, bw = 198, maxp = 3 * DIV_SEASON_MATCHES;
    render_rect(bx, by, bw, 8, RGBA(255, 255, 255, 30));
    int fill = d.pts * bw / maxp;
    unsigned int fc = div_outcome(&d) == DIV_PROMOTED || div_outcome(&d) == DIV_CHAMPION ? GOOD :
                      d.pts < div_survive_pts(d.level) ? BAD : ACCENT;
    if (fill > 0) render_rect(bx, by, fill, 8, fc);
    int sx = bx + div_survive_pts(d.level) * bw / maxp, px = bx + div_promote_pts(d.level) * bw / maxp;
    if (div_survive_pts(d.level) > 0) render_rect(sx, by - 3, 2, 14, BAD);
    render_rect(px, by - 3, 2, 14, GOOD);
    if (div_survive_pts(d.level) > 0) {
        snprintf(buf, sizeof buf, "Maintien %d", div_survive_pts(d.level));
        render_text(bx, by + 14, 1, BAD, buf);
    }
    snprintf(buf, sizeof buf, d.level == 1 ? "Titre %d" : "Montée %d", div_promote_pts(d.level));
    render_text(bx + bw - render_text_width(buf, 1), by + 14, 1, GOOD, buf);

    /* forme : un carre par match */
    for (int k = 0; k < DIV_SEASON_MATCHES; k++) {
        int code = k < d.played ? (options.div_results >> (2 * k)) & 3 : 0;
        unsigned int c = code == 1 ? GOOD : code == 2 ? ACCENT : code == 3 ? BAD : RGBA(255, 255, 255, 40);
        render_rect(bx + k * 20, 152, 16, 16, c);
        if (code) render_text(bx + k * 20 + 5, 156, 1, RGBA(10, 10, 20, 255), code == 1 ? "V" : code == 2 ? "N" : "D");
    }
    snprintf(buf, sizeof buf, "%dV %dN %dD   buts %d-%d", d.w, d.d, d.l, d.gf, d.ga);
    render_text(bx, 176, 1, GREY, buf);
    snprintf(buf, sizeof buf, "Meilleure div. %d   Titres %d", options.div_best, options.div_titles);
    render_text(bx, 194, 1, DIM, buf);

    /* --- droite : prochain adversaire --- */
    DivOpponent o;
    div_opponent(&d, div_seed(), &o);
    draw_window(248, 40, 216, 182, o.rival ? "MATCH DÉCISIF" : "PROCHAIN MATCH");
    const ClubData *op = club_by_index(div_opp_club(&o));
    if (op) {
        render_logo(356, 86, 34, op->logo_shape, kit_rgb(op->logo_c1), kit_rgb(op->logo_c2));
        snprintf(buf, sizeof buf, "%.20s", op->name);
        render_text(356 - render_text_width(buf, 1) / 2, 118, 1, WHITE, buf);
    }
    snprintf(buf, sizeof buf, "Journée %d / %d", d.played + 1, DIV_SEASON_MATCHES);
    render_text(356 - render_text_width(buf, 1) / 2, 136, 1, GREY, buf);
    snprintf(buf, sizeof buf, "IA : %s   %s", TR(diffs[o.difficulty]), tier_names[o.tier]);
    render_text(356 - render_text_width(buf, 1) / 2, 150, 1, GREY, buf);
    const char *status;
    unsigned int sc = GREY;
    if (!div_can_promote(&d)) {
        status = d.level == DIV_COUNT ? "Montée hors de portée" : "Objectif : le maintien";
        sc = BAD;
    } else if (d.pts + 3 >= div_promote_pts(d.level)) { status = d.level == 1 ? "Une victoire pour le titre !" : "Une victoire pour monter !"; sc = GOOD; }
    else if (o.rival) { status = "Le leader de la division"; sc = ACCENT; }
    else status = "Victoire 3 pts, nul 1 pt";
    render_text(356 - render_text_width(status, 1) / 2, 172, 1, sc, status);
    render_text(356 - render_text_width("Abandon = défaite 0-3", 1) / 2, 194, 1, DIM, "Abandon = défaite 0-3");

    if (div_banner[0]) {
        ui_slant(40, 226, 400, 16, 5, RGBA(10, 16, 36, 230), RGBA(4, 6, 16, 240));
        render_text_centered(229, 1, div_banner_col, div_banner);
    }
    draw_help("X : jouer   Carré : classement   Triangle : club   Rond : retour");
}

void modes_draw(float dt)
{
    switch (screen) {
    case SCREEN_MODES:        draw_modes_menu(dt); break;
    case SCREEN_MODE_SETUP:   draw_setup(dt); break;
    case SCREEN_NET_LOBBY:    draw_lobby(dt); break;
    case SCREEN_TOURNEY:      draw_tourney(dt); break;
    case SCREEN_KOTH:         draw_koth(dt); break;
    case SCREEN_CHALLENGES:   draw_challenges(dt); break;
    case SCREEN_DIVISIONS:    draw_divisions(dt); break;
    case SCREEN_CUP:          draw_cup(dt); break;
    case SCREEN_RECORDS:      draw_records(dt); break;
    case SCREEN_MODES_TROPHY: tv_trophy_draw(dt); break;
    default: break;
    }
}
