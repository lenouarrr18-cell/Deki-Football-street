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
