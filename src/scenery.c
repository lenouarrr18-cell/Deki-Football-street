/* Textures du decor (voir scenery.h). */
#include <math.h>
#include <string.h>
#include "scenery.h"
#include "font.h"

static unsigned int px_rgb(int r, int g, int b)
{
    r = r < 0 ? 0 : r > 255 ? 255 : r;
    g = g < 0 ? 0 : g > 255 ? 255 : g;
    b = b < 0 ? 0 : b > 255 ? 255 : b;
    return 0xFF000000u | ((unsigned)b << 16) | ((unsigned)g << 8) | (unsigned)r;
}

static unsigned int hash(unsigned int x)
{
    x ^= x >> 16; x *= 0x7feb352du;
    x ^= x >> 15; x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

static float rnd2(int x, int y, unsigned int seed) { return (hash((unsigned)x * 73856093u ^ (unsigned)y * 19349663u ^ seed) & 0xFFFF) / 65535.0f; }

/* bruit de valeur periodique (periode p cases) : la texture se repete sans couture */
static float vnoise(float x, float y, int p, unsigned int seed)
{
    int x0 = (int)floorf(x), y0 = (int)floorf(y);
    float fx = x - x0, fy = y - y0;
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    int xa = ((x0 % p) + p) % p, xb = (xa + 1) % p, ya = ((y0 % p) + p) % p, yb = (ya + 1) % p;
    float a = rnd2(xa, ya, seed), b = rnd2(xb, ya, seed), c = rnd2(xa, yb, seed), d = rnd2(xb, yb, seed);
    return (a * (1 - fx) + b * fx) * (1 - fy) + (c * (1 - fx) + d * fx) * fy;
}

static float fbm(int x, int y, int base, unsigned int seed)
{
    float s = 0, amp = 0.5f, tot = 0;
    for (int o = 0; o < 4; o++) {
        int p = base << o;
        s += amp * vnoise(x * p / (float)GROUND_TEX, y * p / (float)GROUND_TEX, p, seed + (unsigned)o * 101u);
        tot += amp;
        amp *= 0.5f;
    }
    return s / tot;
}

void scenery_ground(unsigned int *out, int surface)
{
    for (int y = 0; y < GROUND_TEX; y++)
        for (int x = 0; x < GROUND_TEX; x++) {
            float n = fbm(x, y, 4, 11u + (unsigned)surface * 977u);
            float fine = rnd2(x, y, 5u + (unsigned)surface);
            float v;
            float tint_r = 0, tint_b = 0;
            switch (surface) {
            case 0: {   /* beton : taches, gravillons, fissures */
                v = 208 + (n - 0.5f) * 44 + (fine - 0.5f) * 26;
                if (fine > 0.985f) v -= 60;
                float crack = fabsf(fbm(x, y, 2, 999u) - 0.5f);
                if (crack < 0.008f) v -= 22;
                break;
            }
            case 1: {   /* laterite : grain, cailloux clairs, zones plus sombres */
                v = 210 + (n - 0.5f) * 80 + (fine - 0.5f) * 40;
                if (fine > 0.97f) { v += 40; tint_b = 10; }
                if (fine < 0.03f) v -= 45;
                break;
            }
            case 2: {   /* synthetique : brins verticaux */
                float blade = rnd2(x, y / 3, 77u);
                v = 212 + (n - 0.5f) * 36 + (blade - 0.5f) * 50;
                break;
            }
            default: {  /* terrain peint : lisse, use par endroits */
                v = 222 + (n - 0.5f) * 30 + (fine - 0.5f) * 12;
                float wear = fminf(1.0f, fmaxf(0.0f, (n - 0.58f) * 6.0f));   /* usure douce */
                v += wear * 12; tint_r = wear * 6;
                break;
            }
            }
            out[y * GROUND_TEX + x] = px_rgb((int)(v + tint_r), (int)v, (int)(v + tint_b));
        }
}

/* ---------- texte dans une texture ---------- */

static int font_alpha(const FontFace *f, int x, int y)
{
    if (x < 0 || y < 0 || x >= f->tex_w || y >= f->tex_h) return 0;
    unsigned char b = f->tex[(y * f->tex_w + x) / 2];
    return ((x & 1) ? (b >> 4) : (b & 15)) * 17;
}

static float text_width(const FontFace *f, const char *s)
{
    float w = 0;
    while (*s) w += f->glyphs[font_index(font_next_cp(&s))].adv4 * 0.25f;
    return w;
}

static void blend(unsigned int *p, unsigned int color, int a)
{
    unsigned int d = *p, o = 0xFF000000u;
    for (int k = 0; k < 3; k++) {
        int s = (color >> (k * 8)) & 255, t = (d >> (k * 8)) & 255;
        o |= (unsigned)((s * a + t * (255 - a)) / 255) << (k * 8);
    }
    *p = o;
}

/* texte centre en (cx, cy) dans le rectangle [x0, x0 + w[ x [y0, y0 + h[ du tampon (largeur stride),
 * hauteur des majuscules cap pixels (reduite si le texte depasse) */
static void stamp_text(unsigned int *buf, int stride, int x0, int y0, int w, int h, float cap, unsigned int color,
                       const char *s)
{
    const FontFace *f = &font_large;
    float k = cap / f->cap;
    float tw = text_width(f, s) * k;
    if (tw > w - 8) { k *= (w - 8) / tw; tw = w - 8.0f; }
    float ox = x0 + (w - tw) * 0.5f, base = y0 + (h + f->cap * k) * 0.5f;
    const char *p = s;
    while (*p) {
        const FontGlyph *g = &f->glyphs[font_index(font_next_cp(&p))];
        float gx = ox + g->ox * k, gy = base + g->oy * k;
        int ix0 = (int)floorf(gx), iy0 = (int)floorf(gy), ix1 = (int)ceilf(gx + g->w * k), iy1 = (int)ceilf(gy + g->h * k);
        for (int y = iy0; y < iy1; y++)
            for (int x = ix0; x < ix1; x++) {
                if (x < x0 || x >= x0 + w || y < y0 || y >= y0 + h) continue;
                /* moyenne de 2 x 2 echantillons : texte lisse meme reduit */
                int a = 0;
                for (int sy = 0; sy < 2; sy++)
                    for (int sx = 0; sx < 2; sx++) {
                        float u = (x + 0.25f + sx * 0.5f - gx) / k, v = (y + 0.25f + sy * 0.5f - gy) / k;
                        if (u >= 0 && v >= 0 && u < g->w && v < g->h) a += font_alpha(f, g->x + (int)u, g->y + (int)v);
                    }
                a /= 4;
                if (a > 0) blend(&buf[y * stride + x], color, a);
            }
        ox += g->adv4 * 0.25f * k;
    }
}

/* marques imaginaires du quartier */
typedef struct { const char *name; unsigned int bg0, bg1, ink, stripe; } Ad;

void scenery_ads(unsigned int *out)
{
    static const Ad ads[AD_COUNT] = {
        { "DEKI",              0xFF1C1C1C, 0xFF000000, 0xFF28C8FF, 0xFF28C8FF },
        { "BISSAP COLA",       0xFF2A1AB0, 0xFF140A60, 0xFFFFFFFF, 0xFF30D0FF },
        { "TAXI BROUSSE",      0xFF20D0FF, 0xFF0090D0, 0xFF101010, 0xFF101010 },
        { "RADIO KORA FM",     0xFF7A3A10, 0xFF401C06, 0xFFFFFFFF, 0xFF00B4FF },
        { "MAQUIS CHEZ TANTI", 0xFF2E8A2E, 0xFF145014, 0xFFFFFFFF, 0xFF30E0FF },
        { "SOLEIL MOBILE",     0xFF00A0FF, 0xFF0060E0, 0xFFFFFFFF, 0xFF20FFFF },
        { "ATTIEKE EXPRESS",   0xFFF2F2F2, 0xFFC8C8C8, 0xFF1A60E0, 0xFF1A60E0 },
        { "BAOBAB SPORT",      0xFF805020, 0xFF402810, 0xFF40E8FF, 0xFFFFFFFF },
    };
    for (int a = 0; a < AD_COUNT; a++) {
        unsigned int *b = out + a * AD_W * AD_H;
        const Ad *d = &ads[a];
        for (int y = 0; y < AD_H; y++)
            for (int x = 0; x < AD_W; x++) {
                float t = (float)y / (AD_H - 1);
                unsigned int c = 0xFF000000u;
                for (int k = 0; k < 3; k++) {
                    float v0 = (d->bg0 >> (k * 8)) & 255, v1 = (d->bg1 >> (k * 8)) & 255;
                    c |= (unsigned)(v0 + (v1 - v0) * t) << (k * 8);
                }
                if (y < 2 || y >= AD_H - 2) c = 0xFF101010;                  /* cadre du panneau */
                else if (y == 2 || y == AD_H - 3) c = d->stripe;             /* liseré */
                b[y * AD_W + x] = c;
            }
        /* motif oblique discret a gauche */
        for (int y = 3; y < AD_H - 3; y++)
            for (int x = 0; x < 14; x++)
                if (((x + y) / 4) % 2 == 0) blend(&b[y * AD_W + x], d->stripe, 70);
        stamp_text(b, AD_W, 14, 3, AD_W - 18, AD_H - 6, 15.0f, d->ink, d->name);
    }
}

void scenery_crowd(unsigned int *out, unsigned int seed)
{
    static const unsigned int shirts[10] = {
        0xFF2A3AE0, 0xFF30C8F8, 0xFF3CA040, 0xFFF0F0F0, 0xFFC85A28, 0xFF1A1A1A, 0xFF8030C0, 0xFF20A0F0,
        0xFF6060E8, 0xFF40C0A0
    };
    static const unsigned int skins[4] = { 0xFF1E3C5A, 0xFF2A4E78, 0xFF3A6496, 0xFF1A2E44 };
    /* gradins de beton */
    for (int y = 0; y < CROWD_H; y++)
        for (int x = 0; x < CROWD_W; x++) {
            int row = y % 16;
            int v = row >= 11 ? 150 - (row - 11) * 12 : 56 + row * 2;     /* dossier clair des sieges */
            out[y * CROWD_W + x] = px_rgb(v, v, v + 6);
        }
    /* quatre rangees de spectateurs decalees */
    for (int r = 0; r < 4; r++)
        for (int s = 0; s < CROWD_W / 5; s++) {
            unsigned int h = hash(seed + (unsigned)(r * 97 + s * 13));
            if ((h & 7) == 0) continue;                                 /* place vide */
            int x = s * 5 + (r & 1) * 2 + (int)((h >> 3) & 1);
            int top = r * 16 + 3 + (int)((h >> 5) & 1);
            unsigned int shirt = shirts[(h >> 8) % 10], skin = skins[(h >> 12) & 3];
            for (int j = 0; j < 5; j++)
                for (int i = 0; i < 4; i++) {
                    int px = (x + i) % CROWD_W, py = top + 3 + j;
                    if (py < CROWD_H) out[py * CROWD_W + px] = shirt;
                }
            for (int j = 0; j < 3; j++)
                for (int i = 1; i < 3; i++) {
                    int px = (x + i) % CROWD_W, py = top + j;
                    out[py * CROWD_W + px] = skin;
                }
            if (((h >> 16) & 15) == 0) {                                /* bras leve / echarpe */
                for (int j = 0; j < 4; j++) out[(top - 1 + j) * CROWD_W + (x + 4) % CROWD_W] = shirts[(h >> 20) % 10];
            }
        }
}

void scenery_facade(unsigned int *out)
{
    for (int y = 0; y < FACADE_TEX; y++)
        for (int x = 0; x < FACADE_TEX; x++) {
            int lx = x % 16, ly = y % 16;
            int v = 236 + (int)((rnd2(x, y, 3u) - 0.5f) * 16);
            int win = lx >= 3 && lx < 13 && ly >= 3 && ly < 12;
            int frame = win && (lx == 3 || lx == 12 || ly == 3 || ly == 11 || lx == 8);
            int sill = ly == 12 && lx >= 2 && lx < 14;
            if (frame) v = 250;
            else if (win) {
                int lit = (x / 16 + y / 16) % 3 == 0;
                v = lit ? 200 : 70 + ly * 3;
            } else if (sill) v = 255;
            else if (ly == 15) v = 190;                                 /* separation d'etage */
            out[y * FACADE_TEX + x] = px_rgb(v, v, v);
        }
}
