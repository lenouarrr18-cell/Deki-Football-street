/*
 * Test hors PSP de la logique de match : simule des matchs IA contre IA dans tous les formats
 * et les deux types de buts, et verifie des invariants. Lancement : scripts/test.sh
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../src/match.h"
#include "../src/anim.h"

static int failures = 0;

#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("ECHEC: " __VA_ARGS__); printf("\n"); } } while (0)

static int finite3(float a, float b, float c) { return isfinite(a) && isfinite(b) && isfinite(c); }

static ClubData db[DB_CLUBS];
static int dives, shots_total;

static void run_match_teams(const MatchSettings *s, const TeamSetup *h, const TeamSetup *a, unsigned int seed,
                            int *goals, int *catches, Match *out)
{
    Match m;
    match_init(&m, s, h, a, seed);
    m.human = -1;
    const float dt = 1.0f / 60.0f;
    int prev_held = -1, frames = 0;

    while (m.state != STATE_ENDED && frames < 60 * 60 * 20) {
        match_update(&m, NULL, dt);
        frames++;
        Ball *b = &m.ball;
        CHECK(finite3(b->x, b->y, b->z) && finite3(b->vx, b->vy, b->vz), "seed %u : ballon non fini", seed);
        float ext = s->bounds == BOUNDS_OUTS ? 1.0f : 0.01f;
        CHECK(fabsf(b->z) <= m.hw + ext, "seed %u : ballon hors largeur z=%f", seed, b->z);
        CHECK(fabsf(b->x) <= m.hl + 1.0f, "seed %u : ballon hors longueur x=%f", seed, b->x);
        CHECK(b->y >= BALL_RADIUS - 0.001f, "seed %u : ballon sous le sol", seed);
        for (int i = 0; i < m.num_players; i++) {
            Player *p = &m.players[i];
            if (p->dive_timer > DIVE_TIME - 0.008f) dives++;
            CHECK(finite3(p->x, p->z, p->face), "seed %u : joueur %d non fini", seed, i);
            CHECK(fabsf(p->x) <= m.hl + ext && fabsf(p->z) <= m.hw + ext, "seed %u : joueur %d hors terrain", seed, i);
        }
        if (b->held_by >= 0 && prev_held < 0) (*catches)++;
        prev_held = b->held_by;
        if (failures > 20) return;
    }
    CHECK(m.state == STATE_ENDED, "seed %u : le match ne se termine pas", seed);
    *goals += m.score[0] + m.score[1];
    for (int t = 0; t < 2; t++)
        for (int k = 0; k < SQUAD_SIZE; k++) shots_total += m.teams[t].stats[k].shots;
    if (out) *out = m;
}

static void run_match(const MatchSettings *s, unsigned int seed, int *goals, int *catches)
{
    run_match_teams(s, NULL, NULL, seed, goals, catches, NULL);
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
    match_init(&m, &s, NULL, NULL, 3);
    Player *h = &m.players[m.human];
    int keeper = m.has_keeper ? m.team_size : -1;
    for (int i = 0; i < m.num_players; i++) {
        if (i == m.human || i == keeper) continue;
        m.players[i].x = -m.hl + 1.0f;
        m.players[i].home_x = m.players[i].x;
    }
    if (keeper >= 0) m.players[keeper].z = 1.2f;
    h->x = m.hl - 8.0f; h->z = 0.0f; h->face = 1.5708f;
    m.ball.x = h->x + 0.5f; m.ball.z = h->z; m.ball.y = BALL_RADIUS;
    in.move_x = 1.0f;
    match_update(&m, &in, 1.0f / 60.0f);
    /* tir charge : appui maintenu environ 0,4 s puis relache */
    in.shoot = 1; in.shoot_held = 1;
    match_update(&m, &in, 1.0f / 60.0f);
    in.shoot = 0;
    for (int f = 0; f < 24; f++) match_update(&m, &in, 1.0f / 60.0f);
    CHECK(m.shot_charge > 0.5f, "la jauge de tir doit se charger (%f)", m.shot_charge);
    in.shoot_held = 0; in.move_x = 0.0f;
    match_update(&m, &in, 1.0f / 60.0f);
    CHECK(m.shot_charge < 0.0f, "le tir doit partir au relachement");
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
    match_init(&m, &s, NULL, NULL, 9);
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

/* Clubs reels de la base, sorties avec remises en jeu, fautes, remplacements par l'IA. */
static void test_clubs_outs(void)
{
    printf("Clubs de la base, sorties et fautes :\n");
    for (int tier = 0; tier < TIER_COUNT; tier++) {
        MatchSettings s;
        settings_default(&s);
        s.bounds = BOUNDS_OUTS;
        s.fouls = 1;
        TeamSetup h, a;
        team_setup_from_club(&h, &db[tier * 8], 5, 1);
        team_setup_from_club(&a, &db[tier * 8 + 1], 5, 1);
        h.ai_subs = a.ai_subs = 1;
        int goals = 0, catches = 0;
        Match m;
        int fouls = 0, subs = 0;
        for (unsigned int seed = 1; seed <= 4; seed++) {
            run_match_teams(&s, &h, &a, seed * 7u + tier, &goals, &catches, &m);
            for (int t = 0; t < 2; t++) {
                subs += 3 - m.teams[t].subs_left;
                for (int k = 0; k < SQUAD_SIZE; k++) fouls += m.teams[t].stats[k].fouls;
                for (int k = 0; k < SQUAD_SIZE; k++) {
                    float r = match_rating(&m, t, k);
                    CHECK(r == 0.0f || (r >= 3.0f && r <= 10.0f), "note hors bornes %f", r);
                }
            }
        }
        printf("  %-10s %s / %s : %.1f buts/match, %d fautes, %d remplacements\n", tier_names[tier],
               db[tier * 8].abbr, db[tier * 8 + 1].abbr, goals / 4.0f, fouls, subs);
        CHECK(goals >= 2, "%s : presque aucun but", tier_names[tier]);
    }
}

static void test_throwin(void)
{
    Match m;
    MatchSettings s;
    settings_default(&s);
    s.bounds = BOUNDS_OUTS;
    match_init(&m, &s, NULL, NULL, 5);
    m.human = -1;
    m.ball.x = 2.0f; m.ball.z = m.hw - 0.1f; m.ball.vz = 8.0f; m.ball.last_team = 0;
    for (int f = 0; f < 10 && m.state == STATE_PLAYING; f++) match_update(&m, NULL, 1.0f / 60.0f);
    CHECK(m.state == STATE_RESTART && m.restart_type == RESTART_THROWIN && m.restart_team == 1,
          "sortie laterale : touche pour l'equipe 1 (etat %d type %d equipe %d)", m.state, m.restart_type, m.restart_team);
    for (int f = 0; f < 200 && m.state == STATE_RESTART; f++) match_update(&m, NULL, 1.0f / 60.0f);
    CHECK(m.state == STATE_PLAYING, "la touche doit etre jouee");
    /* sortie en fond par l'attaquant : renvoi aux 6 m pour le defenseur */
    match_init(&m, &s, NULL, NULL, 6);
    m.human = -1;
    m.ball.x = m.hl - 0.1f; m.ball.z = m.hw - 1.0f; m.ball.vx = 8.0f; m.ball.last_team = 0;
    for (int f = 0; f < 10 && m.state == STATE_PLAYING; f++) match_update(&m, NULL, 1.0f / 60.0f);
    CHECK(m.state == STATE_RESTART && m.restart_type == RESTART_GOALKICK && m.restart_team == 1, "renvoi attendu");
    match_init(&m, &s, NULL, NULL, 7);
    m.human = -1;
    m.ball.x = m.hl - 0.1f; m.ball.z = m.hw - 1.0f; m.ball.vx = 8.0f; m.ball.last_team = 1;
    for (int f = 0; f < 10 && m.state == STATE_PLAYING; f++) match_update(&m, NULL, 1.0f / 60.0f);
    CHECK(m.state == STATE_RESTART && m.restart_type == RESTART_CORNER && m.restart_team == 0, "corner attendu");
}

static void test_knockout(void)
{
    Match m;
    MatchSettings s;
    settings_default(&s);
    s.knockout = 1;
    s.duration_min = 2;
    int decided = 0, golden = 0, shootouts = 0;
    for (unsigned int seed = 1; seed <= 12; seed++) {
        match_init(&m, &s, NULL, NULL, seed);
        m.human = -1;
        for (int f = 0; f < 60 * 60 * 10 && m.state != STATE_ENDED; f++) match_update(&m, NULL, 1.0f / 60.0f);
        CHECK(m.state == STATE_ENDED, "match a elimination non termine");
        if (match_winner(&m) >= 0) decided++;
        golden += m.golden_goal;
        shootouts += m.shootout;
    }
    /* nul a la fin du but en or : seance de tirs au but */
    match_init(&m, &s, NULL, NULL, 99);
    m.human = -1;
    m.golden_goal = 1;
    m.time_left = 0.01f;
    m.score[0] = m.score[1] = 1;
    match_update(&m, NULL, 1.0f / 60.0f);
    CHECK(m.state == STATE_ENDED && m.shootout && m.pens[0] != m.pens[1] && match_winner(&m) >= 0,
          "tirs au but apres le but en or (%d-%d)", m.pens[0], m.pens[1]);
    printf("Elimination directe : %d/12 decides, %d prolongations, %d seances de tirs au but\n", decided, golden, shootouts);
    CHECK(decided == 12, "un match a elimination doit toujours avoir un vainqueur");
}

static void test_substitution(void)
{
    Match m;
    MatchSettings s;
    settings_default(&s);
    TeamSetup h;
    team_setup_from_club(&h, &db[3], 5, 1);
    CHECK(h.bench_count == 3, "3 remplacants attendus (%d)", h.bench_count);
    match_init(&m, &s, &h, NULL, 4);
    int out_idx = m.players[2].squad_index;
    int in_idx = m.teams[0].bench[0];
    CHECK(match_substitute(&m, 0, 2, 0) == 1, "remplacement refuse");
    CHECK(m.players[2].squad_index == in_idx && m.teams[0].played[in_idx], "le remplacant doit entrer");
    CHECK(m.teams[0].played[out_idx], "le sortant garde ses statistiques");
    CHECK(m.teams[0].subs_left == 2 && m.teams[0].bench_count == 2, "compteurs de remplacement");
    match_substitute(&m, 0, 3, 0);
    match_substitute(&m, 0, 4, 0);
    CHECK(match_substitute(&m, 0, 1, 0) == 0, "4e remplacement refuse");
    CHECK(match_substitute(&m, 1, 7, 0) == 0, "equipe generique : pas de remplacement");
}

static void test_foul_penalty(void)
{
    Match m;
    MatchSettings s;
    settings_default(&s);
    int penalties = 0, fouls = 0;
    for (unsigned int seed = 1; seed <= 60; seed++) {
        match_init(&m, &s, NULL, NULL, seed);
        m.human = -1;
        /* attaquant de l'equipe 0 seul dans la surface adverse, tacle par derriere */
        Player *att = &m.players[3], *def = &m.players[m.team_size + 2];
        att->x = m.hl - 3.0f; att->z = 0.0f; att->face = 1.5708f;
        def->x = att->x - 0.6f; def->z = 0.0f; def->face = 1.5708f;
        def->data.attr[ATTR_DEFENSE] = 10; att->data.attr[ATTR_BALANCE] = 95;
        def->tackle_timer = 0.3f;
        m.ball.x = att->x + 0.3f; m.ball.z = 0.0f; m.ball.y = BALL_RADIUS;
        match_update(&m, NULL, 1.0f / 60.0f);
        if (m.state == STATE_RESTART) { fouls++; if (m.restart_type == RESTART_PENALTY) penalties++; }
    }
    printf("Tacle par derriere dans la surface : %d fautes dont %d penalties sur 60\n", fouls, penalties);
    CHECK(fouls > 10 && penalties == fouls, "les fautes dans la surface donnent penalty");
}

/* Changement de joueur : manuel, semi-assiste, assiste, et L vers le meilleur candidat. */
static void prepare_switch(Match *m, int mode)
{
    MatchSettings s;
    settings_default(&s);
    s.team_size = 4;
    s.goal_type = GOAL_SMALL;
    match_init(m, &s, NULL, NULL, 11);
    m->switch_mode = mode;
    m->human = 0;
    for (int i = 0; i < m->num_players; i++) {
        Player *p = &m->players[i];
        p->x = p->home_x = (i < 4 ? -6.0f : 6.0f) + (i % 4) * 0.2f;
        p->z = p->home_z = -6.0f + (i % 4) * 4.0f;
        p->vx = p->vz = 0.0f;
    }
}

static void test_switch_modes(void)
{
    InputState in;
    Match m;
    for (int mode = 0; mode < 3; mode++) {
        memset(&in, 0, sizeof in);
        prepare_switch(&m, mode);
        /* un coequipier recupere le ballon */
        Player *t = &m.players[2];
        m.ball.x = t->x + 0.3f; m.ball.z = t->z; m.ball.y = BALL_RADIUS;
        m.ball.vx = m.ball.vz = m.ball.vy = 0.0f;
        for (int f = 0; f < 20; f++) match_update(&m, &in, 1.0f / 60.0f);
        if (mode == SWITCH_MANUAL) CHECK(m.human == 0, "manuel : le controle ne doit pas changer seul (%d)", m.human);
        else CHECK(m.human == 2, "mode %d : le coequipier qui a le ballon doit etre selectionne (%d)", mode, m.human);
    }
    /* L : le candidat indique est selectionne */
    prepare_switch(&m, SWITCH_MANUAL);
    m.ball.x = m.players[3].x + 1.0f; m.ball.z = m.players[3].z; m.ball.vx = m.ball.vz = 0.0f;
    m.ball.controller = -1;
    int c = match_switch_candidate(&m);
    CHECK(c == 3, "candidat au changement : le plus proche du ballon (%d)", c);
    memset(&in, 0, sizeof in);
    in.switch_player = 1;
    match_update(&m, &in, 1.0f / 60.0f);
    CHECK(m.human == c, "L doit selectionner le candidat (%d)", m.human);
    /* assiste : en defense, le defenseur bien mieux place est pris automatiquement */
    prepare_switch(&m, SWITCH_ASSISTED);
    Player *o = &m.players[7];
    o->x = m.players[3].x + 1.5f; o->z = m.players[3].z;
    m.ball.x = o->x + 0.3f; m.ball.z = o->z; m.ball.vx = m.ball.vz = 0.0f;
    memset(&in, 0, sizeof in);
    for (int f = 0; f < 30; f++) match_update(&m, &in, 1.0f / 60.0f);
    CHECK(m.human == 3, "assiste : le defenseur le plus proche doit etre pris (%d)", m.human);
    printf("Changement de joueur : manuel, semi-assiste, assiste et L verifies\n");
}

int main(void)
{
    database_generate(db);
    test_formats();
    printf("Plongeons des gardiens : %d (tirs : %d)\n", dives, shots_total);
    CHECK(dives > 20, "les gardiens ne plongent jamais");
    test_human_shot(GOAL_HANDBALL);
    test_human_shot(GOAL_SMALL);
    test_kickoff_after_goal();
    test_clubs_outs();
    test_throwin();
    test_knockout();
    test_substitution();
    test_foul_penalty();
    test_switch_modes();
    if (failures) { printf("%d echec(s)\n", failures); return 1; }
    printf("OK\n");
    return 0;
}
