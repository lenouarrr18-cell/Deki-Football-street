/*
 * Tests hors PSP des carrieres : calendrier, classement, elimination, progression, marche, avatar.
 */
#include <stdio.h>
#include <string.h>
#include "../src/career.h"

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("ECHEC: " __VA_ARGS__); printf("\n"); } } while (0)

static void play_stage(Career *c, uint32_t *s, int always_win)
{
    int met[CAREER_TEAMS] = { 0 };
    int matches = 0;
    while (c->result == STAGE_RUNNING) {
        int opp = career_next_opponent(c);
        CHECK(opp > 0 && opp < c->num_teams, "adversaire invalide %d", opp);
        if (opp <= 0) return;
        met[opp]++;
        matches++;
        int gf, ga;
        if (always_win) { gf = 3; ga = 0; }
        else career_simulate(s, &c->clubs[0], &c->clubs[opp], &gf, &ga);
        int winner = gf > ga ? 0 : gf < ga ? 1 : -1;
        int pens = 0;
        if (winner < 0 && career_next_is_knockout(c)) { winner = (*s >> 3) & 1; pens = 1; }
        career_record_result(c, gf, ga, winner, pens);
        CHECK(matches <= 8, "trop de matchs dans la competition");
        if (matches > 8) return;
    }
    if (c->format == FORMAT_LEAGUE) {
        for (int i = 1; i < c->num_teams; i++) CHECK(met[i] == 1, "ligue : l'equipe %d rencontree %d fois", i, met[i]);
        for (int i = 0; i < c->num_teams; i++)
            CHECK(c->table[i].played == c->num_teams - 1, "ligue : %d matchs joues par %d", c->table[i].played, i);
    } else {
        int alive = 0;
        for (int i = 0; i < c->num_teams; i++) alive += c->table[i].alive;
        CHECK(alive == 1, "elimination : %d equipes encore en lice", alive);
    }
}

int main(void)
{
    ClubData db[DB_CLUBS];
    database_generate(db);
    Career c;
    uint32_t s = 12345;

    /* carriere equipe qui gagne tout : doit atteindre la coupe africaine */
    career_new_team(&c, &db[0], 1, 77);
    for (int stage = 0; stage < 5; stage++) {
        CHECK(c.tier == stage, "niveau attendu %d, obtenu %d", stage, c.tier);
        play_stage(&c, &s, 1);
        CHECK(c.result == STAGE_CHAMPION, "en gagnant tout on doit etre champion (niveau %d)", c.tier);
        if (stage < 4) career_next_stage(&c);
    }
    printf("Carriere equipe invaincue : %d trophees, %d F\n", c.trophies, c.money);
    CHECK(c.trophies == 5, "5 trophees attendus");

    /* carrieres simulees : jamais d'etat incoherent */
    int max_tier = 0;
    for (uint32_t seed = 1; seed <= 30; seed++) {
        career_new_team(&c, &db[seed % 8], 1, seed);
        for (int stage = 0; stage < 8; stage++) {
            play_stage(&c, &s, 0);
            CHECK(c.result != STAGE_RUNNING, "competition non terminee");
            career_next_stage(&c);
            if (c.tier > max_tier) max_tier = c.tier;
        }
    }
    printf("Carrieres simulees : niveau maximal atteint %d\n", max_tier);

    /* marche */
    career_new_team(&c, &db[1], 1, 5);
    c.money = 100000;
    int price = career_player_price(&c.market[2]);
    CHECK(price > 0, "prix nul");
    CHECK(career_recruit(&c, 2, 6) == 1, "recrutement refuse");
    CHECK(memcmp(c.clubs[0].squad[6].name, c.market[2].name, NAME_LEN) == 0, "recrue absente de l'effectif");
    CHECK(c.money == 100000 - price, "argent non debite");
    CHECK(career_recruit(&c, 2, 5) == 0, "recrue deja prise");
    c.money = 0;
    CHECK(career_recruit(&c, 3, 5) == 0, "recrutement sans argent");

    /* carriere joueur */
    PlayerData av;
    memset(&av, 0, sizeof av);
    snprintf(av.name, NAME_LEN, "K. Test");
    av.position = POS_ATT; av.number = 10; av.personality = PERS_FINISHER;
    career_new_player(&c, &av, 1, 99);
    CHECK(strcmp(c.clubs[0].squad[c.avatar].name, "K. Test") == 0, "avatar absent du club");
    CHECK(c.avatar < STARTERS, "l'avatar doit etre titulaire");
    int pts = 0;
    for (int k = 0; k < 30; k++) pts += career_player_match(&c, 1, 1, 8.0f, 1);
    CHECK(pts > 0 && c.attr_points >= pts, "l'avatar doit gagner des points");
    int spent = 0;
    while (career_spend_point(&c, ATTR_SHOT)) spent++;
    CHECK(c.clubs[0].squad[c.avatar].attr[ATTR_SHOT] == career_attr_cap(&c, ATTR_SHOT), "plafond d'attribut");
    CHECK(career_attr_cap(&c, ATTR_SHOT) < 99, "l'avatar ne doit pas etre invincible");
    play_stage(&c, &s, 1);
    career_next_stage(&c);
    CHECK(c.tier == 1 && strcmp(c.clubs[0].squad[c.avatar].name, "K. Test") == 0, "transfert de l'avatar");
    printf("Carriere joueur : %d points depenses en tir, transfere a %s\n", spent, c.clubs[0].name);

    if (failures) { printf("%d echec(s)\n", failures); return 1; }
    printf("OK\n");
    return 0;
}
