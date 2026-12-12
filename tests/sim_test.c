/*
 * Test hors PSP de la logique de match : simule des matchs IA contre IA dans tous les formats
 * et les deux types de buts, et verifie des invariants. Lancement : scripts/test.sh
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../src/match_internal.h"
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
        if (m.events & EV_GOAL) {
            int k = b->last_kicker;
            CHECK(k < 0 || m.players[k].role != ROLE_GOALKEEPER || m.players[k].team == m.last_scorer_team,
                  "seed %u : parade du gardien dans son propre but", seed);
        }
        for (int i = 0; i < m.num_players; i++)
            if (m.players[i].sinbin_timer > 0.0f) CHECK(b->controller != i && b->held_by != i, "seed %u : joueur exclu en jeu", seed);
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
    m.setpiece = 0; m.ball.controller = -1;   /* scene de test : pas de coup d'envoi a jouer */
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
        CHECK(m.score[0] == 1 || m.ball.held_by == keeper || m.last_save_keeper == keeper, "handball : ni but ni arret");
}

static void test_kickoff_after_goal(void)
{
    Match m;
    MatchSettings s;
    settings_default(&s);
    match_init(&m, &s, NULL, NULL, 9);
    m.setpiece = 0; m.ball.controller = -1;   /* scene de test : pas de coup d'envoi a jouer */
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
    m.setpiece = 0; m.ball.controller = -1;   /* scene de test : pas de coup d'envoi a jouer */
    m.human = -1;
    m.ball.x = 2.0f; m.ball.z = m.hw - 0.1f; m.ball.vz = 8.0f; m.ball.last_team = 0;
    for (int f = 0; f < 10 && m.state == STATE_PLAYING; f++) match_update(&m, NULL, 1.0f / 60.0f);
    CHECK(m.state == STATE_RESTART && m.restart_type == RESTART_THROWIN && m.restart_team == 1,
          "sortie laterale : touche pour l'equipe 1 (etat %d type %d equipe %d)", m.state, m.restart_type, m.restart_team);
    for (int f = 0; f < 200 && m.state == STATE_RESTART; f++) match_update(&m, NULL, 1.0f / 60.0f);
    CHECK(m.state == STATE_PLAYING, "la touche doit etre jouee");
    /* sortie en fond par l'attaquant : renvoi aux 6 m pour le defenseur */
    match_init(&m, &s, NULL, NULL, 6);
    m.setpiece = 0; m.ball.controller = -1;   /* scene de test : pas de coup d'envoi a jouer */
    m.human = -1;
    m.ball.x = m.hl - 0.1f; m.ball.z = m.hw - 1.0f; m.ball.vx = 8.0f; m.ball.last_team = 0;
    for (int f = 0; f < 10 && m.state == STATE_PLAYING; f++) match_update(&m, NULL, 1.0f / 60.0f);
    CHECK(m.state == STATE_RESTART && m.restart_type == RESTART_GOALKICK && m.restart_team == 1, "renvoi attendu");
    match_init(&m, &s, NULL, NULL, 7);
    m.setpiece = 0; m.ball.controller = -1;   /* scene de test : pas de coup d'envoi a jouer */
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
    m.setpiece = 0; m.ball.controller = -1;   /* scene de test : pas de coup d'envoi a jouer */
    m.human = -1;
    m.golden_goal = 1;
    m.time_left = 0.01f;
    m.score[0] = m.score[1] = 1;
    match_update(&m, NULL, 1.0f / 60.0f);
    CHECK(m.state == STATE_RESTART && m.so_live && m.restart_type == RESTART_PENALTY, "seance de tirs au but jouee");
    for (int f = 0; f < 60 * 300 && m.state != STATE_ENDED; f++) match_update(&m, NULL, 1.0f / 60.0f);
    CHECK(m.state == STATE_ENDED && m.shootout && m.pens[0] != m.pens[1] && match_winner(&m) >= 0,
          "tirs au but apres le but en or (%d-%d)", m.pens[0], m.pens[1]);
    /* reussite des tirs au but sur plusieurs seances : ni loterie, ni formalite */
    int kicks = 0, scored = 0, ok_order = 1;
    for (unsigned int seed = 1; seed <= 30; seed++) {
        match_init(&m, &s, NULL, NULL, seed * 13u);
        m.human = -1;
        m.golden_goal = 1;
        m.time_left = 0.01f;
        m.score[0] = m.score[1] = 2;
        for (int f = 0; f < 60 * 300 && m.state != STATE_ENDED; f++) match_update(&m, NULL, 1.0f / 60.0f);
        CHECK(m.state == STATE_ENDED && m.pens[0] != m.pens[1], "seance %u non terminee", seed);
        kicks += m.so_taken[0] + m.so_taken[1];
        scored += m.pens[0] + m.pens[1];
        if (m.so_taken[0] - m.so_taken[1] < 0 || m.so_taken[0] - m.so_taken[1] > 1) ok_order = 0;
        CHECK(m.score[0] == 2 && m.score[1] == 2, "les tirs au but ne changent pas le score");
        int st = 0;
        for (int t = 0; t < 2; t++)
            for (int k = 0; k < SQUAD_SIZE; k++) st += m.teams[t].stats[k].shots;
        CHECK(st == 0, "les tirs au but ne comptent pas dans les statistiques (%d tirs)", st);
    }
    printf("Tirs au but : %d/%d reussis (%.0f %%)\n", scored, kicks, 100.0 * scored / (kicks ? kicks : 1));
    CHECK(ok_order, "les equipes tirent a tour de role");
    CHECK(scored > kicks * 0.55 && scored < kicks * 0.92, "reussite des tirs au but hors bornes");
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
    m.setpiece = 0; m.ball.controller = -1;   /* scene de test : pas de coup d'envoi a jouer */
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
        m.setpiece = 0;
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
    m->setpiece = 0; m->ball.controller = -1;   /* scene de test : pas de coup d'envoi a jouer */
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
    for (int f = 0; f < 6; f++) match_update(&m, &in, 1.0f / 60.0f);
    CHECK(m.human == 3, "assiste : le defenseur le plus proche doit etre pris (%d)", m.human);
    printf("Changement de joueur : manuel, semi-assiste, assiste et L verifies\n");
}


/* Place un joueur humain balle au pied face au but adverse, les autres loin. */
static void solo_setup(Match *m, int goal_type, unsigned seed, float x, float z)
{
    MatchSettings s;
    settings_default(&s);
    s.goal_type = goal_type;
    match_init(m, &s, NULL, NULL, seed);
    m->setpiece = 0; m->ball.controller = -1;   /* scene de test : pas de coup d'envoi a jouer */
    int keeper = m->has_keeper ? m->team_size : -1;
    for (int i = 0; i < m->num_players; i++) {
        if (i == m->human || i == keeper) continue;
        m->players[i].x = -m->hl + 1.0f;
        m->players[i].home_x = m->players[i].x;
    }
    Player *h = &m->players[m->human];
    h->x = x; h->z = z; h->face = 1.5708f;
    m->ball.x = h->x + 0.45f; m->ball.z = h->z; m->ball.y = BALL_RADIUS;
}

/* Tir humain avec modificateur : 0 normal, 1 place (R), 2 pique (L). Rend la balle juste apres le depart. */
static void human_shot_mode(Match *m, int mode, float aim_z)
{
    InputState in;
    memset(&in, 0, sizeof in);
    in.move_x = 1.0f;
    match_update(m, &in, 1.0f / 60.0f);
    in.shoot = 1; in.shoot_held = 1;
    match_update(m, &in, 1.0f / 60.0f);
    in.shoot = 0;
    for (int f = 0; f < 15; f++) match_update(m, &in, 1.0f / 60.0f);
    in.shoot_held = 0;
    in.move_x = 1.0f; in.move_z = aim_z;
    in.sprint = mode == 1; in.switch_held = mode == 2;
    match_update(m, &in, 1.0f / 60.0f);
}

static void test_shot_types(void)
{
    Match m;
    solo_setup(&m, GOAL_HANDBALL, 21, 10.0f, 0.0f);
    human_shot_mode(&m, 1, 0.6f);
    CHECK(m.shot_live && fabsf(m.ball.curl) > 0.05f, "tir place : effet attendu (curl=%f)", m.ball.curl);
    solo_setup(&m, GOAL_HANDBALL, 22, 10.0f, 0.0f);
    human_shot_mode(&m, 2, 0.0f);
    CHECK(m.players[m.human].kick_type == KICK_CHIP && m.ball.vy > 4.0f, "pique : ballon leve (vy=%f)", m.ball.vy);
    /* visee au stick : vers +z, le ballon part vers +z */
    solo_setup(&m, GOAL_SMALL, 23, m.hl - 8.0f, 0.0f);
    human_shot_mode(&m, 0, 1.0f);
    CHECK(m.ball.vz > 0.2f, "visee au stick ignoree (vz=%f)", m.ball.vz);
    printf("Tirs : place enroule, pique et visee au stick verifies\n");
}

/* Le gardien ne relache jamais le ballon dans son but ; les poteaux renvoient le ballon. */
static void test_keeper_and_posts(void)
{
    int in_goal = 0, touched = 0;
    for (unsigned seed = 1; seed <= 200; seed++) {
        Match m;
        MatchSettings s;
        settings_default(&s);
        match_init(&m, &s, NULL, NULL, seed);
        m.setpiece = 0; m.ball.controller = -1;   /* scene de test : pas de coup d'envoi a jouer */
        m.human = -1;
        int k = m.team_size;                      /* gardien de l'equipe 1, but en +x */
        Player *gk = &m.players[k];
        for (int i = 0; i < m.num_players; i++) if (i != k) { m.players[i].x = -m.hl + 2.0f; m.players[i].home_x = m.players[i].x; }
        gk->x = m.hl - 0.8f; gk->z = 0.0f;
        /* frappe adverse a bout portant, droit sur le gardien (pas de plongeon possible) */
        Ball *b = &m.ball;
        b->x = m.hl - 4.0f; b->z = (seed % 5) * 0.1f - 0.2f; b->y = 0.6f + (seed % 7) * 0.2f;
        b->vx = 14.0f + (seed % 6); b->vz = 0.0f; b->vy = 1.0f;
        b->last_team = 0; b->last_kicker = 1; b->held_by = -1;
        m.shot_live = 1;
        int touch = 0;
        for (int f = 0; f < 60 && m.state == STATE_PLAYING; f++) {
            match_update(&m, NULL, 1.0f / 60.0f);
            if (b->last_kicker == k) touch = 1;
        }
        touched += touch || b->held_by == k;
        if (touch && m.state == STATE_GOAL) in_goal++;
    }
    printf("Gardien : %d contacts sur 200 frappes, %d relaches dans le but\n", touched, in_goal);
    CHECK(touched > 100, "le gardien doit toucher les frappes sur lui");
    CHECK(in_goal == 0, "une parade ne doit jamais finir dans le but");

    Match m;
    MatchSettings s;
    settings_default(&s);
    match_init(&m, &s, NULL, NULL, 3);
    m.setpiece = 0; m.ball.controller = -1;   /* scene de test : pas de coup d'envoi a jouer */
    m.human = -1;
    for (int i = 0; i < m.num_players; i++) { m.players[i].x = 0.0f; m.players[i].z = (i - 5) * 0.8f; }
    Ball *b = &m.ball;
    b->x = m.hl - 3.0f; b->z = m.goal_hw; b->y = 0.8f; b->vx = 15.0f; b->vz = 0.0f; b->vy = 0.0f;
    b->last_team = 0; b->last_kicker = 1;
    int post = 0;
    for (int f = 0; f < 40 && m.state == STATE_PLAYING; f++) {
        match_update(&m, NULL, 1.0f / 60.0f);
        if (m.events & EV_POST) post = 1;
    }
    CHECK(post && m.state != STATE_GOAL, "le poteau doit renvoyer le ballon");
}

/* Faute grave : carton, exclusion temporaire, retour du joueur. */
static void test_cards(void)
{
    int reds = 0, yellows = 0;
    for (unsigned seed = 1; seed <= 80; seed++) {
        Match m;
        MatchSettings s;
        settings_default(&s);
        match_init(&m, &s, NULL, NULL, seed);
        m.setpiece = 0; m.ball.controller = -1;   /* scene de test : pas de coup d'envoi a jouer */
        m.human = -1;
        Player *att = &m.players[3], *def = &m.players[m.team_size + 2];
        att->x = 0.0f; att->z = 0.0f; att->face = 1.5708f;
        def->x = -0.6f; def->z = 0.0f; def->face = 1.5708f;
        def->data.attr[ATTR_DEFENSE] = 10; att->data.attr[ATTR_BALANCE] = 95;
        def->tackle_timer = 0.45f; def->tackle_kind = 1;
        m.ball.x = 0.3f; m.ball.z = 0.0f; m.ball.y = BALL_RADIUS;
        match_update(&m, NULL, 1.0f / 60.0f);
        if (def->sinbin_timer > 0.0f) {
            reds++;
            /* l'exclu ne joue plus, puis revient */
            for (int f = 0; f < 60 * 150 && def->sinbin_timer > 0.0f; f++) {
                match_update(&m, NULL, 1.0f / 60.0f);
                CHECK(m.ball.controller != m.team_size + 2, "joueur exclu au ballon");
                if (m.state == STATE_ENDED) break;
            }
            CHECK(def->sinbin_timer <= 0.0f || m.state == STATE_ENDED, "l'exclusion doit se terminer");
        } else if (def->yellow) yellows++;
    }
    printf("Glissades par derriere : %d cartons rouges (exclusion), %d jaunes sur 80\n", reds, yellows);
    CHECK(reds + yellows > 10, "les fautes graves doivent etre sanctionnees");
    CHECK(reds > 0, "exclusion temporaire jamais vue");
}

/* Une-deux (L + Croix) : le controle reste au passeur ; L + direction choisit le coequipier vise. */
static void test_give_go_and_direction_switch(void)
{
    Match m;
    solo_setup(&m, GOAL_SMALL, 31, 0.0f, 0.0f);
    int mate = m.human == 0 ? 1 : 0;
    m.players[mate].x = 4.0f; m.players[mate].z = 0.5f;
    InputState in;
    memset(&in, 0, sizeof in);
    in.move_x = 1.0f;
    match_update(&m, &in, 1.0f / 60.0f);
    int passer = m.human;
    in.pass = 1; in.switch_held = 1;
    match_update(&m, &in, 1.0f / 60.0f);
    memset(&in, 0, sizeof in);
    in.move_x = 1.0f;
    for (int f = 0; f < 50; f++) match_update(&m, &in, 1.0f / 60.0f);
    CHECK(m.human == passer, "une-deux : le passeur doit rester controle (%d)", m.human);

    /* L + stick vers -z : le coequipier situe vers -z est choisi */
    MatchSettings s;
    settings_default(&s);
    s.goal_type = GOAL_SMALL;
    match_init(&m, &s, NULL, NULL, 32);
    m.setpiece = 0; m.ball.controller = -1;   /* scene de test : pas de coup d'envoi a jouer */
    m.switch_mode = SWITCH_MANUAL;
    Player *h = &m.players[m.human];
    h->x = 0.0f; h->z = 0.0f;
    int up = -1, down = -1;
    for (int i = 0; i < m.team_size; i++) {
        if (i == m.human) continue;
        if (up < 0) { up = i; m.players[i].x = 1.0f; m.players[i].z = -5.0f; }
        else if (down < 0) { down = i; m.players[i].x = 0.5f; m.players[i].z = 3.0f; }
        else { m.players[i].x = -8.0f; m.players[i].z = 0.0f; }
    }
    m.ball.x = 10.0f; m.ball.z = 4.0f; m.ball.vx = m.ball.vz = 0.0f;
    memset(&in, 0, sizeof in);
    in.switch_player = 1; in.move_z = -1.0f;
    match_update(&m, &in, 1.0f / 60.0f);
    CHECK(m.human == up, "L + direction : coequipier vise attendu (%d au lieu de %d)", m.human, up);
    printf("Une-deux et changement directionnel verifies\n");
}

/* Gestes : le type depend de la direction du stick par rapport a la course. */
static void test_skill_directions(void)
{
    static const float dirs[3][2] = { { 0.0f, 0.0f }, { 1.0f, 0.0f }, { 0.0f, 1.0f } };
    static const int want[3] = { SKILL_FAKE, SKILL_KNOCK, SKILL_STEPOVER };
    for (int k = 0; k < 3; k++) {
        int ok = 0;
        for (unsigned seed = 40; seed < 52 && !ok; seed++) {
            Match m;
            solo_setup(&m, GOAL_SMALL, seed, 0.0f, 0.0f);
            m.players[m.human].data.attr[ATTR_TECHNIQUE] = 99;
            InputState in;
            memset(&in, 0, sizeof in);
            match_update(&m, &in, 1.0f / 60.0f);
            in.skill = 1; in.move_x = dirs[k][0]; in.move_z = dirs[k][1];
            match_update(&m, &in, 1.0f / 60.0f);
            if (m.players[m.human].skill_type == want[k] && m.players[m.human].skill_cooldown > 0.0f) ok = 1;
        }
        CHECK(ok, "geste %d : type attendu %d", k, want[k]);
    }
    printf("Gestes techniques selon la direction verifies\n");
}


static float dist(float ax, float az, float bx, float bz) { return sqrtf((ax - bx) * (ax - bx) + (az - bz) * (az - bz)); }

/* Faute au milieu du terrain : coup franc pour l'equipe 0, tireur humain. */
static int setup_freekick(Match *m, float x)
{
    MatchSettings s;
    settings_default(&s);
    for (unsigned int seed = 1; seed <= 40; seed++) {
        match_init(m, &s, NULL, NULL, seed);
        m->setpiece = 0;
        m->ball.controller = -1;
        Player *att = &m->players[3], *def = &m->players[m->team_size + 2];
        att->x = x; att->z = 2.0f; att->face = 1.5708f;
        def->x = att->x - 0.6f; def->z = 2.0f; def->face = 1.5708f;
        def->data.attr[ATTR_DEFENSE] = 10; att->data.attr[ATTR_BALANCE] = 95;
        def->tackle_timer = 0.3f;
        m->ball.x = att->x + 0.3f; m->ball.z = 2.0f; m->ball.y = BALL_RADIUS;
        match_update(m, NULL, 1.0f / 60.0f);
        if (m->state == STATE_RESTART && m->restart_type == RESTART_FREEKICK) {
            for (int f = 0; f < 200 && m->state == STATE_RESTART; f++) match_update(m, NULL, 1.0f / 60.0f);
            return 1;
        }
    }
    return 0;
}

/* Balles arretees : le tireur ne conduit jamais le ballon, il vise puis joue ; mur, touche a la main,
 * coup d'envoi en passe, coups francs de l'IA reellement tires. */
static void test_set_pieces(void)
{
    Match m;
    InputState in;
    CHECK(setup_freekick(&m, 0.0f), "coup franc introuvable");
    CHECK(m.state == STATE_PLAYING && m.setpiece && m.human == m.restart_taker, "coup franc : tireur humain attendu");
    float bx = m.ball.x, bz = m.ball.z;
    memset(&in, 0, sizeof in);
    in.move_x = 1.0f; in.sprint = 1;
    for (int f = 0; f < 120; f++) {
        match_update(&m, &in, 1.0f / 60.0f);
        Player *t = &m.players[m.restart_taker];
        CHECK(fabsf(m.ball.x - bx) < 0.01f && fabsf(m.ball.z - bz) < 0.01f, "coup franc : le ballon a bouge sans frappe");
        CHECK(dist(t->x, t->z, bx, bz) < 0.6f, "coup franc : le tireur s'est eloigne du ballon");
    }
    in.move_x = 0.0f; in.move_z = 1.0f;
    for (int f = 0; f < 60; f++) match_update(&m, &in, 1.0f / 60.0f);
    Player *t = &m.players[m.restart_taker];
    CHECK(cosf(t->face) > 0.8f, "coup franc : le stick doit faire pivoter le tireur (face %f)", t->face);
    CHECK(m.setpiece, "coup franc : toujours en attente sans appui");
    memset(&in, 0, sizeof in);
    in.pass = 1;
    match_update(&m, &in, 1.0f / 60.0f);
    CHECK(!m.setpiece && (m.ball.vx * m.ball.vx + m.ball.vz * m.ball.vz) > 4.0f, "coup franc : la passe doit partir");
    for (int f = 0; f < 10; f++) match_update(&m, NULL, 1.0f / 60.0f);
    CHECK(m.ball.controller != m.restart_taker, "coup franc : pas de double touche du tireur");

    /* coup franc proche du but adverse : mur de defenseurs a distance */
    CHECK(setup_freekick(&m, m.hl - 9.0f), "coup franc proche introuvable");
    CHECK(m.wall_n >= 2, "mur attendu (%d joueurs)", m.wall_n);
    for (int k = 0; k < m.wall_n; k++) {
        Player *w = &m.players[m.wall[k]];
        float d = dist(w->x, w->z, m.ball.x, m.ball.z);
        CHECK(w->team == 1 && d > 2.5f && d < 4.5f, "joueur du mur mal place (%.2f m)", d);
    }
    for (int i = 0; i < m.num_players; i++) {
        Player *p = &m.players[i];
        if (p->team == 1 && p->role == ROLE_FIELD)
            CHECK(dist(p->x, p->z, m.ball.x, m.ball.z) > 2.5f, "adversaire trop pres du coup franc");
    }

    /* coup franc de l'IA : frappe ou passe, jamais de conduite */
    int kicked = 0, dribbled = 0;
    for (unsigned int seed = 1; seed <= 20; seed++) {
        CHECK(setup_freekick(&m, m.hl - 8.0f - (float)(seed % 4) * 3.0f), "coup franc introuvable");
        m.human = -1;
        bx = m.ball.x; bz = m.ball.z;
        for (int f = 0; f < 60 * 3 && m.setpiece; f++) {
            match_update(&m, NULL, 1.0f / 60.0f);
            if (m.setpiece && (fabsf(m.ball.x - bx) > 0.01f || fabsf(m.ball.z - bz) > 0.01f)) dribbled++;
        }
        if (!m.setpiece) kicked++;
    }
    printf("Coups francs de l'IA : %d/20 joues, %d conduites\n", kicked, dribbled);
    CHECK(kicked == 20 && dribbled == 0, "l'IA doit jouer ses coups francs sans conduire");

    /* touche : ballon tenu au-dessus de la tete, pas de tir, lancer a deux mains */
    MatchSettings s;
    settings_default(&s);
    s.bounds = BOUNDS_OUTS;
    match_init(&m, &s, NULL, NULL, 5);
    m.setpiece = 0; m.ball.controller = -1;
    m.ball.x = 2.0f; m.ball.z = m.hw - 0.5f; m.ball.y = BALL_RADIUS;
    m.ball.vx = 0.0f; m.ball.vz = 12.0f; m.ball.last_team = 1;
    for (int f = 0; f < 30 && m.state == STATE_PLAYING; f++) match_update(&m, NULL, 1.0f / 60.0f);
    CHECK(m.state == STATE_RESTART && m.restart_type == RESTART_THROWIN && m.restart_team == 0, "touche attendue");
    for (int f = 0; f < 200 && m.state == STATE_RESTART; f++) match_update(&m, NULL, 1.0f / 60.0f);
    CHECK(m.setpiece && m.human == m.restart_taker && m.ball.y > 1.8f, "touche : ballon tenu a deux mains");
    memset(&in, 0, sizeof in);
    in.shoot = 1; in.shoot_held = 1;
    for (int f = 0; f < 30; f++) match_update(&m, &in, 1.0f / 60.0f);
    CHECK(m.setpiece, "touche : pas de tir possible");
    memset(&in, 0, sizeof in);
    in.pass = 1;
    match_update(&m, &in, 1.0f / 60.0f);
    CHECK(!m.setpiece && m.players[m.restart_taker].throw_anim > 0.0f, "touche : lancer a la main attendu");
    CHECK(m.ball.vz * -signf(m.ball.z) > 0.0f || fabsf(m.ball.vx) > 1.0f, "touche : le ballon part vers le terrain");

    /* coup d'envoi : on ne peut pas tirer ni conduire, chacun reste dans son camp */
    settings_default(&s);
    match_init(&m, &s, NULL, NULL, 8);
    CHECK(m.setpiece && m.restart_type == RESTART_KICKOFF && m.human == m.restart_taker, "coup d'envoi a jouer");
    memset(&in, 0, sizeof in);
    in.shoot = 1; in.shoot_held = 1; in.move_x = 1.0f;
    for (int f = 0; f < 60; f++) {
        match_update(&m, &in, 1.0f / 60.0f);
        for (int i = 0; i < m.num_players; i++)
            if (i != m.restart_taker && m.players[i].role == ROLE_FIELD)
                CHECK(m.players[i].x * (m.players[i].team == 0 ? 1.0f : -1.0f) <= 0.01f, "coup d'envoi : joueur dans le camp adverse");
    }
    CHECK(m.setpiece && fabsf(m.ball.x) < 0.01f, "coup d'envoi : tir ou conduite refuses");
    memset(&in, 0, sizeof in);
    in.pass = 1;
    match_update(&m, &in, 1.0f / 60.0f);
    CHECK(!m.setpiece, "coup d'envoi : la passe doit partir");
    printf("Balles arretees : coup franc, mur, touche a la main et coup d'envoi verifies\n");
}

/* Framerate faible (PSP a 20 images/s) : le pas fixe garde une physique saine et un match complet. */
static void test_low_framerate(void)
{
    Match m;
    MatchSettings s;
    settings_default(&s);
    s.duration_min = 2;
    int goals = 0;
    for (unsigned int seed = 1; seed <= 4; seed++) {
        match_init(&m, &s, NULL, NULL, seed);
        m.human = -1;
        for (int f = 0; f < 20 * 60 * 6 && m.state != STATE_ENDED; f++) {
            match_update(&m, NULL, 1.0f / 20.0f);
            CHECK(finite3(m.ball.x, m.ball.y, m.ball.z) && fabsf(m.ball.x) <= m.hl + 1.0f, "20 images/s : ballon invalide");
        }
        CHECK(m.state == STATE_ENDED, "20 images/s : match non termine");
        goals += m.score[0] + m.score[1];
    }
    printf("Match a 20 images/s (pas fixe de 1/60 s) : %d buts en 4 matchs\n", goals);
    CHECK(goals > 0, "20 images/s : aucun but");
}

/* 4.0 : deux joueurs humains (duo et face a face) et matchs a theme */
static void test_two_humans(void)
{
    Match m;
    MatchSettings s;
    settings_default(&s);
    s.duration_min = 2;
    for (int team = 0; team < 2; team++) {
        match_init(&m, &s, NULL, NULL, 31u + team);
        match_set_second_human(&m, team);
        CHECK(m.human2 >= 0 && m.human2 != m.human && m.players[m.human2].team == team, "second humain (equipe %d)", team);
        InputState a, b;
        int moved1 = 0, moved2 = 0, goals = 0;
        for (int f = 0; f < 60 * 60 * 3 && m.state != STATE_ENDED; f++) {
            memset(&a, 0, sizeof a);
            memset(&b, 0, sizeof b);
            a.move_x = (f / 90) % 2 ? 1.0f : -0.5f; a.move_z = 0.3f;
            b.move_x = (f / 70) % 2 ? -1.0f : 0.6f; b.move_z = -0.3f;
            a.shoot = f % 53 == 0; b.shoot = f % 47 == 0;
            a.pass = f % 71 == 0; b.pass = f % 67 == 0;
            int h1 = m.human, h2 = m.human2;
            float x1 = m.players[h1].x, x2 = m.players[h2].x;
            match_update2(&m, &a, &b, 1.0f / 60.0f);
            if (m.state == STATE_PLAYING && !m.setpiece && h1 == m.human && fabsf(m.players[h1].x - x1) > 0.001f) moved1++;
            if (m.state == STATE_PLAYING && !m.setpiece && h2 == m.human2 && fabsf(m.players[h2].x - x2) > 0.001f) moved2++;
            CHECK(m.human != m.human2, "les deux humains controlent le meme joueur");
            CHECK(m.players[m.human2].team == team && m.players[m.human].team == 0, "humain change d'equipe");
            CHECK(finite3(m.ball.x, m.ball.y, m.ball.z), "deux humains : ballon invalide");
            if (failures > 20) return;
        }
        goals = m.score[0] + m.score[1];
        CHECK(m.state == STATE_ENDED && moved1 > 500 && moved2 > 500, "deux humains : match joue (%d %d)", moved1, moved2);
        printf("Deux humains (%s) : %d - %d\n", team ? "face a face" : "duo", m.score[0], m.score[1]);
        (void)goals;
    }
}

/* Assistances (6.0) : passe assistee vers le coequipier a 45 degres ; semi et manuelle suivent le stick. */
static void test_assists(void)
{
    float vz[3];
    for (int a = 0; a < 3; a++) {
        Match m;
        solo_setup(&m, GOAL_SMALL, 41, 0.0f, 0.0f);
        m.assist_pass = a;
        int mate = m.human == 0 ? 1 : 0;
        m.players[mate].x = 4.0f; m.players[mate].z = 4.0f;
        InputState in;
        memset(&in, 0, sizeof in);
        in.move_x = 1.0f;
        match_update(&m, &in, 1.0f / 60.0f);
        in.pass = 1;
        match_update(&m, &in, 1.0f / 60.0f);
        vz[a] = m.ball.vz / (fabsf(m.ball.vx) + 0.01f);
        CHECK(m.ball.vx > 3.0f, "assistance %d : la passe part (vx=%f)", a, m.ball.vx);
    }
    CHECK(vz[0] > 0.5f && fabsf(vz[1]) < 0.25f && fabsf(vz[2]) < 0.25f,
          "assistance des passes : assistee vers le partenaire, semi et manuelle dans l'axe (%f %f %f)", vz[0], vz[1], vz[2]);

    /* visee manuelle : stick tres ouvert, la frappe peut sortir du cadre ; assistee : toujours cadree */
    int wide[2] = { 0, 0 };
    for (int a = 0; a < 2; a++)
        for (int seed = 0; seed < 12; seed++) {
            Match m;
            solo_setup(&m, GOAL_SMALL, 60 + seed, m.hl - 9.0f, 0.0f);
            m.players[m.human].x = m.hl - 9.0f;
            m.ball.x = m.players[m.human].x + 0.45f;
            m.assist_shot = a;
            InputState in;
            memset(&in, 0, sizeof in);
            in.move_x = 0.5f; in.move_z = 0.86f;
            match_update(&m, &in, 1.0f / 60.0f);
            in.shoot = 1; in.shoot_held = 1;
            match_update(&m, &in, 1.0f / 60.0f);
            in.shoot = 0;
            for (int f = 0; f < 10; f++) match_update(&m, &in, 1.0f / 60.0f);
            in.shoot_held = 0;
            match_update(&m, &in, 1.0f / 60.0f);
            float t = (m.hl - m.ball.x) / fmaxf(m.ball.vx, 0.1f);
            float zg = m.ball.z + m.ball.vz * t;
            if (fabsf(zg) > m.goal_hw) wide[a]++;
        }
    CHECK(wide[0] <= 2 && wide[1] >= 6, "visee des tirs : assistee cadree, manuelle a cote (%d / %d)", wide[0], wide[1]);
    printf("Assistances verifiees : passes %.2f / %.2f / %.2f, tirs hors cadre %d / %d\n", vz[0], vz[1], vz[2], wide[0], wide[1]);
}

/* 7.0 : controle oriente, appel en profondeur, feinte de frappe, hors-jeu. */
static void test_advanced_7(void)
{
    /* controle oriente avec R : le ballon recu file dans la direction du stick */
    Match m;
    solo_setup(&m, GOAL_SMALL, 71, 0.0f, 0.0f);
    int mate = m.human == 0 ? 1 : 0;
    Player *h = &m.players[m.human];
    m.players[mate].x = -6.0f; m.players[mate].z = 0.0f;
    m.ball.x = -1.0f; m.ball.z = 0.0f; m.ball.vx = 7.0f; m.ball.vz = 0.0f; m.ball.y = BALL_RADIUS;
    m.ball.last_was_pass = 1; m.ball.last_team = h->team; m.ball.last_kicker = mate;
    m.ball.controller = -1;
    InputState in;
    memset(&in, 0, sizeof in);
    int pushed = 0;
    for (int f = 0; f < 40 && !pushed; f++) {
        in.move_z = 1.0f; in.sprint = 1;
        match_update(&m, &in, 1.0f / 60.0f);
        if (m.ball.vz > 4.0f && m.ball.controller < 0) pushed = 1;
    }
    CHECK(pushed, "controle oriente : le ballon part dans la direction du stick (vz=%f)", m.ball.vz);

    /* L + centre : appel en profondeur, le porteur garde le ballon */
    solo_setup(&m, GOAL_SMALL, 72, 0.0f, 0.0f);
    mate = m.human == 0 ? 1 : 0;
    m.players[mate].x = 3.0f; m.players[mate].z = 3.0f;
    memset(&in, 0, sizeof in);
    in.move_x = 1.0f;
    match_update(&m, &in, 1.0f / 60.0f);
    in.cross = 1; in.switch_held = 1;
    match_update(&m, &in, 1.0f / 60.0f);
    int runner = -1;
    for (int i = 0; i < m.team_size; i++) if (i != m.human && m.players[i].run_timer > 2.0f) runner = i;
    CHECK(runner >= 0 && m.ball.controller == m.human, "appel en profondeur : course lancee, ballon garde (%d)", runner);

    /* feinte de frappe : tir arme puis passe */
    solo_setup(&m, GOAL_SMALL, 73, 0.0f, 0.0f);
    memset(&in, 0, sizeof in);
    in.move_x = 1.0f;
    match_update(&m, &in, 1.0f / 60.0f);
    in.shoot = 1; in.shoot_held = 1;
    match_update(&m, &in, 1.0f / 60.0f);
    in.shoot = 0;
    for (int f = 0; f < 5; f++) match_update(&m, &in, 1.0f / 60.0f);
    in.pass = 1;
    match_update(&m, &in, 1.0f / 60.0f);
    CHECK(m.shot_charge < 0.0f && m.players[m.human].skill_timer > 0.0f && m.ball.controller == m.human,
          "feinte de frappe : tir annule, geste lance, ballon garde");

    /* hors-jeu : passe vers un attaquant derriere la defense, sorties, 5v5 */
    MatchSettings st;
    settings_default(&st);
    st.team_size = 5; st.goal_type = GOAL_HANDBALL; st.bounds = BOUNDS_OUTS; st.offside = 1;
    for (int on = 0; on < 2; on++) {
        st.offside = on;
        match_init(&m, &st, NULL, NULL, 74);
        m.setpiece = 0; m.ball.controller = -1;
        int me = m.human, fw = me == 1 ? 2 : 1;
        for (int i = 0; i < m.num_players; i++) {
            Player *q = &m.players[i];
            if (q->team == 1) { q->x = q->role == ROLE_GOALKEEPER ? m.hl - 0.5f : 3.0f + i * 0.1f; q->z = q->role == ROLE_GOALKEEPER ? 0.0f : (i % 2 ? m.hw - 0.8f : -(m.hw - 0.8f)); q->home_x = q->x; q->home_z = q->z; }
            else if (i != me && i != fw) { q->x = -10.0f; q->home_x = q->x; }
        }
        m.players[me].x = 0.0f; m.players[me].z = 0.0f;
        m.players[fw].x = 5.0f; m.players[fw].z = 0.5f;
        m.ball.x = 0.45f; m.ball.z = 0.0f;
        memset(&in, 0, sizeof in);
        in.move_x = 1.0f; in.move_z = 0.1f;
        match_update(&m, &in, 1.0f / 60.0f);
        CHECK(m.ball.controller == me, "hors-jeu : le passeur a le ballon");
        memset(&in, 0, sizeof in);
        in.pass = 1; in.move_x = 1.0f; in.move_z = 0.1f;
        match_update(&m, &in, 1.0f / 60.0f);
        memset(&in, 0, sizeof in);
        int whistle = 0;
        for (int f = 0; f < 120 && !whistle; f++) {
            match_update(&m, &in, 1.0f / 60.0f);
            if (m.offsides[0] > 0) whistle = 1;
        }
        if (on) CHECK(whistle && m.restart_type == RESTART_FREEKICK && m.restart_team == 1, "hors-jeu siffle, coup franc adverse");
        else CHECK(!whistle, "sans la regle : pas de hors-jeu");
    }
    printf("Gameplay 7.0 verifie : controle oriente, appel, feinte de frappe, hors-jeu\n");
}

static void test_modifiers(void)
{
    Match m;
    MatchSettings s;
    settings_default(&s);
    s.duration_min = 2;
    /* sans gardien */
    s.modifiers = MOD_NO_KEEPER;
    match_init(&m, &s, NULL, NULL, 5u);
    int gk = 0;
    for (int i = 0; i < m.num_players; i++) gk += m.players[i].role == ROLE_GOALKEEPER;
    CHECK(gk == 0 && m.goal_hw > 1.0f, "sans gardien : %d gardiens", gk);
    /* mort subite : le premier but termine le match */
    s.modifiers = MOD_SUDDEN;
    int ended_on_goal = 0;
    for (unsigned seed = 1; seed <= 4 && !ended_on_goal; seed++) {
        match_init(&m, &s, NULL, NULL, seed);
        m.human = -1;
        for (int f = 0; f < 60 * 60 * 4 && m.state != STATE_ENDED; f++) match_update(&m, NULL, 1.0f / 60.0f);
        if (m.score[0] + m.score[1] == 1) ended_on_goal = 1;
        CHECK(m.score[0] + m.score[1] <= 1, "mort subite : %d buts", m.score[0] + m.score[1]);
    }
    CHECK(ended_on_goal, "mort subite : aucun match termine sur un but");
    /* but de loin : compte double */
    s.modifiers = MOD_LONG_DOUBLE;
    match_init(&m, &s, NULL, NULL, 9u);
    m.human = -1;
    m.setpiece = 0;
    for (int i = 0; i < m.num_players; i++) { m.players[i].x = -m.hl * 0.5f; m.players[i].z = m.hw - 0.5f; }
    m.ball.x = m.hl - 1.0f; m.ball.z = 0.0f; m.ball.y = 0.5f;
    m.ball.vx = 20.0f; m.ball.vz = 0.0f; m.ball.vy = 0.0f;
    m.ball.controller = -1; m.ball.last_kicker = 2; m.ball.last_team = 0; m.ball.kick_x = -m.hl * 0.3f;
    for (int f = 0; f < 30 && m.state == STATE_PLAYING; f++) match_update(&m, NULL, 1.0f / 60.0f);
    CHECK(m.score[0] == 2 && m.long_goal, "but de loin : score %d", m.score[0]);
    /* ballon fou et pluie : matchs complets sans valeur invalide */
    for (int k = 0; k < 2; k++) {
        settings_default(&s);
        s.duration_min = 2;
        if (k == 0) s.modifiers = MOD_CRAZY_BALL; else s.weather = WEATHER_RAIN;
        match_init(&m, &s, NULL, NULL, 77u + k);
        m.human = -1;
        float maxy = 0.0f;
        for (int f = 0; f < 60 * 60 * 3 && m.state != STATE_ENDED; f++) {
            match_update(&m, NULL, 1.0f / 60.0f);
            CHECK(finite3(m.ball.x, m.ball.y, m.ball.z) && fabsf(m.ball.x) <= m.hl + 1.0f, "theme %d : ballon invalide", k);
            if (m.ball.y > maxy) maxy = m.ball.y;
            if (failures > 20) return;
        }
        CHECK(m.state == STATE_ENDED, "theme %d : match non termine", k);
        printf("%s : %d - %d (hauteur max du ballon %.1f m)\n", k ? "Pluie" : "Ballon fou", m.score[0], m.score[1], maxy);
    }
}

/* 4.1 : audit du gameplay. Passes reussies, tirs cadres coherents, sprint de l'IA, pressing demande par le
 * joueur, egalite en face a face, joueurs humains reattribues apres un but. */
static void test_gameplay_41(void)
{
    static Match m;
    MatchSettings s;
    settings_default(&s);
    long passes = 0, ok = 0, shots = 0, on = 0, goals_from_kicks = 0;
    float max_ai = 0.0f;
    for (unsigned int seed = 1; seed <= 6; seed++) {
        TeamSetup a, b;
        team_setup_from_club(&a, &db[seed % DB_CLUBS], 5, 1);
        team_setup_from_club(&b, &db[(seed * 7) % DB_CLUBS], 5, 1);
        match_init(&m, &s, &a, &b, seed);
        m.human = -1;
        while (m.state != STATE_ENDED) {
            match_update(&m, NULL, 1.0f / 60.0f);
            for (int i = 0; i < m.num_players; i++) {
                float v = hypotf(m.players[i].vx, m.players[i].vz);
                if (m.state == STATE_PLAYING && m.players[i].role == ROLE_FIELD && v > max_ai) max_ai = v;
            }
        }
        for (int t = 0; t < 2; t++)
            for (int k = 0; k < SQUAD_SIZE; k++) {
                const PlayerStats *st = &m.teams[t].stats[k];
                passes += st->passes; ok += st->passes_ok; shots += st->shots; on += st->shots_on;
                goals_from_kicks += st->goals;
                CHECK(st->shots_on <= st->shots, "tirs cadres > tirs (%d > %d)", st->shots_on, st->shots);
            }
    }
    float rate = passes ? (float)ok / (float)passes : 0.0f;
    printf("Passes reussies : %.0f %% (%ld passes), tirs cadres : %.0f %%, vitesse max de l'IA %.1f m/s\n",
           100.0f * rate, passes, shots ? 100.0f * (float)on / (float)shots : 0.0f, max_ai);
    CHECK(rate > 0.7f, "passes reussies trop rares (%.2f)", rate);
    CHECK(on > shots / 4 && on < shots, "tirs cadres incoherents (%ld sur %ld)", on, shots);
    CHECK(max_ai > 7.0f, "l'IA ne sprinte jamais (%.1f m/s)", max_ai);

    /* pressing demande (Rond maintenu) : un coequipier, meme mis a jour avant l'humain, part au porteur */
    match_init(&m, &s, NULL, NULL, 5);
    m.setpiece = 0;
    int carrier = 8;
    m.players[carrier].x = 6.0f; m.players[carrier].z = 0.0f;
    m.ball.x = 6.4f; m.ball.z = 0.0f; m.ball.vx = m.ball.vz = 0.0f;
    m.ball.controller = carrier; m.last_controller = carrier;
    int mate = 1;
    for (int i = 0; i < 5; i++) { m.players[i].x = -8.0f; m.players[i].z = -4.0f + 2.0f * i; }
    m.players[mate].x = 2.0f; m.players[mate].z = 0.0f;
    m.protect_timer = 0.0f;
    InputState in;
    memset(&in, 0, sizeof in);
    in.team_press = 1;
    float d0 = hypotf(m.players[mate].x - m.players[carrier].x, m.players[mate].z - m.players[carrier].z);
    for (int f = 0; f < 20; f++) {
        m.ball.controller = carrier;
        match_update(&m, &in, 1.0f / 60.0f);
    }
    float d1 = hypotf(m.players[mate].x - m.players[carrier].x, m.players[mate].z - m.players[carrier].z);
    CHECK(m.press_mate[0] == mate || d1 < d0 - 1.0f, "pressing demande inoperant (%d, %.1f -> %.1f)", m.press_mate[0], d0, d1);

    /* face a face : la difficulte ne favorise pas le second joueur */
    s.difficulty = DIFF_LEGEND;
    match_init(&m, &s, NULL, NULL, 3);
    CHECK(skill(&m, 1) > 1.15f, "Legende contre l'IA");
    match_set_second_human(&m, 1);
    CHECK(fabsf(skill(&m, 1) - 1.0f) < 0.001f, "face a face : difficulte appliquee au joueur 2");
    match_init(&m, &s, NULL, NULL, 3);
    match_set_second_human(&m, 0);
    CHECK(skill(&m, 1) > 1.15f, "duo : la difficulte doit rester");

    /* apres un but, en duo a 3 contre 3 avec gardien : deux joueurs de champ differents */
    settings_default(&s);
    s.team_size = 3;
    match_init(&m, &s, NULL, NULL, 9);
    match_set_second_human(&m, 0);
    m.players[1].sinbin_timer = 20.0f;   /* un joueur exclu */
    m.ball.x = m.hl + 0.5f; m.ball.z = 0.0f; m.ball.y = 0.5f; m.ball.vx = 5.0f; m.setpiece = 0;
    for (int f = 0; f < 60 * 4 && m.state != STATE_PLAYING; f++) match_update2(&m, NULL, NULL, 1.0f / 60.0f);
    for (int f = 0; f < 60 * 4 && (m.state == STATE_GOAL || m.score[0] == 0); f++) {
        InputState a2, b2;
        memset(&a2, 0, sizeof a2); memset(&b2, 0, sizeof b2);
        match_update2(&m, &a2, &b2, 1.0f / 60.0f);
        if (m.state == STATE_PLAYING && m.score[0] > 0) break;
    }
    CHECK(m.score[0] == 1, "but de test non marque");
    CHECK(m.players[m.human].role == ROLE_FIELD && m.human != m.human2, "apres le but : humain 1 invalide (%d)", m.human);
    CHECK(m.players[m.human].sinbin_timer <= 0.0f, "apres le but : joueur exclu controle");
}

/* 8.0 : incoherences corrigees. Engagement au centre a la mi-temps, receveur qui vient au ballon et reprise
 * directe (tap-in), pas de tacle sur une passe de son equipe, passe en retrait jouee au pied, gardien humain
 * ballon en main, bloc qui s'ecarte a la relance. */
static void test_fixes_8(void)
{
    static Match m;
    MatchSettings s;
    InputState in;
    /* mi-temps */
    settings_default(&s);
    s.duration_min = 2;
    match_init(&m, &s, NULL, NULL, 81u);
    m.human = -1;
    int f = 0;
    for (; f < 60 * 60 * 3 && !m.second_half && m.state != STATE_ENDED; f++) match_update(&m, NULL, 1.0f / 60.0f);
    CHECK(m.second_half && m.kickoff_team == 1 && fabsf(m.ball.x) < 0.5f && fabsf(m.ball.z) < 0.5f,
          "mi-temps : engagement au centre pour l'equipe 1 (x=%.1f, equipe %d)", m.ball.x, m.kickoff_team);
    CHECK(fabsf(m.time_left - 60.0f) < 1.0f, "mi-temps a %.1f s", m.time_left);

    /* reprise directe : passe a ras du sol devant le but, Carre appuye avant l'arrivee */
    int scored = 0, tackles = 0, held = 0, shots = 0;
    for (unsigned seed = 0; seed < 6; seed++) {
        solo_setup(&m, seed < 3 ? GOAL_SMALL : GOAL_HANDBALL, 82u + seed, 0.0f, 1.2f);
        m.players[m.human].x = m.hl - 4.5f;
        Player *h = &m.players[m.human];
        int mate = m.human == 1 ? 2 : 1;
        m.players[mate].x = m.hl - 10.0f; m.players[mate].z = -5.0f;
        m.ball.x = m.players[mate].x + 0.5f; m.ball.z = m.players[mate].z; m.ball.y = BALL_RADIUS;
        float dx = h->x - 0.6f - m.ball.x, dz = h->z - m.ball.z, dl = sqrtf(dx * dx + dz * dz);
        m.ball.vx = dx / dl * 11.0f; m.ball.vz = dz / dl * 11.0f; m.ball.vy = 0.0f;
        m.ball.controller = -1; m.ball.last_team = h->team; m.ball.last_kicker = mate; m.ball.last_was_pass = 1;
        m.ball.receiver = m.human; m.ball.receiver_timer = 2.0f;
        m.ball.target_x = h->x - 0.6f; m.ball.target_z = h->z;
        memset(&in, 0, sizeof in);
        int s0 = m.score[0];
        for (int k = 0; k < 120 && m.state == STATE_PLAYING; k++) {
            in.shoot = k == 4;
            in.shoot_held = 0;
            match_update(&m, &in, 1.0f / 60.0f);
            if (h->tackle_timer > 0.0f) tackles++;
            if (m.ball.controller == m.human) held++;
        }
        if (m.score[0] > s0 || m.state == STATE_GOAL) scored++;
        if (m.ball.last_kicker == m.human || m.score[0] > s0) shots++;
    }
    CHECK(tackles == 0, "reprise : %d images de tacle sur une passe de son equipe", tackles);
    CHECK(shots >= 4 && scored >= 2, "reprise directe : %d tirs, %d buts sur 6", shots, scored);
    printf("Reprises directes : %d tirs, %d buts sur 6\n", shots, scored);
    CHECK(held < 30, "reprise directe : le receveur garde le ballon (%d images)", held);

    /* le receveur vient au-devant du ballon, stick au neutre */
    solo_setup(&m, GOAL_SMALL, 90u, 0.0f, 4.0f);
    {
        Player *h = &m.players[m.human];
        m.ball.x = -8.0f; m.ball.z = -2.0f; m.ball.y = BALL_RADIUS;
        m.ball.vx = 8.0f; m.ball.vz = 0.0f; m.ball.vy = 0.0f;
        m.ball.controller = -1; m.ball.last_team = h->team; m.ball.last_was_pass = 1;
        m.ball.last_kicker = m.human == 1 ? 2 : 1;
        m.ball.receiver = m.human; m.ball.receiver_timer = 2.0f; m.ball.target_x = 0.0f; m.ball.target_z = -2.0f;
        memset(&in, 0, sizeof in);
        int got = 0;
        for (int k = 0; k < 120 && !got; k++) { match_update(&m, &in, 1.0f / 60.0f); got = m.ball.controller == m.human; }
        CHECK(got, "receveur : il ne vient pas au ballon (z=%.1f)", h->z);
    }

    /* passe en retrait au pied : le gardien ne la prend pas a la main */
    solo_setup(&m, GOAL_HANDBALL, 91u, 0.0f, 0.0f);
    {
        int gk = keeper_of(&m, 0);
        Player *k = &m.players[gk];
        float s0 = attack_dir(&m, 0);
        /* les autres joueurs loin de la scene (solo_setup les place pres de ce but) */
        for (int i = 0; i < m.num_players; i++)
            if (i != gk && m.players[i].role != ROLE_GOALKEEPER) { m.players[i].x = s0 * 6.0f; m.players[i].home_x = m.players[i].x; }
        m.ball.x = k->x + s0 * 4.0f; m.ball.z = k->z; m.ball.y = BALL_RADIUS;
        m.ball.vx = -s0 * 5.0f; m.ball.vz = 0.0f; m.ball.vy = 0.0f;
        m.ball.controller = -1; m.ball.last_team = 0; m.ball.last_was_pass = 1; m.ball.last_kicker = m.human;
        int caught = 0, played = 0;
        for (int q = 0; q < 90; q++) {
            match_update(&m, NULL, 1.0f / 60.0f);
            if (m.ball.held_by == gk) caught = 1;
            if (m.ball.last_kicker == gk) played = 1;
        }
        CHECK(!caught && played, "passe en retrait : prise %d, jouee au pied %d", caught, played);
    }

    /* gardien humain ballon en main, bloc ecarte, relance a la main */
    solo_setup(&m, GOAL_HANDBALL, 92u, 0.0f, 0.0f);
    {
        int gk = keeper_of(&m, 0);
        Player *k = &m.players[gk];
        float s0 = attack_dir(&m, 0);
        for (int i = 0; i < m.team_size; i++)
            if (i != gk) { m.players[i].x = k->x + s0 * 2.5f; m.players[i].z = (float)(i - 2) * 0.6f; }
        m.ball.x = k->x + s0 * 1.5f; m.ball.z = k->z; m.ball.y = 0.4f;
        m.ball.vx = -s0 * 4.0f; m.ball.vz = 0.0f; m.ball.vy = 0.0f;
        m.ball.controller = -1; m.ball.last_team = 1; m.ball.last_was_pass = 0; m.ball.last_kicker = m.num_players - 1;
        memset(&in, 0, sizeof in);
        int q = 0;
        for (; q < 60 && m.ball.held_by != gk; q++) match_update(&m, &in, 1.0f / 60.0f);
        CHECK(m.ball.held_by == gk && m.human == gk, "gardien : prise %d, humain %d (gardien %d)", m.ball.held_by, m.human, gk);
        for (q = 0; q < 150; q++) match_update(&m, &in, 1.0f / 60.0f);
        float spread = 0.0f, near = 1e9f;
        for (int i = 0; i < m.team_size; i++) {
            if (i == gk) continue;
            spread += fabsf(m.players[i].z);
            float d = sqrtf((m.players[i].x - k->x) * (m.players[i].x - k->x) + (m.players[i].z - k->z) * (m.players[i].z - k->z));
            if (d < near) near = d;
        }
        spread /= (float)(m.team_size - 1);
        CHECK(m.ball.held_by == gk, "gardien humain : relance automatique trop tot");
        CHECK(spread > m.hw * 0.35f && near > 4.0f, "relance : bloc pas ecarte (z moyen %.1f, plus proche %.1f m)", spread, near);
        in.pass = 1;
        match_update(&m, &in, 1.0f / 60.0f);
        CHECK(m.ball.held_by < 0 && m.human != gk, "gardien humain : lancer (tenu par %d, humain %d)", m.ball.held_by, m.human);
    }
    printf("Corrections 8.0 verifiees : mi-temps, reprise directe, receveur, retrait, gardien humain, relance ecartee\n");
}

/* 8.1 : regles. Changement de cote et temps additionnel, but direct sur touche refuse, expulsion
 * definitive avec les sorties, joueur expulse non remplacable. */
static void test_rules_81(void)
{
    static Match m;
    MatchSettings s;
    settings_default(&s);
    s.duration_min = 2;
    s.bounds = BOUNDS_OUTS;
    match_init(&m, &s, NULL, NULL, 811u);
    m.human = -1;
    float hx0 = m.players[1].home_x, added = 0.0f;
    int f = 0;
    for (; f < 60 * 60 * 4 && !m.second_half && m.state != STATE_ENDED; f++) {
        match_update(&m, NULL, 1.0f / 60.0f);
        if (m.added_left > added) added = m.added_left;
    }
    CHECK(added > 0.0f, "temps additionnel de premiere periode absent");
    CHECK(m.second_half && m.sides_swapped && fabsf(m.players[1].home_x + hx0) < 0.01f && attack_dir(&m, 0) < 0.0f,
          "changement de cote a la mi-temps");
    /* buts apres le changement : l'equipe 0 marque maintenant vers -x */
    m.state = STATE_PLAYING; m.setpiece = 0; m.ball.controller = -1; m.ball.held_by = -1;
    int s0 = m.score[0];
    for (int i = 0; i < m.num_players; i++) { m.players[i].x = 0.0f; m.players[i].z = m.hw - 0.5f; }
    m.ball.x = -m.hl + 0.4f; m.ball.z = 0.0f; m.ball.y = 0.3f; m.ball.vx = -12.0f; m.ball.vz = 0.0f; m.ball.vy = 0.0f;
    m.ball.last_team = 0; m.ball.last_kicker = 2;
    for (int k = 0; k < 20 && m.state == STATE_PLAYING; k++) match_update(&m, NULL, 1.0f / 60.0f);
    CHECK(m.score[0] == s0 + 1, "but de l'equipe 0 dans le but -x en seconde periode (%d)", m.score[0] - s0);
    for (f = 0; f < 60 * 60 * 4 && m.state != STATE_ENDED; f++) match_update(&m, NULL, 1.0f / 60.0f);
    CHECK(m.state == STATE_ENDED, "match non termine apres le temps additionnel");

    /* but direct sur touche : six metres */
    match_init(&m, &s, NULL, NULL, 812u);
    m.human = -1; m.setpiece = 0; m.ball.controller = -1;
    for (int i = 0; i < m.num_players; i++) { m.players[i].x = -5.0f; m.players[i].z = -m.hw + 0.5f; }
    m.throw_live = 1; m.throw_taker = 2;
    m.ball.x = m.hl - 0.5f; m.ball.z = 0.0f; m.ball.y = 0.5f; m.ball.vx = 10.0f; m.ball.vz = 0.0f; m.ball.vy = 0.0f;
    m.ball.last_team = 0; m.ball.last_kicker = 2;
    for (int k = 0; k < 20 && m.state == STATE_PLAYING; k++) match_update(&m, NULL, 1.0f / 60.0f);
    CHECK(m.score[0] == 0 && m.state == STATE_RESTART && m.restart_type == RESTART_GOALKICK,
          "but direct sur touche refuse (score %d, type %d)", m.score[0], m.restart_type);

    /* expulsion definitive et remplacement interdit */
    match_init(&m, &s, NULL, NULL, 813u);
    m.players[2].sinbin_timer = 1.0e7f;
    for (int k = 0; k < 600; k++) match_update(&m, NULL, 1.0f / 60.0f);
    CHECK(m.players[2].sinbin_timer > 1.0e6f, "l'expulsion doit durer tout le match");
    printf("Regles 8.1 verifiees : changement de cote, temps additionnel (%.1f s), but sur touche, expulsion\n", added);
}

/* Arbitrage 9.1 : occasion de but manifeste, retour a la faute apres un avantage sans suite. */
static void test_referee_91(void)
{
    static Match m;
    MatchSettings s;
    settings_default(&s);
    s.duration_min = 3;
    s.bounds = BOUNDS_OUTS;
    s.fouls = 1;
    match_init(&m, &s, NULL, NULL, 911u);
    m.human = -1; m.setpiece = 0; m.state = STATE_PLAYING;
    int n = m.team_size, att = 2, def = n + 2;
    float sx = attack_dir(&m, 0);
    for (int i = 0; i < m.num_players; i++) { m.players[i].x = -sx * (m.hl - 2.0f); m.players[i].z = (i % 2 ? 1.0f : -1.0f) * (m.hw - 0.5f); }
    /* attaquant seul face au but, le defenseur le fauche par derriere hors de la surface */
    Player *a = &m.players[att], *d = &m.players[def];
    a->x = sx * (m.hl - 8.0f); a->z = 0.0f; a->vx = sx * 6.0f; a->vz = 0.0f; a->face = sx > 0 ? 1.5708f : -1.5708f;
    d->x = a->x - sx * 0.8f; d->z = 0.0f;
    m.ball.x = a->x + sx * 0.4f; m.ball.z = 0.0f; m.ball.controller = att;
    int before = 0;
    for (int i = 0; i < m.num_players; i++) before += stats_of(&m, i)->reds;
    commit_foul_sev(&m, def, att, 1);
    int after = 0;
    for (int i = 0; i < m.num_players; i++) after += stats_of(&m, i)->reds;
    CHECK(after == before + 1 && m.highlight == HL_DOGSO, "occasion de but manifeste : rouge attendu (%d)", after - before);

    /* faute de face, un defenseur couvre : pas de rouge, avantage puis retour a la faute */
    match_init(&m, &s, NULL, NULL, 912u);
    m.human = -1; m.setpiece = 0; m.state = STATE_PLAYING;
    for (int i = 0; i < m.num_players; i++) { m.players[i].x = -sx * (m.hl - 2.0f); m.players[i].z = (i % 2 ? 1.0f : -1.0f) * (m.hw - 0.5f); }
    a = &m.players[att]; d = &m.players[def];
    Player *mate = &m.players[att + 1], *cover = &m.players[def + 1];
    a->x = sx * 2.0f; a->z = 0.0f; a->vx = a->vz = 0.0f;
    d->x = a->x + sx * 0.6f; d->z = 0.0f;
    cover->x = sx * 6.0f; cover->z = 0.0f;
    mate->x = sx * 2.5f; mate->z = 1.0f;
    m.ball.x = mate->x; m.ball.z = mate->z; m.ball.controller = att + 1; m.ball.vx = m.ball.vz = 0.0f;
    before = 0;
    for (int i = 0; i < m.num_players; i++) before += stats_of(&m, i)->reds;
    commit_foul_sev(&m, def, att, 0);
    after = 0;
    for (int i = 0; i < m.num_players; i++) after += stats_of(&m, i)->reds;
    CHECK(after == before && m.adv_timer > 0.0f && m.state == STATE_PLAYING, "avantage attendu (timer %.1f, etat %d)", m.adv_timer, m.state);
    /* le defenseur qui couvre prend le ballon tout de suite */
    m.ball.controller = def + 1; m.ball.x = cover->x; m.ball.z = cover->z;
    match_update(&m, NULL, 1.0f / 60.0f);
    CHECK(m.state == STATE_RESTART && m.restart_type == RESTART_FREEKICK && m.restart_team == 0,
          "retour a la faute apres un avantage sans suite (etat %d, type %d)", m.state, m.restart_type);
    printf("Arbitrage 9.1 verifie : occasion de but manifeste, retour a la faute\n");
}

/* Coherence des statistiques (10.0) : jamais plus de passes reussies que tentees, ni de tirs cadres que de tirs. */
static void test_stats_consistency(void)
{
    static Match m;
    int bad = 0, checked = 0;
    for (int g = 0; g < 18; g++) {
        MatchSettings s;
        settings_default(&s);
        s.team_size = 2 + g % 5;
        s.goal_type = g % 2 ? GOAL_SMALL : GOAL_HANDBALL;
        s.duration_min = 2;
        match_init(&m, &s, NULL, NULL, 1000u + (unsigned)g);
        m.human = -1;
        for (int f = 0; f < 60 * 60 * 4 && m.state != STATE_ENDED; f++) match_update(&m, NULL, 1.0f / 60.0f);
        for (int t = 0; t < 2; t++)
            for (int k = 0; k < SQUAD_SIZE; k++) {
                const PlayerStats *st = &m.teams[t].stats[k];
                checked++;
                if (st->passes_ok > st->passes || st->shots_on > st->shots) {
                    if (!bad) printf("  passes %d/%d tirs %d/%d\n", st->passes_ok, st->passes, st->shots_on, st->shots);
                    bad++;
                }
            }
    }
    CHECK(bad == 0, "statistiques incoherentes pour %d joueurs sur %d", bad, checked);
    printf("Statistiques coherentes : %d fiches verifiees\n", checked);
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
    test_shot_types();
    test_keeper_and_posts();
    test_cards();
    test_give_go_and_direction_switch();
    test_skill_directions();
    test_set_pieces();
    test_low_framerate();
    test_two_humans();
    test_modifiers();
    test_assists();
    test_advanced_7();
    test_gameplay_41();
    test_fixes_8();
    test_rules_81();
    test_referee_91();
    test_stats_consistency();
    if (failures) { printf("%d echec(s)\n", failures); return 1; }
    printf("OK\n");
    return 0;
}
