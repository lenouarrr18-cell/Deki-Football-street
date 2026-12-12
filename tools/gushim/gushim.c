/*
 * Emulation logicielle du sous-ensemble de la libgu utilise par src/render.c.
 * But : compiler le vrai moteur de rendu sur PC et en tirer des captures fideles (scripts/scene-preview.sh),
 * puisque PPSSPP n'est pas disponible dans l'environnement de developpement.
 * Couvre : matrices gum, sommets 2D/3D (texture, couleur, normale, position), triangles / bandes /
 * eventails / lignes / sprites, eclairage directionnel, textures 8888 et T4 + palette, filtre bilineaire,
 * melange alpha, test de profondeur, decoupage contre le plan proche.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pspkernel.h"
#include "pspdisplay.h"
#include "pspgu.h"
#include "pspgum.h"

#define W 480
#define H 272

static unsigned int fb[H][W];
static float zb[H][W];
static unsigned char arena[4 << 20];
static int arena_used;

static int enabled[16];
static unsigned int cur_color = 0xFFFFFFFF, clear_color, ambient = 0xFF000000;
static int color_material, shade_model;
static struct { float d[3]; unsigned int col; } lights[4];
static int tex_psm, tex_func, tex_tcc, tex_filter, tex_wrap_u, tex_wrap_v;
static int tex_w = 1, tex_h = 1, tex_tbw = 1;
static const void *tex_ptr;
static float tex_su = 1, tex_sv = 1, tex_ou, tex_ov;
static const unsigned int *clut;
static unsigned int clut_mask = 0xFF;

static int depth_func = 7, depth_mask;          /* GU_GEQUAL par defaut ; masque 1 = pas d'ecriture */
static float fog_near = 1e9f, fog_far = 2e9f;
static unsigned int fog_color;
static int blend_src = 2, blend_dst = 3;
static unsigned int blend_sfix, blend_dfix;

static float mats[4][16];
static int mat_mode;

/* ---------- matrices (colonnes) ---------- */

static void mident(float *m) { memset(m, 0, 64); m[0] = m[5] = m[10] = m[15] = 1.0f; }

static void mmul(float *o, const float *a, const float *b)
{
    float r[16];
    for (int c = 0; c < 4; c++)
        for (int rr = 0; rr < 4; rr++) {
            float s = 0;
            for (int k = 0; k < 4; k++) s += a[k * 4 + rr] * b[c * 4 + k];
            r[c * 4 + rr] = s;
        }
    memcpy(o, r, 64);
}

static void post(const float *t) { mmul(mats[mat_mode], mats[mat_mode], t); }

void sceGumMatrixMode(int mode) { mat_mode = mode & 3; }
void sceGumLoadIdentity(void) { mident(mats[mat_mode]); }
void sceGumLoadMatrix(const ScePspFMatrix4 *m) { memcpy(mats[mat_mode], m, 64); }

void sceGumTranslate(const ScePspFVector3 *v)
{
    float t[16]; mident(t); t[12] = v->x; t[13] = v->y; t[14] = v->z; post(t);
}

void sceGumScale(const ScePspFVector3 *v)
{
    float t[16]; mident(t); t[0] = v->x; t[5] = v->y; t[10] = v->z; post(t);
}

void sceGumRotateY(float a)
{
    float t[16]; mident(t);
    float c = cosf(a), s = sinf(a);
    t[0] = c; t[2] = -s; t[8] = s; t[10] = c;
    post(t);
}

void sceGumPerspective(float fovy, float aspect, float n, float f)
{
    float t[16]; memset(t, 0, 64);
    float ct = 1.0f / tanf(fovy * GU_PI / 360.0f);
    t[0] = ct / aspect; t[5] = ct;
    t[10] = (f + n) / (n - f); t[11] = -1.0f;
    t[14] = 2.0f * f * n / (n - f);
    post(t);
}

void sceGumLookAt(ScePspFVector3 *eye, ScePspFVector3 *c, ScePspFVector3 *up)
{
    float fx = c->x - eye->x, fy = c->y - eye->y, fz = c->z - eye->z;
    float l = sqrtf(fx * fx + fy * fy + fz * fz); fx /= l; fy /= l; fz /= l;
    float sx = fy * up->z - fz * up->y, sy = fz * up->x - fx * up->z, sz = fx * up->y - fy * up->x;
    l = sqrtf(sx * sx + sy * sy + sz * sz); sx /= l; sy /= l; sz /= l;
    float ux = sy * fz - sz * fy, uy = sz * fx - sx * fz, uz = sx * fy - sy * fx;
    float t[16]; mident(t);
    t[0] = sx; t[4] = sy; t[8] = sz;
    t[1] = ux; t[5] = uy; t[9] = uz;
    t[2] = -fx; t[6] = -fy; t[10] = -fz;
    t[12] = -(sx * eye->x + sy * eye->y + sz * eye->z);
    t[13] = -(ux * eye->x + uy * eye->y + uz * eye->z);
    t[14] = (fx * eye->x + fy * eye->y + fz * eye->z);
    post(t);
}

/* ---------- etat ---------- */

void sceKernelDcacheWritebackAll(void) {}
void sceKernelDcacheWritebackRange(const void *p, unsigned int s) { (void)p; (void)s; }
int sceDisplayWaitVblankStart(void) { return 0; }
static float bones[8][16];
void sceGuBoneMatrix(unsigned int index, const ScePspFMatrix4 *m) { if (index < 8) memcpy(bones[index], m, 64); }
void sceGuInit(void) {}
void sceGuTerm(void) {}
void sceGuStart(int cid, void *list) { (void)cid; (void)list; arena_used = 0; }
static int arena_peak;
int sceGuFinish(void) { if (arena_used > arena_peak) arena_peak = arena_used; return 0; }
/* pic de memoire de liste d'affichage par image (sceGuGetMemory), pour verifier le budget PSP */
int gushim_list_peak(void) { return arena_peak; }
int sceGuSync(int a, int b) { (void)a; (void)b; return 0; }
void *sceGuSwapBuffers(void) { return 0; }
int sceGuDisplay(int s) { (void)s; return 0; }
void sceGuDrawBuffer(int a, void *b, int c) { (void)a; (void)b; (void)c; }
void sceGuDispBuffer(int a, int b, void *c, int d) { (void)a; (void)b; (void)c; (void)d; }
void sceGuDepthBuffer(void *a, int b) { (void)a; (void)b; }
void sceGuOffset(unsigned int a, unsigned int b) { (void)a; (void)b; }
void sceGuViewport(int a, int b, int c, int d) { (void)a; (void)b; (void)c; (void)d; }
void sceGuDepthRange(int a, int b) { (void)a; (void)b; }
void sceGuScissor(int a, int b, int c, int d) { (void)a; (void)b; (void)c; (void)d; }
void sceGuDepthFunc(int f) { depth_func = f; }
void sceGuDepthMask(int m) { depth_mask = m; }
void sceGuFog(float n, float f, unsigned int c) { fog_near = n; fog_far = f; fog_color = c; }
void sceGuShadeModel(int m) { shade_model = m; }
void sceGuBlendFunc(int a, int b, int c, unsigned int d, unsigned int e)
{
    (void)a; blend_src = b; blend_dst = c; blend_sfix = d; blend_dfix = e;
}
void sceGuEnable(int s) { if (s >= 0 && s < 16) enabled[s] = 1; }
void sceGuDisable(int s) { if (s >= 0 && s < 16) enabled[s] = 0; }
void sceGuColor(unsigned int c) { cur_color = c; }
void sceGuColorMaterial(int c) { color_material = c; }
void sceGuAmbient(unsigned int c) { ambient = c; }
void sceGuLight(int l, int t, int c, const ScePspFVector3 *p)
{
    (void)t; (void)c;
    float n = sqrtf(p->x * p->x + p->y * p->y + p->z * p->z);
    lights[l].d[0] = p->x / n; lights[l].d[1] = p->y / n; lights[l].d[2] = p->z / n;
}
void sceGuLightColor(int l, int comp, unsigned int c) { (void)comp; lights[l].col = c; }
void sceGuClearColor(unsigned int c) { clear_color = c; }
void sceGuClearDepth(unsigned int d) { (void)d; }
void sceGuClear(int flags)
{
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            if (flags & GU_COLOR_BUFFER_BIT) fb[y][x] = clear_color | 0xFF000000u;
            if (flags & GU_DEPTH_BUFFER_BIT) zb[y][x] = 1e30f;
        }
}
void sceGuTexMode(int psm, int a, int b, int c) { (void)a; (void)b; (void)c; tex_psm = psm; }
void sceGuTexFunc(int f, int tcc) { tex_func = f; tex_tcc = tcc; }
void sceGuTexFilter(int mn, int mg) { (void)mn; tex_filter = mg; }
void sceGuTexWrap(int u, int v) { tex_wrap_u = u; tex_wrap_v = v; }
void sceGuTexScale(float u, float v) { tex_su = u; tex_sv = v; }
void sceGuTexOffset(float u, float v) { tex_ou = u; tex_ov = v; }
void sceGuTexImage(int mip, int w, int h, int tbw, const void *p)
{
    (void)mip; tex_w = w; tex_h = h; tex_tbw = tbw; tex_ptr = p;
}
void sceGuClutMode(unsigned int cpsm, unsigned int shift, unsigned int mask, unsigned int a3)
{
    (void)cpsm; (void)shift; (void)a3; clut_mask = mask;
}
void sceGuClutLoad(int n, const void *p) { (void)n; clut = (const unsigned int *)p; }

void *sceGuGetMemory(int size)
{
    size = (size + 15) & ~15;
    if (arena_used + size > (int)sizeof arena) arena_used = 0;
    void *p = arena + arena_used;
    arena_used += size;
    return p;
}

const unsigned int *gushim_framebuffer(void) { return &fb[0][0]; }

int gushim_save_ppm(const char *path)
{
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            unsigned int c = fb[y][x];
            unsigned char px[3] = { (unsigned char)(c & 255), (unsigned char)((c >> 8) & 255), (unsigned char)((c >> 16) & 255) };
            fwrite(px, 1, 3, f);
        }
    fclose(f);
    return 1;
}

/* ---------- textures ---------- */

static void texel(int x, int y, float out[4])
{
    if (tex_wrap_u == GU_REPEAT) x = ((x % tex_w) + tex_w) % tex_w;
    else x = x < 0 ? 0 : x >= tex_w ? tex_w - 1 : x;
    if (tex_wrap_v == GU_REPEAT) y = ((y % tex_h) + tex_h) % tex_h;
    else y = y < 0 ? 0 : y >= tex_h ? tex_h - 1 : y;
    unsigned int c;
    if (tex_psm == GU_PSM_T4) {
        const unsigned char *p = (const unsigned char *)tex_ptr;
        int i = y * tex_tbw + x;
        int idx = (p[i >> 1] >> ((i & 1) * 4)) & 15;
        c = clut ? clut[idx & clut_mask] : 0xFFFFFFFF;
    } else if (tex_psm == GU_PSM_5650) {
        unsigned int t = ((const unsigned short *)tex_ptr)[y * tex_tbw + x];
        unsigned int r = (t & 31) * 255 / 31, g = ((t >> 5) & 63) * 255 / 63, b = ((t >> 11) & 31) * 255 / 31;
        c = 0xFF000000u | (b << 16) | (g << 8) | r;
    } else {
        c = ((const unsigned int *)tex_ptr)[y * tex_tbw + x];
    }
    for (int k = 0; k < 4; k++) out[k] = ((c >> (k * 8)) & 255) / 255.0f;
}

static void sample(float u, float v, float out[4])
{
    /* u, v en texels */
    if (tex_filter == GU_LINEAR) {
        float fu = u - 0.5f, fv = v - 0.5f;
        int x0 = (int)floorf(fu), y0 = (int)floorf(fv);
        float ax = fu - x0, ay = fv - y0;
        float a[4], b[4], c[4], d[4];
        texel(x0, y0, a); texel(x0 + 1, y0, b); texel(x0, y0 + 1, c); texel(x0 + 1, y0 + 1, d);
        for (int k = 0; k < 4; k++)
            out[k] = (a[k] * (1 - ax) + b[k] * ax) * (1 - ay) + (c[k] * (1 - ax) + d[k] * ax) * ay;
    } else {
        texel((int)floorf(u), (int)floorf(v), out);
    }
}

/* ---------- rasterisation ---------- */

typedef struct {
    float x, y, z, w;       /* espace de decoupage (3D) ou ecran (2D, w = 1) */
    float c[4];             /* couleur 0..1 */
    float u, v;             /* texels */
    float fog;              /* 1 = pas de brouillard, 0 = couleur du brouillard */
} V;

static void plot(int x, int y, float z, const float c[4], int depth)
{
    if (x < 0 || y < 0 || x >= W || y >= H) return;
    if (depth) {
        /* profondeur inversee sur PSP (plage 65535..0) : GEQUAL = plus proche ou egal, GREATER = strictement */
        float d = zb[y][x];
        int pass = depth_func == GU_GREATER ? z < d : depth_func == GU_ALWAYS ? 1 : depth_func == GU_EQUAL ? z == d : z <= d;
        if (!pass) return;
        if (!depth_mask) zb[y][x] = z;
    }
    unsigned int d = fb[y][x];
    float a = enabled[GU_BLEND] ? c[3] : 1.0f;
    if (enabled[GU_BLEND] && blend_dst != GU_FIX && a <= 0.0f) return;
    unsigned int o = 0xFF000000u;
    for (int k = 0; k < 3; k++) {
        float dst = ((d >> (k * 8)) & 255) / 255.0f, v;
        if (!enabled[GU_BLEND]) v = c[k];
        else {
            float sf = blend_src == GU_FIX ? ((blend_sfix >> (k * 8)) & 255) / 255.0f : a;
            float df = blend_dst == GU_FIX ? ((blend_dfix >> (k * 8)) & 255) / 255.0f : 1.0f - a;
            v = c[k] * sf + dst * df;
        }
        int iv = (int)(v * 255.0f + 0.5f);
        iv = iv < 0 ? 0 : iv > 255 ? 255 : iv;
        o |= (unsigned int)iv << (k * 8);
    }
    fb[y][x] = o;
}

static void shade_frag(const float c[4], float u, float v, int textured, float out[4])
{
    memcpy(out, c, 16);
    if (textured) {
        float t[4];
        sample(u, v, t);
        if (tex_func == GU_TFX_REPLACE) {
            out[0] = t[0]; out[1] = t[1]; out[2] = t[2];
            if (tex_tcc == GU_TCC_RGBA) out[3] = t[3];
        } else {
            out[0] *= t[0]; out[1] *= t[1]; out[2] *= t[2];
            if (tex_tcc == GU_TCC_RGBA) out[3] *= t[3];
        }
    }
}

/* triangle en coordonnees ecran ; z = profondeur, w = 1/w pour la correction de perspective */
static void raster_tri(const V *a, const V *b, const V *c, int textured, int depth, int flat, int persp)
{
    float area = (b->x - a->x) * (c->y - a->y) - (b->y - a->y) * (c->x - a->x);
    if (fabsf(area) < 1e-8f) return;
    int x0 = (int)floorf(fminf(a->x, fminf(b->x, c->x))), x1 = (int)ceilf(fmaxf(a->x, fmaxf(b->x, c->x)));
    int y0 = (int)floorf(fminf(a->y, fminf(b->y, c->y))), y1 = (int)ceilf(fmaxf(a->y, fmaxf(b->y, c->y)));
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > W - 1) x1 = W - 1;
    if (y1 > H - 1) y1 = H - 1;
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            float px = x + 0.5f, py = y + 0.5f;
            float w0 = ((b->x - px) * (c->y - py) - (b->y - py) * (c->x - px)) / area;
            float w1 = ((c->x - px) * (a->y - py) - (c->y - py) * (a->x - px)) / area;
            float w2 = 1.0f - w0 - w1;
            if (w0 < -1e-5f || w1 < -1e-5f || w2 < -1e-5f) continue;
            float z = w0 * a->z + w1 * b->z + w2 * c->z;
            float p0 = w0, p1 = w1, p2 = w2;
            if (persp) {
                float iw = w0 * a->w + w1 * b->w + w2 * c->w;
                p0 = w0 * a->w / iw; p1 = w1 * b->w / iw; p2 = w2 * c->w / iw;
            }
            float col[4];
            if (flat) memcpy(col, c->c, 16);
            else for (int k = 0; k < 4; k++) col[k] = p0 * a->c[k] + p1 * b->c[k] + p2 * c->c[k];
            float u = p0 * a->u + p1 * b->u + p2 * c->u, v = p0 * a->v + p1 * b->v + p2 * c->v;
            float out[4];
            shade_frag(col, u, v, textured, out);
            if (persp && enabled[GU_FOG]) {
                float f = p0 * a->fog + p1 * b->fog + p2 * c->fog;
                for (int k = 0; k < 3; k++) out[k] = out[k] * f + ((fog_color >> (k * 8)) & 255) / 255.0f * (1.0f - f);
            }
            plot(x, y, z, out, depth);
        }
}

static void raster_line(const V *a, const V *b, int depth)
{
    float dx = b->x - a->x, dy = b->y - a->y;
    int n = (int)fmaxf(fabsf(dx), fabsf(dy)) + 1;
    for (int k = 0; k <= n; k++) {
        float t = (float)k / n;
        float col[4];
        for (int i = 0; i < 4; i++) col[i] = a->c[i] + (b->c[i] - a->c[i]) * t;
        plot((int)(a->x + dx * t), (int)(a->y + dy * t), a->z + (b->z - a->z) * t, col, depth);
    }
}

/* passage de l'espace de decoupage a l'ecran */
static V to_screen(V v)
{
    float iw = 1.0f / v.w;
    V o = v;
    o.x = (v.x * iw * 0.5f + 0.5f) * W;
    o.y = (0.5f - v.y * iw * 0.5f) * H;
    o.z = v.z * iw;
    o.w = iw;
    return o;
}

static V lerpv(const V *a, const V *b, float t)
{
    V o;
    o.x = a->x + (b->x - a->x) * t; o.y = a->y + (b->y - a->y) * t;
    o.z = a->z + (b->z - a->z) * t; o.w = a->w + (b->w - a->w) * t;
    for (int k = 0; k < 4; k++) o.c[k] = a->c[k] + (b->c[k] - a->c[k]) * t;
    o.u = a->u + (b->u - a->u) * t; o.v = a->v + (b->v - a->v) * t;
    o.fog = a->fog + (b->fog - a->fog) * t;
    return o;
}

/* decoupage contre le plan proche (z > -w) puis rasterisation en eventail */
static void clip_tri(const V *a, const V *b, const V *c, int textured, int depth, int flat)
{
    V in[3] = { *a, *b, *c }, out[6];
    int n = 0;
    for (int i = 0; i < 3; i++) {
        const V *p = &in[i], *q = &in[(i + 1) % 3];
        float dp = p->z + p->w, dq = q->z + q->w;
        if (dp >= 0) out[n++] = *p;
        if ((dp >= 0) != (dq >= 0)) out[n++] = lerpv(p, q, dp / (dp - dq));
    }
    if (n < 3) return;
    V s[6];
    for (int i = 0; i < n; i++) s[i] = to_screen(out[i]);
    if (flat) for (int i = 0; i < n; i++) memcpy(s[i].c, c->c, 16);
    for (int i = 1; i + 1 < n; i++) raster_tri(&s[0], &s[i], &s[i + 1], textured, depth, 0, 1);
}

static void light_vertex(const float n[3], float col[4])
{
    float base[4] = { col[0], col[1], col[2], col[3] };
    float r = ((ambient) & 255) / 255.0f * base[0];
    float g = ((ambient >> 8) & 255) / 255.0f * base[1];
    float b = ((ambient >> 16) & 255) / 255.0f * base[2];
    for (int l = 0; l < 4; l++) {
        if (!enabled[GU_LIGHT0 + l]) continue;
        float d = n[0] * lights[l].d[0] + n[1] * lights[l].d[1] + n[2] * lights[l].d[2];
        if (d <= 0) continue;
        unsigned int lc = lights[l].col;
        r += d * (lc & 255) / 255.0f * base[0];
        g += d * ((lc >> 8) & 255) / 255.0f * base[1];
        b += d * ((lc >> 16) & 255) / 255.0f * base[2];
    }
    col[0] = fminf(1.0f, r); col[1] = fminf(1.0f, g); col[2] = fminf(1.0f, b);
}

static int align_up(int v, int a) { return (v + a - 1) / a * a; }

static void draw(int prim, int vtype, int count, const void *indices, const void *vertices, int use_matrices)
{
    int tfmt = vtype & 3, cfmt = (vtype >> 2) & 7, nfmt = (vtype >> 5) & 3, pfmt = (vtype >> 7) & 3;
    int wfmt = (vtype >> 9) & 3, ifmt = (vtype >> 11) & 3, nw = ((vtype >> 14) & 7) + 1;
    int two_d = (vtype & GU_TRANSFORM_2D) != 0;
    int off_w = -1, off_t = -1, off_c = -1, off_n = -1, off_p, size = 0, maxa = 1;
    if (wfmt) { int s = wfmt == 3 ? 4 : wfmt == 2 ? 2 : 1; off_w = 0; size = nw * s; if (s > maxa) maxa = s; }
    if (tfmt) { int s = tfmt == 3 ? 4 : tfmt == 2 ? 2 : 1; size = align_up(size, s); off_t = size; size += 2 * s; if (s > maxa) maxa = s; }
    if (cfmt) { size = align_up(size, 4); off_c = size; size += 4; if (4 > maxa) maxa = 4; }
    if (nfmt) { int s = nfmt == 3 ? 4 : nfmt == 2 ? 2 : 1; size = align_up(size, s); off_n = size; size += 3 * s; if (s > maxa) maxa = s; }
    { int s = pfmt == 3 ? 4 : pfmt == 2 ? 2 : 1; size = align_up(size, s); off_p = size; size += 3 * s; if (s > maxa) maxa = s; }
    size = align_up(size, maxa);

    float mvp[16], mv[16];
    mmul(mv, mats[GU_VIEW], mats[GU_MODEL]);
    mmul(mvp, mats[GU_PROJECTION], mv);
    const float *model = mats[GU_MODEL];
    int textured = enabled[GU_TEXTURE_2D] && tex_ptr && tfmt;
    int lit = enabled[GU_LIGHTING] && nfmt && !two_d;
    int depth = enabled[GU_DEPTH_TEST];
    int flat = shade_model == GU_FLAT;

    V *vs = (V *)malloc(sizeof(V) * (size_t)count);
    const unsigned char *base = (const unsigned char *)vertices;
    for (int i = 0; i < count; i++) {
        int vi = i;
        if (ifmt == 1 && indices) vi = ((const unsigned char *)indices)[i];
        else if (ifmt == 2 && indices) vi = ((const unsigned short *)indices)[i];
        const unsigned char *p = base + (size_t)vi * size;
        float pos[3], nrm[3] = { 0, 1, 0 }, uv[2] = { 0, 0 };
        for (int k = 0; k < 3; k++) {
            if (pfmt == 3) memcpy(&pos[k], p + off_p + k * 4, 4);
            else if (pfmt == 2) { short s; memcpy(&s, p + off_p + k * 2, 2); pos[k] = two_d ? s : s / 32768.0f; }
            else pos[k] = two_d ? (signed char)p[off_p + k] : (signed char)p[off_p + k] / 128.0f;
        }
        if (nfmt == 3) memcpy(nrm, p + off_n, 12);
        else if (nfmt == 1) for (int k = 0; k < 3; k++) nrm[k] = (signed char)p[off_n + k] / 127.0f;
        else if (nfmt == 2) for (int k = 0; k < 3; k++) { short s; memcpy(&s, p + off_n + k * 2, 2); nrm[k] = s / 32767.0f; }
        if (tfmt == 3) memcpy(uv, p + off_t, 8);
        else if (tfmt == 2) {
            unsigned short s[2]; memcpy(s, p + off_t, 4);
            uv[0] = two_d ? s[0] : s[0] / 32768.0f; uv[1] = two_d ? s[1] : s[1] / 32768.0f;
        }
        if (wfmt && !two_d) {
            /* skinning : somme ponderee des matrices d'os, appliquee avant la matrice du modele */
            float sp[3] = { 0, 0, 0 }, sn[3] = { 0, 0, 0 };
            for (int b = 0; b < nw; b++) {
                float w;
                if (wfmt == 1) w = p[off_w + b] / 128.0f;
                else if (wfmt == 2) { unsigned short s; memcpy(&s, p + off_w + b * 2, 2); w = s / 32768.0f; }
                else memcpy(&w, p + off_w + b * 4, 4);
                if (w == 0.0f) continue;
                const float *m = bones[b];
                for (int r = 0; r < 3; r++) {
                    sp[r] += w * (m[r] * pos[0] + m[4 + r] * pos[1] + m[8 + r] * pos[2] + m[12 + r]);
                    sn[r] += w * (m[r] * nrm[0] + m[4 + r] * nrm[1] + m[8 + r] * nrm[2]);
                }
            }
            memcpy(pos, sp, sizeof sp);
            memcpy(nrm, sn, sizeof sn);
        }
        unsigned int col = cur_color;
        if (cfmt && (two_d || !enabled[GU_LIGHTING] || color_material)) memcpy(&col, p + off_c, 4);
        V v;
        v.fog = 1.0f;
        for (int k = 0; k < 4; k++) v.c[k] = ((col >> (k * 8)) & 255) / 255.0f;
        if (lit) {
            float wn[3];
            for (int r = 0; r < 3; r++) wn[r] = model[r] * nrm[0] + model[4 + r] * nrm[1] + model[8 + r] * nrm[2];
            float l = sqrtf(wn[0] * wn[0] + wn[1] * wn[1] + wn[2] * wn[2]);
            if (l > 0) { wn[0] /= l; wn[1] /= l; wn[2] /= l; }
            light_vertex(wn, v.c);
        }
        if (two_d) {
            v.x = pos[0]; v.y = pos[1]; v.z = 0; v.w = 1;
            v.u = uv[0]; v.v = uv[1];
        } else {
            const float *m = use_matrices ? mvp : mvp;
            v.x = m[0] * pos[0] + m[4] * pos[1] + m[8] * pos[2] + m[12];
            v.y = m[1] * pos[0] + m[5] * pos[1] + m[9] * pos[2] + m[13];
            v.z = m[2] * pos[0] + m[6] * pos[1] + m[10] * pos[2] + m[14];
            v.w = m[3] * pos[0] + m[7] * pos[1] + m[11] * pos[2] + m[15];
            if (enabled[GU_FOG]) {
                /* distance dans l'espace camera, comme le GE */
                float vz = -(mv[2] * pos[0] + mv[6] * pos[1] + mv[10] * pos[2] + mv[14]);
                float f = (fog_far - vz) / (fog_far - fog_near);
                v.fog = f < 0 ? 0 : f > 1 ? 1 : f;
            }
            v.u = (uv[0] * tex_su + tex_ou) * tex_w;
            v.v = (uv[1] * tex_sv + tex_ov) * tex_h;
        }
        vs[i] = v;
    }

    if (two_d) {
        if (prim == GU_SPRITES) {
            for (int i = 0; i + 1 < count; i += 2) {
                V a = vs[i], b = vs[i + 1];
                int xa = (int)fminf(a.x, b.x), xb = (int)fmaxf(a.x, b.x);
                int ya = (int)fminf(a.y, b.y), yb = (int)fmaxf(a.y, b.y);
                for (int y = ya; y < yb; y++)
                    for (int x = xa; x < xb; x++) {
                        float tx = (x + 0.5f - a.x) / (b.x - a.x), ty = (y + 0.5f - a.y) / (b.y - a.y);
                        float out[4];
                        shade_frag(b.c, a.u + (b.u - a.u) * tx, a.v + (b.v - a.v) * ty, textured, out);
                        plot(x, y, 0, out, 0);
                    }
            }
        } else if (prim == GU_TRIANGLES || prim == GU_TRIANGLE_STRIP || prim == GU_TRIANGLE_FAN) {
            for (int i = 2; i < count; i++) {
                const V *a, *b, *c;
                if (prim == GU_TRIANGLES) { if (i % 3 != 2) continue; a = &vs[i - 2]; b = &vs[i - 1]; c = &vs[i]; }
                else if (prim == GU_TRIANGLE_FAN) { a = &vs[0]; b = &vs[i - 1]; c = &vs[i]; }
                else { a = &vs[i - 2]; b = &vs[i - 1]; c = &vs[i]; }
                raster_tri(a, b, c, textured, 0, flat, 0);
            }
        } else if (prim == GU_LINES) {
            for (int i = 0; i + 1 < count; i += 2) raster_line(&vs[i], &vs[i + 1], 0);
        }
    } else {
        if (prim == GU_LINES) {
            for (int i = 0; i + 1 < count; i += 2) {
                if (vs[i].w < 0.1f || vs[i + 1].w < 0.1f) continue;
                V a = to_screen(vs[i]), b = to_screen(vs[i + 1]);
                raster_line(&a, &b, depth);
            }
        } else {
            for (int i = 2; i < count; i++) {
                const V *a, *b, *c;
                if (prim == GU_TRIANGLES) { if (i % 3 != 2) continue; a = &vs[i - 2]; b = &vs[i - 1]; c = &vs[i]; }
                else if (prim == GU_TRIANGLE_FAN) { a = &vs[0]; b = &vs[i - 1]; c = &vs[i]; }
                else if (prim == GU_TRIANGLE_STRIP) { a = &vs[i - 2]; b = &vs[i - 1]; c = &vs[i]; }
                else break;
                clip_tri(a, b, c, textured, depth, flat);
            }
        }
    }
    free(vs);
}

void sceGuDrawArray(int prim, int vtype, int count, const void *indices, const void *vertices)
{
    draw(prim, vtype, count, indices, vertices, 0);
}

void sceGumDrawArray(int prim, int vtype, int count, const void *indices, const void *vertices)
{
    draw(prim, vtype, count, indices, vertices, 1);
}
