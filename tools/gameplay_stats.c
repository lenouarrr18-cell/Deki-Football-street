/*
 * Mesures de gameplay (audit 4.1) : statistiques moyennes de matchs IA contre IA et parties d'un
 * joueur humain simule (bot) contre l'IA a chaque difficulte.
 *   cc -O2 -Isrc tools/gameplay_stats.c src/match.c src/match_setpiece.c src/match_keeper.c src/data.c -lm
 *   ./gameplay_stats [matchs]
 * Le bot « fonceur » sprinte balle au pied vers le but et frappe a 10 m : s'il marque beaucoup plus
 * que l'IA, la defense est exploitable. Le bot « passeur » joue simplement et sert de reference.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "match.h"

typedef struct {
    double goals, shots, on, saves, passes, passes_ok, tackles, fouls, cards, inter, subs;
    double loose, stuck, min_stamina, poss_diff, chaser_speed, chaser_n, carrier_speed, carrier_n;
    double long_loose, kickoff_goals, headers;
    int n;
} Acc;

static const char *diff_names[DIFF_COUNT] = { "Facile", "Normal", "Difficile", "Legende" };

static void team_totals(const Match *m, int t, PlayerStats *o)
{
    memset(o, 0, sizeof *o);
    for (int i = 0; i < SQUAD_SIZE; i++) {
        const PlayerStats *s = &m->teams[t].stats[i];
        o->goals += s->goals; o->shots += s->shots; o->shots_on += s->shots_on; o->saves += s->saves;
        o->passes += s->passes; o->passes_ok += s->passes_ok; o->tackles += s->tackles; o->fouls += s->fouls;
        o->cards += s->cards; o->interceptions += s->interceptions;
    }
}

/* Bot humain. style 0 : fonceur (sprint + frappe), 1 : passeur (passes vers l'avant, frappe a 9 m). */
static void bot_input(const Match *m, InputState *in, int style, int frame)
{
    memset(in, 0, sizeof *in);
    if (m->human < 0) return;
    const Player *p = &m->players[m->human];
    const Ball *b = &m->ball;
    float s = p->team == 0 ? 1.0f : -1.0f;
    static int charging;
    if (b->controller == m->human) {
        float gx = s * m->hl - p->x, gz = -p->z, gl = sqrtf(gx * gx + gz * gz);
        in->move_x = gx / gl; in->move_z = gz / gl;
        if (m->setpiece) {
            in->pass = frame % 20 == 0;
            charging = 0;
            return;
        }
        in->sprint = style == 0;
        if (charging) {
            in->shoot_held = charging++ < 25;
            if (!in->shoot_held) charging = 0;
        } else if (gl < (style == 0 ? 10.0f : 9.0f)) {
            in->shoot = in->shoot_held = 1;
            charging = 1;
        } else if (style == 1 && frame % 45 == 0) {
            in->pass = 1;
        }
    } else {
        charging = 0;
        float tx = b->x - p->x, tz = b->z - p->z, d = sqrtf(tx * tx + tz * tz) + 0.01f;
        in->move_x = tx / d; in->move_z = tz / d;
        in->sprint = d > 3.0f;
        int opp = b->controller >= 0 && m->players[b->controller].team != p->team;
        if (opp && d < 1.0f && frame % 15 == 0) in->shoot = 1;   /* tacle */
        if (frame % 120 == 0 && !opp) in->switch_player = 1;
    }
}

static void play(Acc *a, Acc *opp, MatchSettings *s, int human_style, unsigned seed, const ClubData *c0, const ClubData *c1)
{
    static Match m;
    TeamSetup t0, t1;
    team_setup_from_club(&t0, c0, s->team_size, s->goal_type == GOAL_HANDBALL);
    team_setup_from_club(&t1, c1, s->team_size, s->goal_type == GOAL_HANDBALL);
    t0.ai_subs = t1.ai_subs = 1;
    match_init(&m, s, &t0, &t1, seed);
    if (human_style < 0) m.human = -1;
    int frame = 0, last_ctrl_frame = 0;
    float min_st = 1.0f;
    int subs0 = m.teams[0].subs_left, subs1 = m.teams[1].subs_left;
    int prev_score = 0, kick_frame = 0;
    while (m.state != STATE_ENDED && frame < 60 * 60 * 30) {
        InputState in;
        if (human_style >= 0) bot_input(&m, &in, human_style, frame);
        match_update(&m, human_style >= 0 ? &in : NULL, 1.0f / 60.0f);
        frame++;
        if (m.events & EV_KICKOFF) kick_frame = frame;
        int sc = m.score[0] + m.score[1];
        if (sc != prev_score) {
            if (frame - kick_frame < 60 * 8 && kick_frame > 0) a->kickoff_goals++;
            prev_score = sc;
        }
        if (m.state != STATE_PLAYING) { last_ctrl_frame = frame; continue; }
        if (m.ball.controller < 0 && m.ball.held_by < 0 && !m.setpiece) {
            a->loose += 1.0 / 60.0;
            if (frame - last_ctrl_frame > 60 * 6) { a->long_loose++; last_ctrl_frame = frame; }
        } else last_ctrl_frame = frame;
        for (int i = 0; i < m.num_players; i++) {
            const Player *p = &m.players[i];
            if (p->stamina < min_st) min_st = p->stamina;
            float v = sqrtf(p->vx * p->vx + p->vz * p->vz);
            if (i == m.human) continue;
            if (i == m.ball.controller) { a->carrier_speed += v; a->carrier_n++; }
            else if (m.ball.controller >= 0 && m.players[m.ball.controller].team != p->team &&
                     hypotf(p->x - m.ball.x, p->z - m.ball.z) < 3.0f && p->role == ROLE_FIELD) {
                a->chaser_speed += v; a->chaser_n++;
            }
        }
        if (m.highlight == HL_HEADER) a->headers++;
    }
    PlayerStats ts[2];
    team_totals(&m, 0, &ts[0]);
    team_totals(&m, 1, &ts[1]);
    Acc *acc[2] = { a, opp };
    for (int t = 0; t < 2; t++) {
        Acc *x = acc[t];
        x->goals += m.score[t];
        x->shots += ts[t].shots; x->on += ts[t].shots_on; x->saves += ts[t].saves;
        x->passes += ts[t].passes; x->passes_ok += ts[t].passes_ok; x->tackles += ts[t].tackles;
        x->fouls += ts[t].fouls; x->cards += ts[t].cards; x->inter += ts[t].interceptions;
        x->n++;
    }
    a->subs += (subs0 - m.teams[0].subs_left) + (subs1 - m.teams[1].subs_left);
    a->min_stamina += min_st;
    float tot = m.possession[0] + m.possession[1] + 0.001f;
    a->poss_diff += fabsf(m.possession[0] - m.possession[1]) / tot;
    if (frame >= 60 * 60 * 30) a->stuck++;
}

static void report(const char *label, const Acc *a, const Acc *b)
{
    double n = a->n ? a->n : 1;
    printf("%-26s buts %.2f-%.2f | tirs %.1f-%.1f (cadres %.0f%%-%.0f%%) | conv %.0f%%-%.0f%% | arrets %.1f-%.1f\n",
           label, a->goals / n, b->goals / n, a->shots / n, b->shots / n,
           100 * a->on / (a->shots + 1e-9), 100 * b->on / (b->shots + 1e-9),
           100 * a->goals / (a->shots + 1e-9), 100 * b->goals / (b->shots + 1e-9), a->saves / n, b->saves / n);
    printf("%-26s passes %.0f (%.0f%% reussies) | tacles %.1f | inter %.1f | fautes %.1f | cartons %.2f | remplts %.2f\n", "",
           (a->passes + b->passes) / n, 100 * (a->passes_ok + b->passes_ok) / (a->passes + b->passes + 1e-9),
           (a->tackles + b->tackles) / n, (a->inter + b->inter) / n, (a->fouls + b->fouls) / n, (a->cards + b->cards) / n,
           a->subs / n);
    printf("%-26s ballon libre %.0fs | libre >6s %.2f | endurance min %.2f | ecart possession %.0f%% | "
           "vitesse porteur %.2f, presseur %.2f | buts sur engagement %.2f | tetes %.1f | bloques %.0f\n", "",
           a->loose / n, a->long_loose / n, a->min_stamina / n, 100 * a->poss_diff / n,
           a->carrier_speed / (a->carrier_n + 1e-9), a->chaser_speed / (a->chaser_n + 1e-9), a->kickoff_goals / n,
           a->headers / n, a->stuck);
}

int main(int argc, char **argv)
{
    int n = argc > 1 ? atoi(argv[1]) : 40;
    static ClubData clubs[DB_CLUBS];
    database_generate(clubs);
    MatchSettings s;
    settings_default(&s);
    printf("== IA contre IA (%d matchs de 3 min, clubs de la base)\n", n);
    for (int f = 0; f < 3; f++) {
        static const int sizes[3] = { 3, 5, 6 };
        for (int g = 0; g < 2; g++) {
            Acc a, b;
            memset(&a, 0, sizeof a); memset(&b, 0, sizeof b);
            settings_default(&s);
            s.team_size = sizes[f];
            s.goal_type = g ? GOAL_SMALL : GOAL_HANDBALL;
            s.bounds = f == 2 ? BOUNDS_OUTS : BOUNDS_WALLS;
            /* chaque affiche est jouee dans les deux sens : l'ecart entre equipes 0 et 1 doit etre nul */
            for (int k = 0; k < n; k++) {
                const ClubData *x = &clubs[(k / 2) % DB_CLUBS], *y = &clubs[((k / 2) * 7 + 3) % DB_CLUBS];
                if (k & 1) play(&a, &b, &s, -1, 100u + (unsigned)k, y, x);
                else play(&a, &b, &s, -1, 100u + (unsigned)k, x, y);
            }
            char label[64];
            snprintf(label, sizeof label, "%dv%d %s%s", sizes[f], sizes[f], g ? "petit but" : "handball", f == 2 ? " sorties" : "");
            report(label, &a, &b);
        }
    }
    printf("== Humain simule (equipe 0) contre IA, 5v5 handball\n");
    for (int style = 0; style < 2; style++)
        for (int d = 0; d < DIFF_COUNT; d++) {
            Acc a, b;
            memset(&a, 0, sizeof a); memset(&b, 0, sizeof b);
            settings_default(&s);
            s.difficulty = (Difficulty)d;
            for (int k = 0; k < n; k++) play(&a, &b, &s, style, 500u + (unsigned)k, &clubs[(k * 3) % DB_CLUBS], &clubs[(k * 3) % DB_CLUBS]);
            char label[64];
            snprintf(label, sizeof label, "%s / %s", style ? "passeur" : "fonceur", diff_names[d]);
            report(label, &a, &b);
        }
    return 0;
}
