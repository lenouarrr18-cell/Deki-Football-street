/*
 * Test hors PSP de la logique de match : simule des matchs IA contre IA et verifie des invariants.
 * Compilation : voir scripts/test.sh
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../src/match.h"

static int failures = 0;

#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("ECHEC: " __VA_ARGS__); printf("\n"); } } while (0)

static int finite3(float a, float b, float c) { return isfinite(a) && isfinite(b) && isfinite(c); }

static void run_match(unsigned int seed, int *goals, int *keeper_catches)
{
    Match m;
    match_init(&m, seed);
    m.human = -1;                      /* IA contre IA */
    const float dt = 1.0f / 60.0f;
    int prev_held = -1;
    int frames = 0;

    while (m.state != STATE_ENDED && frames < 60 * 60 * 10) {
        match_update(&m, NULL, dt);
        frames++;

        Ball *b = &m.ball;
        CHECK(finite3(b->x, b->y, b->z) && finite3(b->vx, b->vy, b->vz),
              "seed %u frame %d : ballon non fini", seed, frames);
        CHECK(fabsf(b->z) <= FIELD_HALF_WIDTH + 0.01f, "seed %u : ballon hors largeur z=%f", seed, b->z);
        CHECK(fabsf(b->x) <= FIELD_HALF_LENGTH + 1.0f, "seed %u : ballon hors longueur x=%f", seed, b->x);
        CHECK(b->y >= BALL_RADIUS - 0.001f, "seed %u : ballon sous le sol", seed);
        for (int i = 0; i < NUM_PLAYERS; i++) {
            Player *p = &m.players[i];
            CHECK(finite3(p->x, p->z, p->face), "seed %u : joueur %d non fini", seed, i);
            CHECK(fabsf(p->x) <= FIELD_HALF_LENGTH && fabsf(p->z) <= FIELD_HALF_WIDTH,
                  "seed %u : joueur %d hors terrain (%f,%f)", seed, i, p->x, p->z);
        }
        if (b->held_by >= 0 && prev_held < 0) (*keeper_catches)++;
        prev_held = b->held_by;
        if (failures > 20) return;
    }
    CHECK(m.state == STATE_ENDED, "seed %u : le match ne se termine pas", seed);
    CHECK(m.time_left == 0.0f, "seed %u : chronometre incoherent", seed);
    *goals += m.score[0] + m.score[1];
    printf("  seed %-4u score %d - %d\n", seed, m.score[0], m.score[1]);
}

static void test_pause_and_restart(void)
{
    Match m;
    InputState in;
    memset(&in, 0, sizeof in);
    match_init(&m, 7);
    in.start = 1;
    match_update(&m, &in, 1.0f / 60.0f);
    CHECK(m.state == STATE_PAUSED, "START doit mettre en pause");
    float t = m.time_left;
    in.start = 0;
    match_update(&m, &in, 1.0f);
    CHECK(m.time_left == t, "le chronometre doit etre arrete en pause");
    in.start = 1;
    match_update(&m, &in, 1.0f / 60.0f);
    CHECK(m.state == STATE_PLAYING, "START doit reprendre");
}

static void test_human_shot_scores(void)
{
    /* Le joueur humain, seul face au but adverse, tire : le ballon doit entrer (ou etre arrete). */
    Match m;
    InputState in;
    memset(&in, 0, sizeof in);
    match_init(&m, 3);
    Player *h = &m.players[m.human];
    /* ecarte tout le monde sauf le gardien adverse */
    for (int i = 0; i < NUM_PLAYERS; i++) {
        if (i == m.human || i == TEAM_SIZE) continue;
        m.players[i].x = -FIELD_HALF_LENGTH + 1.0f;
        m.players[i].home_x = m.players[i].x;
    }
    m.players[TEAM_SIZE].z = 1.2f;     /* gardien decale */
    h->x = 12.0f; h->z = -0.6f; h->face = 1.5708f;
    m.ball.x = h->x + 0.5f; m.ball.z = h->z; m.ball.y = BALL_RADIUS;
    in.move_x = 1.0f;
    match_update(&m, &in, 1.0f / 60.0f);       /* prise de controle */
    in.shoot = 1;
    match_update(&m, &in, 1.0f / 60.0f);
    in.shoot = 0;
    in.move_x = 0.0f;
    CHECK(m.ball.vx > 10.0f, "le tir doit partir vers le but adverse (vx=%f)", m.ball.vx);
    for (int f = 0; f < 120 && m.state == STATE_PLAYING && m.ball.held_by < 0; f++)
        match_update(&m, &in, 1.0f / 60.0f);
    CHECK(m.score[0] == 1 || m.ball.held_by == TEAM_SIZE, "tir : ni but ni arret (score %d, x=%f)",
          m.score[0], m.ball.x);
}

int main(void)
{
    int goals = 0, catches = 0;
    printf("Simulation IA contre IA :\n");
    for (unsigned int s = 1; s <= 12; s++) run_match(s, &goals, &catches);
    printf("  total buts : %d, arrets du gardien : %d\n", goals, catches);
    CHECK(goals > 0, "aucun but sur 12 matchs : l'IA n'attaque pas");
    CHECK(catches > 0, "aucun arret : le gardien ne fonctionne pas");
    test_pause_and_restart();
    test_human_shot_scores();
    if (failures) { printf("%d echec(s)\n", failures); return 1; }
    printf("OK\n");
    return 0;
}
