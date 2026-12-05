/*
 * Carrieres equipe et joueur : competitions, classements, simulation des autres matchs,
 * finances, recrutement, entrainement, progression de l'avatar.
 */
#include <math.h>
#include <string.h>
#include <stdio.h>
#include "career.h"

typedef char check_career_size[(sizeof(Career) == 2984) ? 1 : -1];

const char *const training_names[TRAIN_COUNT] = {
    "Équilibré", "Attaque", "Défense", "Physique", "Technique"
};

/* Format de chaque niveau : elimination a 8, ligue a 6, ligue a 8. */
static const uint8_t tier_format[TIER_COUNT] = {
    FORMAT_KNOCKOUT, FORMAT_KNOCKOUT, FORMAT_LEAGUE, FORMAT_LEAGUE, FORMAT_KNOCKOUT
};
static const uint8_t tier_teams[TIER_COUNT] = { 8, 8, 6, 8, 8 };

static ClubData db[DB_CLUBS];
static int db_ready = 0;

static void ensure_db(void)
{
    if (!db_ready) { database_generate(db); db_ready = 1; }
}

static float frand(uint32_t *s)
{
    Rng r = { *s };
    uint32_t v = rng_next(&r);
    *s = r.s;
    return (float)(v >> 8) / 16777216.0f;
}

static int irand(uint32_t *s, int lo, int hi)
{
    Rng r = { *s };
    int v = rng_range(&r, lo, hi);
    *s = r.s;
    return v;
}

static int poisson(uint32_t *s, float lambda)
{
    float l = expf(-lambda), p = 1.0f;
    int k = 0;
    do { k++; p *= frand(s); } while (p > l && k < 12);
    return k - 1;
}

void career_simulate(uint32_t *seed, const ClubData *a, const ClubData *b, int *ga, int *gb)
{
    float oa = (float)club_overall(a), ob = (float)club_overall(b);
    float ra = oa / (ob > 1.0f ? ob : 1.0f);
    *ga = poisson(seed, 2.0f * ra * ra);
    *gb = poisson(seed, 2.0f / (ra * ra));
}

/* ---------- competitions ---------- */

static void refresh_market(Career *c)
{
    Rng r = { c->seed ^ (0x51ED27u * (c->season + 1)) };
    int tier = c->tier + 1 > TIER_AFRICAN ? TIER_AFRICAN : c->tier + 1;
    for (int i = 0; i < MARKET_SIZE; i++) {
        Position pos = (Position)(i == 0 ? POS_GK : 1 + (i % 3));
        player_generate(&c->market[i], &r, i < 2 ? c->tier : tier, pos, 12 + i);
        c->market_taken[i] = 0;
    }
}

static void setup_stage(Career *c)
{
    ensure_db();
    c->format = tier_format[c->tier];
    c->num_teams = tier_teams[c->tier];
    c->num_rounds = c->format == FORMAT_LEAGUE ? c->num_teams - 1 : 3;
    c->round = 0;
    c->result = STAGE_RUNNING;
    c->history_count = 0;
    /* adversaires : clubs de la base du niveau, dans un ordre qui change chaque saison */
    int start = irand(&c->seed, 0, 7);
    int n = 1;
    for (int k = 0; k < 8 && n < c->num_teams; k++) {
        const ClubData *o = &db[c->tier * 8 + (start + k) % 8];
        if (strcmp(o->name, c->clubs[0].name) == 0) continue;
        c->clubs[n++] = *o;
    }
    memset(c->table, 0, sizeof c->table);
    for (int i = 0; i < c->num_teams; i++) c->table[i].alive = 1;
    c->season_goals = 0;
    c->objective_goals = (uint16_t)(2 + c->tier + (c->format == FORMAT_LEAGUE ? 2 : 0));
    refresh_market(c);
}

static void common_init(Career *c, int mode, int difficulty, uint32_t seed)
{
    memset(c, 0, sizeof *c);
    c->mode = (uint8_t)mode;
    c->difficulty = (uint8_t)(difficulty < 0 ? 0 : difficulty > 2 ? 2 : difficulty);
    c->seed = seed ? seed : 0xC0FFEEu;
    c->money = 1500;
    c->training = TRAIN_BALANCED;
}

void career_new_team(Career *c, const ClubData *club, int difficulty, uint32_t seed)
{
    common_init(c, CAREER_TEAM, difficulty, seed);
    c->clubs[0] = *club;
    c->tier = TIER_NEIGHBOURHOOD;
    setup_stage(c);
}

static void place_avatar(Career *c, const PlayerData *avatar)
{
    ClubData *club = &c->clubs[0];
    int slot = -1;
    if (avatar->position == POS_GK) slot = 0;
    for (int i = 1; i < STARTERS && slot < 0; i++)
        if (club->squad[i].position == avatar->position) slot = i;
    if (slot < 0) slot = STARTERS - 1;
    club->squad[slot] = *avatar;
    c->avatar = (uint8_t)slot;
}

void career_new_player(Career *c, const PlayerData *avatar, int difficulty, uint32_t seed)
{
    ensure_db();
    common_init(c, CAREER_PLAYER, difficulty, seed);
    c->tier = TIER_NEIGHBOURHOOD;
    c->clubs[0] = db[irand(&c->seed, 0, 7)];
    PlayerData p = *avatar;
    /* attributs de depart d'un jeune joueur de quartier, selon le poste et la personnalite */
    Rng r = { c->seed };
    PlayerData base;
    player_generate(&base, &r, TIER_NEIGHBOURHOOD, (Position)p.position, p.number);
    memcpy(p.attr, base.attr, sizeof p.attr);
    for (int a = 0; a < ATTR_COUNT; a++) if (p.attr[a] > 58) p.attr[a] = 58;
    p.age = 17;
    place_avatar(c, &p);
    c->attr_points = 5;
    setup_stage(c);
}

/* Paires d'une journee. Ligue : methode du cercle. Elimination : equipes encore en lice, dans l'ordre. */
static int round_pairs(const Career *c, int pairs[CAREER_TEAMS / 2][2])
{
    int n = c->num_teams, np = 0;
    if (c->format == FORMAT_LEAGUE) {
        int r = c->round, m = n - 1;
        pairs[np][0] = r % m; pairs[np][1] = m; np++;
        for (int i = 1; i < n / 2; i++) {
            pairs[np][0] = (r + i) % m;
            pairs[np][1] = (r - i + m) % m;
            np++;
        }
    } else {
        int alive[CAREER_TEAMS], k = 0;
        for (int i = 0; i < n; i++) if (c->table[i].alive) alive[k++] = i;
        for (int i = 0; i + 1 < k; i += 2) { pairs[np][0] = alive[i]; pairs[np][1] = alive[i + 1]; np++; }
    }
    return np;
}

int career_next_opponent(const Career *c)
{
    if (c->result != STAGE_RUNNING || c->round >= c->num_rounds) return -1;
    int pairs[CAREER_TEAMS / 2][2];
    int np = round_pairs(c, pairs);
    for (int i = 0; i < np; i++) {
        if (pairs[i][0] == 0) return pairs[i][1];
        if (pairs[i][1] == 0) return pairs[i][0];
    }
    return -1;
}

int career_next_is_knockout(const Career *c) { return c->format == FORMAT_KNOCKOUT; }

static void apply_result(Career *c, int a, int b, int ga, int gb, int winner_ab)
{
    Standing *sa = &c->table[a], *sb = &c->table[b];
    sa->played++; sb->played++;
    sa->gf += (uint8_t)ga; sa->ga += (uint8_t)gb;
    sb->gf += (uint8_t)gb; sb->ga += (uint8_t)ga;
    if (ga > gb) { sa->won++; sb->lost++; sa->pts += 3; }
    else if (gb > ga) { sb->won++; sa->lost++; sb->pts += 3; }
    else { sa->drawn++; sb->drawn++; sa->pts++; sb->pts++; }
    if (c->format == FORMAT_KNOCKOUT) {
        int w = winner_ab;
        if (w < 0) w = ga > gb ? 0 : 1;
        c->table[w == 0 ? b : a].alive = 0;
    }
}

void career_sorted_table(const Career *c, int order[CAREER_TEAMS])
{
    int n = c->num_teams > CAREER_TEAMS ? CAREER_TEAMS : (int)c->num_teams;
    for (int i = 0; i < CAREER_TEAMS; i++) order[i] = i < n ? i : -1;
    for (int i = 1; i < n; i++) {
        int v = order[i], j = i - 1;
        while (j >= 0) {
            const Standing *x = &c->table[order[j]], *y = &c->table[v];
            int better = y->pts > x->pts ||
                         (y->pts == x->pts && (y->gf - y->ga) > (x->gf - x->ga)) ||
                         (y->pts == x->pts && (y->gf - y->ga) == (x->gf - x->ga) && y->gf > x->gf);
            if (!better) break;
            order[j + 1] = order[j];
            j--;
        }
        order[j + 1] = v;
    }
}

/* L'entrainement fait progresser lentement l'effectif (carriere equipe). */
static void apply_training(Career *c)
{
    static const int groups[TRAIN_COUNT][4] = {
        { -1, -1, -1, -1 },
        { ATTR_SHOT, ATTR_ACCURACY, ATTR_POWER, ATTR_CONTROL },
        { ATTR_DEFENSE, ATTR_BALANCE, ATTR_STAMINA, ATTR_CONTROL },
        { ATTR_SPEED, ATTR_ACCEL, ATTR_STAMINA, ATTR_BALANCE },
        { ATTR_TECHNIQUE, ATTR_CONTROL, ATTR_PASS, ATTR_ACCURACY },
    };
    int cap = 60 + c->tier * 8;
    for (int i = 0; i < SQUAD_SIZE; i++) {
        if (c->mode == CAREER_PLAYER && i == c->avatar) continue;
        if (frand(&c->seed) > 0.35f) continue;
        int a = c->training == TRAIN_BALANCED ? irand(&c->seed, 0, ATTR_COUNT - 1)
                                              : groups[c->training][irand(&c->seed, 0, 3)];
        uint8_t *v = &c->clubs[0].squad[i].attr[a];
        if (*v < cap) (*v)++;
    }
}

static void finish_stage(Career *c)
{
    int prize = 0;
    if (c->format == FORMAT_KNOCKOUT) {
        c->result = c->table[0].alive ? STAGE_CHAMPION : STAGE_ELIMINATED;
    } else {
        int order[CAREER_TEAMS];
        career_sorted_table(c, order);
        c->result = order[0] == 0 ? STAGE_CHAMPION : order[1] == 0 ? STAGE_QUALIFIED : STAGE_FINISHED;
    }
    if (c->result == STAGE_CHAMPION) { prize = 2000 * (c->tier + 1); c->trophies++; }
    else if (c->result == STAGE_QUALIFIED) prize = 1000 * (c->tier + 1);
    c->money += prize;
    if (c->result == STAGE_CHAMPION || c->result == STAGE_QUALIFIED)
        if (c->tier > c->best_tier) c->best_tier = c->tier;
}

void career_record_result(Career *c, int gf, int ga, int winner, int pens)
{
    int opp = career_next_opponent(c);
    if (opp < 0) return;
    int pairs[CAREER_TEAMS / 2][2];
    int np = round_pairs(c, pairs);
    for (int i = 0; i < np; i++) {
        int a = pairs[i][0], b = pairs[i][1];
        if (a == 0 || b == 0) {
            int w = winner;   /* 0 = club du joueur */
            if (a == 0) apply_result(c, a, b, gf, ga, w < 0 ? -1 : w);
            else apply_result(c, a, b, ga, gf, w < 0 ? -1 : 1 - w);
            continue;
        }
        int x, y;
        career_simulate(&c->seed, &c->clubs[a], &c->clubs[b], &x, &y);
        int w = x == y ? (frand(&c->seed) < 0.5f ? 0 : 1) : -1;
        apply_result(c, a, b, x, y, w);
    }
    if (c->history_count < 8) {
        MatchRecord *h = &c->history[c->history_count++];
        h->opp = (uint8_t)opp; h->gf = (uint8_t)gf; h->ga = (uint8_t)ga;
        h->pens = pens ? (winner == 0 ? 1 : 2) : 0;
    }
    int won = winner == 0, draw = winner < 0;
    c->money += (won ? 300 : draw ? 100 : 30) * (c->tier + 1);
    apply_training(c);
    c->round++;

    /* elimine : les tours restants se jouent sans le club du joueur */
    if (c->format == FORMAT_KNOCKOUT && !c->table[0].alive) {
        while (c->round < c->num_rounds) {
            np = round_pairs(c, pairs);
            for (int i = 0; i < np; i++) {
                int x, y;
                career_simulate(&c->seed, &c->clubs[pairs[i][0]], &c->clubs[pairs[i][1]], &x, &y);
                apply_result(c, pairs[i][0], pairs[i][1], x, y, x == y ? (frand(&c->seed) < 0.5f ? 0 : 1) : -1);
            }
            c->round++;
        }
    }
    if (c->round >= c->num_rounds) finish_stage(c);
}

void career_next_stage(Career *c)
{
    int up = (c->result == STAGE_CHAMPION || c->result == STAGE_QUALIFIED) && c->tier < TIER_AFRICAN;
    c->season++;
    if (up) {
        c->tier++;
        if (c->mode == CAREER_PLAYER) {
            /* l'avatar est recrute par un club du niveau superieur */
            ensure_db();
            PlayerData avatar = c->clubs[0].squad[c->avatar];
            c->clubs[0] = db[c->tier * 8 + irand(&c->seed, 0, 7)];
            place_avatar(c, &avatar);
        }
    }
    setup_stage(c);
}

/* ---------- carriere joueur ---------- */

int career_attr_cap(const Career *c, int attr)
{
    const PlayerData *p = &c->clubs[0].squad[c->avatar];
    int cap = 64 + c->tier * 7;
    switch (p->personality) {
    case PERS_DRIBBLER:   if (attr == ATTR_TECHNIQUE || attr == ATTR_CONTROL) cap += 6; break;
    case PERS_PASSER:     if (attr == ATTR_PASS || attr == ATTR_ACCURACY) cap += 6; break;
    case PERS_FINISHER:   if (attr == ATTR_SHOT || attr == ATTR_POWER) cap += 6; break;
    case PERS_AGGRESSIVE: if (attr == ATTR_DEFENSE || attr == ATTR_BALANCE) cap += 6; break;
    case PERS_FAST:       if (attr == ATTR_SPEED || attr == ATTR_ACCEL) cap += 6; break;
    case PERS_PLAYMAKER:  if (attr == ATTR_PASS || attr == ATTR_TECHNIQUE) cap += 6; break;
    default: cap += 2; break;
    }
    return cap > 92 ? 92 : cap;
}

int career_spend_point(Career *c, int attr)
{
    if (c->attr_points == 0 || attr < 0 || attr >= ATTR_COUNT) return 0;
    uint8_t *v = &c->clubs[0].squad[c->avatar].attr[attr];
    if (*v >= career_attr_cap(c, attr)) return 0;
    (*v)++;
    c->attr_points--;
    return 1;
}

int career_player_match(Career *c, int goals, int assists, float rating, int played)
{
    if (!played) return 0;
    c->matches++;
    c->goals += (uint16_t)goals;
    c->assists += (uint16_t)assists;
    c->season_goals += (uint16_t)goals;
    c->rating_sum += (uint16_t)(rating * 10.0f + 0.5f);
    int gain = 20 + (int)(rating * 6.0f) + goals * 15 + assists * 10;
    int before = c->xp / 100;
    c->xp += (uint16_t)gain;
    int points = c->xp / 100 - before;
    c->attr_points += (uint16_t)(points * 2);
    return points * 2;
}

/* ---------- marche ---------- */

int career_player_price(const PlayerData *p)
{
    int ov = player_overall(p);
    return ov * ov * ov / 250;
}

int career_recruit(Career *c, int market_index, int squad_index)
{
    if (market_index < 0 || market_index >= MARKET_SIZE || c->market_taken[market_index]) return 0;
    if (squad_index < 0 || squad_index >= SQUAD_SIZE) return 0;
    if (c->mode == CAREER_PLAYER && squad_index == c->avatar) return 0;
    int price = career_player_price(&c->market[market_index]);
    if (c->money < price) return 0;
    c->money -= price;
    int number = c->clubs[0].squad[squad_index].number;
    c->clubs[0].squad[squad_index] = c->market[market_index];
    c->clubs[0].squad[squad_index].number = (uint8_t)number;
    c->market_taken[market_index] = 1;
    return 1;
}

const char *career_objective(const Career *c)
{
    static char buf[64];
    if (c->mode == CAREER_PLAYER) {
        snprintf(buf, sizeof buf, "Marquer %d buts (%d)", c->objective_goals, c->season_goals);
        return buf;
    }
    if (c->format == FORMAT_KNOCKOUT) return c->tier == TIER_AFRICAN ? "Remporter la coupe africaine"
                                                                     : "Gagner le tournoi pour monter";
    return "Finir dans les 2 premiers pour monter";
}
