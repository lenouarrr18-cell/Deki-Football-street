/* Textures de maillot : motif, numeros, ecusson, grain du tissu (voir kit.h). */
#include <math.h>
#include <stdio.h>
#include "kit.h"
#include "font.h"
#include "data.h"

static void rgb_of(uint32_t c, float o[3]) { o[0] = (c >> 16) & 255; o[1] = (c >> 8) & 255; o[2] = c & 255; }

static float luma(uint32_t c)
{
    float o[3];
    rgb_of(c, o);
    return 0.299f * o[0] + 0.587f * o[1] + 0.114f * o[2];
}

uint32_t kit_number_color(uint32_t shirt, uint32_t second)
{
    if (fabsf(luma(shirt) - luma(second)) > 70.0f) return second;
    return luma(shirt) > 140.0f ? 0x141414 : 0xF5F5F5;
}

uint32_t kit_boot_accent(int number, int skin, int hair)
{
    static const uint32_t accents[6] = { 0xF5F5F5, 0xFF7A00, 0xB4FF00, 0x00C8FF, 0xFF3C8C, 0xFFC800 };
    return accents[(number * 7 + skin * 3 + hair) % 6];
}

/* Le motif choisit la couleur secondaire (1) ou principale (0) d'un pixel. */
static int pattern_at(int pattern, int x, int y)
{
    switch (pattern % KIT_PATTERNS) {
    case 1: return (x / 8) & 1;                                     /* rayures */
    case 2: return (y / 10) & 1;                                    /* cerceaux */
    case 3: {                                                       /* echarpe, sur la poitrine */
        if (x < 32) return 0;
        float d = (float)(x - 32) - (float)y * 0.62f - 4.0f;
        return d > -5.0f && d < 5.0f;
    }
    case 4: return x >= 16 && x < 48;                               /* moities */
    case 5: return x % 6 == 0;                                      /* fines rayures */
    case 6: {                                                       /* chevron sur la poitrine (7.0) */
        if (x < 32) return 0;
        int dx = x - 48;
        int v = 14 + (int)((float)(dx < 0 ? -dx : dx) * 0.6f);
        return y >= v && y < v + 5;
    }
    case 7: return ((x / 8) + (y / 8)) & 1;                         /* damier */
    case 8: return y < 8;                                           /* epaules contrastees */
    default: return 0;
    }
}

static int font_alpha(const FontFace *f, int x, int y)
{
    if (x < 0 || y < 0 || x >= f->tex_w || y >= f->tex_h) return 0;
    unsigned char b = f->tex[(y * f->tex_w + x) / 2];
    return ((x & 1) ? (b >> 4) : (b & 15)) * 17;
}

/* Ecrit un nombre centre en (cx, top) dans un calque d'alpha ; x boucle autour du buste. */
static void stamp_number(unsigned char *alpha, const FontFace *f, int number, int cx, int top)
{
    char buf[4];
    snprintf(buf, sizeof buf, "%d", number % 100);
    int adv4 = 0;   /* largeur a la taille d'origine de la police */
    for (const char *p = buf; *p;) adv4 += f->glyphs[font_index(font_next_cp(&p))].adv4;
    float x = (float)cx - adv4 / 8.0f;
    const char *s = buf;
    while (*s) {
        const FontGlyph *g = &f->glyphs[font_index(font_next_cp(&s))];
        int gx = (int)(x + g->ox), gy = top + f->cap + g->oy;
        for (int j = 0; j < g->h; j++)
            for (int i = 0; i < g->w; i++) {
                int a = font_alpha(f, g->x + i, g->y + j);
                int px = ((gx + i) % KIT_TEX + KIT_TEX) % KIT_TEX, py = gy + j;
                if (a > 0 && py >= 0 && py < KIT_TEX && a > alpha[py * KIT_TEX + px]) alpha[py * KIT_TEX + px] = (unsigned char)a;
            }
        x += g->adv4 * 0.25f;
    }
}

void kit_texture(unsigned int *out, uint32_t shirt, uint32_t second, int pattern, int number)
{
    float c0[3], c1[3], cn[3];
    rgb_of(shirt, c0);
    rgb_of(second, c1);
    rgb_of(kit_number_color(shirt, second), cn);
    static unsigned char num[KIT_TEX * KIT_TEX];
    for (int i = 0; i < KIT_TEX * KIT_TEX; i++) num[i] = 0;
    if (number > 0) {
        stamp_number(num, &font_large, number, 16, 13);   /* dos */
        stamp_number(num, &font_small, number, 55, 12);   /* poitrine, cote droit */
    }
    unsigned int seed = 12345u;
    for (int y = 0; y < KIT_TEX; y++)
        for (int x = 0; x < KIT_TEX; x++) {
            const float *c = pattern_at(pattern, x, y) ? c1 : c0;
            /* 7.0 : passepoil sur les cotes et bas du maillot dans la couleur secondaire */
            if (pattern % KIT_PATTERNS != 4 && y > 12 && (x == 0 || x == 63 || x == 31 || x == 32)) c = c1;
            if (y >= KIT_TEX - 2) c = c1;
            /* tissu : leger grain, epaules un peu plus claires, cotes plus sombres */
            seed = seed * 1103515245u + 12345u;
            float grain = 0.96f + 0.06f * (float)((seed >> 16) & 255) / 255.0f;
            float side = 1.0f - 0.10f * powf(fabsf(cosf((float)x / KIT_TEX * 6.2832f)), 3.0f);
            float shade = grain * side * (1.06f - 0.12f * (float)y / KIT_TEX);
            float o[3];
            for (int k = 0; k < 3; k++) o[k] = c[k] * shade;
            /* ecusson du club sur la poitrine, cote gauche */
            int dx = x - 41, dy = y - 15;
            if (dx * dx + dy * dy <= 9) for (int k = 0; k < 3; k++) o[k] = c1[k];
            if (dx * dx + dy * dy <= 2) for (int k = 0; k < 3; k++) o[k] = c0[k];
            /* numeros avec un contour sombre pour la lisibilite */
            float a = num[y * KIT_TEX + x] / 255.0f;
            if (a > 0.0f) for (int k = 0; k < 3; k++) o[k] = o[k] * (1.0f - a) + cn[k] * a;
            unsigned int r = (unsigned int)fminf(255.0f, o[0]), g = (unsigned int)fminf(255.0f, o[1]),
                         b = (unsigned int)fminf(255.0f, o[2]);
            out[y * KIT_TEX + x] = 0xFF000000u | (b << 16) | (g << 8) | r;
        }
}
