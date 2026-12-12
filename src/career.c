/*
 * Carrieres, version 3 : monde persistant, saisons (championnat + coupe), joueurs (age, potentiel,
 * forme, fraicheur, moral, blessures, suspensions, statistiques), promotions et relegations.
 */
#include <math.h>
#include <string.h>
#include <stddef.h>
#include <stdio.h>
#include "career_internal.h"

/* Taille fixe : toute modification de la structure doit changer CAREER_VERSION (et ce controle). */
typedef char check_career_size[(sizeof(Career) == 23268) ? 1 : -1];
typedef char check_career_v2[(offsetof(Career, ext) == 23256) ? 1 : -1];   /* taille de la version 2 */
typedef char check_career_fits[(sizeof(Career) < 0xFFFF) ? 1 : -1];
typedef char check_pc_size[(sizeof(PlayerCareer) == 20 && sizeof(ClubState) == 20) ? 1 : -1];

const char *const training_names[TRAIN_COUNT] = { "Équilibré", "Attaque", "Défense", "Physique", "Technique" };
const char *const facility_names[FAC_COUNT] = { "Terrain", "Centre d'entraînement", "Centre de formation", "Tribunes" };
const char *const staff_names[STAFF_COUNT] = { "Préparateur physique", "Recruteur", "Médecin" };
const char *const status_names[STATUS_COUNT] = { "Remplaçant", "Rotation", "Titulaire", "Joueur clé", "Capitaine" };
const char *const formation_names[FORMATION_COUNT] = { "2-2 (carré)", "1-2-1 (losange)", "2-1-1 (sapin)", "1-1-2 (attaque)" };
const char *const mentality_names[3] = { "Défensive", "Équilibrée", "Offensive" };
const char *const taker_names[TAKER_COUNT] = { "Penalty", "Coup franc", "Corner" };
const char *const cup_names[DIVISIONS] = {
    "Tournoi de quartier", "Coupe communale", "Coupe régionale", "Coupe nationale", "Coupe africaine"
};
const char *const region_names[5] = { "Afrique de l'Ouest", "Afrique centrale", "Afrique de l'Est",
                                      "Afrique australe", "Afrique du Nord" };
const char *const nation_names[8] = {
    "Sélection du Golfe", "Sélection du Sahel", "Sélection des Grands Lacs", "Sélection de la Savane",
    "Sélection du Fleuve", "Sélection des Plateaux", "Sélection du Désert", "Sélection de la Côte"
};

/* Calendrier : C = coupe, L = championnat. */
static const uint8_t week_comp[SEASON_WEEKS] = { 0, 0, 1, 0, 0, 1, 0, 0, 1, 0 };

/* ---------- outils ---------- */

float c_frand(uint32_t *s)
{
    Rng r = { *s };
    uint32_t v = rng_next(&r);
    *s = r.s;
    return (float)(v >> 8) / 16777216.0f;
}

int c_irand(uint32_t *s, int lo, int hi)
{
    if (hi <= lo) return lo;
    Rng r = { *s };
    int v = rng_range(&r, lo, hi);
    *s = r.s;
    return v;
}

static int poisson(uint32_t *s, float lambda)
{
    float l = expf(-lambda), p = 1.0f;
    int k = 0;
    do { k++; p *= c_frand(s); } while (p > l && k < 12);
    return k - 1;
}

int c_week_comp(int week) { return week >= 0 && week < SEASON_WEEKS ? week_comp[week] : COMP_LEAGUE; }

int c_league_round(int week)
{
    int n = 0;
    for (int w = 0; w < week && w < SEASON_WEEKS; w++) n += week_comp[w] == COMP_LEAGUE;
    return n;
}

int c_cup_round(int week)
{
    int n = 0;
    for (int w = 0; w < week && w < SEASON_WEEKS; w++) n += week_comp[w] == COMP_CUP;
    return n;
}

int c_div_clubs(const Career *c, int division, int out[DIV_CLUBS])
{
    int n = 0;
    for (int i = 0; i < WORLD_CLUBS && n < DIV_CLUBS; i++)
        if (c->cs[i].division == division) out[n++] = i;
    for (int i = n; i < DIV_CLUBS; i++) out[i] = out[0];
    return n;
}

int c_code_club(int code) { return code >= 0 && code < CODE_RESERVE ? code / SQUAD_SIZE : -1; }
int c_code_slot(int code) { return code >= 0 && code < CODE_RESERVE ? code % SQUAD_SIZE : -1; }
int c_user_division(const Career *c) { return c->cs[c->club].division; }

int c_is_avatar(const Career *c, int code)
{
    return c->mode == CAREER_PLAYER && code == c->club * SQUAD_SIZE + c->avatar;
}

void c_add_streak(Career *c, int result)
{
    int w = c->streak & 0xFF, l = c->streak >> 8;
    if (result == 0) { w = w < 255 ? w + 1 : w; l = 0; }
    else if (result == 2) { l = l < 255 ? l + 1 : l; w = 0; }
    else { w = 0; l = 0; }
    c->streak = (uint16_t)(w | (l << 8));
}
int c_wins_streak(const Career *c) { return c->streak & 0xFF; }
int c_loss_streak(const Career *c) { return c->streak >> 8; }

/* ---------- joueurs ---------- */

PlayerData *career_player(Career *c, int code)
{
    if (code >= 0 && code < CODE_RESERVE) return &c->clubs[code / SQUAD_SIZE].squad[code % SQUAD_SIZE];
    if (code >= CODE_RESERVE && code < CODE_FREE) return &c->reserve[code - CODE_RESERVE];
    if (code >= CODE_FREE && code < CODE_FREE + FREE_AGENTS) return &c->free_agents[code - CODE_FREE];
    return &c->clubs[0].squad[0];
}

PlayerCareer *career_pcareer(Career *c, int code)
{
    if (code >= 0 && code < CODE_RESERVE) return &c->pc[code / SQUAD_SIZE][code % SQUAD_SIZE];
    if (code >= CODE_RESERVE && code < CODE_FREE) return &c->reserve_pc[code - CODE_RESERVE];
    if (code >= CODE_FREE && code < CODE_FREE + FREE_AGENTS) return &c->free_pc[code - CODE_FREE];
    return &c->pc[0][0];
}

const PlayerData *career_player_c(const Career *c, int code) { return career_player((Career *)c, code); }
const PlayerCareer *career_pcareer_c(const Career *c, int code) { return career_pcareer((Career *)c, code); }

int career_squad_code(const Career *c, int slot)
{
    if (slot < SQUAD_SIZE) return c->club * SQUAD_SIZE + slot;
    return CODE_RESERVE + (slot - SQUAD_SIZE);
}

int career_slot_available(const Career *c, int slot)
{
    const PlayerCareer *pc = career_pcareer_c(c, career_squad_code(c, slot));
    return pc->injury == 0 && pc->suspension == 0;
}

int career_potential(const PlayerData *p)
{
    int ov = player_overall(p);
    return p->pad > ov ? p->pad : ov;
}

int career_wage_for(const PlayerData *p, int division)
{
    int ov = player_overall(p);
    int w = ov * ov / 60 * (4 + division * 3) / 10;
    return w < 3 ? 3 : w;
}

int career_player_value(const Career *c, int code)
{
    const PlayerData *p = career_player_c(c, code);
    int ov = player_overall(p);
    float v = (float)(ov * ov * ov) / 180.0f;
    int age = p->age;
    if (age <= 21) v *= 1.0f + 0.03f * (float)(career_potential(p) - ov);
    else if (age >= 31) v *= 1.0f - 0.12f * (float)(age - 30);
    if (v < 100.0f) v = 100.0f;
    const PlayerCareer *pc = career_pcareer_c(c, code);
    if (pc->contract == 0 && code < CODE_RESERVE) v *= 0.6f;
    return (int)v / 10 * 10;
}

float career_avg_rating(const PlayerCareer *pc)
{
    return pc->s_matches ? (float)pc->s_rating / 10.0f / (float)pc->s_matches : 0.0f;
}

void c_init_player(Career *c, PlayerData *p, PlayerCareer *pc, int division, uint32_t *seed)
{
    (void)c;
    memset(pc, 0, sizeof *pc);
    int ov = player_overall(p);
    if (p->pad == 0) {
        int room = (25 - (int)p->age) * 3 / 2;
        if (room < 0) room = 0;
        int pot = ov + c_irand(seed, 0, room + 3);
        p->pad = (uint8_t)c_clamp(pot, ov, 94);
    }
    pc->contract = (uint8_t)c_irand(seed, 1, 4);
    pc->form = 3;
    pc->fitness = 100;
    pc->morale = (uint8_t)c_irand(seed, 55, 80);
    pc->wage = (uint16_t)career_wage_for(p, division);
}

void c_make_youth(PlayerData *p, uint32_t *seed, int division, int pos, int number, int quality)
{
    Rng r = { *seed };
    int tier = c_clamp(division - 1 + quality / 2, 0, TIER_AFRICAN);
    player_generate(p, &r, tier, (Position)pos, number);
    *seed = r.s ^ 0x9E3779B9u;
    p->age = (uint8_t)c_irand(seed, 16, 19);
    for (int a = 0; a < ATTR_COUNT; a++) p->attr[a] = (uint8_t)c_clamp(p->attr[a] - 4, 10, 99);
    int ov = player_overall(p);
    p->pad = (uint8_t)c_clamp(ov + c_irand(seed, 6, 16) + quality * 3, ov + 4, 94);
}

int career_club_overall(const Career *c, int world) { return club_overall(&c->clubs[world]); }

/* Points de progression : positifs (jeune, loin du potentiel), negatifs (veteran). */
static void grow_player(PlayerData *p, int points, uint32_t *seed)
{
    static const uint8_t key[POS_COUNT][4] = {
        { ATTR_DEFENSE, ATTR_BALANCE, ATTR_CONTROL, ATTR_ACCEL },
        { ATTR_DEFENSE, ATTR_BALANCE, ATTR_STAMINA, ATTR_POWER },
        { ATTR_PASS, ATTR_CONTROL, ATTR_TECHNIQUE, ATTR_STAMINA },
        { ATTR_SHOT, ATTR_ACCURACY, ATTR_SPEED, ATTR_TECHNIQUE },
    };
    int pos = p->position % POS_COUNT;
    for (int k = 0; k < points; k++) {
        int a = c_frand(seed) < 0.6f ? key[pos][c_irand(seed, 0, 3)] : c_irand(seed, 0, ATTR_COUNT - 1);
        if (p->attr[a] < 99) p->attr[a]++;
    }
    for (int k = 0; k < -points; k++) {
        int a = c_frand(seed) < 0.6f ? c_irand(seed, ATTR_SPEED, ATTR_STAMINA) : c_irand(seed, 0, ATTR_COUNT - 1);
        if (p->attr[a] > 20) p->attr[a]--;
    }
}

static int season_growth(const PlayerData *p, uint32_t *seed, int bonus)
{
    int ov = player_overall(p), gap = career_potential(p) - ov, age = p->age;
    int g;   /* progression de la note sur la saison */
    if (age <= 21) g = 2 + gap / 4 + c_irand(seed, 0, 2);
    else if (age <= 24) g = 1 + gap / 5 + c_irand(seed, 0, 1);
    else if (age <= 27) g = gap / 8 + c_irand(seed, 0, 1);
    else if (age <= 30) g = c_irand(seed, -1, 0);
    else if (age <= 33) g = c_irand(seed, -2, -1);
    else g = c_irand(seed, -4, -2);
    if (g > 0) {
        if (g > gap) g = gap > 0 ? gap : 0;
        if (g > 0) g += bonus / 2;
    }
    return g * 8;   /* environ 8 points d'attributs par point de note */
}

/* ---------- creation ---------- */

static void world_init(Career *c)
{
    database_generate(c->clubs);
    for (int i = 0; i < WORLD_CLUBS; i++) {
        ClubState *s = &c->cs[i];
        memset(s, 0, sizeof *s);
        s->division = (uint8_t)(i / DIV_CLUBS);
        s->rival = (uint8_t)(i ^ 1);
        s->reputation = (uint8_t)c_clamp(8 + s->division * 20 + c_irand(&c->seed, 0, 10), 0, 100);
        s->budget = 2500 * (s->division + 1) * (s->division + 1);
        for (int k = 0; k < SQUAD_SIZE; k++)
            c_init_player(c, &c->clubs[i].squad[k], &c->pc[i][k], s->division, &c->seed);
    }
    for (int k = 0; k < FREE_AGENTS; k++) {
        Rng r = { c->seed + (uint32_t)k * 7919u };
        player_generate(&c->free_agents[k], &r, c_irand(&c->seed, 0, 2), (Position)(k % POS_COUNT), 20 + k);
        c->free_agents[k].age = (uint8_t)c_irand(&c->seed, 24, 32);
        c_init_player(c, &c->free_agents[k], &c->free_pc[k], 1, &c->seed);
    }
}

static void common_init(Career *c, int mode, int difficulty, uint32_t seed)
{
    memset(c, 0, sizeof *c);
    c->mode = (uint8_t)mode;
    c->difficulty = (uint8_t)c_clamp(difficulty, 0, 3);
    c->seed = seed ? seed : 0xC0FFEEu;
    c->training = TRAIN_BALANCED;
    c->intensity = 1;
    c->mentality = 1;
    c->formation = FORM_22;
    c->president = 60;
    c->fans = 45;
    c->cohesion = 60;
    world_init(c);
}

static void season_start(Career *c);

void career_new_team(Career *c, const ClubData *club, int difficulty, uint32_t seed)
{
    common_init(c, CAREER_TEAM, difficulty, seed);
    int idx = -1;
    for (int i = 0; i < WORLD_CLUBS; i++)
        if (strcmp(c->clubs[i].name, club->name) == 0) idx = i;
    if (idx < 0 || idx >= DIV_CLUBS) {
        /* club cree (ou d'un autre niveau) : il remplace un club de quartier */
        if (idx < 0) idx = DIV_CLUBS - 1;
        else {
            /* club de la base d'un niveau superieur : on repart du quartier avec lui */
            int dst = DIV_CLUBS - 1;
            ClubData t = c->clubs[dst];
            c->clubs[dst] = c->clubs[idx];
            c->clubs[idx] = t;
            idx = dst;
        }
        c->clubs[idx] = *club;
        for (int k = 0; k < SQUAD_SIZE; k++) {
            c->clubs[idx].squad[k].pad = 0;
            if (c->clubs[idx].squad[k].age < 16) c->clubs[idx].squad[k].age = 22;
            c_init_player(c, &c->clubs[idx].squad[k], &c->pc[idx][k], 0, &c->seed);
        }
    }
    c->club = (uint8_t)idx;
    c->money = 2500;
    for (int k = 0; k < RESERVE_SIZE; k++) {
        static const uint8_t pos[RESERVE_SIZE] = { POS_GK, POS_DEF, POS_MID, POS_ATT };
        c_make_youth(&c->reserve[k], &c->seed, 0, pos[k], 13 + k, 0);
        c_init_player(c, &c->reserve[k], &c->reserve_pc[k], 0, &c->seed);
        c->reserve_pc[k].contract = 2;
    }
    for (int k = 0; k < SQUAD_SIZE; k++)
        if (c->pc[idx][k].contract < 1) c->pc[idx][k].contract = 1;
    season_start(c);
    career_message(c, MSG_BOARD, "Bienvenue au %s ! Le président attend : %s.", c->clubs[idx].name,
                   career_objective(c));
}

static void place_avatar(Career *c, int world, const PlayerData *avatar)
{
    ClubData *club = &c->clubs[world];
    int slot = -1;
    if (avatar->position == POS_GK) slot = 0;
    for (int i = 1; i < STARTERS && slot < 0; i++)
        if (club->squad[i].position == avatar->position) slot = i;
    if (slot < 0) slot = STARTERS - 1;
    club->squad[slot] = *avatar;
    c->pc[world][slot].injury = c->pc[world][slot].suspension = 0;
    c->club = (uint8_t)world;
    c->avatar = (uint8_t)slot;
}

void career_new_player(Career *c, const PlayerData *avatar, int difficulty, uint32_t seed)
{
    common_init(c, CAREER_PLAYER, difficulty, seed);
    int world = c_irand(&c->seed, 0, DIV_CLUBS - 1);
    PlayerData p = *avatar;
    Rng r = { c->seed };
    PlayerData base;
    player_generate(&base, &r, TIER_NEIGHBOURHOOD, (Position)(p.position % POS_COUNT), p.number);
    memcpy(p.attr, base.attr, sizeof p.attr);
    for (int a = 0; a < ATTR_COUNT; a++) if (p.attr[a] > 58) p.attr[a] = 58;
    p.age = 17;
    p.pad = 90;
    place_avatar(c, world, &p);
    PlayerCareer *pc = &c->pc[world][c->avatar];
    c_init_player(c, &c->clubs[world].squad[c->avatar], pc, 0, &c->seed);
    pc->contract = 2;
    pc->morale = 75;
    c->wage = 20;
    pc->wage = 20;
    c->money = 300;
    c->coach = 38;
    c->status = STATUS_ROTATION;
    c->popularity = 3;
    c->attr_points = 5;
    season_start(c);
    career_message(c, MSG_AGENT, "Repéré sur un terrain de quartier, vous signez au %s. Gagnez votre place !",
                   c->clubs[world].name);
}

void career_become_manager(Career *c)
{
    int world = c->club;
    PlayerData *av = &c->clubs[world].squad[c->avatar];
    c_make_youth(av, &c->seed, c->cs[world].division, av->position % POS_COUNT, av->number, 1);
    c_init_player(c, av, &c->pc[world][c->avatar], c->cs[world].division, &c->seed);
    c->mode = CAREER_TEAM;
    c->phase = PHASE_SEASON_END;
    c->retired = 0;
    c->money = 3000 + 1000 * c->cs[world].division;
    c->president = 70;
    c->fans = 70;
    c->cohesion = 65;
    c->captain = 0;
    memset(c->takers, 0, sizeof c->takers);
    c->offer_count = 0;
    c->event_id = 0;
    for (int k = 0; k < RESERVE_SIZE; k++) {
        static const uint8_t pos[RESERVE_SIZE] = { POS_GK, POS_DEF, POS_MID, POS_ATT };
        c_make_youth(&c->reserve[k], &c->seed, c->cs[world].division, pos[k], 13 + k, 0);
        c_init_player(c, &c->reserve[k], &c->reserve_pc[k], c->cs[world].division, &c->seed);
    }
    career_message(c, MSG_BOARD, "Le %s confie son banc à sa légende. Une nouvelle carrière commence !",
                   c->clubs[world].name);
}

void career_from_legacy(Career *c, const CareerLegacy *l)
{
    int tier = c_clamp(l->tier, 0, DIVISIONS - 1);
    if (l->mode == CAREER_PLAYER) {
        PlayerData av = l->club.squad[c_clamp(l->avatar, 0, SQUAD_SIZE - 1)];
        common_init(c, CAREER_PLAYER, l->difficulty, l->seed);
        int world = tier * DIV_CLUBS + c_irand(&c->seed, 0, DIV_CLUBS - 1);
        av.pad = 90;
        place_avatar(c, world, &av);
        PlayerCareer *pc = &c->pc[world][c->avatar];
        c_init_player(c, &c->clubs[world].squad[c->avatar], pc, tier, &c->seed);
        pc->contract = 2;
        c->wage = career_wage_for(&av, tier);
        pc->wage = (uint16_t)c->wage;
        c->coach = 55;
        c->status = (uint8_t)career_status_of(c->coach);
        c->xp = (uint16_t)c_clamp(l->xp, 0, 65000);
        c->attr_points = (uint16_t)c_clamp(l->attr_points, 0, 999);
        c->c_matches = (uint16_t)c_clamp(l->matches, 0, 65000);
        c->c_goals = (uint16_t)c_clamp(l->goals, 0, 65000);
        c->c_assists = (uint16_t)c_clamp(l->assists, 0, 65000);
        c->c_rating_sum = (uint32_t)(l->rating_sum > 0 ? l->rating_sum : 0);
        c->money = 300 + 200 * tier;
        c->popularity = (uint8_t)c_clamp(5 + l->goals, 0, 60);
    } else {
        career_new_team(c, &l->club, l->difficulty, l->seed);
        if (tier > 0) {
            /* le club retrouve sa division : il echange sa place avec un club de ce niveau */
            int other = tier * DIV_CLUBS + c_irand(&c->seed, 0, DIV_CLUBS - 1);
            uint8_t d = c->cs[other].division;
            c->cs[other].division = c->cs[c->club].division;
            c->cs[c->club].division = d;
        }
        c->money = l->money;
    }
    c->season = (uint8_t)c_clamp(l->season, 0, 200);
    c->won_cup = (uint16_t)c_clamp(l->trophies, 0, 999);
    c->legacy = 1;
    c->inbox_count = 0;
    season_start(c);
    career_message(c, MSG_INFO, "Carrière reprise de l'ancienne version : bienvenue dans le monde persistant !");
}

/* ---------- classements ---------- */

static int table_better(const ClubState *y, const ClubState *x)
{
    if (y->pts != x->pts) return y->pts > x->pts;
    int dy = y->gf - y->ga, dx = x->gf - x->ga;
    if (dy != dx) return dy > dx;
    return y->gf > x->gf;
}

void career_division_table(const Career *c, int division, int order[DIV_CLUBS])
{
    c_div_clubs(c, division, order);
    for (int i = 1; i < DIV_CLUBS; i++) {
        int v = order[i], j = i - 1;
        while (j >= 0 && table_better(&c->cs[v], &c->cs[order[j]])) { order[j + 1] = order[j]; j--; }
        order[j + 1] = v;
    }
}

int career_league_position(const Career *c, int world)
{
    int order[DIV_CLUBS];
    career_division_table(c, c->cs[world].division, order);
    for (int i = 0; i < DIV_CLUBS; i++) if (order[i] == world) return i + 1;
    return DIV_CLUBS;
}

int career_top_scorers(const Career *c, int division, uint16_t out[], int max)
{
    int n = 0;
    int clubs[DIV_CLUBS];
    c_div_clubs(c, division, clubs);
    for (int i = 0; i < DIV_CLUBS; i++)
        for (int k = 0; k < SQUAD_SIZE; k++) {
            int g = c->pc[clubs[i]][k].s_goals;
            if (g == 0) continue;
            int j;
            if (n < max) j = n++;
            else if (c->pc[c_code_club(out[max - 1])][c_code_slot(out[max - 1])].s_goals < g) j = max - 1;
            else continue;
            while (j > 0 && c->pc[c_code_club(out[j - 1])][c_code_slot(out[j - 1])].s_goals < g) { out[j] = out[j - 1]; j--; }
            out[j] = (uint16_t)(clubs[i] * SQUAD_SIZE + k);
        }
    return n;
}

/* ---------- calendrier ---------- */

static int league_pairs(const Career *c, int division, int round, int pairs[DIV_CLUBS / 2][2], int home[DIV_CLUBS / 2])
{
    int t[DIV_CLUBS];
    c_div_clubs(c, division, t);
    int m = DIV_CLUBS - 1, np = 0;
    int r = round % m;
    pairs[np][0] = t[r % m]; pairs[np][1] = t[m]; home[np] = r & 1; np++;
    for (int i = 1; i < DIV_CLUBS / 2; i++) {
        pairs[np][0] = t[(r + i) % m];
        pairs[np][1] = t[(r - i + m) % m];
        home[np] = (r + i) & 1;
        np++;
    }
    return np;
}

static int cup_pairs(const Career *c, int pairs[DIV_CLUBS / 2][2])
{
    int alive[DIV_CLUBS], k = 0, np = 0;
    for (int i = 0; i < DIV_CLUBS; i++) if (c->cs[c->cup_teams[i]].cup_alive) alive[k++] = c->cup_teams[i];
    for (int i = 0; i + 1 < k; i += 2) { pairs[np][0] = alive[i]; pairs[np][1] = alive[i + 1]; np++; }
    return np;
}

int career_next_fixture(const Career *c, Fixture *f)
{
    memset(f, 0, sizeof *f);
    f->opp = -1;
    if (c->phase == PHASE_INTL) {
        if (!c->intl_alive) return 0;
        f->opp = -1 - c->intl_round;
        f->comp = COMP_INTL;
        f->round = c->intl_round;
        f->knockout = c->season % 2 == 1;
        f->home = 1;
        return 1;
    }
    if (c->phase != PHASE_SEASON || c->week >= SEASON_WEEKS) return 0;
    int pairs[DIV_CLUBS / 2][2], home[DIV_CLUBS / 2] = { 0 }, np;
    f->comp = week_comp[c->week];
    if (f->comp == COMP_LEAGUE) {
        f->round = c_league_round(c->week);
        np = league_pairs(c, c_user_division(c), f->round, pairs, home);
    } else {
        f->round = c_cup_round(c->week);
        f->knockout = 1;
        np = cup_pairs(c, pairs);
        for (int i = 0; i < np; i++) home[i] = (f->round + i) & 1;
    }
    for (int i = 0; i < np; i++) {
        if (pairs[i][0] == c->club) { f->opp = pairs[i][1]; f->home = !home[i]; }
        else if (pairs[i][1] == c->club) { f->opp = pairs[i][0]; f->home = home[i]; }
    }
    if (f->opp < 0) return 0;
    f->derby = c->cs[c->club].rival == f->opp || c->cs[f->opp].rival == c->club;
    if (c->mode == CAREER_PLAYER) {
        f->avatar_out = !career_slot_available(c, c->avatar);
        f->avatar_sub = c->sub_entry && !f->avatar_out;
    }
    return 1;
}

/* ---------- club pret pour un match ---------- */

static int attr_delta(const Career *c, int world, const PlayerCareer *pc)
{
    int d = (int)pc->form - 3;
    if (pc->morale > 80) d += 1; else if (pc->morale < 30) d -= 2;
    if (pc->fitness < 50) d -= 3; else if (pc->fitness < 70) d -= 1;
    if (world == c->club && c->mode == CAREER_TEAM) {
        if (c->cohesion > 80) d += 1; else if (c->cohesion < 30) d -= 1;
    }
    return d;
}

void career_match_club(const Career *c, int world, ClubData *out, uint8_t map[SQUAD_SIZE], uint8_t avail[SQUAD_SIZE])
{
    *out = c->clubs[world];
    for (int k = 0; k < SQUAD_SIZE; k++) {
        map[k] = (uint8_t)k;
        const PlayerCareer *pc = &c->pc[world][k];
        avail[k] = pc->injury == 0 && pc->suspension == 0;
    }
    /* titulaire indisponible : remplace par un remplacant disponible du meme poste si possible */
    for (int k = 0; k < STARTERS; k++) {
        if (avail[k]) continue;
        int best = -1;
        for (int pass = 0; pass < 2 && best < 0; pass++)
            for (int j = STARTERS; j < SQUAD_SIZE && best < 0; j++) {
                if (!avail[j]) continue;
                int same = out->squad[j].position == out->squad[k].position;
                int gk_ok = (out->squad[j].position == POS_GK) == (out->squad[k].position == POS_GK);
                if (pass == 0 ? same : gk_ok || k != 0) best = j;
            }
        if (best < 0) continue;
        PlayerData tp = out->squad[k]; out->squad[k] = out->squad[best]; out->squad[best] = tp;
        uint8_t tm = map[k]; map[k] = map[best]; map[best] = tm;
        uint8_t ta = avail[k]; avail[k] = avail[best]; avail[best] = ta;
    }
    /* causerie d'avant-match du manager (9.0) : meme effet sur tout le groupe */
    int talk = world == c->club && c->mode == CAREER_TEAM ? career_talk_effect(c, NULL) : 0;
    for (int k = 0; k < SQUAD_SIZE; k++) {
        int d = attr_delta(c, world, &c->pc[world][map[k]]) + talk;
        for (int a = 0; a < ATTR_COUNT; a++) out->squad[k].attr[a] = (uint8_t)c_clamp(out->squad[k].attr[a] + d, 10, 99);
    }
}

void career_national_club(const Career *c, int n, ClubData *out)
{
    memset(out, 0, sizeof *out);
    uint32_t s = 0xA11CE5u + (uint32_t)c->season * 131u + (uint32_t)(n + 2) * 977u;
    Rng r = { s };
    int nation = n < 0 ? 0 : 1 + (int)((c->season * 3u + (unsigned)n) % 7u);
    club_generate(out, &r, TIER_AFRICAN, nation);
    snprintf(out->name, CLUB_NAME_LEN, "%s", nation_names[nation]);
    club_make_abbr(out);
    if (n < 0) {
        /* selection du joueur : l'avatar et les meilleurs joueurs du monde a chaque poste */
        static const uint8_t layout[SQUAD_SIZE] = { POS_GK, POS_DEF, POS_DEF, POS_MID, POS_ATT, POS_DEF, POS_MID, POS_ATT };
        uint8_t used[WORLD_CLUBS * SQUAD_SIZE] = { 0 };
        int av_code = c->club * SQUAD_SIZE + c->avatar;
        used[av_code] = 1;
        const PlayerData *av = &c->clubs[c->club].squad[c->avatar];
        int av_slot = av->position == POS_GK ? 0 : av->position == POS_DEF ? 1 : av->position == POS_MID ? 3 : 4;
        for (int k = 0; k < SQUAD_SIZE; k++) {
            if (k == av_slot) { out->squad[k] = *av; continue; }
            int best = -1, bv = -1;
            for (int code = 0; code < WORLD_CLUBS * SQUAD_SIZE; code++) {
                const PlayerData *p = &c->clubs[code / SQUAD_SIZE].squad[code % SQUAD_SIZE];
                if (used[code] || p->position != layout[k]) continue;
                int ov = player_overall(p);
                if (ov > bv) { bv = ov; best = code; }
            }
            if (best >= 0) { used[best] = 1; out->squad[k] = c->clubs[best / SQUAD_SIZE].squad[best % SQUAD_SIZE]; }
        }
        out->shirt_home = 5; out->shorts_home = 1; out->shirt_away = 1; out->shorts_away = 5;
        out->logo_c1 = 5; out->logo_c2 = 3;
    } else {
        for (int k = 0; k < SQUAD_SIZE; k++)
            for (int a = 0; a < ATTR_COUNT; a++)
                out->squad[k].attr[a] = (uint8_t)c_clamp(out->squad[k].attr[a] - 4 + n * 2, 10, 99);
    }
    out->tier = TIER_AFRICAN;
}

/* ---------- simulation ---------- */

void career_simulate(uint32_t *seed, const ClubData *a, const ClubData *b, int *ga, int *gb)
{
    float oa = (float)club_overall(a) * 1.03f, ob = (float)club_overall(b);
    float ra = oa / (ob > 1.0f ? ob : 1.0f);
    /* lecture tactique (9.0) : un style qui contre celui de l'adversaire pese dans les matchs simules */
    ra *= 1.0f + 0.05f * (float)career_style_matchup(a->style % STYLE_COUNT, b->style % STYLE_COUNT);
    *ga = poisson(seed, 1.7f * ra * ra);
    *gb = poisson(seed, 1.7f / (ra * ra));
}

static int weighted_pick(Career *c, int world, int slots, int for_assist)
{
    static const int w_goal[POS_COUNT] = { 0, 2, 5, 10 };
    static const int w_assist[POS_COUNT] = { 1, 3, 9, 6 };
    int w[SQUAD_SIZE], total = 0;
    for (int k = 0; k < slots; k++) {
        const PlayerData *p = &c->clubs[world].squad[k];
        int base = (for_assist ? w_assist : w_goal)[p->position % POS_COUNT];
        int attr = for_assist ? p->attr[ATTR_PASS] : p->attr[ATTR_SHOT];
        w[k] = c->pc[world][k].injury || c->pc[world][k].suspension ? 0 : base * (attr + 20);
        total += w[k];
    }
    if (total <= 0) return -1;
    int r = c_irand(&c->seed, 0, total - 1);
    for (int k = 0; k < slots; k++) { if (r < w[k]) return k; r -= w[k]; }
    return slots - 1;
}

/* Statistiques individuelles d'un match simule (scorers, notes, cartons). */
static void sim_club_stats(Career *c, int world, int gf, int ga, MatchReport *rep)
{
    MatchReport tmp;
    MatchReport *r = rep ? rep : &tmp;
    if (!rep) memset(r, 0, sizeof *r);
    int lineup[STARTERS + 1], n = 0;
    for (int k = 0; k < SQUAD_SIZE && n < STARTERS; k++)
        if (!c->pc[world][k].injury && !c->pc[world][k].suspension) lineup[n++] = k;
    for (int k = STARTERS; k < SQUAD_SIZE && n < STARTERS + 1; k++)
        if (!c->pc[world][k].injury && !c->pc[world][k].suspension) {
            int dup = 0;
            for (int j = 0; j < n; j++) dup |= lineup[j] == k;
            if (!dup) { lineup[n++] = k; break; }
        }
    for (int i = 0; i < n; i++) r->played[lineup[i]] = 1;
    for (int g = 0; g < gf; g++) {
        int s = weighted_pick(c, world, SQUAD_SIZE, 0);
        if (s < 0 || !r->played[s]) s = lineup[c_irand(&c->seed, 1, n - 1 > 0 ? n - 1 : 0)];
        r->goals[s]++;
        if (c_frand(&c->seed) < 0.7f) {
            int a = weighted_pick(c, world, SQUAD_SIZE, 1);
            if (a >= 0 && a != s && r->played[a]) r->assists[a]++;
        }
    }
    float base = gf > ga ? 6.8f : gf == ga ? 6.3f : 5.8f;
    int club_ov = club_overall(&c->clubs[world]);
    float best = 0.0f;
    r->motm = -1;
    for (int i = 0; i < n; i++) {
        int k = lineup[i];
        const PlayerData *p = &c->clubs[world].squad[k];
        float rt = base + 0.9f * r->goals[k] + 0.5f * r->assists[k] + 0.03f * (float)(player_overall(p) - club_ov)
                 + (c_frand(&c->seed) - 0.5f) * 1.2f;
        if (p->position == POS_GK) rt += ga == 0 ? 1.0f : -0.25f * (float)ga;
        if (p->position == POS_DEF && ga == 0) rt += 0.4f;
        if (c_frand(&c->seed) < 0.08f) { r->cards[k] = 1; rt -= 0.3f; }
        if (c_frand(&c->seed) < 0.008f) { r->red[k] = 1; r->cards[k] = 1; rt -= 1.0f; }
        rt = rt < 3.0f ? 3.0f : rt > 10.0f ? 10.0f : rt;
        r->rating[k] = rt;
        if (rt > best) { best = rt; r->motm = k; }
    }
    r->gf = gf; r->ga = ga;
}

static int fitness_cost(const PlayerData *p) { return 26 - p->attr[ATTR_STAMINA] / 10; }

/* Applique les statistiques d'un match a un club (saison, forme, moral, fraicheur, cartons, blessures). */
static void apply_club_match(Career *c, int world, const MatchReport *r, int result, WeekSummary *ws)
{
    int user = world == c->club;
    for (int k = 0; k < SQUAD_SIZE; k++) {
        PlayerCareer *pc = &c->pc[world][k];
        PlayerData *p = &c->clubs[world].squad[k];
        if (pc->suspension > 0) pc->suspension--;
        if (!r->played[k]) {
            if (user && c->mode == CAREER_TEAM && pc->injury == 0) pc->morale = (uint8_t)c_clamp(pc->morale - 2, 0, 100);
            continue;
        }
        pc->s_matches = (uint8_t)c_clamp(pc->s_matches + 1, 0, 255);
        pc->s_goals = (uint8_t)c_clamp(pc->s_goals + r->goals[k], 0, 255);
        pc->s_assists = (uint8_t)c_clamp(pc->s_assists + r->assists[k], 0, 255);
        int rt10 = (int)(r->rating[k] * 10.0f + 0.5f);
        if (rt10 <= 0) rt10 = 60;
        pc->s_rating = (uint16_t)c_clamp(pc->s_rating + rt10, 0, 65000);
        if (r->motm == k) pc->s_motm++;
        /* forme : tend vers la note du match */
        int target = rt10 >= 75 ? 5 : rt10 >= 68 ? 4 : rt10 >= 60 ? 3 : rt10 >= 53 ? 2 : 1;
        pc->form = (uint8_t)c_clamp(pc->form + (target > pc->form) - (target < pc->form), 1, 5);
        pc->morale = (uint8_t)c_clamp(pc->morale + (result == 0 ? 3 : result == 2 ? -3 : 0) + (rt10 >= 70) * 2, 0, 100);
        pc->fitness = (uint8_t)c_clamp(pc->fitness - fitness_cost(p), 0, 100);
        /* cartons : 1 match apres un rouge (2 en cas de rouge direct), 1 match tous les 3 jaunes */
        if (r->red[k]) { pc->suspension = 2; pc->s_cards++; }
        else if (r->cards[k]) {
            pc->s_cards++;
            pc->yellows++;
            if (pc->yellows >= 3) { pc->yellows = 0; pc->suspension = 1; }
        }
        /* blessures : plus probables quand le joueur est fatigue */
        float risk = 0.025f + (pc->fitness < 45 ? 0.03f : 0.0f);
        if (user) risk *= 1.0f - 0.15f * (float)c->staff[STAFF_FITNESS];
        if (c_frand(&c->seed) < risk && pc->injury == 0) {
            int weeks = c_irand(&c->seed, 1, 4);
            if (user && c->staff[STAFF_DOCTOR] >= 2 && weeks > 1) weeks--;
            pc->injury = (uint8_t)weeks;
            if (user && ws && ws->n_injured < 3) {
                ws->injured[ws->n_injured] = k;
                ws->injured_weeks[ws->n_injured] = weeks;
                ws->n_injured++;
            }
            if (user) career_message(c, MSG_INJURY, "%s est blessé : %d semaine%s d'absence.", p->name, weeks,
                                     weeks > 1 ? "s" : "");
        }
    }
}

static void league_result(Career *c, int a, int b, int ga, int gb)
{
    ClubState *sa = &c->cs[a], *sb = &c->cs[b];
    sa->played++; sb->played++;
    sa->gf = (uint8_t)c_clamp(sa->gf + ga, 0, 255); sa->ga = (uint8_t)c_clamp(sa->ga + gb, 0, 255);
    sb->gf = (uint8_t)c_clamp(sb->gf + gb, 0, 255); sb->ga = (uint8_t)c_clamp(sb->ga + ga, 0, 255);
    int ra = ga > gb ? 1 : ga == gb ? 2 : 3, rb = ra == 1 ? 3 : ra == 3 ? 1 : 2;
    if (ra == 1) { sa->won++; sb->lost++; sa->pts += 3; }
    else if (ra == 3) { sb->won++; sa->lost++; sb->pts += 3; }
    else { sa->drawn++; sb->drawn++; sa->pts++; sb->pts++; }
    sa->form5 = (uint16_t)(((sa->form5 << 2) | ra) & 0x3FF);
    sb->form5 = (uint16_t)(((sb->form5 << 2) | rb) & 0x3FF);
}

/* Match simule entre deux clubs de l'IA (championnat ou coupe). */
static void sim_ai_match(Career *c, int a, int b, int knockout)
{
    int ga, gb;
    career_simulate(&c->seed, &c->clubs[a], &c->clubs[b], &ga, &gb);
    MatchReport ra, rb;
    memset(&ra, 0, sizeof ra);
    memset(&rb, 0, sizeof rb);
    sim_club_stats(c, a, ga, gb, &ra);
    sim_club_stats(c, b, gb, ga, &rb);
    int res = ga > gb ? 0 : ga == gb ? 1 : 2;
    apply_club_match(c, a, &ra, res, NULL);
    apply_club_match(c, b, &rb, 2 - res, NULL);
    if (knockout) {
        int a_wins = ga > gb || (ga == gb && c_frand(&c->seed) < 0.5f);
        c->cs[a_wins ? b : a].cup_alive = 0;
    } else {
        league_result(c, a, b, ga, gb);
    }
}

void career_simulate_match(Career *c, MatchReport *r, SimEvent *ev, int *nev)
{
    Fixture f;
    memset(r, 0, sizeof *r);
    *nev = 0;
    if (!career_next_fixture(c, &f)) return;
    ClubData me, opp;
    uint8_t map[SQUAD_SIZE], avail[SQUAD_SIZE];
    if (f.comp == COMP_INTL) career_national_club(c, -1, &me);
    else {
        career_match_club(c, c->club, &me, map, avail);
        (void)map; (void)avail;
    }
    if (f.comp == COMP_INTL) career_national_club(c, f.round, &opp);
    else opp = c->clubs[f.opp];
    float oa = (float)club_overall(&me) * (f.home ? 1.03f : 1.0f), ob = (float)club_overall(&opp);
    oa *= 1.0f - 0.03f * (float)(c->difficulty - 1);
    float ra = oa / (ob > 1.0f ? ob : 1.0f);
    /* lecture tactique (9.0) : un style qui contre celui de l'adversaire pese dans les matchs simules */
    ra *= 1.0f + 0.05f * (float)career_style_matchup(me.style % STYLE_COUNT, opp.style % STYLE_COUNT);
    int gf = poisson(&c->seed, 1.7f * ra * ra), ga = poisson(&c->seed, 1.7f / (ra * ra));
    if (f.comp == COMP_INTL) {
        /* statistiques de la selection : uniquement l'avatar compte */
        memset(r, 0, sizeof *r);
        int av_goals = 0;
        for (int g = 0; g < gf; g++) if (c_frand(&c->seed) < 0.3f) av_goals++;
        const PlayerData *av = &c->clubs[c->club].squad[c->avatar];
        int s = av->position == POS_GK ? 0 : av->position == POS_DEF ? 1 : av->position == POS_MID ? 3 : 4;
        r->played[s] = 1;
        r->goals[s] = (uint8_t)av_goals;
        r->rating[s] = (float)c_clamp((int)(62 + av_goals * 9 + (gf - ga) * 4 + c_irand(&c->seed, -6, 6)), 30, 100) / 10.0f;
        r->gf = gf; r->ga = ga;
        r->motm = -1;
    } else {
        sim_club_stats(c, c->club, gf, ga, r);
        if (c->mode == CAREER_PLAYER && !f.avatar_out && !r->played[c->avatar]) {
            r->played[c->avatar] = 1;
            r->rating[c->avatar] = 6.0f;
        }
        if (c->mode == CAREER_PLAYER && f.avatar_out) r->played[c->avatar] = 0;
    }
    r->winner = gf > ga ? 0 : gf < ga ? 1 : -1;
    if (r->winner < 0 && f.knockout) { r->winner = c_frand(&c->seed) < 0.5f ? 0 : 1; r->pens = 1; }
    /* resume : buts et cartons dans l'ordre des minutes */
    for (int k = 0; k < SQUAD_SIZE && *nev < SIM_EVENTS; k++) {
        for (int g = 0; g < r->goals[k] && *nev < SIM_EVENTS; g++)
            ev[(*nev)++] = (SimEvent){ (uint8_t)c_irand(&c->seed, 1, 90), 0, 0, (uint8_t)k };
        if (r->cards[k] && *nev < SIM_EVENTS) ev[(*nev)++] = (SimEvent){ (uint8_t)c_irand(&c->seed, 10, 90), 0, 1, (uint8_t)k };
    }
    for (int g = 0; g < ga && *nev < SIM_EVENTS; g++) {
        int s = f.comp == COMP_INTL ? 4 : weighted_pick(c, f.opp, SQUAD_SIZE, 0);
        ev[(*nev)++] = (SimEvent){ (uint8_t)c_irand(&c->seed, 1, 90), 1, 0, (uint8_t)(s < 0 ? 4 : s) };
    }
    for (int i = 1; i < *nev; i++)
        for (int j = i; j > 0 && ev[j].minute < ev[j - 1].minute; j--) { SimEvent t = ev[j]; ev[j] = ev[j - 1]; ev[j - 1] = t; }
}

/* ---------- semaine ---------- */

static void recover_all(Career *c)
{
    for (int w = 0; w < WORLD_CLUBS; w++)
        for (int k = 0; k < SQUAD_SIZE; k++) {
            PlayerCareer *pc = &c->pc[w][k];
            int rec = 14 + (w == c->club ? 3 * c->staff[STAFF_DOCTOR] : 0);
            pc->fitness = (uint8_t)c_clamp(pc->fitness + rec, 0, 100);
            if (pc->injury > 0) {
                pc->injury--;
                if (w == c->club && pc->injury == 0)
                    career_message(c, MSG_INJURY, "%s est rétabli.", c->clubs[w].squad[k].name);
            }
        }
    for (int k = 0; k < RESERVE_SIZE; k++) {
        PlayerCareer *pc = &c->reserve_pc[k];
        pc->fitness = (uint8_t)c_clamp(pc->fitness + 15, 0, 100);
        if (pc->injury) pc->injury--;
    }
}

/* Entrainement hebdomadaire du club du joueur (carriere equipe). */
static void weekly_training(Career *c)
{
    static const int groups[TRAIN_COUNT][4] = {
        { -1, -1, -1, -1 },
        { ATTR_SHOT, ATTR_ACCURACY, ATTR_POWER, ATTR_CONTROL },
        { ATTR_DEFENSE, ATTR_BALANCE, ATTR_STAMINA, ATTR_CONTROL },
        { ATTR_SPEED, ATTR_ACCEL, ATTR_STAMINA, ATTR_BALANCE },
        { ATTR_TECHNIQUE, ATTR_CONTROL, ATTR_PASS, ATTR_ACCURACY },
    };
    static const float imul[3] = { 0.7f, 1.0f, 1.45f };
    if (c->mode != CAREER_TEAM) return;
    int grew[SQUAD_SIZE + RESERVE_SIZE] = { 0 }, grew_attr[SQUAD_SIZE + RESERVE_SIZE] = { 0 };
    for (int slot = 0; slot < SQUAD_SIZE + RESERVE_SIZE; slot++) {
        int code = career_squad_code(c, slot);
        PlayerData *p = career_player(c, code);
        PlayerCareer *pc = career_pcareer(c, code);
        if (!p->name[0] || pc->injury) continue;
        float chance = 0.2f * (1.0f + 0.2f * (float)c->facilities[FAC_TRAINING]) * imul[c->intensity % 3];
        if (p->age <= 23) chance *= 1.4f; else if (p->age >= 31) chance *= 0.4f;
        if (player_overall(p) < career_potential(p) && c_frand(&c->seed) < chance) {
            int a;
            if (pc->focus > 0 && pc->focus <= ATTR_COUNT) a = pc->focus - 1;
            else if (c->training == TRAIN_BALANCED) a = c_irand(&c->seed, 0, ATTR_COUNT - 1);
            else a = groups[c->training % TRAIN_COUNT][c_irand(&c->seed, 0, 3)];
            if (p->attr[a] < 99) { p->attr[a]++; grew[slot] = 1; grew_attr[slot] = a; }
        }
        if (c->intensity == 2 && slot < SQUAD_SIZE && c_frand(&c->seed) < 0.012f && pc->injury == 0) {
            pc->injury = 1;
            career_message(c, MSG_INJURY, "%s s'est blessé à l'entraînement (1 semaine).", p->name);
        }
        if (c->intensity == 0) pc->fitness = (uint8_t)c_clamp(pc->fitness + 4, 0, 100);
    }
    career_staff_report(c, grew, grew_attr);
}

/* Semaines de coupe sans le club du joueur (elimine) : simulees directement. */
static void world_week(Career *c, int with_user, const MatchReport *r, const Fixture *f, WeekSummary *ws);

static void season_end(Career *c, WeekSummary *ws);

static void skip_dead_weeks(Career *c, WeekSummary *ws)
{
    Fixture f;
    while (c->phase == PHASE_SEASON && c->week < SEASON_WEEKS && !career_next_fixture(c, &f)) {
        world_week(c, 0, NULL, NULL, ws);
        c->week++;
    }
    if (c->phase == PHASE_SEASON && c->week >= SEASON_WEEKS) season_end(c, ws);
}

static void world_week(Career *c, int with_user, const MatchReport *r, const Fixture *f, WeekSummary *ws)
{
    int comp = week_comp[c->week];
    if (comp == COMP_LEAGUE) {
        int round = c_league_round(c->week);
        for (int d = 0; d < DIVISIONS; d++) {
            int pairs[DIV_CLUBS / 2][2], home[DIV_CLUBS / 2];
            int np = league_pairs(c, d, round, pairs, home);
            for (int i = 0; i < np; i++) {
                int a = pairs[i][0], b = pairs[i][1];
                if (with_user && (a == c->club || b == c->club)) continue;
                if (home[i]) { int t = a; a = b; b = t; }
                sim_ai_match(c, a, b, 0);
            }
        }
    } else {
        int pairs[DIV_CLUBS / 2][2];
        int np = cup_pairs(c, pairs);
        for (int i = 0; i < np; i++) {
            if (with_user && (pairs[i][0] == c->club || pairs[i][1] == c->club)) continue;
            sim_ai_match(c, pairs[i][0], pairs[i][1], 1);
        }
    }
    (void)r; (void)f;
    recover_all(c);
    weekly_training(c);
    career_finance_week(c, with_user && f && f->home);
    career_market_week(c);
    (void)ws;
}

void career_play_week(Career *c, const MatchReport *r, WeekSummary *ws)
{
    WeekSummary dummy;
    if (!ws) ws = &dummy;
    memset(ws, 0, sizeof *ws);
    int unread0 = career_unread(c);
    Fixture f;
    if (!career_next_fixture(c, &f)) return;
    int result = r->winner == 0 ? 0 : r->winner < 0 ? 1 : 2;

    if (f.comp == COMP_INTL) {
        int s = -1;
        for (int k = 0; k < SQUAD_SIZE; k++) if (r->played[k] && (s < 0 || r->goals[k])) s = k;
        const PlayerData *av = &c->clubs[c->club].squad[c->avatar];
        s = av->position == POS_GK ? 0 : av->position == POS_DEF ? 1 : av->position == POS_MID ? 3 : 4;
        c->caps++;
        c->intl_goals = (uint16_t)(c->intl_goals + r->goals[s]);
        c->popularity = (uint8_t)c_clamp(c->popularity + 2 + r->goals[s] * 2, 0, 100);
        int knockout = c->season % 2 == 1;
        if (knockout) {
            if (r->winner != 0) {
                c->intl_alive = 0;
                career_message(c, MSG_RESULT, "Coupe des nations : la %s est éliminée.", nation_names[0]);
            } else if (++c->intl_round >= 3) {
                c->intl_alive = 0;
                c->won_intl++;
                c->popularity = (uint8_t)c_clamp(c->popularity + 15, 0, 100);
                if (c->history_count) c->history[c->history_count - 1].intl = 2;
                career_message(c, MSG_AWARD, "CHAMPIONS D'AFRIQUE ! La %s remporte la coupe des nations !", nation_names[0]);
            }
        } else {
            c->intl_alive = 0;
            career_message(c, MSG_RESULT, "Match amical de la sélection : %d - %d.", r->gf, r->ga);
        }
        if (!c->intl_alive) c->phase = PHASE_SEASON_END;
        career_check_achievements(c);
        ws->new_messages = career_unread(c) - unread0;
        return;
    }

    /* 1. match du club du joueur */
    if (f.comp == COMP_LEAGUE) {
        if (f.home) league_result(c, c->club, f.opp, r->gf, r->ga);
        else league_result(c, f.opp, c->club, r->ga, r->gf);
    } else {
        int won = r->winner == 0;
        c->cs[won ? f.opp : c->club].cup_alive = 0;
        if (won) c->cup_round++;
    }
    MatchReport opp_rep;
    memset(&opp_rep, 0, sizeof opp_rep);
    sim_club_stats(c, f.opp, r->ga, r->gf, &opp_rep);
    apply_club_match(c, c->club, r, result, ws);
    apply_club_match(c, f.opp, &opp_rep, 2 - result, NULL);
    if (c->result_count < SEASON_WEEKS) {
        MatchRecord *h = &c->results[c->result_count++];
        h->opp = (uint8_t)f.opp; h->comp = (uint8_t)f.comp;
        h->gf = (uint8_t)c_clamp(r->gf, 0, 255); h->ga = (uint8_t)c_clamp(r->ga, 0, 255);
        h->pens = r->pens ? (r->winner == 0 ? 1 : 2) : 0;
        h->home = (uint8_t)f.home;
    }
    c_add_streak(c, result);
    int d = c_user_division(c);
    if (c->mode == CAREER_TEAM) {
        c->ledger_in[2] += (result == 0 ? 160 : result == 1 ? 50 : 0) * (d + 1);
        c->money += (result == 0 ? 160 : result == 1 ? 50 : 0) * (d + 1);
    } else {
        int bonus = (result == 0 ? 30 : 0) * (d + 1) + r->goals[c->avatar] * 15 * (d + 1);
        c->money += bonus;
    }

    /* 2. le reste du monde, recuperation, entrainement, finances, marche */
    world_week(c, 1, r, &f, ws);

    /* 3. recit : confiance, objectifs, evenements, messages */
    career_story_week(c, r, &f);
    if (c->mode == CAREER_PLAYER && r->played[c->avatar]) {
        int gain = 20 + (int)(r->rating[c->avatar] * 6.0f) + r->goals[c->avatar] * 15 + r->assists[c->avatar] * 10;
        for (int i = 0; i < 2; i++) {
            int kind = c->obj_kind[i], v = c->obj_value[i], ok = 0, s = c->avatar;
            switch (kind) {
            case OBJ_GOALS:    ok = r->goals[s] >= v; break;
            case OBJ_ASSISTS:  ok = r->assists[s] >= v; break;
            case OBJ_RATING:   ok = r->rating[s] * 10.0f >= (float)v; break;
            case OBJ_TACKLES:  ok = r->tackles[s] >= v; break;
            case OBJ_PASSES:   ok = r->passes_ok[s] >= v; break;
            case OBJ_SHOTS_ON: ok = r->shots_on[s] >= v; break;
            case OBJ_SAVES:    ok = r->saves[s] >= v; break;
            case OBJ_WIN:      ok = r->winner == 0; break;
            default: break;
            }
            ws->obj_done[i] = kind != OBJ_NONE ? (ok ? 1 : -1) : 0;
            if (ok) gain += 25;
        }
        if (c->shop & SHOP_COACH) gain += gain / 6;
        int before = c->xp / 100;
        c->xp = (uint16_t)c_clamp(c->xp + gain, 0, 65000);
        int pts = (c->xp / 100 - before) * 2;
        c->attr_points = (uint16_t)c_clamp(c->attr_points + pts, 0, 999);
        ws->xp_gain = gain;
        ws->points_gain = pts;
        c->c_matches++;
        c->c_goals = (uint16_t)(c->c_goals + r->goals[c->avatar]);
        c->c_assists = (uint16_t)(c->c_assists + r->assists[c->avatar]);
        c->c_rating_sum += (uint32_t)(r->rating[c->avatar] * 10.0f + 0.5f);
        if (r->motm == c->avatar) c->c_motm++;
        c->popularity = (uint8_t)c_clamp(c->popularity + r->goals[c->avatar] + (r->motm == c->avatar), 0, 100);
        /* confiance de l'entraineur */
        int delta = (int)((r->rating[c->avatar] - 6.2f) * 7.0f);
        for (int i = 0; i < 2; i++) delta += ws->obj_done[i] > 0 ? 4 : ws->obj_done[i] < 0 ? -2 : 0;
        if (c->sub_entry) delta += 2;
        c->coach = (uint8_t)c_clamp(c->coach + delta, 0, 100);
        ws->coach_delta = delta;
        c->status = (uint8_t)career_status_of(c->coach);
    } else if (c->mode == CAREER_PLAYER) {
        c->coach = (uint8_t)c_clamp(c->coach - 1, 0, 100);
        ws->coach_delta = -1;
        c->status = (uint8_t)career_status_of(c->coach);
    }
    c->week++;
    c->drill_done = 0;
    career_player_objectives(c);
    career_check_achievements(c);
    skip_dead_weeks(c, ws);
    ws->promoted = c->phase != PHASE_SEASON;
    ws->new_messages = career_unread(c) - unread0;
    if (ws->new_messages < 0) ws->new_messages = 0;
}

/* ---------- fin de saison ---------- */

static void season_end(Career *c, WeekSummary *ws)
{
    (void)ws;
    int d = c_user_division(c);
    for (int dv = 0; dv < DIVISIONS; dv++) {
        int order[DIV_CLUBS];
        career_division_table(c, dv, order);
        for (int i = 0; i < DIV_CLUBS; i++) c->cs[order[i]].last_pos = (uint8_t)(i + 1);
    }
    int pos = c->cs[c->club].last_pos;
    int cup = c->cs[c->club].cup_alive ? 3 : c->cup_round;
    if (pos == 1) c->won_league++;
    if (cup == 3) c->won_cup++;
    /* palmares de la saison */
    if (c->history_count >= HISTORY_MAX) {
        memmove(&c->history[0], &c->history[1], sizeof c->history[0] * (HISTORY_MAX - 1));
        c->history_count = HISTORY_MAX - 1;
    }
    SeasonRecord *h = &c->history[c->history_count++];
    memset(h, 0, sizeof *h);
    h->season = c->season; h->division = (uint8_t)d; h->league_pos = (uint8_t)pos; h->cup = (uint8_t)cup;
    h->club = c->club;
    if (c->mode == CAREER_PLAYER) {
        const PlayerCareer *pc = &c->pc[c->club][c->avatar];
        h->goals = pc->s_goals; h->assists = pc->s_assists; h->matches = pc->s_matches; h->rating_sum = pc->s_rating;
    }
    career_finance_season(c, pos, cup);
    career_story_season(c);
    c->phase = PHASE_SEASON_END;
    if (c->mode == CAREER_PLAYER) {
        c_national_selection(c);
        h->intl = c->national ? 1 : 0;
        career_player_season(c);
        c_player_offers(c);
        if (c->national) { c->phase = PHASE_INTL; c->intl_round = 0; c->intl_alive = 1; }
    } else if (c->president < 15) {
        c->phase = PHASE_SACKED;
        c->sacked++;
        c_job_offers(c);
        career_message(c, MSG_BOARD, "Le président vous remercie : vous êtes démis de vos fonctions.");
    }
    career_check_achievements(c);
}

static void promotions(Career *c)
{
    int table[DIVISIONS][DIV_CLUBS];
    for (int d = 0; d < DIVISIONS; d++) career_division_table(c, d, table[d]);
    for (int d = 0; d + 1 < DIVISIONS; d++)
        for (int i = 0; i < 2; i++) {
            c->cs[table[d][i]].division = (uint8_t)(d + 1);
            c->cs[table[d + 1][DIV_CLUBS - 1 - i]].division = (uint8_t)d;
        }
}

static void season_aging(Career *c)
{
    for (int w = 0; w < WORLD_CLUBS; w++) {
        int div = c->cs[w].division;
        for (int k = 0; k < SQUAD_SIZE; k++) {
            int code = w * SQUAD_SIZE + k;
            PlayerData *p = &c->clubs[w].squad[k];
            PlayerCareer *pc = &c->pc[w][k];
            if (p->age < 60) p->age++;
            if (c_is_avatar(c, code)) {
                if (p->age >= 31) grow_player(p, -c_irand(&c->seed, 1, 3 + (p->age - 31)), &c->seed);
                continue;
            }
            int bonus = (w == c->club && c->mode == CAREER_TEAM) ? c->facilities[FAC_TRAINING] : 0;
            grow_player(p, season_growth(p, &c->seed, bonus), &c->seed);
            /* retraite */
            int retire = p->age >= 37 || (p->age >= 34 && c_frand(&c->seed) < 0.3f * (float)(p->age - 33));
            if (retire) {
                if (w == c->club) career_message(c, MSG_INFO, "%s (%d ans) prend sa retraite.", p->name, p->age);
                int quality = w == c->club && c->mode == CAREER_TEAM ? c->facilities[FAC_ACADEMY] : 1;
                c_make_youth(p, &c->seed, div, p->position % POS_COUNT, p->number, quality);
                c_init_player(c, p, pc, div, &c->seed);
                pc->contract = 3;
                continue;
            }
            /* contrats */
            if (pc->contract > 0) { pc->contract--; continue; }
            if (w == c->club && c->mode == CAREER_TEAM) {
                /* fin de contrat non prolongee : le joueur part libre, un jeune le remplace */
                int slot = c_irand(&c->seed, 0, FREE_AGENTS - 1);
                c->free_agents[slot] = *p;
                c->free_pc[slot] = *pc;
                c->free_pc[slot].contract = 2;
                career_message(c, MSG_TRANSFER, "%s quitte le club en fin de contrat.", p->name);
                c_make_youth(p, &c->seed, div, p->position % POS_COUNT, p->number, c->facilities[FAC_ACADEMY]);
                c_init_player(c, p, pc, div, &c->seed);
                pc->contract = 2;
            } else {
                pc->contract = (uint8_t)c_irand(&c->seed, 1, 3);
                pc->wage = (uint16_t)career_wage_for(p, div);
            }
        }
    }
    for (int k = 0; k < RESERVE_SIZE; k++) {
        PlayerData *p = &c->reserve[k];
        if (!p->name[0]) continue;
        p->age++;
        grow_player(p, season_growth(p, &c->seed, c->facilities[FAC_TRAINING]), &c->seed);
        if (c->reserve_pc[k].contract > 0) c->reserve_pc[k].contract--;
    }
    for (int k = 0; k < FREE_AGENTS; k++) {
        c->free_agents[k].age++;
        grow_player(&c->free_agents[k], season_growth(&c->free_agents[k], &c->seed, 0), &c->seed);
    }
}

void c_season_reset_stats(Career *c)
{
    for (int w = 0; w < WORLD_CLUBS; w++)
        for (int k = 0; k < SQUAD_SIZE; k++) {
            PlayerCareer *pc = &c->pc[w][k];
            pc->s_matches = pc->s_goals = pc->s_assists = pc->s_motm = pc->s_cards = 0;
            pc->s_rating = 0;
            pc->yellows = 0;
            pc->suspension = 0;
            pc->fitness = 100;
        }
}

static void season_start(Career *c)
{
    for (int i = 0; i < WORLD_CLUBS; i++) {
        ClubState *s = &c->cs[i];
        s->played = s->won = s->drawn = s->lost = s->pts = s->gf = s->ga = 0;
        s->cup_alive = 0;
    }
    c_season_reset_stats(c);
    c->ext.ambition = AMB_NONE; c->ext.amb_result = 0; c->ext.transfer_wish = 0; c->ext.request_cd = 0;
    career_rival_reset(c);
    int t[DIV_CLUBS];
    c_div_clubs(c, c_user_division(c), t);
    for (int i = DIV_CLUBS - 1; i > 0; i--) { int j = c_irand(&c->seed, 0, i); int x = t[i]; t[i] = t[j]; t[j] = x; }
    for (int i = 0; i < DIV_CLUBS; i++) { c->cup_teams[i] = (uint8_t)t[i]; c->cs[t[i]].cup_alive = 1; }
    c->cup_round = 0;
    c->week = 0;
    c->phase = PHASE_SEASON;
    c->result_count = 0;
    c->intl_round = 0;
    c->intl_alive = 0;
    c->national = 0;
    c->drill_done = 0;
    memset(c->ledger_in, 0, sizeof c->ledger_in);
    memset(c->ledger_out, 0, sizeof c->ledger_out);
    c_president_objective(c);
    career_finance_season(c, 0, -1);
    career_player_objectives(c);
}

void career_new_season(Career *c)
{
    if (c->phase == PHASE_RETIRED) return;
    if (c->phase == PHASE_SACKED) return;   /* il faut d'abord choisir un nouveau club */
    /* offres de joueur non acceptees : l'avatar reste (prolongation automatique si fin de contrat) */
    if (c->mode == CAREER_PLAYER) {
        PlayerCareer *pc = &c->pc[c->club][c->avatar];
        if (pc->contract == 0) pc->contract = 2;
        else pc->contract--;
        if (c->loan_from) {
            /* fin de pret : retour au club preteur */
            int from = c->loan_from - 1;
            c->loan_from = 0;
            PlayerData av = c->clubs[c->club].squad[c->avatar];
            PlayerCareer apc = *pc;
            int slot = av.position == POS_GK ? 0 : -1;
            for (int k = 1; k < STARTERS && slot < 0; k++) if (c->clubs[from].squad[k].position == av.position) slot = k;
            if (slot < 0) slot = STARTERS - 1;
            c->clubs[c->club].squad[c->avatar] = c->clubs[from].squad[slot];
            c->pc[c->club][c->avatar] = c->pc[from][slot];
            c->clubs[from].squad[slot] = av;
            c->pc[from][slot] = apc;
            c->club = (uint8_t)from;
            c->avatar = (uint8_t)slot;
            c->coach = 55;
            career_message(c, MSG_AGENT, "Fin du prêt : retour au %s.", c->clubs[from].name);
        }
    }
    c->offer_count = 0;
    promotions(c);
    season_aging(c);
    career_market_new_season(c);
    c->season++;
    c->seasons_at_club++;
    season_start(c);
    if (c->mode == CAREER_PLAYER) {
        const PlayerData *av = &c->clubs[c->club].squad[c->avatar];
        if (av->age >= 37) career_retire(c);
    }
    career_message(c, MSG_INFO, "Saison %d : %s. Objectif : %s.", c->season + 1, tier_names[c_user_division(c)],
                   career_objective(c));
}

/* ---------- effectif ---------- */

int career_swap_slots(Career *c, int a, int b)
{
    if (a == b || a < 0 || b < 0 || a >= SQUAD_SIZE + RESERVE_SIZE || b >= SQUAD_SIZE + RESERVE_SIZE) return 0;
    if (c->mode == CAREER_PLAYER) return 0;
    PlayerData *pa = career_player(c, career_squad_code(c, a)), *pb = career_player(c, career_squad_code(c, b));
    PlayerCareer *ca = career_pcareer(c, career_squad_code(c, a)), *cb = career_pcareer(c, career_squad_code(c, b));
    /* une place de l'effectif ne peut pas rester vide */
    if ((a < SQUAD_SIZE && !pb->name[0]) || (b < SQUAD_SIZE && !pa->name[0])) return 0;
    PlayerData tp = *pa; *pa = *pb; *pb = tp;
    PlayerCareer tc = *ca; *ca = *cb; *cb = tc;
    for (int t = 0; t < TAKER_COUNT; t++) {
        if (c->takers[t] == a + 1) c->takers[t] = (uint8_t)(b + 1);
        else if (c->takers[t] == b + 1) c->takers[t] = (uint8_t)(a + 1);
        if (c->takers[t] > SQUAD_SIZE) c->takers[t] = 0;
    }
    if (c->captain == a) c->captain = (uint8_t)b; else if (c->captain == b) c->captain = (uint8_t)a;
    if (c->captain >= SQUAD_SIZE) c->captain = 0;
    return 1;
}
