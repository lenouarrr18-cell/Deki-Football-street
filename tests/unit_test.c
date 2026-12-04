/*
 * Tests hors PSP : format de sauvegarde des options et synthetiseur sonore.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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
    int n = options_serialize(&a, buf, sizeof buf);
    CHECK(n > 0, "serialisation");
    memset(&b, 0, sizeof b);
    CHECK(options_deserialize(&b, buf, n) == 1, "relecture d'un fichier valide");
    CHECK(b.exhibition.team_size == 3 && b.exhibition.goal_type == GOAL_SMALL &&
          b.exhibition.surface == SURFACE_DIRT && b.exhibition.duration_min == 8 &&
          b.exhibition.difficulty == DIFF_HARD && b.vol_music == 0 && b.show_fps == 0,
          "valeurs relues differentes");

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

    /* file d'evenements pleine : ne doit pas planter ni bloquer */
    for (int k = 0; k < 500; k++) synth_play(SFX_KICK, 1.0f, 0.0f);
    synth_render(pcm, 1024);
    free(pcm);
}

int main(void)
{
    test_save_roundtrip();
    test_synth();
    if (failures) { printf("%d echec(s)\n", failures); return 1; }
    printf("OK\n");
    return 0;
}
