/*
 * Tests du multijoueur (4.0) :
 *  - partage de la manette (coop.c) : passe sur appui bref, tir charge sur appui long, tacle, sprint ;
 *  - lockstep (net.c) sur une boucle locale avec pertes et retard : les deux consoles simulent
 *    exactement le meme match, identique a une simulation de reference avec les memes commandes.
 */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "../src/coop.h"
#include "../src/net.h"
#include "../src/netlink.h"
#include "../src/modes.h"

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("ECHEC: " __VA_ARGS__); printf("\n"); } } while (0)

static void test_coop(void)
{
    CoopPad c;
    InputState raw, p1, p2;
    coop_reset(&c);
    memset(&raw, 0, sizeof raw);
    const float dt = 1.0f / 60.0f;

    /* appui bref sur L avec le ballon : passe au relachement, pas de tir */
    int pass = 0, shoot = 0;
    for (int f = 0; f < 20; f++) {
        raw.pad = f < 6 ? PAD_L : 0;
        coop_split(&c, &raw, 1, 0, dt, &p1, &p2);
        pass += p1.pass; shoot += p1.shoot;
    }
    CHECK(pass == 1 && shoot == 0, "coop : appui bref = une passe (passes %d, tirs %d)", pass, shoot);

    /* appui long sur R avec le ballon : debut de jauge, jauge maintenue, puis relache */
    int start = 0, held_frames = 0, released = 0;
    for (int f = 0; f < 60; f++) {
        raw.pad = f < 40 ? PAD_R : 0;
        coop_split(&c, &raw, 0, 1, dt, &p1, &p2);
        start += p2.shoot; held_frames += p2.shoot_held;
        if (f == 41 && !p2.shoot_held) released = 1;
        CHECK(!p2.pass, "coop : un appui long ne fait pas de passe");
    }
    CHECK(start == 1 && held_frames > 20 && released, "coop : appui long = tir charge (debut %d, maintien %d)", start, held_frames);

    /* sans ballon : tacle immediat */
    raw.pad = PAD_L;
    coop_split(&c, &raw, 0, 0, dt, &p1, &p2);
    CHECK(p1.shoot == 1, "coop : appui sans ballon = tacle");
    raw.pad = 0;
    coop_split(&c, &raw, 0, 0, dt, &p1, &p2);

    /* directions du joueur 2 et sprint apres maintien */
    int sprint = 0;
    for (int f = 0; f < 50; f++) {
        raw.pad = PAD_CIRCLE | PAD_TRIANGLE;
        coop_split(&c, &raw, 0, 0, dt, &p1, &p2);
        sprint = p2.sprint;
    }
    CHECK(p2.move_x > 0.6f && p2.move_z < -0.6f, "coop : Rond+Triangle = droite-haut (%.2f, %.2f)", p2.move_x, p2.move_z);
    CHECK(sprint, "coop : direction maintenue = sprint");
    CHECK(p1.move_x == 0.0f && p1.move_z == 0.0f, "coop : les boutons du joueur 2 ne bougent pas le joueur 1");

    /* stick du joueur 1 */
    raw.pad = 0; raw.stick_x = -1.0f; raw.stick_z = 0.0f;
    coop_split(&c, &raw, 0, 0, dt, &p1, &p2);
    CHECK(p1.move_x < -0.9f && p1.sprint, "coop : stick a fond = course et sprint");
    printf("Partage de la manette : OK si aucun echec ci-dessus\n");
}

/* commandes de test deterministes pour une equipe */
static void bot_input(unsigned int *r, int frame, InputState *in)
{
    memset(in, 0, sizeof *in);
    *r = *r * 1664525u + 1013904223u;
    float a = (float)((*r >> 8) & 0xFFFF) / 65536.0f * 6.2832f;
    (void)a;
    if ((frame / 40) % 5 != 4) { in->move_x = cosf((float)(frame / 40)); in->move_z = sinf((float)(frame / 40) * 1.7f); }
    in->sprint = (*r >> 20) & 1;
    in->pass = ((*r >> 12) & 63) == 0;
    in->shoot = ((*r >> 12) & 127) == 1;
    in->shoot_held = ((*r >> 24) & 3) != 0;
    in->skill = ((*r >> 4) & 255) == 7;
}

static void setup(Match *m, const MatchSettings *s, uint32_t seed)
{
    static ClubData db[DB_CLUBS];
    static int ready = 0;
    if (!ready) { database_generate(db); ready = 1; }
    TeamSetup h, a;
    int keeper = s->goal_type == GOAL_HANDBALL;
    team_setup_from_club(&h, &db[3], s->team_size, keeper);
    team_setup_from_club(&a, &db[11], s->team_size, keeper);
    match_init(m, s, &h, &a, seed);
    match_set_second_human(m, 1);
}

static void test_lockstep(float loss, int latency, int team_size, int perturb)
{
    MatchSettings s;
    settings_default(&s);
    s.team_size = team_size;
    s.duration_min = 2;
    s.weather = WEATHER_RAIN;
    const uint32_t seed = 4242u + (uint32_t)team_size;

    static Match ma, mb, ref;
    setup(&ma, &s, seed);
    setup(&mb, &s, seed);
    setup(&ref, &s, seed);

    NetLoop *loop = net_loop_create(loss, latency, 99u + (unsigned)team_size);
    NetTransport ta, tb;
    net_loop_ends(loop, &ta, &tb);
    NetHello ha, hb;
    memset(&ha, 0, sizeof ha); memset(&hb, 0, sizeof hb);
    ha.settings = s; ha.seed = seed;
    hb.seed = 1;
    static NetSession A, B;
    net_begin(&A, &ta, 1, &ha);
    net_begin(&B, &tb, 0, &hb);

    /* commandes enregistrees pour la reference */
    static InputState rec_home[20000], rec_away[20000];
    unsigned int ra = 1u, rb = 2u;
    int fa = 0, fb = 0, stalls = 0, ticks = 0;
    const float dt = 1.0f / 60.0f;
    int ended = 0;
    while (!ended && ticks < 40000) {
        ticks++;
        net_loop_tick(loop);
        net_service(&A, dt);
        net_service(&B, dt);
        if (!net_ready(&A) || !net_ready(&B)) {
            /* B peut etre pret avant A : il avance de quelques images neutres */
        }
        InputState la, lb, h, w;
        int progressed = 0;
        if (net_ready(&A) && ma.state != STATE_ENDED) {
            bot_input(&ra, fa, &la);
            if (net_step(&A, &la, &h, &w)) {
                if (fa < 20000) { rec_home[fa] = h; rec_away[fa] = w; }
                match_update2(&ma, &h, &w, dt);
                fa++;
                if (fa % 60 == 0) net_report_checksum(&A, (uint32_t)fa, net_match_checksum(&ma));
                progressed = 1;
            }
        }
        if (net_ready(&B) && mb.state != STATE_ENDED && (ticks % 7) != 0) {   /* la seconde console tourne un peu moins vite */
            bot_input(&rb, fb, &lb);
            if (net_step(&B, &lb, &h, &w)) {
                if (fb < 20000) {
                    CHECK(memcmp(&rec_home[fb], &h, sizeof h) == 0 || fb >= fa, "lockstep : commandes differentes image %d", fb);
                }
                match_update2(&mb, &h, &w, dt);
                fb++;
                if (perturb && fb == 600) mb.ball.x += 0.5f;   /* console qui diverge */
                if (fb % 60 == 0) net_report_checksum(&B, (uint32_t)fb, net_match_checksum(&mb));
            }
        }
        if (!progressed) stalls++;
        if (A.state == NETS_DESYNC || B.state == NETS_DESYNC) {
            CHECK(perturb, "lockstep : desynchronisation detectee");
            if (perturb) { printf("Desynchronisation detectee a l'image %d : OK\n", fb); net_loop_destroy(loop); return; }
            break;
        }
        if (A.state == NETS_LOST || B.state == NETS_LOST) { CHECK(0, "lockstep : liaison perdue"); break; }
        ended = ma.state == STATE_ENDED && mb.state == STATE_ENDED;
    }
    CHECK(!perturb, "lockstep : la divergence n'a pas ete detectee");
    CHECK(ended, "lockstep : le match va au bout des deux cotes (images %d / %d)", fa, fb);
    CHECK(B.theirs.seed == seed && A.theirs.seed == 1, "lockstep : poignee de main (graines echangees)");
    CHECK(fa == fb, "lockstep : meme nombre d'images (%d / %d)", fa, fb);
    CHECK(net_match_checksum(&ma) == net_match_checksum(&mb) && ma.score[0] == mb.score[0] && ma.score[1] == mb.score[1],
          "lockstep : etats identiques en fin de match");

    /* reference : un seul match avec les memes commandes */
    for (int f = 0; f < fa && f < 20000; f++) match_update2(&ref, &rec_home[f], &rec_away[f], dt);
    CHECK(net_match_checksum(&ref) == net_match_checksum(&ma), "lockstep : identique a la simulation de reference");
    printf("Lockstep %dv%d (pertes %.0f%%, retard %d) : %d images, %d-%d, %d attentes\n", team_size, team_size,
           loss * 100.0f, latency, fa, ma.score[0], ma.score[1], stalls);

    /* abandon : message de depart, sinon silence de plus de 5 s */
    net_quit(&A);
    for (int k = 0; k < 400 && B.state != NETS_LOST; k++) { net_loop_tick(loop); net_service(&B, dt); }
    CHECK(B.state == NETS_LOST, "lockstep : l'autre console voit l'abandon");
    net_loop_destroy(loop);
}

static void test_pack(void)
{
    InputState in, out;
    memset(&in, 0, sizeof in);
    in.move_x = 0.5f; in.move_z = -1.0f; in.sprint = 1; in.shoot_held = 1; in.lob = 1; in.switch_player = 1;
    NetInput n;
    net_pack(&in, &n);
    net_unpack(&n, &out);
    CHECK(out.sprint && out.shoot_held && out.lob && out.switch_player && !out.pass && !out.shoot,
          "paquet : boutons conserves");
    CHECK(out.move_x > 0.49f && out.move_x < 0.51f && out.move_z == -1.0f, "paquet : direction conservee");
}

static void fake_sim(void *ctx, int a, int b, int knockout, int *ga, int *gb)
{
    unsigned int *r = ctx;
    *r = *r * 1664525u + 1013904223u;
    *ga = (int)((*r >> 10) % 4u) + (a < b);
    *gb = (int)((*r >> 14) % 4u);
    if (knockout && *ga == *gb) (*ga)++;
}

/* Divisions : regles d'une saison, puis une carriere de joueur simulee (taux de victoire selon la division). */
static void test_divisions(void)
{
    DivSeason d;
    div_new_season(&d, 10);
    for (int k = 0; k < 6; k++) div_record(&d, 2, 0);
    CHECK(div_outcome(&d) == DIV_PROMOTED && d.played == 6 && div_next_level(10, DIV_PROMOTED) == 9,
          "divisions : 6 victoires suffisent pour quitter la division 10");
    CHECK(div_record(&d, 0, 5) == DIV_PROMOTED && d.played == 6, "divisions : saison close apres la montee");
    div_new_season(&d, 5);
    for (int k = 0; k < DIV_SEASON_MATCHES; k++) div_record(&d, 0, 1);
    CHECK(div_outcome(&d) == DIV_RELEGATED && div_next_level(5, DIV_RELEGATED) == 6, "divisions : descente");
    div_new_season(&d, 10);
    for (int k = 0; k < DIV_SEASON_MATCHES; k++) div_record(&d, 0, 1);
    CHECK(div_outcome(&d) == DIV_STAYED && div_next_level(10, DIV_STAYED) == 10, "divisions : pas de descente sous la 10");
    div_new_season(&d, 1);
    for (int k = 0; k < 8; k++) div_record(&d, 1, 0);
    CHECK(div_outcome(&d) == DIV_CHAMPION && div_next_level(1, DIV_CHAMPION) == 1, "divisions : titre de l'elite");
    div_new_season(&d, 3);
    for (int k = 0; k < 3; k++) div_record(&d, 0, 2);
    CHECK(div_can_promote(&d), "divisions : montee encore possible a 0 pt apres 3 matchs");
    div_record(&d, 0, 2);
    CHECK(!div_can_promote(&d), "divisions : montee impossible apres 4 defaites");
    for (int lv = 1; lv <= DIV_COUNT; lv++)
        CHECK(div_survive_pts(lv) < div_promote_pts(lv) && div_promote_pts(lv) <= 3 * DIV_SEASON_MATCHES,
              "divisions : seuils coherents (division %d)", lv);
    /* adversaires : plus forts en haut de l'echelle, deterministes */
    DivOpponent lo, hi, again;
    div_new_season(&d, 10); div_opponent(&d, 3u, &lo);
    div_new_season(&d, 1); div_opponent(&d, 3u, &hi);
    div_opponent(&d, 3u, &again);
    CHECK(lo.tier == 0 && lo.difficulty == DIFF_EASY && hi.tier == 4 && hi.difficulty == DIFF_LEGEND &&
          memcmp(&hi, &again, sizeof hi) == 0 && hi.pick < 8, "divisions : adversaires croissants");
    d.played = DIV_SEASON_MATCHES - 1; div_opponent(&d, 3u, &hi);
    CHECK(hi.rival, "divisions : match decisif en fin de saison");

    /* un joueur moyen (65 % de victoires en bas, 35 % en haut) plafonne au milieu ; un expert atteint l'elite */
    for (int skill = 0; skill < 2; skill++) {
        int level = DIV_COUNT, best = DIV_COUNT;
        unsigned int r = 99u;
        for (int season = 0; season < 40; season++) {
            div_new_season(&d, level);
            while (div_outcome(&d) == DIV_RUNNING) {
                r = r * 1664525u + 1013904223u;
                int roll = (int)((r >> 8) % 100u);
                int win = (skill ? 92 : 70) - (DIV_COUNT - level) * (skill ? 2 : 5);
                int draw = 20;
                if (roll < win) div_record(&d, 2, 1);
                else if (roll < win + draw) div_record(&d, 1, 1);
                else div_record(&d, 0, 1);
            }
            level = div_next_level(level, div_outcome(&d));
            if (level < best) best = level;
        }
        if (skill) CHECK(best == 1, "divisions : un expert atteint l'elite (meilleure %d)", best);
        else CHECK(best > 2 && best < 9, "divisions : un joueur moyen progresse sans atteindre l'elite (meilleure %d)", best);
        printf("Divisions : joueur %s, meilleure division %d\n", skill ? "expert" : "moyen", best);
    }
}

static void test_modes(void)
{
    int clubs[TOURNEY_TEAMS] = { 10, 11, 12, 13, 14, 15, 16, 17 };
    int champions = 0, outs = 0;
    for (int run = 0; run < 200; run++) {
        Tourney t;
        unsigned int r = 7u + (unsigned)run;
        tourney_new(&t, clubs);
        int matches = 0;
        while (tourney_opponent(&t) >= 0) {
            int opp = tourney_opponent(&t);
            CHECK(opp > 0 && opp < TOURNEY_TEAMS, "tournoi : adversaire valide (%d)", opp);
            int gf = (run + matches) % 4, ga = (run * 3 + matches) % 3;
            int won = gf > ga || (gf == ga && run % 2);
            tourney_record(&t, gf, ga, won, fake_sim, &r);
            matches++;
            CHECK(matches <= 5, "tournoi : au plus 5 matchs pour le joueur");
            if (matches > 5) break;
        }
        tourney_finish(&t, fake_sim, &r);
        CHECK(t.phase == TP_DONE && t.champion >= 0, "tournoi : un champion a la fin");
        int total = 0;
        for (int k = 0; k < TOURNEY_TEAMS; k++) { CHECK(t.played[k] == 3, "tournoi : 3 matchs de poule par equipe"); total += t.pts[k]; }
        CHECK(total >= 24 && total <= 36, "tournoi : total de points coherent (%d)", total);
        if (t.champion == 0) { champions++; CHECK(matches == 5 && !t.out, "tournoi : le champion a joue la finale"); }
        if (t.out) outs++;
    }
    CHECK(champions > 0 && outs > 0, "tournoi : victoires et eliminations possibles (%d / %d)", champions, outs);

    KothChallenger a, b;
    koth_challenger(0, 5u, &a);
    koth_challenger(9, 5u, &b);
    CHECK(a.tier == 0 && a.difficulty == DIFF_EASY && b.tier == 4 && b.difficulty == DIFF_LEGEND && a.pick < 8 && b.pick < 8,
          "roi du terrain : difficulte croissante");

    CHECK(modes_day_number(2000, 1, 1) == 0 && modes_day_number(2000, 3, 1) == 60 && modes_day_number(2001, 1, 1) == 366,
          "defis : numero de jour");
    int types[CH_TYPES] = { 0 };
    for (int d = 9000; d < 9100; d++) {
        Challenge c1, c2;
        for (int i = 0; i < CHALLENGES_PER_DAY; i++) {
            challenge_generate(d, i, &c1);
            challenge_generate(d, i, &c2);
            CHECK(memcmp(&c1, &c2, sizeof c1) == 0, "defis : meme jour, meme defi");
            CHECK(c1.settings.team_size >= 3 && c1.settings.team_size <= 5 && c1.desc[0] && c1.home_pick != c1.away_pick + 8 * (c1.away_tier - c1.home_tier),
                  "defis : reglages valides");
            types[c1.type]++;
        }
    }
    for (int k = 0; k < CH_TYPES; k++) CHECK(types[k] > 0, "defis : type %d jamais tire", k);
    Challenge c;
    memset(&c, 0, sizeof c);
    c.type = CH_WIN_BY; c.param = 2;
    CHECK(challenge_check(&c, 3, 1) && !challenge_check(&c, 2, 1), "defis : large victoire");
    c.type = CH_CLEAN_SHEET;
    CHECK(challenge_check(&c, 1, 0) && !challenge_check(&c, 2, 1), "defis : sans encaisser");
    printf("Modes (tournoi, roi du terrain, defis) : %d titres et %d eliminations sur 200 tournois\n", champions, outs);
}

static void cup_sim(void *ctx, int a, int b, int knockout, int *ga, int *gb)
{
    unsigned int *r = (unsigned int *)ctx;
    *r = *r * 1664525u + 1013904223u;
    *ga = (int)((*r >> 10) % 4u);
    *gb = (int)((*r >> 14) % 4u);
    if (knockout && *ga == *gb) { if ((*r >> 20) & 1) (*ga)++; else (*gb)++; }
    (void)a; (void)b;
}

static void test_competition_7(void)
{
    /* classement des divisions : calendrier, coherence des points, match decisif contre le leader */
    for (uint32_t seed = 1; seed < 60; seed++) {
        int seen[DIV_RIVALS + 1] = { 0 };
        for (int r = 0; r < DIV_RIVALS; r++) {
            int x = div_round_rival(seed, r, 0);
            CHECK(x >= 1 && x <= DIV_RIVALS, "classement : rival valide (%d)", x);
            seen[x]++;
        }
        for (int k = 1; k <= DIV_RIVALS; k++) CHECK(seen[k] == 1, "classement : chaque rival une fois a l'aller");
        DivSeason d;
        div_new_season(&d, 7);
        int codes = 0;
        for (int r = 0; r < DIV_SEASON_MATCHES; r++) {
            int gf = (int)((seed + (uint32_t)r) % 3u), ga = (int)((seed * 3u + (uint32_t)r) % 2u);
            if (div_outcome(&d) != DIV_RUNNING) break;
            div_record(&d, gf, ga);
            codes |= (gf > ga ? 1 : gf == ga ? 2 : 3) << (2 * r);
        }
        DivRow rows[DIV_RIVALS + 1];
        int order[DIV_RIVALS + 1];
        div_table(&d, seed, codes, rows);
        div_table_order(rows, order);
        int games = 0, wins = 0, losses = 0;
        for (int k = 0; k <= DIV_RIVALS; k++) {
            CHECK(rows[k].played == d.played, "classement : %d matchs joues pour tous (%d)", d.played, rows[k].played);
            CHECK(rows[k].pts == 3 * rows[k].w + rows[k].d, "classement : points = 3V + N");
            games += rows[k].played; wins += rows[k].w; losses += rows[k].l;
            if (k) CHECK(rows[order[k - 1]].pts >= rows[order[k]].pts, "classement : ordre des points");
        }
        CHECK(wins == losses, "classement : autant de victoires que de defaites (%d / %d)", wins, losses);
        CHECK(games == 10 * d.played, "classement : total des matchs");
        if (d.played == DIV_SEASON_MATCHES) {
            DivSeason nine = d;
            nine.played = DIV_RIVALS;
            DivRow r9[DIV_RIVALS + 1];
            div_table(&nine, seed, codes, r9);
            int lead = div_round_rival(seed, DIV_RIVALS, codes), best = 0;
            for (int k = 1; k <= DIV_RIVALS; k++) if (r9[k].pts > best) best = r9[k].pts;
            CHECK(r9[lead].pts == best, "classement : le match decisif oppose le leader");
        }
    }
    /* le meilleur rival vise le seuil de montee : environ 15 a 22 points */
    int sum = 0;
    for (uint32_t seed = 1; seed <= 100; seed++) {
        DivSeason d;
        div_new_season(&d, 8);
        int codes = 0;
        for (int r = 0; r < DIV_SEASON_MATCHES; r++) { d.played++; codes |= 2 << (2 * r); d.d++; d.pts++; }
        DivRow rows[DIV_RIVALS + 1];
        div_table(&d, seed, codes, rows);
        int best = 0;
        for (int k = 1; k <= DIV_RIVALS; k++) if (rows[k].pts > best) best = rows[k].pts;
        sum += best;
    }
    CHECK(sum >= 1500 && sum <= 2300, "classement : leader moyen a %d pts", sum / 100);

    /* coupe : 4 tours, un vainqueur, elimination du joueur */
    int clubs[CLUBCUP_TEAMS];
    for (int k = 0; k < CLUBCUP_TEAMS; k++) clubs[k] = k + 3;
    int titles = 0, outs = 0;
    for (int run = 0; run < 200; run++) {
        Cup c;
        unsigned int r = 11u + (unsigned)run * 7u;
        cup_new(&c, clubs);
        int matches = 0;
        while (cup_opponent(&c) >= 0) {
            int opp = cup_opponent(&c);
            CHECK(opp > 0 && opp < CLUBCUP_TEAMS, "coupe : adversaire valide");
            int gf = (run + matches) % 3, ga = run % 5 == 0 ? 0 : (run * 5 + matches) % 3;
            if (run % 5 == 0) gf = 1 + matches % 2;   /* un parcours sur cinq : le joueur gagne tout */
            cup_record(&c, gf, ga, gf > ga || (gf == ga && run % 3 != 0), cup_sim, &r);
            if (++matches > CLUBCUP_ROUNDS) break;
        }
        cup_finish(&c, cup_sim, &r);
        CHECK(c.round == CLUBCUP_DONE && c.champion >= 0 && c.champion < CLUBCUP_TEAMS, "coupe : un vainqueur");
        CHECK(matches <= CLUBCUP_ROUNDS, "coupe : au plus 4 matchs");
        if (c.champion == 0) { titles++; CHECK(matches == CLUBCUP_ROUNDS && !c.out, "coupe : le vainqueur a joue la finale"); }
        else CHECK(c.out, "coupe : le joueur est elimine s'il ne gagne pas");
        if (c.out) outs++;
        for (int rd = 0; rd < CLUBCUP_ROUNDS; rd++) {
            int n = CLUBCUP_TEAMS >> rd;
            for (int i = 0; i < n; i += 2) {
                int w = c.slot[rd + 1][i / 2];
                CHECK(w == c.slot[rd][i] || w == c.slot[rd][i + 1], "coupe : le qualifie vient du match");
            }
        }
    }
    CHECK(titles > 0 && outs > 0, "coupe : titres et eliminations (%d / %d)", titles, outs);
    CHECK(cup_difficulty(CLUBCUP_R16, 1) == 1 && cup_difficulty(CLUBCUP_FINAL, 1) == 3 && cup_difficulty(CLUBCUP_FINAL, 3) == 3,
          "coupe : difficulte croissante");

    /* succes et recompenses */
    MatchFacts f;
    memset(&f, 0, sizeof f);
    Records rc;
    memset(&rc, 0, sizeof rc);
    rc.div_best = DIV_COUNT;
    CHECK(ach_update(0, &f, &rc) == 0, "succes : rien sans exploit");
    f.won = 1; f.gf = 5; f.ga = 0; f.legend = 1; f.comeback = 1;
    uint32_t h = ach_update(0, &f, &rc);
    CHECK((h >> ACH_FIRST_WIN & 1u) && (h >> ACH_CLEAN_SHEET & 1u) && (h >> ACH_FIVE_GOALS & 1u) &&
          (h >> ACH_LEGEND & 1u) && (h >> ACH_COMEBACK & 1u) && !(h >> ACH_HAT_TRICK & 1u), "succes de match");
    rc.div_best = 1; rc.div_titles = 1; rc.cup_wins = 1; rc.koth_best = 5; rc.matches = 50; rc.goals = 100;
    rc.stars = 10; rc.tourney_wins = 1;
    h = ach_update(h, NULL, &rc);
    CHECK((h >> ACH_PROMOTION & 1u) && (h >> ACH_ELITE & 1u) && (h >> ACH_CHAMPION & 1u) && (h >> ACH_CUP & 1u) &&
          (h >> ACH_KOTH & 1u) && (h >> ACH_MATCHES & 1u) && (h >> ACH_GOALS & 1u) && (h >> ACH_STARS & 1u),
          "succes de palmares");
    CHECK(ach_update(h, NULL, NULL) == h, "succes : jamais perdus");
    CHECK(ACH_COUNT == 17, "succes : 17 (le format d'options v8 en garde 17)");
    CHECK(ball_unlocked(0, 0) && !ball_unlocked(0, 3) && ball_unlocked(1u << ACH_CHAMPION, 3), "recompense : ballon en or");
    CHECK(kit_pattern_unlocked(0, 5) && !kit_pattern_unlocked(0, 6) && kit_pattern_unlocked(1u << ACH_PROMOTION, 6),
          "recompense : maillot a chevron");
    CHECK(stadium_unlocked(0, 3) && !stadium_unlocked(0, 4) && stadium_unlocked(1u << ACH_ELITE, 4),
          "recompense : stade des champions");
    for (int a = 0; a < ACH_COUNT; a++) CHECK(ach_name(a)[0] && ach_desc(a)[0], "succes %d : textes", a);
    printf("Competition 7.0 : classement, coupe (%d titres / 200), succes\n", titles);
}

int main(void)
{
    test_competition_7();
    test_modes();
    test_divisions();
    test_coop();
    test_pack();
    test_lockstep(0.0f, 1, 3, 0);
    test_lockstep(0.25f, 4, 5, 0);
    test_lockstep(0.4f, 8, 2, 0);
    test_lockstep(0.1f, 2, 4, 1);
    if (failures) { printf("%d echec(s)\n", failures); return 1; }
    printf("OK\n");
    return 0;
}
