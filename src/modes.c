/* Modes inedits : voir modes.h. */
#include <stdio.h>
#include <string.h>
#include "modes.h"

/* ---------- tournoi ---------- */

/* journees de poule : (0,1)(2,3) / (0,2)(1,3) / (0,3)(1,2), meme schema pour la poule B (+4) */
static const int rr[3][2][2] = { { { 0, 1 }, { 2, 3 } }, { { 0, 2 }, { 1, 3 } }, { { 0, 3 }, { 1, 2 } } };

void tourney_new(Tourney *t, const int clubs[TOURNEY_TEAMS])
{
    memset(t, 0, sizeof *t);
    memcpy(t->clubs, clubs, sizeof t->clubs);
    t->phase = TP_GROUP1;
    t->champion = -1;
}

int tourney_is_knockout(const Tourney *t) { return t->phase >= TP_SEMI; }

static void group_result(Tourney *t, int a, int b, int ga, int gb)
{
    t->gf[a] += (uint8_t)ga; t->ga[a] += (uint8_t)gb;
    t->gf[b] += (uint8_t)gb; t->ga[b] += (uint8_t)ga;
    t->played[a]++; t->played[b]++;
    if (ga > gb) t->pts[a] += 3;
    else if (gb > ga) t->pts[b] += 3;
    else { t->pts[a]++; t->pts[b]++; }
}

void tourney_group_order(const Tourney *t, int group, int order[4])
{
    for (int k = 0; k < 4; k++) order[k] = group * 4 + k;
    for (int i = 0; i < 4; i++)
        for (int j = i + 1; j < 4; j++) {
            int a = order[i], b = order[j];
            int ka = t->pts[a] * 1000 + (t->gf[a] - t->ga[a]) * 20 + t->gf[a];
            int kb = t->pts[b] * 1000 + (t->gf[b] - t->ga[b]) * 20 + t->gf[b];
            if (kb > ka || (kb == ka && b < a)) { order[i] = b; order[j] = a; }
        }
}

int tourney_opponent(const Tourney *t)
{
    if (t->out || t->phase == TP_DONE) return -1;
    if (t->phase <= TP_GROUP3) {
        const int (*m)[2] = rr[t->phase];
        return m[0][0] == 0 ? m[0][1] : m[1][0] == 0 ? m[1][1] : -1;
    }
    if (t->phase == TP_SEMI) {
        for (int s = 0; s < 2; s++) {
            if (t->semi[s][0] == 0) return t->semi[s][1];
            if (t->semi[s][1] == 0) return t->semi[s][0];
        }
        return -1;
    }
    if (t->final_team[0] == 0) return t->final_team[1];
    if (t->final_team[1] == 0) return t->final_team[0];
    return -1;
}

static void note(Tourney *t, int a, int b, int ga, int gb)
{
    if (t->last_count >= 4) return;
    int k = t->last_count++;
    t->last_a[k] = a; t->last_b[k] = b; t->last_ga[k] = ga; t->last_gb[k] = gb;
}

/* Joue un tour ; player_* : resultat du joueur s'il est concerne. */
static void play_round(Tourney *t, int pgf, int pga, int pwon, int has_player, TourneySim sim, void *ctx)
{
    t->last_count = 0;
    if (t->phase <= TP_GROUP3) {
        for (int g = 0; g < 2; g++)
            for (int k = 0; k < 2; k++) {
                int a = rr[t->phase][k][0] + g * 4, b = rr[t->phase][k][1] + g * 4;
                int ga, gb;
                if (has_player && a == 0) { ga = pgf; gb = pga; }
                else if (has_player && b == 0) { ga = pga; gb = pgf; }
                else sim(ctx, a, b, 0, &ga, &gb);
                group_result(t, a, b, ga, gb);
                note(t, a, b, ga, gb);
            }
        t->phase++;
        if (t->phase == TP_SEMI) {
            int oa[4], ob[4];
            tourney_group_order(t, 0, oa);
            tourney_group_order(t, 1, ob);
            t->semi[0][0] = oa[0]; t->semi[0][1] = ob[1];
            t->semi[1][0] = ob[0]; t->semi[1][1] = oa[1];
            if (oa[0] != 0 && oa[1] != 0) t->out = 1;     /* le joueur ne sort pas de sa poule */
        }
        return;
    }
    if (t->phase == TP_SEMI) {
        for (int s = 0; s < 2; s++) {
            int a = t->semi[s][0], b = t->semi[s][1], ga, gb, wa;
            if (has_player && (a == 0 || b == 0)) {
                ga = a == 0 ? pgf : pga; gb = a == 0 ? pga : pgf;
                wa = a == 0 ? pwon : !pwon;
                if (!pwon) t->out = 1;
            } else {
                sim(ctx, a, b, 1, &ga, &gb);
                wa = ga > gb;
            }
            t->semi_goals[s][0] = ga; t->semi_goals[s][1] = gb;
            t->final_team[s] = wa ? a : b;
            note(t, a, b, ga, gb);
        }
        t->phase = TP_FINAL;
        return;
    }
    if (t->phase == TP_FINAL) {
        int a = t->final_team[0], b = t->final_team[1], ga, gb, wa;
        if (has_player && (a == 0 || b == 0)) {
            ga = a == 0 ? pgf : pga; gb = a == 0 ? pga : pgf;
            wa = a == 0 ? pwon : !pwon;
            if (!pwon) t->out = 1;
        } else {
            sim(ctx, a, b, 1, &ga, &gb);
            wa = ga > gb;
        }
        t->final_goals[0] = ga; t->final_goals[1] = gb;
        t->champion = wa ? a : b;
        note(t, a, b, ga, gb);
        t->phase = TP_DONE;
    }
}

void tourney_record(Tourney *t, int gf, int ga, int won, TourneySim sim, void *ctx)
{
    if (tourney_opponent(t) < 0) return;
    if (!tourney_is_knockout(t)) won = gf > ga;
    play_round(t, gf, ga, won, 1, sim, ctx);
}

void tourney_finish(Tourney *t, TourneySim sim, void *ctx)
{
    while (t->phase != TP_DONE) play_round(t, 0, 0, 0, 0, sim, ctx);
}

/* ---------- roi du terrain ---------- */

void koth_challenger(int streak, uint32_t seed, KothChallenger *c)
{
    uint32_t r = seed * 2654435761u + (uint32_t)streak * 40503u + 17u;
    r ^= r >> 13; r *= 0x5bd1e995u; r ^= r >> 15;
    c->tier = streak / 2 > 4 ? 4 : streak / 2;
    c->difficulty = streak < 2 ? DIFF_EASY : streak < 5 ? DIFF_NORMAL : streak < 8 ? DIFF_HARD : DIFF_LEGEND;
    c->pick = (int)(r % 8u);
}

/* ---------- defis du jour ---------- */

int modes_day_number(int year, int month, int day)
{
    static const int cum[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
    if (month < 1) month = 1;
    if (month > 12) month = 12;
    int y = year - 2000;
    if (y < 0) y = 0;
    int leap_days = (y + 3) / 4;          /* 2000, 2004... */
    int n = y * 365 + leap_days + cum[month - 1] + day - 1;
    if (month > 2 && (year % 4 == 0)) n++;
    return n;
}

static uint32_t mix(uint32_t x)
{
    x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
    return x;
}

void challenge_generate(int day, int index, Challenge *c)
{
    memset(c, 0, sizeof *c);
    uint32_t r = mix((uint32_t)day * 3u + (uint32_t)index + 0x9e3779b9u);
    settings_default(&c->settings);
    MatchSettings *s = &c->settings;
    s->team_size = 3 + (int)(r % 3u);              /* 3v3 a 5v5 */
    s->goal_type = (r >> 3) & 1 ? GOAL_HANDBALL : GOAL_SMALL;
    s->surface = (Surface)((r >> 5) % SURFACE_COUNT);
    s->duration_min = 3;
    s->weather = (int)((r >> 8) % WEATHER_COUNT);
    s->difficulty = DIFF_NORMAL;
    s->knockout = 0;
    c->home_tier = (int)((r >> 11) % 3u);
    c->home_pick = (int)((r >> 13) % 8u);
    c->away_tier = c->home_tier;
    c->away_pick = (c->home_pick + 1 + (int)((r >> 16) % 7u)) % 8;
    /* un defi de chaque famille par jour, dans un ordre qui change */
    int type = (int)((mix((uint32_t)day) + (uint32_t)index * 2u) % CH_TYPES);
    if (index == 1 && type == (int)(mix((uint32_t)day) % CH_TYPES)) type = (type + 1) % CH_TYPES;
    c->type = type;
    switch (type) {
    case CH_WIN_BY:
        c->param = 2 + (int)((r >> 19) % 2u);
        snprintf(c->title, sizeof c->title, "Large victoire");
        snprintf(c->desc, sizeof c->desc, "Gagne avec au moins %d buts d'écart", c->param);
        break;
    case CH_CLEAN_SHEET:
        s->goal_type = GOAL_HANDBALL;
        snprintf(c->title, sizeof c->title, "Mur infranchissable");
        snprintf(c->desc, sizeof c->desc, "Gagne sans encaisser de but");
        break;
    case CH_SCORE:
        c->param = 4 + (int)((r >> 19) % 3u);
        snprintf(c->title, sizeof c->title, "Festival offensif");
        snprintf(c->desc, sizeof c->desc, "Marque au moins %d buts", c->param);
        break;
    case CH_COMEBACK:
        c->start_deficit = 1 + (int)((r >> 19) % 2u);
        snprintf(c->title, sizeof c->title, "Remontada");
        snprintf(c->desc, sizeof c->desc, "Mené %d-0 au coup d'envoi : gagne quand même", c->start_deficit);
        break;
    case CH_THEME_WIN:
        s->modifiers = 1 << ((r >> 19) % MOD_COUNT_BITS);
        if (s->modifiers == MOD_NO_KEEPER) s->goal_type = GOAL_HANDBALL;
        snprintf(c->title, sizeof c->title, "Match à thème");
        snprintf(c->desc, sizeof c->desc, "Gagne un match %s",
                 s->modifiers == MOD_NO_KEEPER ? "sans gardiens" : s->modifiers == MOD_LONG_DOUBLE ? "où les buts de loin comptent double" :
                 s->modifiers == MOD_SUDDEN ? "en mort subite" : "avec le ballon fou");
        break;
    default:   /* CH_UNDERDOG */
        c->away_tier = c->home_tier + 1;
        s->difficulty = DIFF_HARD;
        snprintf(c->title, sizeof c->title, "David contre Goliath");
        snprintf(c->desc, sizeof c->desc, "Bats une équipe du niveau supérieur");
        break;
    }
}

int challenge_check(const Challenge *c, int gf, int ga)
{
    switch (c->type) {
    case CH_WIN_BY:      return gf - ga >= c->param;
    case CH_CLEAN_SHEET: return gf > ga && ga == 0;
    case CH_SCORE:       return gf >= c->param;
    default:             return gf > ga;
    }
}

/* ---------- divisions ---------- */

void div_new_season(DivSeason *s, int level)
{
    memset(s, 0, sizeof *s);
    s->level = level < 1 ? 1 : level > DIV_COUNT ? DIV_COUNT : level;
}

int div_promote_pts(int level)
{
    /* 18 points en division 10, puis plus exigeant ; titre de l'elite : 23 points sur 30 */
    static const int pts[DIV_COUNT + 1] = { 0, 23, 22, 21, 21, 20, 20, 19, 19, 18, 18 };
    return pts[level < 1 ? 1 : level > DIV_COUNT ? DIV_COUNT : level];
}

int div_survive_pts(int level)
{
    static const int pts[DIV_COUNT + 1] = { 0, 13, 12, 12, 11, 11, 10, 10, 9, 8, 0 };
    return pts[level < 1 ? 1 : level > DIV_COUNT ? DIV_COUNT : level];
}

int div_outcome(const DivSeason *s)
{
    if (s->pts >= div_promote_pts(s->level)) return s->level == 1 ? DIV_CHAMPION : DIV_PROMOTED;
    if (s->played < DIV_SEASON_MATCHES) return DIV_RUNNING;
    return s->pts < div_survive_pts(s->level) ? DIV_RELEGATED : DIV_STAYED;
}

int div_record(DivSeason *s, int gf, int ga)
{
    if (div_outcome(s) != DIV_RUNNING) return div_outcome(s);
    s->played++;
    s->gf += gf;
    s->ga += ga;
    if (gf > ga) { s->w++; s->pts += 3; }
    else if (gf == ga) { s->d++; s->pts += 1; }
    else s->l++;
    return div_outcome(s);
}

int div_next_level(int level, int outcome)
{
    if (outcome == DIV_PROMOTED && level > 1) return level - 1;
    if (outcome == DIV_RELEGATED && level < DIV_COUNT) return level + 1;
    return level;
}

int div_can_promote(const DivSeason *s)
{
    return s->pts + 3 * (DIV_SEASON_MATCHES - s->played) >= div_promote_pts(s->level);
}

void div_opponent(const DivSeason *s, uint32_t season_seed, DivOpponent *o)
{
    int lv = s->level;
    /* niveau des clubs : quartier en division 10-9 ... continental en division 2-1 */
    o->tier = (DIV_COUNT - lv) / 2;
    if (o->tier > 4) o->tier = 4;
    o->difficulty = lv >= 9 ? 0 : lv >= 6 ? 1 : lv >= 3 ? 2 : 3;
    o->rival = s->played == DIV_SEASON_MATCHES - 1;
    uint32_t h = season_seed * 2654435761u + (uint32_t)(s->played * 40503 + lv * 977);
    h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
    o->pick = (int)(h % 8u);
    /* fin de saison serree : les deux derniers matchs sont un cran plus durs */
    if (s->played >= DIV_SEASON_MATCHES - 2 && o->difficulty < 3 && lv <= 8) o->difficulty++;
    if (o->rival) o->pick = (int)((season_seed + (uint32_t)lv) % 8u);
}

/* ---------- divisions 7.0 : classement ---------- */

static uint32_t mix32(uint32_t h)
{
    h ^= h >> 16; h *= 0x7feb352du;
    h ^= h >> 15; h *= 0x846ca68bu;
    h ^= h >> 16;
    return h;
}

/* Permutation des 9 rivaux selon la saison (perm[k] : etiquette 1..9). */
static void div_perm(uint32_t seed, int perm[DIV_RIVALS])
{
    for (int k = 0; k < DIV_RIVALS; k++) perm[k] = k + 1;
    uint32_t h = mix32(seed ^ 0x51ed270bu);
    for (int k = DIV_RIVALS - 1; k > 0; k--) {
        h = mix32(h + (uint32_t)k);
        int j = (int)(h % (uint32_t)(k + 1));
        int t = perm[k]; perm[k] = perm[j]; perm[j] = t;
    }
}

int div_rival_strength(uint32_t seed, int rival)
{
    static const int str[DIV_RIVALS] = { 88, 80, 72, 65, 58, 52, 46, 40, 34 };
    int perm[DIV_RIVALS];
    div_perm(seed ^ 0xa5a5u, perm);
    if (rival < 1 || rival > DIV_RIVALS) return 50;
    return str[perm[rival - 1] - 1];
}

/* Journee r (0..8) de la phase aller, methode du cercle : 5 rencontres (a[i], b[i]), le joueur (0) en premier. */
static void div_round_pairs(uint32_t seed, int r, int a[5], int b[5])
{
    int perm[DIV_RIVALS], arr[DIV_RIVALS + 1];
    div_perm(seed, perm);
    arr[0] = 0;
    for (int k = 0; k < DIV_RIVALS; k++) arr[1 + k] = perm[(k + r) % DIV_RIVALS];
    for (int i = 0; i < 5; i++) { a[i] = arr[i]; b[i] = arr[DIV_RIVALS - i]; }
}

static void row_add(DivRow *r, int gf, int ga)
{
    r->played++;
    r->gf += gf;
    r->ga += ga;
    if (gf > ga) { r->w++; r->pts += 3; }
    else if (gf == ga) { r->d++; r->pts++; }
    else r->l++;
}

static void div_sim_pair(uint32_t seed, int r, int x, int y, int *gx, int *gy)
{
    uint32_t h = mix32(seed * 2654435761u + (uint32_t)(r * 131 + x * 17 + y * 7 + 1));
    float sx = (float)div_rival_strength(seed, x), sy = (float)div_rival_strength(seed, y);
    float px = sx / (sx + sy), pd = 0.24f;
    float u = (float)(h >> 8) / 16777216.0f;
    int g1 = 1 + (int)((h >> 2) % 3u), g2 = (int)((h >> 4) % (uint32_t)g1);
    if (u < (1.0f - pd) * px) { *gx = g1; *gy = g2; }
    else if (u < (1.0f - pd) * px + pd) { *gx = *gy = (int)((h >> 6) % 3u); }
    else { *gx = g2; *gy = g1; }
}

void div_table_order(const DivRow rows[DIV_RIVALS + 1], int order[DIV_RIVALS + 1])
{
    for (int k = 0; k <= DIV_RIVALS; k++) order[k] = k;
    for (int i = 1; i <= DIV_RIVALS; i++)
        for (int j = i; j > 0; j--) {
            const DivRow *p = &rows[order[j - 1]], *q = &rows[order[j]];
            int better = q->pts > p->pts || (q->pts == p->pts && (q->gf - q->ga > p->gf - p->ga ||
                         (q->gf - q->ga == p->gf - p->ga && q->gf > p->gf)));
            if (!better) break;
            int t = order[j]; order[j] = order[j - 1]; order[j - 1] = t;
        }
}

/* Leader des rivaux (le joueur exclu) */
static int rivals_leader(const DivRow rows[DIV_RIVALS + 1])
{
    int order[DIV_RIVALS + 1];
    div_table_order(rows, order);
    return order[0] != 0 ? order[0] : order[1];
}

/* Rivaux seuls (rows[0] laisse vide) apres `rounds` journees. */
static void rivals_table(uint32_t seed, int rounds, int codes, DivRow rows[DIV_RIVALS + 1])
{
    memset(rows, 0, sizeof(DivRow) * (DIV_RIVALS + 1));
    for (int r = 0; r < rounds && r < DIV_SEASON_MATCHES; r++) {
        int a[5], b[5];
        if (r < DIV_RIVALS) div_round_pairs(seed, r, a, b);
        else {
            /* match decisif : le joueur contre le leader, les 8 autres entre eux */
            int lead = rivals_leader(rows), n = 0, rest[DIV_RIVALS];
            for (int k = 1; k <= DIV_RIVALS; k++) if (k != lead) rest[n++] = k;
            a[0] = 0; b[0] = lead;
            for (int i = 0; i < 4; i++) { a[1 + i] = rest[2 * i]; b[1 + i] = rest[2 * i + 1]; }
        }
        for (int i = 0; i < 5; i++) {
            int gx, gy;
            if (a[i] == 0) {
                /* resultat du joueur : seul le vainqueur compte, score type pour le rival */
                int code = (codes >> (2 * r)) & 3;
                gx = code == 1 ? 0 : code == 2 ? 1 : 1;
                gy = code == 1 ? 1 : code == 2 ? 1 : 0;
                row_add(&rows[b[i]], gx, gy);
                continue;
            }
            div_sim_pair(seed, r, a[i], b[i], &gx, &gy);
            row_add(&rows[a[i]], gx, gy);
            row_add(&rows[b[i]], gy, gx);
        }
    }
}

int div_round_rival(uint32_t seed, int round, int codes)
{
    if (round < 0) round = 0;
    if (round < DIV_RIVALS) {
        int a[5], b[5];
        div_round_pairs(seed, round, a, b);
        return b[0];
    }
    DivRow rows[DIV_RIVALS + 1];
    rivals_table(seed, DIV_RIVALS, codes, rows);
    return rivals_leader(rows);
}

void div_table(const DivSeason *s, uint32_t seed, int codes, DivRow rows[DIV_RIVALS + 1])
{
    rivals_table(seed, s->played, codes, rows);
    rows[0].played = s->played;
    rows[0].pts = s->pts;
    rows[0].w = s->w; rows[0].d = s->d; rows[0].l = s->l;
    rows[0].gf = s->gf; rows[0].ga = s->ga;
}

/* ---------- coupe ---------- */

void cup_new(Cup *c, const int clubs[CLUBCUP_TEAMS])
{
    memset(c, 0, sizeof *c);
    for (int i = 0; i < CLUBCUP_TEAMS; i++) { c->clubs[i] = clubs[i]; c->slot[0][i] = i; }
    c->champion = -1;
}

static int cup_slot_of(const Cup *c, int place)
{
    if (c->round >= CLUBCUP_DONE) return -1;
    int n = CLUBCUP_TEAMS >> c->round;
    for (int i = 0; i < n; i++) if (c->slot[c->round][i] == place) return i;
    return -1;
}

int cup_opponent(const Cup *c)
{
    if (c->out) return -1;
    int i = cup_slot_of(c, 0);
    return i < 0 ? -1 : c->slot[c->round][i ^ 1];
}

/* Joue le tour courant ; pi : creneau du joueur (-1 s'il ne joue pas), gf/ga/won : son match. */
static void cup_play_round(Cup *c, int pi, int gf, int ga, int won, TourneySim sim, void *ctx)
{
    int r = c->round, n = CLUBCUP_TEAMS >> r;
    for (int i = 0; i < n; i += 2) {
        int a = c->slot[r][i], b = c->slot[r][i + 1], g1, g2, wa;
        if (pi == i || pi == i + 1) {
            g1 = pi == i ? gf : ga;
            g2 = pi == i ? ga : gf;
            wa = pi == i ? won : !won;
        } else {
            sim(ctx, a, b, 1, &g1, &g2);
            wa = g1 > g2;
        }
        c->goals[r][i] = g1;
        c->goals[r][i + 1] = g2;
        c->slot[r + 1][i / 2] = wa ? a : b;
    }
    c->round++;
    if (c->round == CLUBCUP_DONE) c->champion = c->slot[CLUBCUP_DONE][0];
}

void cup_record(Cup *c, int gf, int ga, int won, TourneySim sim, void *ctx)
{
    int pi = c->out ? -1 : cup_slot_of(c, 0);
    if (pi < 0 || c->round >= CLUBCUP_DONE) return;
    if (gf != ga) won = gf > ga;
    cup_play_round(c, pi, gf, ga, won, sim, ctx);
    if (!won) c->out = 1;
}

void cup_finish(Cup *c, TourneySim sim, void *ctx)
{
    while (c->round < CLUBCUP_DONE) {
        int pi = c->out ? -1 : cup_slot_of(c, 0);
        if (pi >= 0) return;            /* le joueur doit jouer son match */
        cup_play_round(c, -1, 0, 0, 0, sim, ctx);
    }
}

int cup_difficulty(int round, int base)
{
    int d = base + (round >= CLUBCUP_SF) + (round >= CLUBCUP_FINAL);
    return d < 0 ? 0 : d > 3 ? 3 : d;
}

/* ---------- succes et recompenses ---------- */

static const char *const ach_names[ACH_COUNT] = {
    "Premier succès", "Mur de béton", "Coup du chapeau", "Festival", "Remontada", "Tombeur de légendes",
    "Acrobate", "Sang-froid", "Ça monte !", "L'élite", "Champion", "Vainqueur de coupe", "Roi du quartier",
    "Indéboulonnable", "Collectionneur", "Fidèle au poste", "Machine à buts"
};
static const char *const ach_descs[ACH_COUNT] = {
    "Gagner un match", "Gagner sans encaisser de but", "Un joueur marque 3 buts dans un match",
    "Marquer 5 buts dans un match", "Gagner après avoir été mené de 2 buts", "Battre l'IA Légende",
    "Marquer sur un retourné ou un ciseau", "Se qualifier aux tirs au but", "Monter de division",
    "Atteindre la division 1", "Être champion de l'élite", "Gagner la coupe des clubs",
    "Gagner un tournoi de quartier", "5 victoires d'affilée au roi du terrain", "Gagner 10 étoiles de défis",
    "Jouer 50 matchs", "Marquer 100 buts"
};

const char *ach_name(int a) { return a >= 0 && a < ACH_COUNT ? ach_names[a] : "?"; }
const char *ach_desc(int a) { return a >= 0 && a < ACH_COUNT ? ach_descs[a] : "?"; }

uint32_t ach_update(uint32_t have, const MatchFacts *f, const Records *r)
{
    uint32_t h = have;
    if (f) {
        if (f->won) h |= 1u << ACH_FIRST_WIN;
        if (f->won && f->ga == 0) h |= 1u << ACH_CLEAN_SHEET;
        if (f->hat_trick) h |= 1u << ACH_HAT_TRICK;
        if (f->gf >= 5) h |= 1u << ACH_FIVE_GOALS;
        if (f->won && f->comeback) h |= 1u << ACH_COMEBACK;
        if (f->won && f->legend) h |= 1u << ACH_LEGEND;
        if (f->acro) h |= 1u << ACH_ACRO;
        if (f->shootout_won) h |= 1u << ACH_SHOOTOUT;
    }
    if (r) {
        if (r->div_best < DIV_COUNT) h |= 1u << ACH_PROMOTION;
        if (r->div_best <= 1) h |= 1u << ACH_ELITE;
        if (r->div_titles > 0) h |= 1u << ACH_CHAMPION;
        if (r->cup_wins > 0) h |= 1u << ACH_CUP;
        if (r->tourney_wins > 0) h |= 1u << ACH_TOURNEY;
        if (r->koth_best >= 5) h |= 1u << ACH_KOTH;
        if (r->stars >= 10) h |= 1u << ACH_STARS;
        if (r->matches >= 50) h |= 1u << ACH_MATCHES;
        if (r->goals >= 100) h |= 1u << ACH_GOALS;
    }
    return h & ((1u << ACH_COUNT) - 1u);
}

static const int reward_ach[RW_COUNT] = {
    ACH_HAT_TRICK, ACH_CUP, ACH_CHAMPION, ACH_PROMOTION, ACH_TOURNEY, ACH_KOTH, ACH_ELITE
};
static const char *const reward_names[RW_COUNT] = {
    "Ballon rétro", "Ballon fluo", "Ballon en or", "Maillot à chevron", "Maillot damier",
    "Maillot à épaules", "Stade des champions"
};
const char *const ball_style_names[BALL_STYLES] = { "Classique", "Rétro", "Fluo", "Or" };

int reward_achievement(int reward) { return reward >= 0 && reward < RW_COUNT ? reward_ach[reward] : 0; }
const char *reward_name(int reward) { return reward >= 0 && reward < RW_COUNT ? reward_names[reward] : "?"; }

static int has_reward(uint32_t ach, int reward) { return (int)((ach >> reward_ach[reward]) & 1u); }

int ball_unlocked(uint32_t ach, int style)
{
    if (style <= 0) return 1;
    if (style >= BALL_STYLES) return 0;
    return has_reward(ach, RW_BALL_RETRO + style - 1);
}

int kit_pattern_unlocked(uint32_t ach, int pattern)
{
    /* motifs 6 a 8 (chevron, damier, epaules) : recompenses */
    if (pattern < 6) return 1;
    if (pattern > 8) return 0;
    return has_reward(ach, RW_KIT_CHEVRON + pattern - 6);
}

int stadium_unlocked(uint32_t ach, int stadium)
{
    if (stadium < 4) return 1;
    return stadium == 4 && has_reward(ach, RW_STADIUM_CHAMPIONS);
}
