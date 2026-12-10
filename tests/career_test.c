/*
 * Tests hors PSP des carrieres (version 3) : monde persistant, calendrier, classements, coupe,
 * promotions, vieillissement, marche des transferts, finances, evenements, carriere joueur
 * (confiance, offres, selection, retraite) et equilibrage sur 20 saisons.
 */
#include <stdio.h>
#include <string.h>
#include "../src/career.h"

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("ECHEC: " __VA_ARGS__); printf("\n"); } } while (0)

static Career c;

static void check_world(const Career *k, const char *when)
{
    int per[DIVISIONS] = { 0 };
    for (int i = 0; i < WORLD_CLUBS; i++) per[k->cs[i].division % DIVISIONS]++;
    for (int d = 0; d < DIVISIONS; d++) CHECK(per[d] == DIV_CLUBS, "%s : division %d a %d clubs", when, d, per[d]);
    for (int i = 0; i < WORLD_CLUBS; i++)
        for (int s = 0; s < SQUAD_SIZE; s++) {
            const PlayerData *p = &k->clubs[i].squad[s];
            CHECK(p->name[0] != 0, "%s : joueur sans nom (%d,%d)", when, i, s);
            CHECK(p->age >= 15 && p->age <= 45, "%s : age %d", when, p->age);
        }
}

/* Joue (ou simule) la semaine ; mode 1 = victoire forcee, 2 = defaite forcee. */
static int play_week(int force, float avatar_rating)
{
    Fixture f;
    if (!career_next_fixture(&c, &f)) return 0;
    MatchReport r;
    SimEvent ev[SIM_EVENTS];
    int nev;
    career_simulate_match(&c, &r, ev, &nev);
    CHECK(nev >= 0 && nev <= SIM_EVENTS, "evenements simules");
    if (force == 1) { r.gf = 3; r.ga = 0; r.winner = 0; r.pens = 0; }
    if (force == 2) { r.gf = 0; r.ga = 2; r.winner = 1; r.pens = 0; }
    if (c.mode == CAREER_PLAYER && avatar_rating > 0.0f && f.comp != COMP_INTL && !f.avatar_out) {
        r.played[c.avatar] = 1;
        r.rating[c.avatar] = avatar_rating;
        if (avatar_rating >= 8.0f) { r.goals[c.avatar] = 1; r.shots_on[c.avatar] = 3; r.passes_ok[c.avatar] = 15;
                                     r.tackles[c.avatar] = 3; r.assists[c.avatar] = 1; r.saves[c.avatar] = 4; }
    }
    WeekSummary ws;
    int week = c.week, phase = c.phase;
    career_play_week(&c, &r, &ws);
    CHECK(c.week > week || c.phase != phase || f.comp == COMP_INTL, "la semaine doit avancer");
    return 1;
}

static void play_season(int force, float rating)
{
    int guard = 0;
    while (c.phase == PHASE_SEASON && guard++ < 20) play_week(force, rating);
    CHECK(c.phase != PHASE_SEASON, "saison non terminee");
    while (c.phase == PHASE_INTL && guard++ < 30) play_week(force, rating);
    CHECK(c.phase == PHASE_SEASON_END || c.phase == PHASE_SACKED || c.phase == PHASE_RETIRED,
          "phase de fin de saison attendue (%d)", c.phase);
}

static void test_season_structure(const ClubData *db)
{
    career_new_team(&c, &db[3], 1, 77);
    check_world(&c, "creation");
    CHECK(c.cs[c.club].division == 0, "le club commence au quartier");
    Fixture f;
    CHECK(career_next_fixture(&c, &f) && f.opp >= 0 && f.opp != c.club && f.comp == COMP_LEAGUE, "premier match");
    int weeks = 0;
    while (c.phase == PHASE_SEASON && weeks < 20) { play_week(0, 0); weeks++; }
    CHECK(weeks >= 7 && weeks <= SEASON_WEEKS, "%d matchs dans la saison", weeks);
    for (int i = 0; i < WORLD_CLUBS; i++) CHECK(c.cs[i].played == DIV_CLUBS - 1, "club %d : %d matchs de championnat", i, c.cs[i].played);
    int alive = 0;
    for (int i = 0; i < DIV_CLUBS; i++) alive += c.cs[c.cup_teams[i]].cup_alive;
    CHECK(alive == 1, "coupe : %d vainqueur(s)", alive);
    int order[DIV_CLUBS];
    career_division_table(&c, 0, order);
    for (int i = 1; i < DIV_CLUBS; i++) CHECK(c.cs[order[i - 1]].pts >= c.cs[order[i]].pts, "classement trie");
    uint16_t sc[10];
    int n = career_top_scorers(&c, 0, sc, 10);
    CHECK(n > 0, "meilleurs buteurs");
    for (int i = 1; i < n; i++) {
        const PlayerCareer *a = career_pcareer_c(&c, sc[i - 1]), *b = career_pcareer_c(&c, sc[i]);
        CHECK(a->s_goals >= b->s_goals, "buteurs tries");
    }
    CHECK(c.history_count == 1, "palmares de la saison");
    career_new_season(&c);
    check_world(&c, "nouvelle saison");
    CHECK(c.season == 1 && c.week == 0 && c.phase == PHASE_SEASON, "saison suivante");
}

static void test_unbeaten(const ClubData *db)
{
    career_new_team(&c, &db[0], 1, 5);
    for (int s = 0; s < DIVISIONS; s++) {
        CHECK(c.cs[c.club].division == s, "division attendue %d, obtenue %d", s, c.cs[c.club].division);
        play_season(1, 0);
        CHECK(c.cs[c.club].last_pos == 1, "invaincu : champion (division %d)", s);
        CHECK(c.history[c.history_count - 1].cup == 3, "invaincu : coupe gagnee");
        career_new_season(&c);
    }
    CHECK(c.cs[c.club].division == DIVISIONS - 1, "elite africaine atteinte");
    CHECK(c.won_league == 5 && c.won_cup == 5, "10 trophees (%d + %d)", c.won_league, c.won_cup);
    CHECK(career_achievement_done(&c, 7) && career_achievement_done(&c, 3), "defis du doublé et du titre africain");
    printf("Carriere invaincue : %d championnats, %d coupes, %ld F, %d defis\n", c.won_league, c.won_cup,
           (long)c.money, __builtin_popcount(c.achievements));
}

static void test_relegation(const ClubData *db)
{
    career_new_team(&c, &db[0], 1, 9);
    play_season(1, 0); career_new_season(&c);
    CHECK(c.cs[c.club].division == 1, "montee");
    play_season(2, 0);
    CHECK(c.cs[c.club].last_pos == DIV_CLUBS, "toujours battu : dernier");
    CHECK(c.phase == PHASE_SACKED || c.president < 60, "le president doit reagir");
    if (c.phase == PHASE_SACKED) {
        CHECK(c.offer_count > 0 && c.offers[0].kind == OFFER_JOB, "offres d'emploi apres un renvoi");
        int before = c.club;
        CHECK(career_accept_offer(&c, 0) == 1 && c.club != before, "nouveau club");
    }
    career_new_season(&c);
    check_world(&c, "apres relegation");
}

static void test_market(const ClubData *db)
{
    career_new_team(&c, &db[2], 1, 31);
    c.money = 500000;
    CHECK(career_window_open(&c), "mercato ouvert en debut de saison");
    uint16_t list[60];
    int n = career_market_search(&c, POS_ATT, list, 60);
    CHECK(n > 10, "recherche : %d attaquants", n);
    for (int i = 0; i < n; i++) CHECK(career_player_c(&c, list[i])->position == POS_ATT, "filtre de poste");
    for (int i = 1; i < n; i++)
        CHECK(player_overall(career_player_c(&c, list[i - 1])) >= player_overall(career_player_c(&c, list[i])), "tri par note");
    /* un joueur d'une division proche, acheté au prix demande */
    int target = -1;
    for (int i = 0; i < n && target < 0; i++) {
        int code = list[i];
        if (code < CODE_RESERVE && c.cs[code / SQUAD_SIZE].division <= 1) target = code;
    }
    CHECK(target >= 0, "cible trouvee");
    if (target >= 0) {
        char name[NAME_LEN];
        snprintf(name, sizeof name, "%s", career_player_c(&c, target)->name);
        int ask = career_asking_price(&c, target);
        long money = c.money;
        DealResult low = career_make_offer(&c, target, ask / 2, 4);
        CHECK(low == DEAL_REFUSED_CLUB || low == DEAL_REFUSED_PLAYER, "offre trop basse refusee (%d)", low);
        DealResult ctr = career_make_offer(&c, target, ask * 85 / 100, 4);
        CHECK(ctr == DEAL_COUNTER || ctr == DEAL_REFUSED_PLAYER, "contre-proposition (%d)", ctr);
        DealResult ok = career_make_offer(&c, target, ask, 4);
        if (ok == DEAL_ACCEPTED) {
            CHECK(strcmp(c.clubs[c.club].squad[4].name, name) == 0, "la recrue est dans l'effectif");
            CHECK(c.money == money - ask, "argent debite");
            check_world(&c, "apres transfert");
        } else CHECK(ok == DEAL_REFUSED_PLAYER, "transfert au prix demande (%d)", ok);
    }
    /* trop loin : un joueur de l'elite refuse le quartier */
    int far = -1;
    for (int code = 4 * DIV_CLUBS * SQUAD_SIZE; code < CODE_RESERVE && far < 0; code++)
        if (c.cs[code / SQUAD_SIZE].division == 4) far = code;
    CHECK(career_make_offer(&c, far, 900000 > c.money ? (int)c.money : 900000, 5) == DEAL_REFUSED_PLAYER,
          "un joueur de l'elite ne descend pas au quartier");
    /* agent libre */
    DealResult fr = career_make_offer(&c, CODE_FREE, 0, SQUAD_SIZE + 1);
    CHECK(fr == DEAL_ACCEPTED || fr == DEAL_REFUSED_PLAYER, "agent libre (%d)", fr);
    /* mercato ferme en milieu de saison */
    for (int w = 0; w < 3; w++) play_week(0, 0);
    if (c.week == 3) CHECK(career_make_offer(&c, CODE_FREE + 2, 0, 9) == DEAL_CLOSED, "mercato ferme");
    /* installations et staff */
    c.money = 100000;
    CHECK(career_upgrade_facility(&c, FAC_TRAINING) && c.facilities[FAC_TRAINING] == 1, "installation amelioree");
    CHECK(career_upgrade_staff(&c, STAFF_SCOUT) && c.staff[STAFF_SCOUT] == 1, "staff ameliore");
    career_send_scout(&c, 2);
    for (int w = 0; w < 3 && c.phase == PHASE_SEASON; w++) play_week(0, 0);
    CHECK(c.prospect_count == PROSPECTS, "rapport du recruteur (%d)", c.prospect_count);
    if (c.prospect_count) CHECK(career_sign_prospect(&c, 0, SQUAD_SIZE + 2), "pepite signee");
    /* offre recue acceptee */
    c.offers[0] = (Offer){ OFFER_BID, (uint8_t)((c.club + 9) % WORLD_CLUBS), 0, 3, 0, 5000 };
    c.offer_count = 1;
    long m0 = c.money;
    CHECK(career_accept_offer(&c, 0) && c.money == m0 + 5000, "vente acceptee");
    check_world(&c, "apres vente");
    /* echange effectif / reserve */
    char a[NAME_LEN];
    snprintf(a, sizeof a, "%s", c.clubs[c.club].squad[6].name);
    CHECK(career_swap_slots(&c, 6, SQUAD_SIZE), "echange avec la reserve");
    CHECK(strcmp(c.reserve[0].name, a) == 0, "le joueur est en reserve");
}

static void test_events(const ClubData *db)
{
    career_new_team(&c, &db[1], 1, 3);
    for (int mode = 0; mode < 2; mode++) {
        int seen = 0;
        for (int e = 1; e < 40; e++) {
            for (int ch = 0; ch < 3; ch++) {
                c.event_id = (uint8_t)e;
                c.event_arg = 2;
                EventView v;
                if (!career_event_view(&c, &v)) break;
                CHECK(v.title && v.text && v.n_choices >= 1, "evenement %d", e);
                if (ch >= v.n_choices) break;
                career_event_choose(&c, ch);
                CHECK(c.event_id == 0, "evenement %d resolu", e);
                seen++;
            }
        }
        CHECK(seen > 40, "choix d'evenements testes : %d", seen);
        PlayerData av;
        memset(&av, 0, sizeof av);
        snprintf(av.name, NAME_LEN, "K. Evt");
        av.position = POS_MID;
        career_new_player(&c, &av, 1, 4);
    }
    /* messagerie : jamais plus de INBOX_SIZE messages */
    for (int i = 0; i < 50; i++) career_message(&c, MSG_INFO, "message %d", i);
    CHECK(c.inbox_count == INBOX_SIZE && strcmp(career_inbox_at(&c, 0)->text, "message 49") == 0, "messagerie circulaire");
}

static void test_player_career(const ClubData *db)
{
    (void)db;
    PlayerData av;
    memset(&av, 0, sizeof av);
    snprintf(av.name, NAME_LEN, "K. Test");
    av.position = POS_ATT; av.number = 10; av.personality = PERS_FINISHER;
    career_new_player(&c, &av, 1, 99);
    CHECK(strcmp(c.clubs[c.club].squad[c.avatar].name, "K. Test") == 0, "avatar dans son club");
    CHECK(c.avatar < STARTERS, "avatar titulaire");
    CHECK(c.obj_kind[0] != OBJ_NONE, "objectifs de match");
    int coach0 = c.coach;
    for (int w = 0; w < 4 && c.phase == PHASE_SEASON; w++) play_week(1, 8.5f);
    CHECK(c.coach > coach0, "la confiance du coach monte (%d -> %d)", coach0, c.coach);
    CHECK(c.c_goals >= 1 && c.attr_points > 0, "statistiques et points");
    c.attr_points = 200;
    while (career_spend_point(&c, ATTR_SHOT)) {}
    CHECK(c.clubs[c.club].squad[c.avatar].attr[ATTR_SHOT] == career_attr_cap(&c, ATTR_SHOT), "plafond");
    c.attr_points = 20;
    CHECK(career_buy_trait(&c, 0) && (c.traits & TRAIT_FINISHER), "trait achete");
    CHECK(!career_buy_trait(&c, 0), "trait deja acquis");
    char buf[64];
    c.drill_done = 0;
    CHECK(career_drill_result(&c, 0, 3, buf, sizeof buf) == 1, "atelier reussi");
    CHECK(career_drill_result(&c, 0, 3, buf, sizeof buf) == 0, "un seul atelier par semaine");
    c.money = 100000;
    CHECK(career_buy_shop(&c, 1) && (c.shop & SHOP_COACH), "boutique");
    play_season(1, 8.0f);
    CHECK(c.offer_count > 0, "offres de contrat en fin de saison (%d)", c.offer_count);
    int moved = -1;
    for (int i = 0; i < c.offer_count; i++) if (c.offers[i].kind == OFFER_TRANSFER) moved = i;
    if (moved >= 0) {
        int dest = c.offers[moved].club;
        CHECK(career_accept_offer(&c, moved), "transfert accepte");
        CHECK(c.club == dest && strcmp(c.clubs[dest].squad[c.avatar].name, "K. Test") == 0, "avatar transfere");
    }
    int count = 0;
    for (int code = 0; code < CODE_RESERVE; code++) count += strcmp(career_player_c(&c, code)->name, "K. Test") == 0;
    CHECK(count == 1, "l'avatar existe une seule fois (%d)", count);
    /* toute une carriere : retraite a 37 ans au plus tard */
    int seasons = 0, max_ov = 0, intl = 0;
    while (c.phase != PHASE_RETIRED && seasons < 30) {
        if (c.phase == PHASE_SEASON_END) {
            for (int i = 0; i < c.offer_count; i++)
                if (c.offers[i].kind == OFFER_TRANSFER && c.cs[c.offers[i].club].division > c.cs[c.club].division) {
                    career_accept_offer(&c, i);
                    break;
                }
            career_new_season(&c);
            seasons++;
            if (c.phase == PHASE_RETIRED) break;
        }
        while (c.attr_points && career_spend_point(&c, seasons % ATTR_COUNT)) {}
        for (int a = 0; a < ATTR_COUNT; a++) while (career_spend_point(&c, a)) {}
        play_season(0, 7.4f);
        intl += c.caps > 0;
        int ov = player_overall(&c.clubs[c.club].squad[c.avatar]);
        if (ov > max_ov) max_ov = ov;
        check_world(&c, "carriere joueur");
    }
    CHECK(c.phase == PHASE_RETIRED, "retraite atteinte (%d saisons)", seasons);
    CHECK(max_ov <= 92, "jamais invincible (%d)", max_ov);
    CHECK(max_ov >= 70, "progression visible (%d)", max_ov);
    printf("Carriere joueur : %d saisons, note max %d, %d buts, %d selections, division %d, legende %d (%s)\n",
           seasons, max_ov, c.c_goals, c.caps, c.cs[c.club].division, career_legend_score(&c), career_legend_title(&c));
    career_become_manager(&c);
    CHECK(c.mode == CAREER_TEAM && c.phase == PHASE_SEASON_END, "reconversion en entraineur");
    career_new_season(&c);
    CHECK(c.phase == PHASE_SEASON, "premiere saison d'entraineur");
}

static void test_balance(const ClubData *db)
{
    long money_min = 1L << 30, money_max = -(1L << 30);
    int champions[WORLD_CLUBS] = { 0 }, distinct = 0;
    float age_sum = 0.0f;
    int age_n = 0, top_ov_max = 0;
    for (uint32_t seed = 1; seed <= 3; seed++) {
        career_new_team(&c, &db[seed % 8], 1, seed * 101);
        for (int s = 0; s < 20; s++) {
            play_season(0, 0);
            if (c.phase == PHASE_SACKED) career_accept_offer(&c, 0);
            int order[DIV_CLUBS];
            career_division_table(&c, DIVISIONS - 1, order);
            if (!champions[order[0]]++) distinct++;
            if (c.money < money_min) money_min = c.money;
            if (c.money > money_max) money_max = c.money;
            career_new_season(&c);
            check_world(&c, "equilibrage");
        }
        for (int code = 0; code < CODE_RESERVE; code++) {
            age_sum += career_player_c(&c, code)->age;
            age_n++;
            int ov = player_overall(career_player_c(&c, code));
            if (ov > top_ov_max) top_ov_max = ov;
        }
    }
    float avg_age = age_sum / (float)age_n;
    printf("Equilibrage 3 x 20 saisons : %d champions d'Afrique differents, argent %ld..%ld F, age moyen %.1f, note max %d\n",
           distinct, money_min, money_max, avg_age, top_ov_max);
    CHECK(distinct >= 6, "les champions doivent varier (%d)", distinct);
    CHECK(avg_age > 21.0f && avg_age < 29.0f, "age moyen stable (%.1f)", avg_age);
    CHECK(top_ov_max <= 95, "pas de joueur surpuissant (%d)", top_ov_max);
    CHECK(money_max < 400000, "l'argent ne doit pas exploser (%ld)", money_max);
}

static void test_legacy(const ClubData *db)
{
    CareerLegacy l;
    memset(&l, 0, sizeof l);
    l.mode = CAREER_TEAM; l.tier = 3; l.season = 4; l.money = 12345; l.trophies = 3; l.difficulty = 1; l.seed = 42;
    l.club = db[2];
    career_from_legacy(&c, &l);
    check_world(&c, "reprise v1");
    CHECK(c.cs[c.club].division == 3 && c.money >= 12345 && c.season == 4, "reprise de carriere equipe");
    CHECK(strcmp(c.clubs[c.club].name, db[2].name) == 0, "club repris");
    l.mode = CAREER_PLAYER; l.avatar = 4; l.goals = 12;
    career_from_legacy(&c, &l);
    CHECK(c.mode == CAREER_PLAYER && c.c_goals == 12 && c.cs[c.club].division == 3, "reprise de carriere joueur");
    CHECK(strcmp(c.clubs[c.club].squad[c.avatar].name, db[2].squad[4].name) == 0, "avatar repris");
}

/* 9.0 : carriere manager approfondie */
static void test_manager(const ClubData *db)
{
    career_new_team(&c, &db[2], 1, 4242u);
    Fixture f;
    CHECK(career_next_fixture(&c, &f), "manager : pas de match");
    /* causerie : effet borne, applique aux attributs du match, remis a zero apres la semaine */
    ClubData base, boosted;
    uint8_t map[SQUAD_SIZE], av[SQUAD_SIZE];
    career_match_club(&c, c.club, &base, map, av);
    int best_e = -9, best_t = 0;
    for (int t = 1; t < TALK_COUNT; t++) {
        career_set_talk(&c, &f, t);
        const char *re = NULL;
        int e = career_talk_effect(&c, &re);
        CHECK(e >= -1 && e <= 2 && re && re[0], "causerie %d : effet %d", t, e);
        if (e > best_e) { best_e = e; best_t = t; }
    }
    career_set_talk(&c, &f, best_t);
    career_match_club(&c, c.club, &boosted, map, av);
    CHECK(boosted.squad[0].attr[ATTR_PASS] == base.squad[0].attr[ATTR_PASS] + best_e ||
          base.squad[0].attr[ATTR_PASS] + best_e > 99, "causerie : effet non applique (%d -> %d, %+d)",
          base.squad[0].attr[ATTR_PASS], boosted.squad[0].attr[ATTR_PASS], best_e);
    /* lecture tactique : relation antisymetrique, chaque style a un point fort et un point faible */
    for (int a = 0; a < STYLE_COUNT; a++) {
        int w = 0, l = 0;
        for (int b = 0; b < STYLE_COUNT; b++) {
            CHECK(career_style_matchup(a, b) == -career_style_matchup(b, a), "styles %d/%d", a, b);
            w += career_style_matchup(a, b) > 0; l += career_style_matchup(a, b) < 0;
        }
        if (a != STYLE_BALANCED) CHECK(w > 0 && l > 0, "style %d sans force ou faiblesse", a);
        int ctr = career_counter_style(a);
        if (a != STYLE_BALANCED) CHECK(career_style_matchup(ctr, a) > 0, "contre du style %d", a);
    }
    ScoutReport sr;
    career_scout_report(&c, &f, &sr);
    CHECK(sr.valid && sr.key_name[0] && sr.advice[0], "rapport d'observation incomplet");
    /* vestiaire : le meilleur joueur laisse sur le banc trois semaines demande son transfert */
    int star = 0, sv = -1;
    for (int k = 0; k < SQUAD_SIZE; k++) {
        int ov = player_overall(&c.clubs[c.club].squad[k]);
        if (ov > sv) { sv = ov; star = k; }
    }
    int requested = 0;
    for (int w = 0; w < 4 && c.phase == PHASE_SEASON; w++) {
        MatchReport r; SimEvent ev[SIM_EVENTS]; int nev; WeekSummary ws;
        c.pc[c.club][star].injury = 0; c.pc[c.club][star].suspension = 0;
        career_simulate_match(&c, &r, ev, &nev);
        for (int k = 0; k < SQUAD_SIZE; k++) r.played[k] = k != star && k < 6;
        career_play_week(&c, &r, &ws);
        c.event_id = 0;
        if (career_transfer_requested(&c, star)) requested = 1;
    }
    CHECK(requested, "vestiaire : pas de demande de transfert (frustration %d)", c.pc[c.club][star].pad[0]);
    CHECK(career_player_mood(&c, star) == 3, "humeur du joueur mecontent");
    c.pc[c.club][star].contract = 0;
    c.money = 1000000;
    CHECK(career_extend_contract(&c, star) <= 0, "un joueur qui veut partir ne prolonge pas");
    int cleared = 0;
    for (int w = 0; w < 6 && c.phase == PHASE_SEASON; w++) {
        MatchReport r; SimEvent ev[SIM_EVENTS]; int nev; WeekSummary ws;
        c.pc[c.club][star].injury = 0; c.pc[c.club][star].suspension = 0;
        career_simulate_match(&c, &r, ev, &nev);
        r.played[star] = 1;
        c.pc[c.club][star].morale = 70;
        career_play_week(&c, &r, &ws);
        c.event_id = 0;
        if (!career_transfer_requested(&c, star)) { cleared = 1; break; }
    }
    CHECK(cleared, "vestiaire : le joueur qui rejoue doit retirer sa demande");
    printf("Manager 9.0 : causerie (%s %+d), lecture tactique, rapport (%s), vestiaire verifies\n",
           talk_names[best_t], best_e, sr.key_name);
}

/* 9.0 : carriere joueur approfondie */
static void test_player_depth(const ClubData *db)
{
    PlayerData av;
    memset(&av, 0, sizeof av);
    snprintf(av.name, NAME_LEN, "Test");
    av.number = 9; av.position = POS_ATT; av.age = 18;
    for (int a = 0; a < ATTR_COUNT; a++) av.attr[a] = 58;
    career_new_player(&c, &av, 1, 99u);
    (void)db;
    CHECK(career_ambition_open(&c), "ambition : doit etre ouverte en debut de saison");
    CHECK(career_ambition_target(&c, AMB_GOALS) >= 5, "ambition buteur : objectif %d", career_ambition_target(&c, AMB_GOALS));
    CHECK(career_set_ambition(&c, AMB_GOALS) == 1, "ambition non enregistree");
    CHECK(!career_ambition_open(&c) && career_set_ambition(&c, AMB_RATING) == 0, "ambition modifiable deux fois");
    char out[96];
    int r1 = career_request(&c, 0, out, sizeof out);
    CHECK(r1 >= 0 && out[0], "demande au coach sans reponse");
    CHECK(career_request(&c, 1, out, sizeof out) == -1, "delai entre deux demandes non respecte");
    int pts0 = c.attr_points, pop0 = c.popularity;
    play_season(0, 8.4f);
    CHECK(c.ext.amb_result == 1 || c.ext.amb_result == 2, "ambition non evaluee en fin de saison");
    CHECK(c.ext.bdo_rank > 0 && c.ext.bdo_best > 0, "Ballon d'Or : pas de classement (%d)", c.ext.bdo_rank);
    int lead, tot;
    career_bdo_rank(&c, &lead, &tot);
    CHECK(lead >= 0 && tot >= 20, "Ballon d'Or : %d joueurs classes", tot);
    printf("Joueur 9.0 : ambition %s (%s, %d buts), Ballon d'Or %de sur %d, points %d -> %d, popularite %d -> %d\n",
           ambition_names[AMB_GOALS], c.ext.amb_result == 1 ? "reussie" : "manquee", c.history[c.history_count - 1].goals,
           c.ext.bdo_rank, tot, pts0, c.attr_points, pop0, c.popularity);
}

/* conference de presse (9.1) */
static void test_press(const ClubData *db)
{
    career_new_team(&c, &db[3], 1, 9191u);
    Fixture f;
    CHECK(career_next_fixture(&c, &f), "presse : pas de match");
    f.derby = 0;
    MatchReport r;
    memset(&r, 0, sizeof r);
    r.gf = 0; r.ga = 1; r.winner = 1; r.motm = -1;
    PressConf pc;
    CHECK(career_press_begin(&c, &r, &f, "Adversaire FC", &pc) && pc.answers[2] && strstr(pc.question, "Adversaire FC"),
          "presse : question apres une defaite");
    int mor0 = c.pc[c.club][0].morale, pres0 = c.president;
    char out[96];
    career_press_answer(&c, &pc, 2, out, sizeof out);
    CHECK(c.pc[c.club][0].morale < mor0 && c.president > pres0 && out[0], "presse : ton exigeant (moral %d -> %d)",
          mor0, c.pc[c.club][0].morale);
    /* repetition : le meme ton finit par ne plus rien rapporter */
    int fans_gain[4];
    for (int k = 0; k < 4; k++) {
        int f0 = c.fans;
        career_press_begin(&c, &r, &f, "Adversaire FC", &pc);
        career_press_answer(&c, &pc, 1, out, sizeof out);
        fans_gain[k] = c.fans - f0;
    }
    CHECK(fans_gain[0] > 0 && fans_gain[3] == 0, "presse : discours repete (%d puis %d)", fans_gain[0], fans_gain[3]);
    /* promesse apres un nul, non tenue au match suivant */
    r.gf = r.ga = 1; r.winner = -1;
    career_press_begin(&c, &r, &f, "Adversaire FC", &pc);
    career_press_answer(&c, &pc, 1, out, sizeof out);
    r.gf = 0; r.ga = 2; r.winner = 1;
    int p1 = c.president;
    career_press_begin(&c, &r, &f, "Adversaire FC", &pc);
    CHECK(pc.note[0] && c.president < p1, "presse : promesse non tenue");
    /* pas de conference de presse en selection nationale */
    f.comp = COMP_INTL;
    CHECK(!career_press_begin(&c, &r, &f, "X", &pc), "presse : pas de conference en selection");
    printf("Conference de presse : %s\n", out);
    /* causerie de mi-temps (10.0) : secouer quand on est mene, calmer quand on mene d'un but */
    const char *re = NULL;
    for (int k = 0; k < SQUAD_SIZE; k++) c.pc[c.club][k].morale = 60;
    career_set_talk(&c, &f, TALK_NONE);
    CHECK(career_halftime_effect(&c, -1, 1, &re) == 2 && re && re[0], "mi-temps : se reveiller quand on est mene");
    CHECK(career_halftime_effect(&c, 1, 2, &re) == 2, "mi-temps : rester concentre a 1-0");
    CHECK(career_halftime_effect(&c, 2, 1, &re) < 0, "mi-temps : secouer une equipe qui mene");
    CHECK(career_halftime_coach(8.0f, 1) != career_halftime_coach(4.0f, 1), "mi-temps : mot du coach selon la note");
}

static void test_rival(const ClubData *db)
{
    (void)db;
    PlayerData av;
    memset(&av, 0, sizeof av);
    snprintf(av.name, NAME_LEN, "K. Rival");
    av.position = POS_MID; av.number = 8;
    career_new_player(&c, &av, 1, 1111u);
    int rv = career_rival(&c);
    CHECK(rv >= 0 && rv != c.avatar && c.clubs[c.club].squad[rv].position == POS_MID, "concurrent : meme poste");
    CHECK(career_rival_duel(&c) == 0, "concurrent : duel a egalite au depart");
    MatchReport r;
    memset(&r, 0, sizeof r);
    r.motm = -1;
    r.played[c.avatar] = r.played[rv] = 1;
    r.rating[c.avatar] = 8.0f; r.rating[rv] = 5.5f;
    int coach0 = c.coach, inbox0 = c.inbox_count;
    for (int k = 0; k < 3; k++) career_player_week(&c, &r);
    CHECK(career_rival_duel(&c) == 3 && c.coach > coach0 && c.inbox_count > inbox0, "concurrent : ascendant pris (duel %d)",
          career_rival_duel(&c));
    r.rating[c.avatar] = 5.0f; r.rating[rv] = 7.5f;
    for (int k = 0; k < 8; k++) career_player_week(&c, &r);
    CHECK(career_rival_duel(&c) <= -3, "concurrent : depasse (duel %d)", career_rival_duel(&c));
    /* sauvegarde corrompue ramenee a l'egalite ; aucun concurrent en carriere manager */
    c.ext.pad[2] = 200;
    CHECK(career_rival_duel(&c) == 9, "concurrent : borne");
    career_rival_reset(&c);
    CHECK(career_rival_duel(&c) == 0, "concurrent : remise a zero");
    career_new_team(&c, &db[2], 1, 5u);
    CHECK(career_rival(&c) < 0, "concurrent : pas en carriere manager");
    printf("Concurrent au poste : OK\n");
}

static void test_board(const ClubData *db)
{
    /* reunion du president : convoquee a mi-saison, effets selon le classement */
    career_new_team(&c, &db[4], 1, 4242u);
    int convened = 0;
    for (int w = 0; w < 6 && c.phase == PHASE_SEASON; w++) {
        if (c.event_id) {
            EventView v;
            career_event_view(&c, &v);
            if (strcmp(v.title, "Réunion avec le président") == 0) { convened = c.week; break; }
            career_event_choose(&c, 0);
        }
        MatchReport r; SimEvent ev[SIM_EVENTS]; int nev; WeekSummary ws;
        career_simulate_match(&c, &r, ev, &nev);
        career_play_week(&c, &r, &ws);
    }
    CHECK(convened > 0, "president : reunion convoquee a mi-saison");
    EventView v;
    CHECK(career_event_view(&c, &v) && v.n_choices == 3 && strstr(v.text, "Mi-saison"), "president : texte de la reunion");
    printf("Reunion du president : %s\n", v.text);
    Career save = c;
    /* devant l'objectif : relever l'objectif rapporte une prime */
    c.event_arg = 1; c.objective = 4;
    long m0 = c.money;
    career_event_choose(&c, 1);
    CHECK(c.objective == 3 && c.money == m0 + 800, "president : objectif releve");
    /* derriere l'objectif : budget refuse, objectif revu a la baisse */
    c = save; c.event_arg = 7; c.objective = 3; c.president = 60;
    m0 = c.money;
    career_event_choose(&c, 0);
    CHECK(c.money == m0 && c.president == 56, "president : budget refuse quand on est loin");
    c = save; c.event_arg = 7; c.objective = 3; c.president = 60;
    career_event_choose(&c, 1);
    CHECK(c.objective == 4 && c.president == 53, "president : objectif revu a la baisse");
    c = save; c.event_arg = 2; c.objective = 3; c.president = 60;
    m0 = c.money;
    career_event_choose(&c, 0);
    CHECK(c.money > m0 && c.event_id == 0, "president : budget accorde");
}

int main(void)
{
    static ClubData db[DB_CLUBS];
    database_generate(db);
    test_season_structure(db);
    test_unbeaten(db);
    test_relegation(db);
    test_market(db);
    test_events(db);
    test_player_career(db);
    test_legacy(db);
    test_manager(db);
    test_press(db);
    test_rival(db);
    test_board(db);
    test_player_depth(db);
    test_balance(db);
    if (failures) { printf("%d echec(s)\n", failures); return 1; }
    printf("OK\n");
    return 0;
}
