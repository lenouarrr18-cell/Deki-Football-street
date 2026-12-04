/*
 * Test hors PSP de la logique de match : simule des matchs IA contre IA dans tous les formats
 * et les deux types de buts, et verifie des invariants. Lancement : scripts/test.sh
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../src/match.h"

static int failures = 0;

#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("ECHEC: " __VA_ARGS__); printf("\n"); } } while (0)

static int finite3(float a, float b, float c) { return isfinite(a) && isfinite(b) && isfinite(c); }

static void run_match(const MatchSettings *s, unsigned int seed, int *goals, int *catches)
{
    Match m;
    match_init(&m, s, seed);
    m.human = -1;
    const float dt = 1.0f / 60.0f;
    int prev_held = -1, frames = 0;

    while (m.state != STATE_ENDED && frames < 60 * 60 * 20) {
        match_update(&m, NULL, dt);
        frames++;
        Ball *b = &m.ball;
        CHECK(finite3(b->x, b->y, b->z) && finite3(b->vx, b->vy, b->vz), "seed %u : ballon non fini", seed);
        CHECK(fabsf(b->z) <= m.hw + 0.01f, "seed %u : ballon hors largeur z=%f", seed, b->z);
        CHECK(fabsf(b->x) <= m.hl + 1.0f, "seed %u : ballon hors longueur x=%f", seed, b->x);
        CHECK(b->y >= BALL_RADIUS - 0.001f, "seed %u : ballon sous le sol", seed);
        for (int i = 0; i < m.num_players; i++) {
            Player *p = &m.players[i];
            CHECK(finite3(p->x, p->z, p->face), "seed %u : joueur %d non fini", seed, i);
            CHECK(fabsf(p->x) <= m.hl && fabsf(p->z) <= m.hw, "seed %u : joueur %d hors terrain", seed, i);
        }
        if (b->held_by >= 0 && prev_held < 0) (*catches)++;
        prev_held = b->held_by;
        if (failures > 20) return;
    }
    CHECK(m.state == STATE_ENDED, "seed %u : le match ne se termine pas", seed);
    *goals += m.score[0] + m.score[1];
}

static void test_formats(void)
{
    printf("Simulation IA contre IA (8 matchs de 3 min par configuration) :\n");
    for (int g = 0; g < 2; g++) {
        for (int n = MIN_TEAM_SIZE; n <= MAX_TEAM_SIZE; n++) {
            MatchSettings s;
            settings_default(&s);
            s.team_size = n;
            s.goal_type = g;
            int goals = 0, catches = 0;
            for (unsigned int seed = 1; seed <= 8; seed++) run_match(&s, seed * 31u + n, &goals, &catches);
            printf("  %s %dv%d : %.1f buts/match, %d arrets\n", g == GOAL_HANDBALL ? "handball   " : "petit poteau",
                   n, n, goals / 8.0f, catches);
            CHECK(goals >= 4, "%dv%d buts=%d : l'IA ne marque presque jamais", n, n, goals);
            CHECK(goals <= 8 * 20, "%dv%d buts=%d : trop facile de marquer", n, n, goals);
            if (g == GOAL_HANDBALL) CHECK(catches > 0, "%dv%d : le gardien n'arrete rien", n, n);
            else CHECK(catches == 0, "%dv%d : pas de gardien en petit poteau", n, n);
        }
    }
}

static void test_human_shot(int goal_type)
{
    Match m;
    MatchSettings s;
    InputState in;
    memset(&in, 0, sizeof in);
    settings_default(&s);
    s.goal_type = goal_type;
    match_init(&m, &s, 3);
    Player *h = &m.players[m.human];
    int keeper = m.has_keeper ? m.team_size : -1;
    for (int i = 0; i < m.num_players; i++) {
        if (i == m.human || i == keeper) continue;
        m.players[i].x = -m.hl + 1.0f;
        m.players[i].home_x = m.players[i].x;
    }
    if (keeper >= 0) m.players[keeper].z = 1.2f;
    h->x = m.hl - 8.0f; h->z = -0.3f; h->face = 1.5708f;
    m.ball.x = h->x + 0.5f; m.ball.z = h->z; m.ball.y = BALL_RADIUS;
    in.move_x = 1.0f;
    match_update(&m, &in, 1.0f / 60.0f);
    in.shoot = 1;
    match_update(&m, &in, 1.0f / 60.0f);
    in.shoot = 0; in.move_x = 0.0f;
    CHECK(m.ball.vx > 10.0f, "le tir doit partir vers le but adverse (vx=%f)", m.ball.vx);
    for (int f = 0; f < 120 && m.state == STATE_PLAYING && m.ball.held_by < 0; f++)
        match_update(&m, &in, 1.0f / 60.0f);
    if (goal_type == GOAL_SMALL)
        CHECK(m.score[0] == 1, "petit poteau : tir face au but vide non marque (x=%f y=%f)", m.ball.x, m.ball.y);
    else
        CHECK(m.score[0] == 1 || m.ball.held_by == keeper, "handball : ni but ni arret");
}

static void test_kickoff_after_goal(void)
{
    Match m;
    MatchSettings s;
    settings_default(&s);
    match_init(&m, &s, 9);
    m.human = -1;
    /* l'equipe 0 marque : l'equipe 1 doit engager */
    m.ball.x = m.hl + 0.5f; m.ball.z = 0.0f; m.ball.y = 0.5f; m.ball.vx = 5.0f;
    match_update(&m, NULL, 1.0f / 60.0f);
    CHECK(m.state == STATE_GOAL && m.score[0] == 1, "le but doit etre accorde");
    for (int f = 0; f < 200 && m.state == STATE_GOAL; f++) match_update(&m, NULL, 1.0f / 60.0f);
    CHECK(m.kickoff_team == 1, "l'equipe qui encaisse engage");
    int nearest = -1; float bd = 1e9f;
    for (int i = 0; i < m.num_players; i++) {
        float d = hypotf(m.players[i].x - m.ball.x, m.players[i].z - m.ball.z);
        if (d < bd) { bd = d; nearest = i; }
        if (m.players[i].team == 0) CHECK(d >= 3.0f || m.state != STATE_PLAYING, "adversaire trop pres au coup d'envoi");
    }
    CHECK(nearest >= 0 && m.players[nearest].team == 1, "le joueur le plus proche du ballon doit etre de l'equipe 1");
}

int main(void)
{
    test_formats();
    test_human_shot(GOAL_HANDBALL);
    test_human_shot(GOAL_SMALL);
    test_kickoff_after_goal();
    if (failures) { printf("%d echec(s)\n", failures); return 1; }
    printf("OK\n");
    return 0;
}
