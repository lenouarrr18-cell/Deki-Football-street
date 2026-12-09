/*
 * Apercu sur PC des modeles et des animations des joueurs (sans PSP ni emulateur).
 * Rasteriseur logiciel minimal : z-buffer, eclairage diffus, meme squelette et memes maillages
 * que le jeu. Produit une planche d'images PPM.
 * Compilation : cc -O2 -Isrc tools/preview.c src/anim.c src/mesh.c src/kit.c src/font.c src/font_data.c -lm -o build-tests/preview
 * Usage : build-tests/preview sortie.ppm [vue]   (vue 0 = trois-quarts, 1 = camera du jeu, 2 plongeon, 3 coiffures, 4 allures, 5 regard)
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "anim.h"
#include "mesh.h"
#include "config.h"
#include "kit.h"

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

static const unsigned int *cur_tex;   /* texture du maillot, NULL = couleur unie */
static float tuv[3][2];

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
            float cc[3] = { col[0], col[1], col[2] };
            if (cur_tex) {
                float u = w0 * tuv[0][0] + w1 * tuv[1][0] + w2 * tuv[2][0];
                float v = w0 * tuv[0][1] + w1 * tuv[1][1] + w2 * tuv[2][1];
                int tx = ((int)floorf(u * KIT_TEX) % KIT_TEX + KIT_TEX) % KIT_TEX;
                int ty = (int)fminf(KIT_TEX - 1, fmaxf(0.0f, v * KIT_TEX));
                unsigned int t = cur_tex[ty * KIT_TEX + tx];
                cc[0] = t & 255; cc[1] = (t >> 8) & 255; cc[2] = (t >> 16) & 255;
            }
            for (int k = 0; k < 3; k++) img[y][x][k] = (unsigned char)fminf(255.0f, cc[k] * l);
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
        { 255, 122, 0 },   /* accent des chaussures */
        { 232, 200, 112 }, /* seconde couleur de coiffure */
    };
    memcpy(c, tab[s], sizeof(float) * 3);
    if (keeper && (s == C_SHIRT || s == C_SOCK)) { c[0] = 40; c[1] = 60; c[2] = 160; }
}

static float root_x;

static unsigned int kit_pix[KIT_TEX * KIT_TEX];
static int kit_pattern = 1, kit_number = 10;

static void draw_torso_tex(const Mat4 *m)
{
    int count;
    const TNVtx *v = mesh_torso_tex(&count);
    cur_tex = kit_pix;
    for (int i = 2; i < count; i++) {
        V3 p[3]; float l[3];
        for (int k = 0; k < 3; k++) {
            const TNVtx *q = &v[i - 2 + k];
            float in[3] = { q->x, q->y, q->z }, out[3], nin[3] = { q->nx, q->ny, q->nz }, nout[3];
            mat_apply(m, in, out, 0);
            mat_apply(m, nin, nout, 1);
            p[k] = (V3){ out[0], out[1], out[2] };
            l[k] = shade_n((V3){ nout[0], nout[1], nout[2] }) / 255.0f;
            tuv[k][0] = q->u; tuv[k][1] = q->v;
        }
        /* evite l'etirement sur la couture (u qui saute de 1 a 0) */
        if (fabsf(tuv[0][0] - tuv[1][0]) > 0.5f || fabsf(tuv[1][0] - tuv[2][0]) > 0.5f) continue;
        static const float white[3] = { 255, 255, 255 };
        tri(p[0], p[1], p[2], l[0] * 255.0f, l[1] * 255.0f, l[2] * 255.0f, white);
    }
    cur_tex = NULL;
}

static void draw_player(const AnimInput *a, float face, int hair, int acc, int keeper)
{
    Skeleton sk;
    anim_skeleton(a, &sk);
    BodyPart parts[56];
    int n = mesh_body_parts(hair, acc, keeper, parts, 56);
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
        if (parts[i].mesh == M_TORSO) {
            kit_texture(kit_pix, keeper ? 0x283CA0 : 0x1EA032, keeper ? 0x141414 : 0xF5F5F5, keeper ? 0 : kit_pattern,
                        keeper ? 1 : kit_number);
            draw_torso_tex(&m);
            continue;
        }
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
    a.kick = a.tackle = a.skill = a.dive = a.acro = a.stumble = -1.0f;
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
        if (view == 3) {
            /* galerie des 16 coiffures (8.0), plan rapproche de trois quarts */
            camera((V3){ 0.9f, 1.75f, 1.35f }, (V3){ 0, 1.55f, 0 });
            ground();
            a.speed = 0.0f;
            a.time = 1.0f + (float)k * 0.37f;
            draw_player(&a, 0.35f, k, 0, 0);
            continue;
        }
        if (view == 4) {
            /* allures (9.0), vues de profil : marche, footing, course, sprint ; 4 instants de la foulee */
            static const float spd[4] = { 1.5f, 3.0f, 5.5f, 8.5f };
            camera((V3){ 3.6f, 1.2f, 0.4f }, (V3){ 0, 0.85f, 0 });
            ground();
            a.speed = spd[k / 4];
            a.phase = (float)(k % 4) * 1.5708f;
            draw_player(&a, 0.0f, 1, 0, 0);
            continue;
        }
        if (view == 5) {
            /* regard et reception (9.1) : tete qui suit le ballon de la droite vers la gauche du joueur
             * (2 premieres lignes, ballon au sol puis en l'air), puis montee de la posture de reception */
            camera((V3){ 0.0f, 1.6f, 3.4f }, (V3){ 0, 0.95f, 0 });
            ground();
            a.speed = 0.0f;
            a.look_w = 1.0f;
            if (k < 8) { a.look_yaw = -1.6f + (float)(k % 8) * (3.2f / 7.0f); a.look_pitch = k < 4 || k >= 8 ? 0.4f : -0.3f; }
            else if (k < 12) { a.look_yaw = 0.0f; a.look_pitch = 0.3f; a.receive = (float)(k - 8) / 3.0f; }
            else { a.speed = 5.0f; a.phase = (float)(k - 12) * 1.5708f; a.look_yaw = 1.2f; a.look_pitch = 0.1f; }
            draw_player(&a, 0.0f, 2, 0, 0);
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
