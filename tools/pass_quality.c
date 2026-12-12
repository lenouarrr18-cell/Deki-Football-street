/*
 * Mesure de la qualite des passes et des receptions (8.1) selon le niveau des joueurs.
 *   ./scripts/pass-quality.sh [matchs]   (PQ_LOG=1 : pertes courtes, PQ_D=1 / PQ_O=1 : diagnostics)
 * Matchs IA contre IA entre clubs d'un meme niveau (quartier ... elite) : passes reussies par tranche
 * de l'attribut Passe du passeur, passes interceptees, controles rates.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "match.h"

static ClubData db[DB_CLUBS];
static double g_rm, g_rm_out;
static char diag[200];

int main(int argc, char **argv)
{
    int n = argc > 1 ? atoi(argv[1]) : 6;
    database_generate(db);
    MatchSettings s;
    settings_default(&s);
    s.team_size = 5; s.goal_type = GOAL_HANDBALL; s.bounds = BOUNDS_OUTS; s.duration_min = 4;
    double bp[3] = { 0 }, bo[3] = { 0 }, dn[4] = { 0 }, dok[4] = { 0 }, dopp[4] = { 0 };
    for (int tier = 0; tier < 5; tier++) {
        double passes = 0, ok = 0, inter = 0, heavy = 0, defl = 0, loose = 0;
        double o_mate = 0, o_opp = 0, o_out = 0, o_far = 0, o_n = 0;
        for (int k = 0; k < n; k++) {
            static Match m;
            TeamSetup t0, t1;
            const ClubData *c0 = &db[tier * 8 + k % 8], *c1 = &db[tier * 8 + (k + 3) % 8];
            team_setup_from_club(&t0, c0, s.team_size, 1);
            team_setup_from_club(&t1, c1, s.team_size, 1);
            match_init(&m, &s, &t0, &t1, 900u + (unsigned)k * 7u + (unsigned)tier);
            m.human = -1;
            int f = 0, track = 0, team = 0, db_ = 0;
            float tx = 0, tz = 0, ts0 = 0; int rcv = -1, kk = -1; float kx=0,kz=0, rmin=1e9f;
            while (m.state != STATE_ENDED && f++ < 60 * 60 * 20) {
                int was = m.ball.last_was_pass;
                match_update(&m, NULL, 1.0f / 60.0f);
                if (!was && m.ball.last_was_pass && m.ball.last_kicker >= 0) {
                    track = 1; team = m.players[m.ball.last_kicker].team; tx = m.ball.target_x; tz = m.ball.target_z; o_n++; rmin = 1e9f;
                    { const Player *kp = &m.players[m.ball.last_kicker]; float dd = sqrtf((tx-kp->x)*(tx-kp->x)+(tz-kp->z)*(tz-kp->z));
                      rcv = m.ball.receiver; kk = m.ball.last_kicker; kx = kp->x; kz = kp->z; ts0 = (float)f / 60.0f;
                      db_ = dd < 8 ? 0 : dd < 14 ? 1 : dd < 20 ? 2 : 3; dn[db_]++; }
                } else if (track) {
                    if (rcv >= 0) { float e = hypotf(m.players[rcv].x - m.ball.x, m.players[rcv].z - m.ball.z); if (e < rmin) { rmin = e; const Player *r_ = &m.players[rcv]; float bs = hypotf(m.ball.vx, m.ball.vz);
                        float away = ((r_->x - m.ball.x) * m.ball.vx + (r_->z - m.ball.z) * m.ball.vz);
                        snprintf(diag, sizeof diag, "d=%.2f cd=%.2f st=%.2f y=%.2f spd=%.1f away=%.2f ctl=%d heavy=%d", e, r_->kick_cooldown, r_->stumble_timer, m.ball.y, bs, away, m.ball.controller, m.q_heavy[0]+m.q_heavy[1]); } }
                    if (m.state != STATE_PLAYING || m.setpiece) { o_out++; track = 0; if (rmin < 0.8f) { g_rm_out++; static int so=0; if (getenv("PQ_O") && so++ < 30) printf("OUT st=%d sp=%d rt=%d %s\n", m.state, m.setpiece, m.restart_type, diag); } }
                    else if (m.ball.controller >= 0 || m.ball.held_by >= 0 || (m.ball.last_kicker != kk && m.ball.last_kicker >= 0)) {
                        int c = m.ball.controller >= 0 ? m.ball.controller : m.ball.held_by >= 0 ? m.ball.held_by : m.ball.last_kicker;
                        if (m.players[c].team == team) { o_mate++; dok[db_]++; } else { o_opp++; dopp[db_]++; if (rmin < 0.8f) { g_rm++; static int sh=0; if (getenv("PQ_D") && sh++ < 30) printf("%s\n", diag); }
                            static int shown = 0;
                            if (getenv("PQ_LOG") && shown < 25 && db_ == 0) { shown++;
                                float od = 1e9f; for (int j = 0; j < m.num_players; j++) if (m.players[j].team != team) { float e = hypotf(m.players[j].x-kx, m.players[j].z-kz); if (e < od) od = e; }
                                printf("perte: t=%.2fs cible(%.1f,%.1f) ballon(%.1f,%.1f) recv=%d dist recv-ballon %.1f, capteur dist-passeur %.1f, adv le plus proche du passeur au tir %.1f\n",
                                    (float)f/60.0f - ts0, tx, tz, m.ball.x, m.ball.z, rcv, rcv>=0?hypotf(m.players[rcv].x-m.ball.x,m.players[rcv].z-m.ball.z):-1.f,
                                    hypotf(m.players[c].x-kx, m.players[c].z-kz), od); (void)kk; } }
                        float dx = m.ball.x - tx, dz = m.ball.z - tz;
                        if (dx * dx + dz * dz > 9.0f) o_far++;
                        track = 0;
                    }
                }
                if (m.state == STATE_PLAYING && m.ball.controller < 0 && m.ball.held_by < 0 && !m.setpiece) loose += 1.0 / 60.0;
            }
            for (int t = 0; t < 2; t++) {
                const ClubData *c = t ? c1 : c0;
                inter += m.q_inter[t]; heavy += m.q_heavy[t]; defl += m.q_deflect[t];
                for (int i = 0; i < SQUAD_SIZE; i++) {
                    const PlayerStats *st = &m.teams[t].stats[i];
                    passes += st->passes; ok += st->passes_ok;
                    int a = c->squad[i].attr[ATTR_PASS], b = a < 55 ? 0 : a < 70 ? 1 : 2;
                    bp[b] += st->passes; bo[b] += st->passes_ok;
                }
            }
        }
        printf("niveau %d : passes %.0f/match, reussies %.0f%%, interceptees %.0f%%, controles longs %.1f/match, "
               "devies %.1f/match, ballon libre %.0f s/match\n", tier, passes / n, 100 * ok / (passes + 1e-9),
               100 * inter / (passes + 1e-9), heavy / n, defl / n, loose / n);
        printf("   issue : coequipier %.0f%%  adversaire %.0f%%  arret de jeu %.0f%%  (loin de la cible >3 m %.0f%%)\n",
               100 * o_mate / o_n, 100 * o_opp / o_n, 100 * o_out / o_n, 100 * o_far / o_n);
    }
    printf("pertes ou le receveur est passe a moins de 1.5 m du ballon : vers adversaire %.0f, sorties %.0f\n", g_rm, g_rm_out);
    for (int i = 0; i < 4; i++) printf("dist %d : %.0f passes, coequipier %.0f%% adversaire %.0f%%\n", i, dn[i], 100*dok[i]/(dn[i]+1e-9), 100*dopp[i]/(dn[i]+1e-9));
    printf("par passeur : <55 %.0f%% (%.0f)  55-69 %.0f%% (%.0f)  70+ %.0f%% (%.0f)\n", 100 * bo[0] / (bp[0] + 1e-9), bp[0],
           100 * bo[1] / (bp[1] + 1e-9), bp[1], 100 * bo[2] / (bp[2] + 1e-9), bp[2]);
    return 0;
}
