/*
 * Apercu sur PC des modeles et des animations des joueurs (sans PSP ni emulateur).
 * Rasteriseur logiciel minimal : z-buffer, eclairage diffus, meme squelette et memes maillages
 * que le jeu. Produit une planche d'images PPM.
 * Compilation : cc -O2 -Isrc tools/preview.c src/anim.c src/mesh.c -lm -o build-tests/preview
 * Usage : build-tests/preview sortie.ppm [vue]   (vue 0 = trois-quarts, 1 = camera du jeu)
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "anim.h"
#include "mesh.h"
#include "config.h"

#define PW 240
#define PH 240
#define COLS 4
#define ROWS 4
#define W (PW * COLS)
#define H (PH * ROWS)

static unsigned char img[H][W][3];
static float zbuf[H][W];

typedef struct { float x, y, z; } V3;
static V3 sub(V3 a, V3 b) { return (V3){ a.x - b.x, a.y - b.y, a.z - b.z }; }
static V3 cross(V3 a, V3 b) { return (V3){ a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
static float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static V3 norm(V3 a) { float l = sqrtf(dot(a, a)); return (V3){ a.x / l, a.y / l, a.z / l }; }

static V3 eye, fwd, right, up;
static int ox, oy;

static void camera(V3 e, V3 at)
{
    eye = e;
    fwd = norm(sub(at, e));
    right = norm(cross(fwd, (V3){ 0, 1, 0 }));
    up = cross(right, fwd);
}

/* projection : renvoie x, y ecran et profondeur */
static int project(V3 p, float *sx, float *sy, float *sz)
{
    V3 d = sub(p, eye);
    float z = dot(d, fwd);
    if (z < 0.1f) return 0;
    float f = PH * 0.5f / tanf(0.35f);
    *sx = ox + PW * 0.5f + dot(d, right) * f / z;
    *sy = oy + PH * 0.5f - dot(d, up) * f / z;
    *sz = z;
    return 1;
}

static void tri(V3 a, V3 b, V3 c, float la, float lb, float lc, const float col[3])
{
    float ax, ay, az, bx, by, bz, cx, cy, cz;
    if (!project(a, &ax, &ay, &az) || !project(b, &bx, &by, &bz) || !project(c, &cx, &cy, &cz)) return;
    float area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
    if (fabsf(area) < 1e-6f) return;
    int x0 = (int)fmaxf(ox, floorf(fminf(ax, fminf(bx, cx))));
    int x1 = (int)fminf(ox + PW - 1, ceilf(fmaxf(ax, fmaxf(bx, cx))));
    int y0 = (int)fmaxf(oy, floorf(fminf(ay, fminf(by, cy))));
    int y1 = (int)fminf(oy + PH - 1, ceilf(fmaxf(ay, fmaxf(by, cy))));
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            float px = x + 0.5f, py = y + 0.5f;
            float w0 = ((bx - px) * (cy - py) - (by - py) * (cx - px)) / area;
            float w1 = ((cx - px) * (ay - py) - (cy - py) * (ax - px)) / area;
            float w2 = 1.0f - w0 - w1;
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            float z = w0 * az + w1 * bz + w2 * cz;
            if (z >= zbuf[y][x]) continue;
            zbuf[y][x] = z;
            float l = w0 * la + w1 * lb + w2 * lc;
            for (int k = 0; k < 3; k++) img[y][x][k] = (unsigned char)fminf(255.0f, col[k] * l);
        }
}

static V3 light;

static float shade_n(V3 n) { return 0.42f + 0.68f * fmaxf(0.0f, dot(n, light)); }

static void draw_strip(const NVtx *v, int count, const Mat4 *m, const float col[3])
{
    for (int i = 2; i < count; i++) {
        V3 p[3], n[3];
        for (int k = 0; k < 3; k++) {
            const NVtx *q = &v[i - 2 + k];
            float in[3] = { q->x, q->y, q->z }, out[3], nin[3] = { q->nx, q->ny, q->nz }, nout[3];
            mat_apply(m, in, out, 0);
            mat_apply(m, nin, nout, 1);
            p[k] = (V3){ out[0], out[1], out[2] };
            n[k] = (V3){ nout[0], nout[1], nout[2] };
        }
        tri(p[0], p[1], p[2], shade_n(n[0]), shade_n(n[1]), shade_n(n[2]), col);
    }
}

static void color_of(ColorSlot s, int keeper, float c[3])
{
    static const float tab[][3] = {
        { 30, 160, 50 },   /* maillot */
        { 245, 245, 245 }, /* short */
        { 122, 78, 46 },   /* peau */
        { 20, 16, 14 },    /* cheveux */
        { 30, 160, 50 },   /* chaussettes */
        { 30, 30, 34 },    /* chaussures */
        { 15, 12, 10 },    /* yeux */
        { 250, 250, 250 }, /* blanc */
        { 200, 230, 40 },  /* gants */
        { 245, 245, 245 }, /* col */
        { 250, 200, 30 },  /* brassard */
    };
    memcpy(c, tab[s], sizeof(float) * 3);
    if (keeper && (s == C_SHIRT || s == C_SOCK)) { c[0] = 40; c[1] = 60; c[2] = 160; }
}

static float root_x;

static void draw_player(const AnimInput *a, float face, int hair, int acc, int keeper)
{
    Skeleton sk;
    anim_skeleton(a, &sk);
    BodyPart parts[40];
    int n = mesh_body_parts(hair, acc, keeper, parts, 40);
    Mat4 root, rt, tr;
    mat_rot_y(&rt, face);
    mat_translate(&tr, root_x, 0.0f, 0.0f);
    mat_mul(&root, &tr, &rt);
    for (int i = 0; i < n; i++) {
        Mat4 m;
        mat_mul(&m, &root, &sk.bone[parts[i].bone]);
        const Mesh *me = mesh_get(parts[i].mesh);
        float c[3];
        color_of(parts[i].color, keeper, c);
        draw_strip(me->v, me->count, &m, c);
    }
}

static void ground(void)
{
    for (int y = oy; y < oy + PH; y++)
        for (int x = ox; x < ox + PW; x++) {
            int t = (y - oy) * 255 / PH;
            img[y][x][0] = (unsigned char)(150 + t / 4); img[y][x][1] = (unsigned char)(110 + t / 6); img[y][x][2] = 80;
            zbuf[y][x] = 1e9f;
        }
    /* sol */
    float col[3] = { 176, 104, 58 };
    for (int i = -3; i < 3; i++)
        for (int j = -3; j < 3; j++) {
            V3 a = { i, 0, j }, b = { i + 1.0f, 0, j }, c = { i + 1.0f, 0, j + 1.0f }, d = { i, 0, j + 1.0f };
            float l = ((i + j) & 1) ? 0.95f : 1.0f;
            tri(a, b, c, l, l, l, col);
            tri(a, c, d, l, l, l, col);
        }
}

static AnimInput base(void)
{
    AnimInput a;
    memset(&a, 0, sizeof a);
    a.kick = a.tackle = a.skill = a.dive = -1.0f;
    a.celebrate = -1;
    a.time = 1.0f;
    return a;
}

int main(int argc, char **argv)
{
    const char *out = argc > 1 ? argv[1] : "preview.ppm";
    int view = argc > 2 ? atoi(argv[2]) : 0;
    mesh_build_all();
    printf("sommets des maillages : %d\n", mesh_vertex_total());
    light = norm((V3){ -0.4f, 1.0f, 0.6f });
    for (int k = 0; k < COLS * ROWS; k++) {
        ox = (k % COLS) * PW;
        oy = (k / COLS) * PH;
        if (view == 1) camera((V3){ 0, 7.5f, 10.0f }, (V3){ 0, 0.8f, 0 });
        else camera((V3){ 2.3f, 1.55f, 3.4f }, (V3){ 0, 0.85f, 0 });
        ground();
        AnimInput a = base();
        int keeper = 0, hair = k % 5, acc = k % 3;
        root_x = 0.0f;
        if (view == 2) {
            /* sequence de plongeon vue de face : haut (2 premieres lignes) puis ras du sol */
            static const float secs[8] = { 0.06f, 0.16f, 0.24f, 0.32f, 0.42f, 0.56f, 0.8f, 0.98f };
            float sec = secs[k % 8];
            camera((V3){ 0.0f, 1.3f, 5.2f }, (V3){ 0.9f, 0.75f, 0 });
            ground();
            a.keeper = 1; a.dive_side = 1.0f;
            a.dive = sec / DIVE_TIME;
            a.dive_height = k < 8 ? 1.0f : 0.0f;
            a.holding = (k % 8) >= 5 && k >= 8;
            float t1 = fminf(sec, DIVE_LAND) - DIVE_PUSH;
            root_x = t1 > 0.0f ? t1 * 4.5f : 0.0f;
            draw_player(&a, 0.0f, 2, 0, 1);
            continue;
        }
        float face = view == 1 ? 1.5708f : 0.0f;
        switch (k) {
        case 0: case 1: case 2: case 3: a.speed = 6.0f; a.phase = k * 1.5708f; break;
        case 4: a.speed = 0.0f; break;
        case 5: a.kick = 0.3f; break;
        case 6: a.kick = 0.5f; break;
        case 7: a.kick = 0.75f; break;
        case 8: a.tackle = 0.6f; break;
        case 9: a.skill = 0.25f; break;
        case 10: a.shielding = 1; break;
        case 11: keeper = 1; a.keeper = 1; break;
        case 12: keeper = 1; a.keeper = 1; a.dive = 0.55f; a.dive_side = 1.0f; break;
        case 13: keeper = 1; a.keeper = 1; a.holding = 1; break;
        case 14: a.celebrate = 0; a.celebrate_t = 0.2f; break;
        case 15: a.celebrate = 2; a.celebrate_t = 1.0f; break;
        }
        draw_player(&a, face, hair, acc, keeper);
    }
    FILE *f = fopen(out, "wb");
    if (!f) return 1;
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    fwrite(img, 1, sizeof img, f);
    fclose(f);
    return 0;
}
