/*
 * Tests hors PSP : format de sauvegarde des options et synthetiseur sonore.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stddef.h>
#include "../src/savefmt.h"
#include "../src/synth.h"

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("ECHEC: " __VA_ARGS__); printf("\n"); } } while (0)

static void test_save_roundtrip(void)
{
    Options a, b;
    unsigned char buf[OPTIONS_MAX_BYTES];
    options_default(&a);
    a.exhibition.team_size = 3;
    a.exhibition.goal_type = GOAL_SMALL;
    a.exhibition.surface = SURFACE_DIRT;
    a.exhibition.duration_min = 8;
    a.exhibition.difficulty = DIFF_HARD;
    a.vol_music = 0;
    a.show_fps = 0;
    a.koth_best = 12; a.tourney_wins = 3; a.challenge_day = 9876; a.challenge_done = 5; a.challenge_total = 300;
    a.stadium = 2; a.crowd = 2; a.banner = 7; a.match_music = 0;
    a.exhibition.weather = WEATHER_DUST; a.exhibition.modifiers = MOD_SUDDEN | MOD_CRAZY_BALL;
    int n = options_serialize(&a, buf, sizeof buf);
    CHECK(n > 0, "serialisation");
    memset(&b, 0, sizeof b);
    CHECK(options_deserialize(&b, buf, n) == 1, "relecture d'un fichier valide");
    CHECK(b.exhibition.team_size == 3 && b.exhibition.goal_type == GOAL_SMALL &&
          b.exhibition.surface == SURFACE_DIRT && b.exhibition.duration_min == 8 &&
          b.exhibition.difficulty == DIFF_HARD && b.vol_music == 0 && b.show_fps == 0,
          "valeurs relues differentes");
    CHECK(b.koth_best == 12 && b.tourney_wins == 3 && b.challenge_day == 9876 && b.challenge_done == 5 &&
          b.challenge_total == 300 && b.stadium == 2 && b.crowd == 2 && b.banner == 7 && b.match_music == 0 &&
          b.exhibition.weather == WEATHER_DUST && b.exhibition.modifiers == (MOD_SUDDEN | MOD_CRAZY_BALL),
          "options v6 relues differentes");
    /* v7 (6.0) : divisions et assistances */
    a.div_level = 4; a.div_played = 3; a.div_w = 2; a.div_d = 1; a.div_l = 0; a.div_pts = 7; a.div_gf = 9; a.div_ga = 4;
    a.div_best = 3; a.div_titles = 2; a.div_seasons = 300; a.div_club = 12; a.pass_assist = 2; a.shot_assist = 1;
    a.div_results = 1 | 1 << 2 | 2 << 4;
    n = options_serialize(&a, buf, sizeof buf);
    CHECK(options_deserialize(&b, buf, n) == 1 && b.div_level == 4 && b.div_played == 3 && b.div_pts == 7 &&
          b.div_w == 2 && b.div_d == 1 && b.div_gf == 9 && b.div_ga == 4 && b.div_best == 3 && b.div_titles == 2 &&
          b.div_seasons == 300 && b.div_club == 12 && b.pass_assist == 2 && b.shot_assist == 1 &&
          b.div_results == (1 | 1 << 2 | 2 << 4), "options v7 relues differentes");
    options_default(&b);
    CHECK(b.div_level == 10 && b.div_club == -1 && b.pass_assist == 0, "options v7 par defaut");
    /* v8 (7.0) : hors-jeu, statistiques, succes, recompenses, buteurs */
    a.exhibition.offside = 1;
    a.stat_matches = 70; a.stat_w = 40; a.stat_d = 10; a.stat_l = 20; a.stat_gf = 1234; a.stat_ga = 99;
    a.stat_best_win = 7; a.achievements = 0x1A5A5u; a.ball_style = 3; a.cup_wins = 4;
    for (int k = 0; k < SQUAD_SIZE; k++) { a.div_goals[k] = 300 + k; a.div_assists[k] = k * 3; }
    n = options_serialize(&a, buf, sizeof buf);
    CHECK(n > 0 && n <= OPTIONS_MAX_BYTES, "options v8 : taille %d", n);
    CHECK(options_deserialize(&b, buf, n) == 1 && b.exhibition.offside == 1 && b.stat_matches == 70 && b.stat_w == 40 &&
          b.stat_d == 10 && b.stat_l == 20 && b.stat_gf == 1234 && b.stat_ga == 99 && b.stat_best_win == 7 &&
          b.achievements == 0x1A5A5u && b.ball_style == 3 && b.cup_wins == 4 && b.div_goals[7] == 307 &&
          b.div_assists[5] == 15 && b.div_level == 4, "options v8 relues differentes");
    /* incoherence corrigee : plus de victoires que de matchs */
    a.stat_w = 500;
    n = options_serialize(&a, buf, sizeof buf);
    CHECK(options_deserialize(&b, buf, n) == 1 && b.stat_w == 0 && b.stat_l == b.stat_matches - b.stat_d,
          "options v8 : bilan corrige");
    {
        /* un fichier v7 (6.0) reste lisible : les ajouts v8 prennent leur valeur par defaut */
        unsigned char v7[OPTIONS_MAX_BYTES];
        const unsigned char *pl;
        unsigned int ver;
        n = options_serialize(&a, buf, sizeof buf);
        CHECK(blob_unpack(buf, n, 8, &ver, &pl) > 55, "options v8 : contenu");
        int m = blob_pack(v7, sizeof v7, 7, pl, 55);
        CHECK(options_deserialize(&b, v7, m) == 1 && b.div_level == 4 && b.exhibition.offside == 0 &&
              b.stat_matches == 0 && b.achievements == 0 && b.ball_style == 0, "options v7 lues en 7.0");
    }

    /* un octet corrompu doit etre detecte par le CRC */
    unsigned char bad[OPTIONS_MAX_BYTES];
    memcpy(bad, buf, n);
    bad[n - 1] ^= 0x40;
    CHECK(options_deserialize(&b, bad, n) == 0, "corruption non detectee");
    /* fichier tronque (coupure pendant l'ecriture) */
    CHECK(options_deserialize(&b, buf, n - 3) == 0, "fichier tronque accepte");
    /* mauvais en-tete */
    memcpy(bad, buf, n); bad[0] = 'X';
    CHECK(options_deserialize(&b, bad, n) == 0, "mauvais en-tete accepte");
    /* version future */
    memcpy(bad, buf, n); bad[4] = 99;
    CHECK(options_deserialize(&b, bad, n) == 0, "version future acceptee");
    /* valeurs hors limites avec CRC correct : corrigees */
    a.exhibition.team_size = 40; a.vol_master = 99;
    n = options_serialize(&a, buf, sizeof buf);
    CHECK(options_deserialize(&b, buf, n) == 1, "fichier avec valeurs hors limites");
    CHECK(b.exhibition.team_size == 5 && b.vol_master == 8, "valeurs hors limites non corrigees");
    CHECK(options_serialize(&a, buf, 4) == 0, "tampon trop petit");
}

/* Fichier ecrit par la version 0.03 (format 1, 9 octets) : doit rester lisible. */
static void test_options_v1(void)
{
    unsigned char pl[9] = { 3, 1, 5, 2, 1, 7, 4, 6, 0 };
    unsigned char buf[OPTIONS_MAX_BYTES];
    int n = blob_pack(buf, sizeof buf, 1, pl, 9);
    Options o;
    CHECK(options_deserialize(&o, buf, n) == 1, "options v1 refusees");
    CHECK(o.exhibition.team_size == 3 && o.exhibition.duration_min == 5 && o.vol_master == 7 &&
          o.exhibition.bounds == BOUNDS_WALLS && o.cam_distance == 2 && o.home_club == -1, "options v1 mal relues");
    Options a;
    options_default(&a);
    a.exhibition.bounds = BOUNDS_OUTS; a.cam_height = 4; a.control_preset = 1; a.home_club = 41; a.away_club = 3;
    n = options_serialize(&a, buf, sizeof buf);
    CHECK(options_deserialize(&o, buf, n) == 1 && o.exhibition.bounds == BOUNDS_OUTS && o.cam_height == 4 &&
          o.control_preset == 1 && o.home_club == 41 && o.away_club == 3, "options v3 mal relues");
    a.switch_mode = 2;
    n = options_serialize(&a, buf, sizeof buf);
    CHECK(options_deserialize(&o, buf, n) == 1 && o.switch_mode == 2, "mode de changement de joueur");
    /* fichier v2 (18 octets) : mode de changement par defaut (semi-assiste) */
    unsigned char pl2[18] = { 4, 0, 3, 1, 0, 8, 6, 8, 1, 1, 1, 2, 2, 2, 0, 1, 0, 0 };
    n = blob_pack(buf, sizeof buf, 2, pl2, 18);
    CHECK(options_deserialize(&o, buf, n) == 1 && o.switch_mode == 1 && o.exhibition.bounds == BOUNDS_OUTS,
          "options v2 mal relues");
    /* valeur hors limites corrigee */
    a.switch_mode = 9;
    n = options_serialize(&a, buf, sizeof buf);
    CHECK(options_deserialize(&o, buf, n) == 1 && o.switch_mode == 1, "mode hors limites non corrige");
    /* v4 : radar et ralenti ; un fichier v3 garde les valeurs par defaut */
    a.show_radar = 0; a.replays = 0;
    n = options_serialize(&a, buf, sizeof buf);
    CHECK(options_deserialize(&o, buf, n) == 1 && o.show_radar == 0 && o.replays == 0, "options v4 mal relues");
    unsigned char pl3[19] = { 4, 0, 3, 1, 0, 8, 6, 8, 1, 1, 1, 2, 2, 2, 0, 1, 0, 0, 2 };
    n = blob_pack(buf, sizeof buf, 3, pl3, 19);
    CHECK(options_deserialize(&o, buf, n) == 1 && o.switch_mode == 2 && o.show_radar == 1 && o.replays == 1,
          "options v3 mal relues en v4");
    /* v5 : presentation tele ; un fichier v4 la garde activee */
    a.tv = 0;
    n = options_serialize(&a, buf, sizeof buf);
    CHECK(options_deserialize(&o, buf, n) == 1 && o.tv == 0, "options v5 mal relues");
    unsigned char pl4[21] = { 4, 0, 3, 1, 0, 8, 6, 8, 1, 1, 1, 2, 2, 2, 0, 1, 0, 0, 2, 1, 0 };
    n = blob_pack(buf, sizeof buf, 4, pl4, 21);
    CHECK(options_deserialize(&o, buf, n) == 1 && o.replays == 0 && o.tv == 1, "options v4 mal relues en v5");
}

static void test_career_save(void)
{
    static ClubData db[DB_CLUBS];
    static Career c, d;
    static unsigned char buf[CAREER_MAX_BYTES];
    database_generate(db);
    career_new_team(&c, &db[2], 1, 1234);
    {
        MatchReport r;
        SimEvent ev[SIM_EVENTS];
        int nev;
        career_simulate_match(&c, &r, ev, &nev);
        career_play_week(&c, &r, NULL);
    }
    int n = career_serialize(&c, buf, sizeof buf);
    CHECK(n == CAREER_MAX_BYTES, "taille de carriere %d", n);
    CHECK(career_deserialize(&d, buf, n) == 1 && memcmp(&c, &d, sizeof c) == 0, "carriere relue differente");
    buf[100] ^= 1;
    CHECK(career_deserialize(&d, buf, n) == 0, "carriere corrompue acceptee");
    buf[100] ^= 1;
    CHECK(career_deserialize(&d, buf, n - 10) == 0, "carriere tronquee acceptee");
    /* valeur incoherente avec un CRC correct : refusee plutot que de planter */
    static Career bad;
    bad = c;
    bad.cs[3].division = 4;    /* une division a 9 clubs */
    n = career_serialize(&bad, buf, sizeof buf);
    CHECK(career_deserialize(&d, buf, n) == 0, "carriere incoherente acceptee");
    /* carriere de la version 2 (8.x, sans bloc ext) : relue telle quelle, bloc ext a zero (9.0) */
    {
        static unsigned char v2[CAREER_MAX_BYTES];
        static Career src;
        src = c;
        src.ext.ambition = 3; src.ext.bdo_best = 7;
        int vn = blob_pack(v2, sizeof v2, 2, &src, (int)offsetof(Career, ext));
        CHECK(career_deserialize(&d, v2, vn) == 1, "carriere v2 refusee");
        CHECK(memcmp(&d, &c, offsetof(Career, ext)) == 0, "carriere v2 mal relue");
        CHECK(d.ext.ambition == 0 && d.ext.bdo_best == 0, "bloc ext non remis a zero");
    }
    /* carriere de l'ancienne version (v1) : convertie a la lecture */
    {
        static unsigned char old[SAVE_HEADER_BYTES + 2984];
        static unsigned char pl[2984];
        memset(pl, 0, sizeof pl);
        pl[0] = 0; pl[1] = 2; pl[7] = 3;           /* equipe, niveau 2, saison 3 */
        memcpy(pl + 40, &db[5], sizeof db[5]);     /* club du joueur (apres l'en-tete de 40 octets) */
        int on = blob_pack(old, sizeof old, 1, pl, sizeof pl);
        CHECK(career_deserialize(&d, old, on) == 0, "une carriere v1 n'est pas une v2");
        CHECK(career_deserialize_legacy(&d, old, on) == 1, "carriere v1 convertie");
        CHECK(d.cs[d.club].division == 2 && d.season == 3, "niveau et saison repris (%d, %d)", d.cs[d.club].division, d.season);
        CHECK(strcmp(d.clubs[d.club].name, db[5].name) == 0, "club v1 repris");
    }

    static CustomClubs cc, ce;
    static unsigned char cb[CLUBS_MAX_BYTES];
    memset(&cc, 0, sizeof cc);
    cc.count = 2;
    cc.clubs[0] = db[5];
    cc.clubs[1] = db[9];
    cc.clubs[1].shirt_home = 200;   /* hors bornes : corrige */
    n = clubs_serialize(&cc, cb, sizeof cb);
    CHECK(clubs_deserialize(&ce, cb, n) == 1 && ce.count == 2, "clubs relus");
    CHECK(strcmp(ce.clubs[0].name, db[5].name) == 0 && ce.clubs[1].shirt_home < KIT_COLORS, "contenu des clubs");
}

static void test_synth(void)
{
    const int frames = SYNTH_RATE * 6;
    short *pcm = malloc(sizeof(short) * 2 * frames);
    synth_init(42);
    synth_set_volumes(10, 10, 10);
    synth_set_music(1);
    synth_set_crowd(0.6f);
    int peak = 0;
    long long energy_first = 0;
    for (int chunk = 0; chunk < frames / 1024; chunk++) {
        /* tous les sons, plusieurs fois et en meme temps (pire cas) */
        if (chunk % 10 == 0)
            for (int s = 0; s < SFX_COUNT; s++) synth_play((SfxId)s, 1.0f, (s % 3) - 1.0f);
        synth_render(pcm + chunk * 2048, 1024);
    }
    for (int i = 0; i < frames * 2; i++) {
        int v = abs(pcm[i]);
        if (v > peak) peak = v;
        if (i < SYNTH_RATE * 2) energy_first += v;
    }
    printf("  synthe : crete %d / 32767\n", peak);
    CHECK(peak > 3000, "le synthetiseur ne produit presque rien (crete %d)", peak);
    CHECK(energy_first > 0, "silence au debut");

    /* volume general a 0 : silence (apres le lissage du volume) */
    synth_set_volumes(0, 10, 10);
    for (int k = 0; k < 40; k++) synth_render(pcm, 1024);
    synth_render(pcm, 1024);
    int quiet = 0;
    for (int i = 0; i < 2048; i++) if (abs(pcm[i]) > quiet) quiet = abs(pcm[i]);
    CHECK(quiet < 50, "volume general a 0 mais crete %d", quiet);

    /* chants de tribune et musique de match (4.0) : sons audibles, seuls */
    synth_set_volumes(10, 10, 10);
    for (int k = 0; k < 80; k++) synth_render(pcm, 1024);
    synth_set_music(0);
    synth_set_crowd(0.0f);
    for (int k = 0; k < 400; k++) synth_render(pcm, 1024);      /* laisse retomber le public */
    static const SfxId chants[5] = { SFX_CHANT_CLAP, SFX_CHANT_SING, SFX_CHANT_DRUMS, SFX_CHANT_WHISTLES, SFX_CHANT_VICTORY };
    for (int kind = 0; kind < 6; kind++) {
        if (kind < 5) synth_play(chants[kind], 1.0f, 0.0f);
        else synth_set_music(2);
        int cpeak = 0;
        for (int k = 0; k < 90; k++) {
            synth_render(pcm, 1024);
            for (int i = 0; i < 2048; i++) if (abs(pcm[i]) > cpeak) cpeak = abs(pcm[i]);
        }
        CHECK(cpeak > 1500, "son de tribune %d inaudible (crete %d)", kind, cpeak);
        CHECK(cpeak < 32767, "son de tribune %d sature", kind);
        synth_set_music(0);
        for (int k = 0; k < 60; k++) synth_render(pcm, 1024);
    }

    /* file d'evenements pleine : ne doit pas planter ni bloquer */
    for (int k = 0; k < 500; k++) synth_play(SFX_KICK, 1.0f, 0.0f);
    synth_render(pcm, 1024);
    free(pcm);
}

int main(void)
{
    test_save_roundtrip();
    test_options_v1();
    test_career_save();
    test_synth();
    if (failures) { printf("%d echec(s)\n", failures); return 1; }
    printf("OK\n");
    return 0;
}
