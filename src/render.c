/*
 * Rendu avec la libgu de PSPSDK : scene 3D (sol texture, decor, joueurs eclaires), texte et panneaux 2D.
 * Tout passe par le GPU : PPSSPP n'affiche pas les ecritures directes du CPU dans le framebuffer.
 */
#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspgu.h>
#include <pspgum.h>
#include <math.h>
#include <string.h>
#include "render.h"
#include "anim.h"
#include "mesh.h"
#include "font.h"
#include "kit.h"
#include "scenery.h"

typedef struct { float x, y, z; } Vtx;
typedef struct { unsigned int color; float x, y, z; } CVtx;
typedef struct { unsigned short u, v; short x, y, z; } TVtx;
typedef struct { short x, y, z; } SVtx;
typedef struct { float u, v; unsigned int color; float x, y, z; } TCVtx;

/* ---------- palettes de terrains (§5.1) ---------- */

typedef struct {
    unsigned int tile_a, tile_b, outside, wall, line, sky, horizon;
    int night;              /* eclairage de stade */
} Palette;

/* tile_a / tile_b : bandes de tonte (ou dalles), sky -> horizon : degrade du ciel */
static const Palette palettes[SURFACE_COUNT] = {
    /* beton / asphalte de quartier, fin d'apres-midi */
    { RGBA(150, 146, 140, 255), RGBA(138, 134, 129, 255), RGBA(122, 96, 70, 255),
      RGBA(196, 120, 56, 255), RGBA(245, 245, 240, 255), RGBA(52, 96, 160, 255), RGBA(250, 196, 140, 255), 0 },
    /* terre battue (laterite), plein soleil */
    { RGBA(198, 112, 60, 255), RGBA(186, 104, 55, 255), RGBA(140, 98, 62, 255),
      RGBA(214, 206, 188, 255), RGBA(252, 248, 236, 255), RGBA(70, 130, 205, 255), RGBA(206, 226, 240, 255), 0 },
    /* synthetique, match de nuit sous les projecteurs */
    { RGBA(62, 168, 72, 255), RGBA(50, 146, 60, 255), RGBA(58, 60, 66, 255),
      RGBA(36, 60, 82, 255), RGBA(250, 250, 250, 255), RGBA(6, 10, 30, 255), RGBA(36, 52, 92, 255), 1 },
    /* urbain amenage : terrain peint au pied des immeubles, coucher de soleil */
    { RGBA(56, 104, 170, 255), RGBA(50, 96, 160, 255), RGBA(170, 80, 56, 255),
      RGBA(62, 62, 70, 255), RGBA(255, 222, 70, 255), RGBA(90, 70, 150, 255), RGBA(255, 160, 90, 255), 0 },
};

#define COL_POST    RGBA(255, 255, 255, 255)
#define COL_NET     RGBA(176, 176, 176, 255)
#define COL_BOOT    RGBA(32, 32, 32, 255)
#define COL_SHADOW  RGBA(40, 40, 40, 160)
#define COL_MARKER  RGBA(0, 230, 255, 255)   /* cyan : joueur controle */
#define COL_MARKER2 RGBA(255, 140, 30, 255)  /* orange : second joueur humain (4.0) */

unsigned int render_rgb(uint32_t rgb)
{
    return RGBA((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255, 255);
}

/* Maillots des gardiens : les couleurs de la liste les plus eloignees des deux equipes. */
static void keeper_colors(const Match *m, uint32_t out[2]) { match_keeper_colors(m, out); }

/* ---------- memoire ---------- */

static unsigned int __attribute__((aligned(16))) gu_list[262144];

#define TILE 2.0f
#define MAX_GRID_X 26
#define MAX_GRID_Z 18
static TCVtx __attribute__((aligned(16))) ground_vtx[MAX_GRID_X * MAX_GRID_Z * 6];
/* textures du decor (scenery.c) */
static unsigned int __attribute__((aligned(16))) ground_tex[GROUND_TEX * GROUND_TEX];
static unsigned int __attribute__((aligned(16))) ad_tex[AD_W * AD_H * AD_COUNT];
static unsigned int __attribute__((aligned(16))) crowd_tex[CROWD_W * CROWD_H];
static unsigned int __attribute__((aligned(16))) facade_tex[FACADE_TEX * FACADE_TEX];
static int ground_count = 0;
static Vtx  __attribute__((aligned(16))) cube_vtx[6][6];
#define MAX_LINE_VTX 3600
static Vtx  __attribute__((aligned(16))) line_vtx[MAX_LINE_VTX];
static int line_count = 0;
static unsigned int __attribute__((aligned(16))) font_clut[16];   /* blanc, alpha de 0 a 255 */

/* terrain actuellement construit */
static float built_hl = -1.0f, built_hw = -1.0f;
static int built_surface = -1, built_keeper = -1, built_bounds = -1, built_weather = -1;
static const Palette *pal = &palettes[0];
static Palette weather_pal;                 /* palette du terrain modifiee par la meteo */
static int cur_weather;
/* ambiance du stade (4.0) */
static int amb_stadium, amb_crowd = 1;
static unsigned int amb_banner = 0xFFD020;

void render_set_ambience(int stadium, int crowd, uint32_t banner)
{
    amb_stadium = stadium < 0 || stadium > 3 ? 0 : stadium;
    amb_crowd = crowd < 0 || crowd > 2 ? 1 : crowd;
    amb_banner = banner & 0xFFFFFFu;
}

static unsigned int mix_col(unsigned int a, unsigned int b, float t)
{
    unsigned int out = 0xFF000000u;
    for (int sh = 0; sh < 24; sh += 8) {
        float ca = (float)((a >> sh) & 255), cb = (float)((b >> sh) & 255);
        out |= (unsigned int)(ca + (cb - ca) * t) << sh;
    }
    return out;
}

/* Pluie : ciel gris, sol plus sombre (mouille) ; poussiere : brume ocre ; soiree : projecteurs. */
static void build_weather_palette(int surf, int weather)
{
    weather_pal = palettes[surf];
    Palette *p = &weather_pal;
    switch (weather) {
    case WEATHER_RAIN:
        p->sky = RGBA(92, 98, 110, 255);
        p->horizon = RGBA(150, 156, 164, 255);
        p->tile_a = mix_col(p->tile_a, RGBA(40, 44, 52, 255), 0.32f);
        p->tile_b = mix_col(p->tile_b, RGBA(40, 44, 52, 255), 0.38f);
        p->outside = mix_col(p->outside, RGBA(40, 44, 52, 255), 0.3f);
        break;
    case WEATHER_DUST:
        p->sky = RGBA(196, 150, 96, 255);
        p->horizon = RGBA(232, 196, 140, 255);
        p->tile_a = mix_col(p->tile_a, RGBA(214, 170, 110, 255), 0.25f);
        p->tile_b = mix_col(p->tile_b, RGBA(214, 170, 110, 255), 0.25f);
        p->outside = mix_col(p->outside, RGBA(214, 170, 110, 255), 0.35f);
        break;
    case WEATHER_EVENING:
        p->sky = RGBA(18, 20, 58, 255);
        p->horizon = RGBA(196, 96, 80, 255);
        p->tile_a = mix_col(p->tile_a, RGBA(30, 30, 70, 255), 0.35f);
        p->tile_b = mix_col(p->tile_b, RGBA(30, 30, 70, 255), 0.35f);
        p->outside = mix_col(p->outside, RGBA(30, 30, 70, 255), 0.4f);
        p->wall = mix_col(p->wall, RGBA(30, 30, 70, 255), 0.3f);
        p->night = 1;
        break;
    default:
        break;
    }
    pal = p;
}

static void *draw_buffer = (void *)0;
static ScePspFVector3 cam_eye = { 0.0f, 14.0f, 18.0f };
static ScePspFVector3 cam_at = { 0.0f, 0.0f, 0.0f };
static float anim_time = 0.0f;
static int cam_distance = 2, cam_height = 2, cam_speed = 2;
static RenderCine cine;             /* mise en scene « tele » active si cine_on */
static int cine_on;

/* ---------- generation de la geometrie ---------- */

static void build_cube(void)
{
    static const float f[6][4][3] = {
        { {-.5f, .5f,-.5f}, { .5f, .5f,-.5f}, { .5f, .5f, .5f}, {-.5f, .5f, .5f} }, /* haut */
        { {-.5f,-.5f, .5f}, { .5f,-.5f, .5f}, { .5f, .5f, .5f}, {-.5f, .5f, .5f} }, /* avant */
        { {-.5f,-.5f,-.5f}, { .5f,-.5f,-.5f}, { .5f, .5f,-.5f}, {-.5f, .5f,-.5f} }, /* arriere */
        { { .5f,-.5f,-.5f}, { .5f,-.5f, .5f}, { .5f, .5f, .5f}, { .5f, .5f,-.5f} }, /* droite */
        { {-.5f,-.5f,-.5f}, {-.5f,-.5f, .5f}, {-.5f, .5f, .5f}, {-.5f, .5f,-.5f} }, /* gauche */
        { {-.5f,-.5f,-.5f}, { .5f,-.5f,-.5f}, { .5f,-.5f, .5f}, {-.5f,-.5f, .5f} }, /* bas */
    };
    static const int idx[6] = { 0, 1, 2, 0, 2, 3 };
    for (int face = 0; face < 6; face++)
        for (int k = 0; k < 6; k++) {
            cube_vtx[face][k].x = f[face][idx[k]][0];
            cube_vtx[face][k].y = f[face][idx[k]][1];
            cube_vtx[face][k].z = f[face][idx[k]][2];
        }
}

static void build_font(void)
{
    for (int k = 0; k < 16; k++) font_clut[k] = ((unsigned int)(k * 17) << 24) | 0x00FFFFFFu;
}

static unsigned int scale_rgb(unsigned int c, float f)
{
    int r = (int)((c & 255) * f), g = (int)(((c >> 8) & 255) * f), b = (int)(((c >> 16) & 255) * f);
    r = r > 255 ? 255 : r; g = g > 255 ? 255 : g; b = b > 255 ? 255 : b;
    return (c & 0xFF000000u) | ((unsigned)b << 16) | ((unsigned)g << 8) | (unsigned)r;
}

/* Lumiere du sol en un point : un peu plus sombre au pied des murets et vers les bords (profondeur). */
static float ground_light(float x, float z, float hl, float hw, int walls)
{
    float f = 1.0f;
    if (walls) {
        float d = fminf(hl - fabsf(x), hw - fabsf(z));
        if (d < 1.6f) f *= 0.74f + 0.26f * fmaxf(0.0f, d) / 1.6f;
    }
    float rx = x / (hl + 4.0f), rz = z / (hw + 3.0f);
    f *= 1.0f - 0.16f * (rx * rx + rz * rz);
    return f;
}

static void build_ground(float hl, float hw, int walls)
{
    /* Grille de petites tuiles : evite les gros triangles mal clippes par le GE de la PSP.
     * Le detail vient de la texture du sol, les bandes de tonte de la couleur des sommets. */
    int gx = (int)ceilf(hl / TILE) * 2 + 4;
    int gz = (int)ceilf(hw / TILE) * 2 + 4;
    if (gx > MAX_GRID_X) gx = MAX_GRID_X;
    if (gz > MAX_GRID_Z) gz = MAX_GRID_Z;
    float x0 = -gx * TILE * 0.5f, z0 = -gz * TILE * 0.5f;
    static const int idx[6] = { 0, 1, 2, 0, 2, 3 };
    const float boost = 1.18f;      /* compense la texture, plus sombre que le blanc */
    int n = 0;
    for (int i = 0; i < gx; i++) {
        for (int j = 0; j < gz; j++) {
            float ax = x0 + i * TILE, az = z0 + j * TILE;
            float cx = ax + TILE * 0.5f, cz = az + TILE * 0.5f;
            int inside = fabsf(cx) < hl && fabsf(cz) < hw;
            unsigned int c = inside ? ((i / 2 + (gx / 2 & 1)) & 1 ? pal->tile_a : pal->tile_b) : pal->outside;
            float qx[4] = { ax, ax + TILE, ax + TILE, ax };
            float qz[4] = { az, az, az + TILE, az + TILE };
            for (int k = 0; k < 6; k++) {
                float vx = qx[idx[k]], vz = qz[idx[k]];
                TCVtx *v = &ground_vtx[n++];
                v->u = vx * 0.25f;
                v->v = vz * 0.25f;
                v->color = scale_rgb(c, boost * (inside ? ground_light(vx, vz, hl, hw, walls) : 0.8f));
                v->x = vx;
                v->y = 0.0f;
                v->z = vz;
            }
        }
    }
    ground_count = n;
}

/* Lignes peintes : bandes de 10 cm (deux triangles par metre) plutot que des lignes d'un pixel. */
static void add_segment(float x0, float z0, float x1, float z1)
{
    float dx = x1 - x0, dz = z1 - z0;
    float len = sqrtf(dx * dx + dz * dz);
    if (len < 1e-4f) return;
    float nx = -dz / len * 0.05f, nz = dx / len * 0.05f;
    int parts = (int)len + 1;
    for (int k = 0; k < parts && line_count + 6 <= MAX_LINE_VTX; k++) {
        float t0 = (float)k / parts, t1 = (float)(k + 1) / parts;
        float ax = x0 + dx * t0, az = z0 + dz * t0, bx = x0 + dx * t1, bz = z0 + dz * t1;
        Vtx q[4] = { { ax - nx, 0.02f, az - nz }, { bx - nx, 0.02f, bz - nz }, { bx + nx, 0.02f, bz + nz },
                     { ax + nx, 0.02f, az + nz } };
        static const int idx[6] = { 0, 1, 2, 0, 2, 3 };
        for (int i = 0; i < 6; i++) line_vtx[line_count++] = q[idx[i]];
    }
}

static void add_arc(float cx, float cz, float r, float a0, float a1, int segs)
{
    for (int k = 0; k < segs; k++) {
        float t0 = a0 + (a1 - a0) * k / segs, t1 = a0 + (a1 - a0) * (k + 1) / segs;
        add_segment(cx + cosf(t0) * r, cz + sinf(t0) * r, cx + cosf(t1) * r, cz + sinf(t1) * r);
    }
}

static void build_lines(float hl, float hw, int keeper)
{
    float e = 0.15f;
    line_count = 0;
    add_segment(-hl + e, -hw + e,  hl - e, -hw + e);
    add_segment(-hl + e,  hw - e,  hl - e,  hw - e);
    add_segment(-hl + e, -hw + e, -hl + e,  hw - e);
    add_segment( hl - e, -hw + e,  hl - e,  hw - e);
    add_segment(0.0f, -hw + e, 0.0f, hw - e);
    add_arc(0.0f, 0.0f, fminf(3.0f, hw * 0.3f), 0.0f, 6.2832f, 24);
    if (keeper) {
        /* zones de but facon handball */
        float r = fminf(5.0f, hw * 0.45f);
        add_arc(-hl, 0.0f, r, -1.5708f, 1.5708f, 16);
        add_arc( hl, 0.0f, r,  1.5708f, 4.7124f, 16);
    }
    /* point central et points de penalty (meme distance que le moteur du match) */
    float pd = keeper ? fminf(7.0f, hl * 0.35f) : fminf(5.0f, hl * 0.3f);
    add_arc(0.0f, 0.0f, 0.09f, 0.0f, 6.2832f, 6);
    add_arc(-hl + pd, 0.0f, 0.09f, 0.0f, 6.2832f, 6);
    add_arc( hl - pd, 0.0f, 0.09f, 0.0f, 6.2832f, 6);
}

static void ensure_field(const Match *m)
{
    int surf = m->settings.surface;
    if (surf < 0 || surf >= SURFACE_COUNT) surf = 0;
    int weather = m->settings.weather;
    if (weather < 0 || weather >= WEATHER_COUNT) weather = WEATHER_CLEAR;
    cur_weather = weather;
    if (m->hl == built_hl && m->hw == built_hw && surf == built_surface && m->has_keeper == built_keeper &&
        (int)m->settings.bounds == built_bounds && weather == built_weather)
        return;
    build_weather_palette(surf, weather);
    if (surf != built_surface) scenery_ground(ground_tex, surf);
    build_ground(m->hl, m->hw, m->settings.bounds == BOUNDS_WALLS);
    build_lines(m->hl, m->hw, m->has_keeper);
    built_hl = m->hl; built_hw = m->hw; built_surface = surf; built_keeper = m->has_keeper;
    built_bounds = m->settings.bounds;
    built_weather = weather;
    sceKernelDcacheWritebackAll();
}

/* ---------- primitives 3D ---------- */

static unsigned int shade(unsigned int c, float f)
{
    unsigned int r = (unsigned int)((c & 0xFF) * f);
    unsigned int g = (unsigned int)(((c >> 8) & 0xFF) * f);
    unsigned int b = (unsigned int)(((c >> 16) & 0xFF) * f);
    return (c & 0xFF000000) | (b << 16) | (g << 8) | r;
}

static void bind_tex(const unsigned int *tex, int w, int h, int wrap_u, int wrap_v)
{
    sceGuEnable(GU_TEXTURE_2D);
    sceGuTexMode(GU_PSM_8888, 0, 0, 0);
    sceGuTexImage(0, w, h, w, tex);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGB);
    sceGuTexFilter(GU_LINEAR, GU_LINEAR);
    sceGuTexWrap(wrap_u, wrap_v);
    sceGuTexScale(1.0f, 1.0f);
    sceGuTexOffset(0.0f, 0.0f);
}

/* Ciel : degrade plein ecran dessine avant la scene. */
static void draw_sky(void)
{
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_TEXTURE_2D);
    CVtx *v = (CVtx *)sceGuGetMemory(8 * sizeof(CVtx));
    float hy = 150.0f;
    v[0] = (CVtx){ pal->sky, 0.0f, 0.0f, 0.0f };
    v[1] = (CVtx){ pal->sky, (float)SCR_WIDTH, 0.0f, 0.0f };
    v[2] = (CVtx){ pal->horizon, 0.0f, hy, 0.0f };
    v[3] = (CVtx){ pal->horizon, (float)SCR_WIDTH, hy, 0.0f };
    v[4] = v[2];
    v[5] = v[3];
    v[6] = (CVtx){ pal->horizon, 0.0f, (float)SCR_HEIGHT, 0.0f };
    v[7] = (CVtx){ pal->horizon, (float)SCR_WIDTH, (float)SCR_HEIGHT, 0.0f };
    sceGuShadeModel(GU_SMOOTH);
    sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, 0, v);
    sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, 0, v + 4);
    sceGuShadeModel(GU_FLAT);
    sceGuEnable(GU_DEPTH_TEST);
}

/* Quadrilatere texture dans le monde (a, b, c, d dans l'ordre du contour), couleur multipliee. */
static void tex_quad(const float a[3], const float b[3], const float c[3], const float d[3],
                     float u0, float v0, float u1, float v1, unsigned int color)
{
    TCVtx *v = (TCVtx *)sceGuGetMemory(4 * sizeof(TCVtx));
    v[0] = (TCVtx){ u0, v0, color, a[0], a[1], a[2] };
    v[1] = (TCVtx){ u1, v0, color, b[0], b[1], b[2] };
    v[2] = (TCVtx){ u0, v1, color, d[0], d[1], d[2] };
    v[3] = (TCVtx){ u1, v1, color, c[0], c[1], c[2] };
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGumDrawArray(GU_TRIANGLE_STRIP, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, 4, 0, v);
}

/* Tube a 8 faces de p0 a p1 (poteaux, troncs), eclaire par le soleil de facon douce. */
static void draw_tube(float x0, float y0, float z0, float x1, float y1, float z1, float r0, float r1,
                      unsigned int color)
{
    float ax = x1 - x0, ay = y1 - y0, az = z1 - z0;
    float l = sqrtf(ax * ax + ay * ay + az * az);
    if (l < 1e-4f) return;
    ax /= l; ay /= l; az /= l;
    /* base orthonormee autour de l'axe */
    float ux, uy, uz;
    if (fabsf(ay) < 0.9f) { ux = az; uy = 0.0f; uz = -ax; } else { ux = 1.0f; uy = 0.0f; uz = 0.0f; }
    float ul = sqrtf(ux * ux + uy * uy + uz * uz);
    ux /= ul; uy /= ul; uz /= ul;
    float wx = ay * uz - az * uy, wy = az * ux - ax * uz, wz = ax * uy - ay * ux;
    static const float sun[3] = { -0.338f, 0.845f, 0.507f };
    CVtx *v = (CVtx *)sceGuGetMemory(18 * sizeof(CVtx));
    for (int k = 0; k <= 8; k++) {
        float a = k * 6.2832f / 8.0f, c = cosf(a), s = sinf(a);
        float nx = ux * c + wx * s, ny = uy * c + wy * s, nz = uz * c + wz * s;
        float d = nx * sun[0] + ny * sun[1] + nz * sun[2];
        unsigned int col = shade(color, 0.58f + 0.42f * fmaxf(0.0f, d) + 0.12f * fmaxf(0.0f, -d * 0.5f));
        v[k * 2] = (CVtx){ col, x0 + nx * r0, y0 + ny * r0, z0 + nz * r0 };
        v[k * 2 + 1] = (CVtx){ col, x1 + nx * r1, y1 + ny * r1, z1 + nz * r1 };
    }
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGuShadeModel(GU_SMOOTH);
    sceGumDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, 18, 0, v);
    sceGuShadeModel(GU_FLAT);
}

/* Ombre douce : ellipse dont l'opacite diminue vers le bord, decalee a l'oppose du soleil. */
static void draw_soft_shadow(float x, float z, float rx, float rz, int alpha)
{
    CVtx *v = (CVtx *)sceGuGetMemory(14 * sizeof(CVtx));
    unsigned int c0 = RGBA(10, 8, 6, alpha), c1 = RGBA(10, 8, 6, 0);
    v[0] = (CVtx){ c0, x, 0.03f, z };
    for (int k = 0; k <= 12; k++) {
        float a = k * 6.2832f / 12.0f;
        v[k + 1] = (CVtx){ c1, x + cosf(a) * rx, 0.03f, z + sinf(a) * rz };
    }
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGuShadeModel(GU_SMOOTH);
    sceGumDrawArray(GU_TRIANGLE_FAN, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, 14, 0, v);
    sceGuShadeModel(GU_FLAT);
}

/* Anneau au sol du joueur controle, avec une fleche dans le sens de sa course. */
static void draw_marker_ring(float x, float z, float face, float pulse, unsigned int color)
{
    CVtx *v = (CVtx *)sceGuGetMemory(34 * sizeof(CVtx));
    float r0 = 0.46f + pulse * 0.05f, r1 = r0 + 0.11f;
    unsigned int ci = (color & 0x00FFFFFFu) | 0xF0000000u, co = (color & 0x00FFFFFFu) | 0x50000000u;
    for (int k = 0; k <= 16; k++) {
        float a = k * 6.2832f / 16.0f;
        v[k * 2] = (CVtx){ ci, x + cosf(a) * r0, 0.04f, z + sinf(a) * r0 };
        v[k * 2 + 1] = (CVtx){ co, x + cosf(a) * r1, 0.04f, z + sinf(a) * r1 };
    }
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGuShadeModel(GU_SMOOTH);
    sceGumDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, 34, 0, v);
    sceGuShadeModel(GU_FLAT);
    float fx = sinf(face), fz = cosf(face), sx = fz, sz = -fx;
    float d0 = r1 + 0.06f, d1 = r1 + 0.36f;
    CVtx *t = (CVtx *)sceGuGetMemory(3 * sizeof(CVtx));
    t[0] = (CVtx){ ci, x + fx * d0 + sx * 0.2f, 0.04f, z + fz * d0 + sz * 0.2f };
    t[1] = (CVtx){ ci, x + fx * d0 - sx * 0.2f, 0.04f, z + fz * d0 - sz * 0.2f };
    t[2] = (CVtx){ ci, x + fx * d1, 0.04f, z + fz * d1 };
    sceGumDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, 3, 0, t);
}

/* Balle arretee : chevrons au sol dans la direction visee par le tireur humain. */
static void draw_aim_arrow(const Match *m)
{
    if (!m->setpiece || m->state != STATE_PLAYING || m->human < 0 || m->human != m->restart_taker) return;
    const Player *p = &m->players[m->human];
    float fx = sinf(p->face), fz = cosf(p->face), sx = fz, sz = -fx;
    float bx = m->restart_x, bz = m->restart_z;
    float slide = fmodf(anim_time * 1.6f, 1.0f);
    CVtx *t = (CVtx *)sceGuGetMemory(6 * 6 * sizeof(CVtx));
    int n = 0;
    for (int k = 0; k < 6; k++) {
        float d = 0.7f + (k + slide) * 0.85f;
        int al = (int)(255.0f * (1.0f - (k + slide) / 6.0f));
        unsigned int c = ((unsigned int)al << 24) | (COL_MARKER & 0x00FFFFFFu);
        float cx = bx + fx * d, cz = bz + fz * d;
        float w = 0.4f, th = 0.22f, tip = 0.3f;
        /* chevron : deux bandes en V */
        CVtx a0 = { c, cx - sx * w, 0.05f, cz - sz * w }, a1 = { c, cx - sx * w + fx * th, 0.05f, cz - sz * w + fz * th };
        CVtx m1 = { c, cx + fx * (tip + th), 0.05f, cz + fz * (tip + th) };
        CVtx b0 = { c, cx + sx * w, 0.05f, cz + sz * w }, b1 = { c, cx + sx * w + fx * th, 0.05f, cz + sz * w + fz * th };
        t[n++] = a0; t[n++] = a1; t[n++] = m1;
        t[n++] = b0; t[n++] = b1; t[n++] = m1;
    }
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGumDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, n, 0, t);
}

static void draw_box(float x, float y, float z, float sx, float sy, float sz, float rot_y, unsigned int color)
{
    static const float face_shade[6] = { 1.0f, 0.82f, 0.70f, 0.88f, 0.76f, 0.55f };
    ScePspFVector3 pos = { x, y, z };
    ScePspFVector3 scl = { sx, sy, sz };
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGumTranslate(&pos);
    if (rot_y != 0.0f) sceGumRotateY(rot_y);
    sceGumScale(&scl);
    /* la face du dessous n'est jamais visible depuis la camera */
    for (int f = 0; f < 5; f++) {
        if (f == 2 && rot_y == 0.0f && z < -2.0f) continue;   /* decor fixe : face arriere cachee */
        sceGuColor(shade(color, face_shade[f]));
        sceGumDrawArray(GU_TRIANGLES, GU_VERTEX_32BITF | GU_TRANSFORM_3D, 6, 0, cube_vtx[f]);
    }
}

/* Disque plat (ombre, anneau du joueur controle), dessine en eventail. */
static void draw_disc(float x, float z, float r, unsigned int color)
{
    Vtx *v = (Vtx *)sceGuGetMemory(10 * sizeof(Vtx));
    v[0] = (Vtx){ x, 0.03f, z };
    for (int k = 0; k <= 8; k++) {
        float a = k * 6.2832f / 8.0f;
        v[k + 1] = (Vtx){ x + cosf(a) * r, 0.03f, z + sinf(a) * r };
    }
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGuColor(color);
    sceGumDrawArray(GU_TRIANGLE_FAN, GU_VERTEX_32BITF | GU_TRANSFORM_3D, 10, 0, v);
}

/* ---------- joueurs articules (squelette + maillages eclaires) ---------- */

#define COL_GLOVE  RGBA(190, 225, 40, 255)
#define COL_BAND   RGBA(250, 200, 30, 255)
#define COL_EYE    RGBA(18, 14, 12, 255)
#define COL_WHITE  RGBA(240, 240, 240, 255)

static float run_phase[MAX_PLAYERS];
static int next_switch = -1;
#define COL_NEXT   RGBA(255, 255, 255, 230)

typedef struct { unsigned int c[C_BOOT2 + 1]; } Kit;

/* ---------- textures de maillot (une par joueur, regenerees quand le maillot change) ---------- */

#define KIT_SLOTS (MAX_PLAYERS + 1)      /* + l'apercu des menus */
typedef struct { uint32_t shirt, second; int pattern, number, valid; } KitKey;
static unsigned int __attribute__((aligned(16))) kit_tex[KIT_SLOTS][KIT_TEX * KIT_TEX];
static KitKey kit_keys[KIT_SLOTS];
static int preview_pattern = 0;
static uint32_t preview_second = 0xF2F2F2;

void render_set_preview_kit(int pattern, uint32_t second)
{
    preview_pattern = pattern;
    preview_second = second;
}

static const unsigned int *kit_get(int slot, uint32_t shirt, uint32_t second, int pattern, int number)
{
    KitKey *k = &kit_keys[slot];
    if (!k->valid || k->shirt != shirt || k->second != second || k->pattern != pattern || k->number != number) {
        kit_texture(kit_tex[slot], shirt, second, pattern, number);
        sceKernelDcacheWritebackRange(kit_tex[slot], sizeof kit_tex[slot]);
        k->shirt = shirt; k->second = second; k->pattern = pattern; k->number = number; k->valid = 1;
    }
    return kit_tex[slot];
}

/* Maillot d'un joueur pour le dessin : couleurs RGB, motif et numero. */
typedef struct { uint32_t shirt, second; int pattern, number, slot; } KitInfo;

static void make_kit(Kit *k, const PlayerData *d, unsigned int shirt, unsigned int shorts)
{
    k->c[C_BOOT2] = render_rgb(kit_boot_accent(d->number, d->skin, d->hair));
    k->c[C_SHIRT] = shirt;
    k->c[C_SHORTS] = shorts;
    k->c[C_SKIN] = render_rgb(skin_rgb(d->skin));
    k->c[C_HAIR] = render_rgb(hair_rgb(d->hair));
    k->c[C_SOCK] = shirt;
    k->c[C_BOOT] = COL_BOOT;
    k->c[C_EYE] = COL_EYE;
    k->c[C_WHITE] = COL_WHITE;
    k->c[C_GLOVE] = COL_GLOVE;
    k->c[C_TRIM] = shorts != shirt ? shorts : COL_WHITE;
    k->c[C_BAND] = COL_BAND;
}

static void lighting(int on)
{
    if (on) {
        sceGuEnable(GU_LIGHTING);
        sceGuEnable(GU_LIGHT0);
        sceGuEnable(GU_LIGHT1);
        sceGuShadeModel(GU_SMOOTH);
    } else {
        sceGuDisable(GU_LIGHT0);
        sceGuDisable(GU_LIGHT1);
        sceGuDisable(GU_LIGHTING);
        sceGuShadeModel(GU_FLAT);
    }
}

static void load_model(const Mat4 *m)
{
    ScePspFMatrix4 g;
    memcpy(&g, m->m, sizeof g);
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadMatrix(&g);
}

/* Dessine un joueur complet a la position (x, z), oriente selon face. */
static void draw_body(float x, float z, float face, const AnimInput *a, const PlayerData *d, int keeper,
                      unsigned int shirt, unsigned int shorts, const KitInfo *ki)
{
    Skeleton sk;
    BodyPart parts[56];
    Kit kit;
    Mat4 t, r, root, w;
    anim_skeleton(a, &sk);
    int n = mesh_body_parts(d->hair, d->accessory, keeper, parts, 56);
    make_kit(&kit, d, shirt, shorts);
    mat_translate(&t, x, 0.0f, z);
    mat_rot_y(&r, face);
    mat_mul(&root, &t, &r);
    int bone = -1;
    for (int i = 0; i < n; i++) {
        if ((int)parts[i].bone != bone) {
            bone = parts[i].bone;
            mat_mul(&w, &root, &sk.bone[bone]);
            load_model(&w);
        }
        if (parts[i].mesh == M_TORSO && ki) {
            /* buste texture : motif du club et numeros */
            int count;
            const TNVtx *tv = mesh_torso_tex(&count);
            const unsigned int *tex = kit_get(ki->slot, ki->shirt, ki->second, ki->pattern, ki->number);
            sceGuEnable(GU_TEXTURE_2D);
            sceGuTexMode(GU_PSM_8888, 0, 0, 0);
            sceGuTexImage(0, KIT_TEX, KIT_TEX, KIT_TEX, tex);
            sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGB);
            sceGuTexFilter(GU_LINEAR, GU_LINEAR);
            sceGuTexWrap(GU_REPEAT, GU_CLAMP);
            sceGuTexScale(1.0f, 1.0f);
            sceGuTexOffset(0.0f, 0.0f);
            sceGuColor(0xFFFFFFFF);
            sceGumDrawArray(GU_TRIANGLE_STRIP, GU_TEXTURE_32BITF | GU_NORMAL_32BITF | GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                            count, 0, tv);
            sceGuDisable(GU_TEXTURE_2D);
            continue;
        }
        const Mesh *me = mesh_get(parts[i].mesh);
        sceGuColor(kit.c[parts[i].color]);
        sceGumDrawArray(GU_TRIANGLE_STRIP, GU_NORMAL_32BITF | GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                        me->count, 0, me->v);
    }
}

static AnimInput anim_from_match(const Match *m, int i, float dt, float *face)
{
    const Player *p = &m->players[i];
    AnimInput a;
    memset(&a, 0, sizeof a);
    a.speed = sqrtf(p->vx * p->vx + p->vz * p->vz);
    run_phase[i] += a.speed * dt * 6.2832f / anim_stride(a.speed);
    if (run_phase[i] > 62.832f) run_phase[i] -= 62.832f;
    a.phase = run_phase[i];
    a.time = anim_time + i * 0.37f;
    a.kick = p->kick_anim > 0.0f ? 1.0f - p->kick_anim / 0.3f : -1.0f;
    a.kick_left = p->data.foot == 1;
    a.kick_type = p->kick_type == KICK_HEADER ? 1 : p->kick_type == KICK_VOLLEY ? 2 : p->kick_type == KICK_CHIP ? 3 : 0;
    a.tackle_kind = p->tackle_kind;
    a.tackle = p->tackle_timer > 0.0f ? 1.0f - p->tackle_timer / (p->tackle_kind ? 0.45f : 0.3f) : -1.0f;
    float skill_len = p->skill_type == SKILL_ROULETTE ? 0.4f : p->skill_type == SKILL_FAKE ? 0.35f : 0.3f;
    a.skill = p->skill_timer > 0.0f ? 1.0f - p->skill_timer / skill_len : -1.0f;
    a.skill_type = p->skill_type;
    a.stumble = p->stumble_timer > 0.0f ? 1.0f - fminf(1.0f, p->stumble_timer / 0.5f) : -1.0f;
    a.jockey = p->jockey;
    a.lean = -p->turn_rate * fminf(a.speed, 8.0f) * 0.012f;
    if (p->keeper_action != GK_NONE && p->action_timer > 0.0f) {
        static const float dur[4] = { 1.0f, 0.35f, 0.45f, 0.4f };
        a.keeper_action = p->keeper_action;
        a.action = 1.0f - p->action_timer / dur[p->keeper_action];
    }
    if (p->throw_anim > 0.0f) a.throwin = 2.0f - p->throw_anim / 0.4f;
    else if (m->setpiece && m->restart_type == RESTART_THROWIN && i == m->restart_taker) a.throwin = 1.0f;
    a.shielding = p->shielding;
    a.keeper = p->role == ROLE_GOALKEEPER;
    a.holding = m->ball.held_by == i && a.keeper;
    a.dive = p->dive_timer > 0.0f ? 1.0f - p->dive_timer / DIVE_TIME : -1.0f;
    a.dive_height = p->dive_height;
    /* sens du plongeon dans le repere du joueur : +x local = (cos f, -sin f) en monde */
    a.dive_side = p->dive_dir * -sinf(p->face) >= 0.0f ? 1.0f : -1.0f;
    a.celebrate = -1;
    *face = p->face;
    if (m->state == STATE_GOAL && m->scorer >= 0 && p->team == m->players[m->scorer].team && p->role == ROLE_FIELD) {
        a.celebrate = i == m->scorer ? m->celebration % 3 : 3;
        a.celebrate_t = GOAL_PAUSE - m->state_timer;
        if (a.celebrate_t < 0.0f) a.celebrate_t = 0.0f;
        if (a.celebrate == 1) *face = p->face + a.celebrate_t * 2.5f;   /* l'avion tourne */
        a.speed = 0.0f;
    }
    if (cine_on && cine.pose_on && cine.pose[i] != CINE_POSE_ENGINE) {
        a.celebrate = (int)cine.pose[i];
        a.celebrate_t = cine.pose_t + i * 0.21f;     /* desynchronise les joueurs */
        if (a.celebrate == 1) *face = p->face + a.celebrate_t * 2.5f;
        a.speed = 0.0f;
    }
    return a;
}

static void draw_player(const Match *m, int i, const uint32_t keepers[2], float dt)
{
    const Player *p = &m->players[i];
    const MatchTeam *t = &m->teams[p->team];
    int keeper = p->role == ROLE_GOALKEEPER;
    unsigned int shirt = render_rgb(keeper ? keepers[p->team] : t->shirt);
    unsigned int shorts = render_rgb(t->shorts);
    float face;
    AnimInput a = anim_from_match(m, i, dt, &face);

    lighting(0);
    draw_soft_shadow(p->x + 0.14f, p->z - 0.2f, 0.55f, 0.45f, pal->night ? 120 : 150);
    if (pal->night) draw_soft_shadow(p->x - 0.2f, p->z + 0.18f, 0.5f, 0.4f, 60);   /* second projecteur */
    if (i == m->human && !cine_on) {
        float pop = m->switch_flash < 0.3f ? (0.3f - m->switch_flash) * 3.0f : 0.0f;
        draw_marker_ring(p->x, p->z, p->face, pop + 0.5f + 0.5f * sinf(anim_time * 6.0f), COL_MARKER);
    } else if (i == m->human2 && !cine_on) {
        float pop = m->switch_flash2 < 0.3f ? (0.3f - m->switch_flash2) * 3.0f : 0.0f;
        draw_marker_ring(p->x, p->z, p->face, pop + 0.5f + 0.5f * sinf(anim_time * 6.0f), COL_MARKER2);
    }
    KitInfo ki;
    ki.shirt = keeper ? keepers[p->team] : t->shirt;
    ki.second = keeper ? 0x141414 : t->second;
    ki.pattern = keeper ? 0 : t->kit_pattern;
    ki.number = p->data.number;
    ki.slot = i;
    lighting(1);
    draw_body(p->x, p->z, face, &a, &p->data, keeper, shirt, shorts, &ki);
    lighting(0);

    /* le joueur controle est signale par l'anneau au sol et l'etiquette du HUD */
    if (i == next_switch && i != m->human && !cine_on) {
        /* prochain joueur selectionnable avec L : petit repere blanc */
        draw_marker_ring(p->x, p->z, p->face, 0.25f + 0.15f * sinf(anim_time * 5.0f), COL_NEXT);
    }
}

/* Trainee derriere le ballon sur les frappes puissantes : ruban vertical qui s'efface. */
#define TRAIL_N 10
static float trail[TRAIL_N][3];
static int trail_len;

static void update_trail(const Ball *b)
{
    float spd = sqrtf(b->vx * b->vx + b->vz * b->vz + b->vy * b->vy);
    if (spd < 13.0f || b->held_by >= 0) { if (trail_len > 0) trail_len--; return; }
    memmove(trail[1], trail[0], sizeof(float) * 3 * (TRAIL_N - 1));
    trail[0][0] = b->x; trail[0][1] = b->y; trail[0][2] = b->z;
    if (trail_len < TRAIL_N) trail_len++;
}

static void draw_trail(void)
{
    if (trail_len < 2) return;
    CVtx *v = (CVtx *)sceGuGetMemory(trail_len * 2 * sizeof(CVtx));
    for (int k = 0; k < trail_len; k++) {
        float f = 1.0f - (float)k / trail_len;
        float h = BALL_RADIUS * (0.9f * f + 0.1f);
        unsigned int c = RGBA(255, 250, 220, (int)(170 * f));
        v[k * 2] = (CVtx){ c, trail[k][0], trail[k][1] + h, trail[k][2] };
        v[k * 2 + 1] = (CVtx){ c, trail[k][0], trail[k][1] - h, trail[k][2] };
    }
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGumDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, trail_len * 2, 0, v);
}

/* Orientation du ballon : il roule autour de l'axe perpendiculaire a sa course (et tourne sur lui-meme
 * avec l'effet), integree image par image. */
static Mat4 ball_rot;
static int ball_rot_init;

static void axis_rotation(Mat4 *o, float ax, float ay, float az, float a)
{
    float c = cosf(a), s = sinf(a), t = 1.0f - c;
    mat_identity(o);
    o->m[0] = t * ax * ax + c;      o->m[1] = t * ax * ay + s * az; o->m[2] = t * ax * az - s * ay;
    o->m[4] = t * ax * ay - s * az; o->m[5] = t * ay * ay + c;      o->m[6] = t * ay * az + s * ax;
    o->m[8] = t * ax * az + s * ay; o->m[9] = t * ay * az - s * ax; o->m[10] = t * az * az + c;
}

static void update_ball_rotation(const Ball *b, float dt)
{
    if (!ball_rot_init) { mat_identity(&ball_rot); ball_rot_init = 1; }
    Mat4 r, o;
    float v = sqrtf(b->vx * b->vx + b->vz * b->vz);
    if (v > 0.05f && dt > 0.0f) {
        axis_rotation(&r, b->vz / v, 0.0f, -b->vx / v, v * dt / BALL_RADIUS);
        mat_mul(&o, &r, &ball_rot);
        ball_rot = o;
    }
    if (b->curl != 0.0f && dt > 0.0f) {
        axis_rotation(&r, 0.0f, 1.0f, 0.0f, b->curl * dt * 6.0f);
        mat_mul(&o, &r, &ball_rot);
        ball_rot = o;
    }
    /* re-orthonormalisation (Gram-Schmidt) contre la derive numerique */
    float *x = &ball_rot.m[0], *y = &ball_rot.m[4], *z = &ball_rot.m[8];
    float l = sqrtf(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]);
    for (int i = 0; i < 3; i++) x[i] /= l;
    float d = x[0] * y[0] + x[1] * y[1] + x[2] * y[2];
    for (int i = 0; i < 3; i++) y[i] -= d * x[i];
    l = sqrtf(y[0] * y[0] + y[1] * y[1] + y[2] * y[2]);
    for (int i = 0; i < 3; i++) y[i] /= l;
    z[0] = x[1] * y[2] - x[2] * y[1];
    z[1] = x[2] * y[0] - x[0] * y[2];
    z[2] = x[0] * y[1] - x[1] * y[0];
}

static void draw_ball(const Ball *b)
{
    int count;
    const CNVtx *v = mesh_ball(&count);
    Mat4 t, w;
    mat_translate(&t, b->x, b->y, b->z);
    mat_mul(&w, &t, &ball_rot);
    lighting(1);
    sceGuColorMaterial(GU_AMBIENT | GU_DIFFUSE);
    load_model(&w);
    sceGumDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_NORMAL_32BITF | GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                    count, 0, v);
    sceGuColorMaterial(0);
    lighting(0);
}

/* But : poteaux ronds, filet en mailles semi-transparentes (fond, toit et cotes). */
/* Point du filet, repousse vers l'arriere autour du point d'impact du ballon. */
static Vtx net_point(float x, float y, float z, float gx, float sgn, float amp, float iy, float iz)
{
    if (amp > 0.0f) {
        float dy = y - iy, dz = z - iz;
        float w = expf(-(dy * dy + dz * dz) / 0.35f);
        x += sgn * amp * w * (fabsf(x - gx) / 0.9f + 0.3f);
    }
    return (Vtx){ x, y, z };
}

static void draw_goal(const Match *m, float gx)
{
    float hw = m->goal_hw, h = m->goal_h;
    float r = m->has_keeper ? 0.07f : 0.05f;
    float sgn = gx > 0 ? 1.0f : -1.0f;
    float depth = m->has_keeper ? 0.9f : 0.45f;
    float bx = gx + sgn * depth, bh = h * 0.55f;           /* le filet descend vers l'arriere */
    draw_tube(gx, 0.0f, -hw, gx, h, -hw, r, r, COL_POST);
    draw_tube(gx, 0.0f, hw, gx, h, hw, r, r, COL_POST);
    draw_tube(gx, h, -hw - r, gx, h, hw + r, r, r, COL_POST);
    draw_tube(bx, 0.0f, -hw, bx, bh, -hw, r * 0.5f, r * 0.5f, RGBA(200, 200, 200, 255));
    draw_tube(bx, 0.0f, hw, bx, bh, hw, r * 0.5f, r * 0.5f, RGBA(200, 200, 200, 255));

    /* mailles : lignes du filet (fond incline, toit, deux cotes) ; le fond se gonfle sous le ballon apres un but */
    int nz = (int)(hw * 2.0f / 0.25f), ny = (int)(h / 0.25f);
    const int SEG = 4;
    int max = (nz + 1) * (2 + SEG * 2) + (ny + 1) * (6 + nz * 2) + 16;
    Vtx *v = (Vtx *)sceGuGetMemory(max * sizeof(Vtx));
    int n = 0;
    float amp = 0.0f, iy = 0.0f, iz = 0.0f;
    if (m->state == STATE_GOAL && m->ball.x * sgn > 0.0f) {
        float t = GOAL_PAUSE - m->state_timer;
        amp = (m->has_keeper ? 0.45f : 0.25f) * expf(-2.2f * t) * (1.0f - expf(-25.0f * t));
        iy = m->ball.y; iz = m->ball.z;
    }
#define NET_PT(xx, yy, zz) net_point(xx, yy, zz, gx, sgn, amp, iy, iz)
    for (int k = 0; k <= nz && n + 2 + SEG * 2 <= max; k++) {
        float z = -hw + k * (hw * 2.0f / nz);
        v[n++] = (Vtx){ gx, h, z };   v[n++] = NET_PT(bx, bh, z);           /* toit */
        for (int q = 0; q < SEG; q++) {                                      /* fond */
            v[n++] = NET_PT(bx, bh * (1.0f - (float)q / SEG), z);
            v[n++] = NET_PT(bx, bh * (1.0f - (float)(q + 1) / SEG), z);
        }
    }
    for (int k = 0; k <= ny && n + 6 + nz * 2 <= max; k++) {
        float t = (float)k / ny;
        float y = h * t, yb = bh * t;
        for (int q = 0; q < nz; q++) {                                       /* fond, horizontales */
            v[n++] = NET_PT(bx, yb, -hw + q * (hw * 2.0f / nz));
            v[n++] = NET_PT(bx, yb, -hw + (q + 1) * (hw * 2.0f / nz));
        }
        v[n++] = (Vtx){ gx, y, -hw };  v[n++] = NET_PT(bx, yb, -hw);        /* cotes */
        v[n++] = (Vtx){ gx, y, hw };   v[n++] = NET_PT(bx, yb, hw);
        float xt = gx + (bx - gx) * t;
        v[n++] = (Vtx){ xt, h + (bh - h) * t, -hw }; v[n++] = (Vtx){ xt, h + (bh - h) * t, hw };   /* toit */
    }
#undef NET_PT
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGuColor(RGBA(235, 235, 235, 150));
    sceGumDrawArray(GU_LINES, GU_VERTEX_32BITF | GU_TRANSFORM_3D, n, 0, v);
}

/* Panneau publicitaire ad (0..AD_COUNT-1) sur le segment (x0, z0) -> (x1, z1), de y0 a y1. */
static void ad_board(float x0, float z0, float x1, float z1, float y0, float y1, int ad, unsigned int tint)
{
    float a[3] = { x0, y1, z0 }, b[3] = { x1, y1, z1 }, c[3] = { x1, y0, z1 }, d[3] = { x0, y0, z0 };
    float v0 = (float)(ad % AD_COUNT) / AD_COUNT, v1 = v0 + 1.0f / AD_COUNT;
    tex_quad(a, b, c, d, 0.0f, v0 + 0.5f / (AD_H * AD_COUNT), 1.0f, v1 - 0.5f / (AD_H * AD_COUNT), tint);
}

/* Rangee de panneaux le long d'une droite (de 4 m chacun, la longueur est partagee au mieux). */
static void ad_row(float xa, float za, float xb, float zb, float y0, float y1, int first, unsigned int tint)
{
    float dx = xb - xa, dz = zb - za;
    float len = sqrtf(dx * dx + dz * dz);
    int n = (int)(len / 4.0f + 0.5f);
    if (n < 1) n = 1;
    for (int k = 0; k < n; k++) {
        float t0 = (float)k / n, t1 = (float)(k + 1) / n;
        ad_board(xa + dx * t0, za + dz * t0, xa + dx * t1, za + dz * t1, y0, y1, first + k * 3, tint);
    }
}

static void draw_walls(const Match *m)
{
    const float h = 0.9f, th = 0.3f;
    float hl = m->hl, hw = m->hw;
    draw_box(0.0f, h * 0.5f, -hw - th * 0.5f, hl * 2.0f + th * 2.0f, h, th, 0.0f, pal->wall);
    draw_box(0.0f, h * 0.5f,  hw + th * 0.5f, hl * 2.0f + th * 2.0f, h, th, 0.0f, pal->wall);
    float seg = hw - m->goal_hw;
    float zc = m->goal_hw + seg * 0.5f;
    for (int s = -1; s <= 1; s += 2) {
        float x = s * (hl + th * 0.5f);
        draw_box(x, h * 0.5f, -zc, th, h, seg, 0.0f, pal->wall);
        draw_box(x, h * 0.5f,  zc, th, h, seg, 0.0f, pal->wall);
    }
    /* chaperon clair sur le dessus des murets */
    draw_box(0.0f, h + 0.03f, -hw - th * 0.5f, hl * 2.0f + th * 2.0f + 0.06f, 0.06f, th + 0.06f, 0.0f, RGBA(230, 228, 220, 255));
    /* publicites peintes sur la face interieure du muret du fond et des cotes */
    bind_tex(ad_tex, AD_W, AD_H * AD_COUNT, GU_CLAMP, GU_CLAMP);
    unsigned int tint = pal->night ? RGBA(225, 225, 235, 255) : RGBA(255, 255, 255, 255);
    ad_row(-hl, -hw + 0.01f, hl, -hw + 0.01f, 0.05f, h - 0.05f, 0, tint);
    ad_row(-hl + 0.01f, hw, -hl + 0.01f, m->goal_hw, 0.05f, h - 0.05f, 5, shade(tint, 0.85f));
    ad_row(-hl + 0.01f, -m->goal_hw, -hl + 0.01f, -hw, 0.05f, h - 0.05f, 6, shade(tint, 0.85f));
    ad_row(hl - 0.01f, -hw, hl - 0.01f, -m->goal_hw, 0.05f, h - 0.05f, 2, shade(tint, 0.85f));
    ad_row(hl - 0.01f, m->goal_hw, hl - 0.01f, hw, 0.05f, h - 0.05f, 3, shade(tint, 0.85f));
    sceGuDisable(GU_TEXTURE_2D);
}

/* Sans murets : panneaux sur pieds derriere la ligne de fond et derriere les buts. */
static void draw_ad_boards(const Match *m)
{
    float hl = m->hl, hw = m->hw;
    float zb = -hw - 2.0f, xe = hl + 2.6f;
    draw_box(0.0f, 0.45f, zb - 0.08f, xe * 2.0f, 0.9f, 0.12f, 0.0f, RGBA(30, 30, 34, 255));
    bind_tex(ad_tex, AD_W, AD_H * AD_COUNT, GU_CLAMP, GU_CLAMP);
    unsigned int tint = pal->night ? RGBA(225, 225, 235, 255) : RGBA(255, 255, 255, 255);
    ad_row(-xe, zb, xe, zb, 0.0f, 0.9f, 1, tint);
    ad_row(-xe, hw * 0.9f, -xe, zb, 0.0f, 0.9f, 4, shade(tint, 0.85f));
    ad_row(xe, zb, xe, hw * 0.9f, 0.0f, 0.9f, 2, shade(tint, 0.85f));
    sceGuDisable(GU_TEXTURE_2D);
}

/* Tribune inclinee pleine de supporters derriere le terrain ; elle saute quand on marque. */
/* Excitation du public : monte sur les occasions, retombe doucement. */
static float crowd_excite;

static void draw_stand(const Match *m, float z_front, float x_half)
{
    float y0 = 1.0f, y1 = 4.6f, z1 = z_front - 4.2f;
    /* structure : dessous sombre et mur du fond */
    draw_box(0.0f, y0 * 0.5f, z_front - 0.3f, x_half * 2.0f, y0, 0.6f, 0.0f, RGBA(70, 70, 76, 255));
    draw_box(0.0f, (y1 + 1.4f) * 0.5f, z1 - 0.4f, x_half * 2.0f, y1 + 1.4f, 0.8f, 0.0f, RGBA(88, 84, 80, 255));
    bind_tex(crowd_tex, CROWD_W, CROWD_H, GU_REPEAT, GU_REPEAT);
    unsigned int tint = pal->night ? RGBA(170, 175, 200, 255) : RGBA(235, 230, 225, 255);
    /* segments de 4 m (une repetition de la texture) : le GE decoupe mal les tres grands triangles */
    int segs = (int)ceilf(x_half * 2.0f / 4.0f);
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGuShadeModel(GU_SMOOTH);
    for (int k = 0; k < segs; k++) {
        float xa = -x_half + k * 4.0f, xb = fminf(x_half, xa + 4.0f), ub = (xb - xa) / 4.0f;
        /* le public ondule doucement ; il saute sur les buts et se leve sur les occasions */
        float jump = 0.006f * sinf(anim_time * 2.3f + k * 1.7f + z_front);
        if (m->state == STATE_GOAL) jump += fabsf(sinf(anim_time * 10.0f + k * 0.9f)) * 0.06f;
        else jump += crowd_excite * fabsf(sinf(anim_time * 8.0f + k * 1.3f)) * 0.045f;
        sceGuTexOffset(0.0f, jump);
        TCVtx *v = (TCVtx *)sceGuGetMemory(4 * sizeof(TCVtx));
        v[0] = (TCVtx){ 0.0f, 0.0f, shade(tint, 0.8f), xa, y1, z1 };
        v[1] = (TCVtx){ ub, 0.0f, shade(tint, 0.8f), xb, y1, z1 };
        v[2] = (TCVtx){ 0.0f, 1.0f, tint, xa, y0, z_front };
        v[3] = (TCVtx){ ub, 1.0f, tint, xb, y0, z_front };
        sceGumDrawArray(GU_TRIANGLE_STRIP, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, 4, 0, v);
    }
    sceGuShadeModel(GU_FLAT);
    sceGuTexOffset(0.0f, 0.0f);
    sceGuDisable(GU_TEXTURE_2D);
    /* toit de la tribune */
    draw_box(0.0f, y1 + 1.5f, z1 + 1.2f, x_half * 2.0f + 0.4f, 0.12f, 3.2f, 0.0f, RGBA(200, 200, 205, 255));
}

/* Immeuble : bloc colore, facade a fenetres texturee, toit avec reservoir ou antenne. */
static void draw_building(float x, float z, float w, float h, float d, unsigned int color, int variant)
{
    draw_box(x, h * 0.5f, z, w, h, d, 0.0f, color);
    bind_tex(facade_tex, FACADE_TEX, FACADE_TEX, GU_REPEAT, GU_REPEAT);
    float zf = z + d * 0.5f + 0.02f;
    float a[3] = { x - w * 0.5f + 0.3f, h - 0.4f, zf }, b[3] = { x + w * 0.5f - 0.3f, h - 0.4f, zf };
    float c[3] = { x + w * 0.5f - 0.3f, 0.6f, zf }, dd[3] = { x - w * 0.5f + 0.3f, 0.6f, zf };
    tex_quad(a, b, c, dd, 0.0f, 0.0f, (w - 0.6f) / 6.0f, (h - 1.0f) / 6.0f, shade(color, 1.0f));
    sceGuDisable(GU_TEXTURE_2D);
    draw_box(x, h + 0.08f, z, w + 0.2f, 0.16f, d + 0.2f, 0.0f, shade(color, 0.7f));     /* acrotere */
    if (variant % 3 == 0) {
        draw_tube(x + w * 0.25f, h, z, x + w * 0.25f, h + 0.9f, z, 0.45f, 0.45f, RGBA(60, 90, 160, 255));
    } else if (variant % 3 == 1) {
        draw_tube(x - w * 0.3f, h, z, x - w * 0.3f, h + 2.2f, z, 0.04f, 0.04f, RGBA(60, 60, 60, 255));
        draw_box(x - w * 0.3f, h + 1.8f, z, 0.6f, 0.05f, 0.05f, 0.0f, RGBA(60, 60, 60, 255));
    }
}

/* Palmier : tronc courbe en trois troncons, palmes retombantes. */
static void draw_palm(float x, float z, float lean, float height)
{
    float px = x, py = 0.0f;
    for (int k = 0; k < 3; k++) {
        float nx = x + lean * (k + 1) * (k + 1) * 0.12f, ny = height * (k + 1) / 3.0f;
        draw_tube(px, py, z, nx, ny, z, 0.2f - k * 0.03f, 0.17f - k * 0.03f, RGBA(130, 96, 62, 255));
        px = nx; py = ny;
    }
    CVtx *v = (CVtx *)sceGuGetMemory(9 * 9 * sizeof(CVtx));
    int n = 0;
    for (int f = 0; f < 9; f++) {
        float a = f * 6.2832f / 9.0f + 0.3f;
        float dx = cosf(a), dz = sinf(a);
        float len = 2.2f;
        unsigned int c0 = RGBA(60, 150, 56, 255), c1 = RGBA(34, 104, 40, 255);
        /* palme : trois points le long d'une courbe, largeur au milieu */
        float mx = px + dx * len * 0.5f, my = py + 0.35f, mz = z + dz * len * 0.5f;
        float ex = px + dx * len, ey = py - 0.9f, ez = z + dz * len;
        float sx = -dz * 0.35f, sz = dx * 0.35f;
        v[n++] = (CVtx){ c0, px, py, z };
        v[n++] = (CVtx){ c0, mx + sx, my, mz + sz };
        v[n++] = (CVtx){ c1, mx - sx, my, mz - sz };
        v[n++] = (CVtx){ c1, mx + sx, my, mz + sz };
        v[n++] = (CVtx){ c1, mx - sx, my, mz - sz };
        v[n++] = (CVtx){ shade(c1, 0.8f), ex, ey, ez };
        v[n++] = (CVtx){ c0, px, py, z };
        v[n++] = (CVtx){ c0, mx + sx, my, mz + sz };
        v[n++] = (CVtx){ c0, mx - sx, my, mz - sz };
    }
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGuShadeModel(GU_SMOOTH);
    sceGumDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, n, 0, v);
    sceGuShadeModel(GU_FLAT);
}

/* Pylone d'eclairage avec sa rampe de projecteurs (matchs de nuit). */
static void draw_floodlight(float x, float z)
{
    draw_tube(x, 0.0f, z, x, 9.0f, z, 0.18f, 0.12f, RGBA(150, 150, 158, 255));
    draw_box(x, 9.3f, z, 1.8f, 0.9f, 0.3f, 0.0f, RGBA(60, 60, 66, 255));
    draw_box(x, 9.3f, z + 0.17f, 1.6f, 0.7f, 0.05f, 0.0f, RGBA(255, 252, 230, 255));
}

/* Decor autour du terrain (§5) : panneaux, tribune, immeubles a fenetres, palmiers, projecteurs. */
static void draw_decor(const Match *m)
{
    static const unsigned int building[6] = {
        RGBA(214, 180, 128, 255), RGBA(190, 120, 86, 255), RGBA(228, 218, 196, 255), RGBA(128, 150, 172, 255),
        RGBA(210, 150, 160, 255), RGBA(160, 190, 140, 255)
    };
    static const unsigned int towers[3] = { RGBA(150, 150, 156, 255), RGBA(176, 170, 160, 255), RGBA(120, 126, 136, 255) };
    static const unsigned int awnings[5] = { RGBA(220, 50, 40, 255), RGBA(40, 120, 210, 255), RGBA(250, 190, 30, 255),
                                             RGBA(40, 160, 80, 255), RGBA(230, 110, 30, 255) };
    float hl = m->hl, hw = m->hw;
    int urban = m->settings.surface == SURFACE_URBAN;
    if (m->settings.bounds == BOUNDS_OUTS) draw_ad_boards(m);
    float zs = m->settings.bounds == BOUNDS_OUTS ? -hw - 2.6f : -hw - 0.5f;
    /* public : tribune plus ou moins longue */
    static const float stand_len[3] = { 0.45f, 0.8f, 1.0f };
    draw_stand(m, zs, hl * stand_len[amb_crowd]);
    /* banderoles accrochees devant la tribune */
    {
        unsigned int bc = render_rgb(amb_banner);
        int nb = amb_crowd + 2;
        for (int k = 0; k < nb; k++) {
            float bx = (k - (nb - 1) * 0.5f) * hl * stand_len[amb_crowd] * 1.6f / nb;
            float sway = 0.04f * sinf(anim_time * 2.0f + k);
            draw_box(bx, 1.35f, zs - 0.62f + sway, 2.2f, 0.55f, 0.05f, 0.0f, (k & 1) ? bc : shade(bc, 0.75f));
            draw_box(bx, 1.35f, zs - 0.6f + sway, 1.4f, 0.14f, 0.06f, 0.0f, RGBA(250, 250, 250, 255));
        }
    }
    /* supporters debout derriere les buts quand le stade est plein */
    if (amb_crowd == 2) {
        for (int side = -1; side <= 1; side += 2)
            for (int k = 0; k < 9; k++) {
                float fz = (k - 4) * 0.9f, fx = side * (hl + (m->settings.bounds == BOUNDS_OUTS ? 2.6f : 1.4f) + (k & 1) * 0.5f);
                float hop = m->state == STATE_GOAL ? fabsf(sinf(anim_time * 9.0f + k)) * 0.25f : 0.03f * sinf(anim_time * 3.0f + k);
                unsigned int shirt = (k % 3 == 0) ? render_rgb(amb_banner) : awnings[(k * 3 + (side > 0)) % 5];
                draw_box(fx, 0.75f + hop, fz, 0.35f, 0.9f, 0.3f, 0.0f, shirt);
                draw_box(fx, 1.32f + hop, fz, 0.22f, 0.24f, 0.22f, 0.0f, RGBA(96, 62, 40, 255));
            }
    }
    int n = (int)(hl / 4.0f) + 2;
    if (amb_stadium == 2) {
        /* front de mer : la mer et une digue a la place des immeubles */
        draw_box(0.0f, 0.05f, zs - 30.0f, 200.0f, 0.1f, 40.0f, 0.0f, pal->night ? RGBA(16, 30, 70, 255) : RGBA(40, 120, 190, 255));
        draw_box(0.0f, 0.5f, zs - 9.0f, hl * 2.0f + 30.0f, 1.0f, 1.2f, 0.0f, RGBA(206, 196, 170, 255));
        for (int k = -n; k <= n; k++) draw_palm(k * 6.0f + 2.0f, zs - 8.0f, (k & 1) ? 0.7f : -0.6f, 5.0f + (k & 3) * 0.5f);
    } else {
        /* immeubles derriere la tribune (plus hauts et gris dans la cite) */
        for (int k = -n; k <= n; k++) {
            float x = k * 7.5f;
            float h = 7.0f + (float)((k * 7 + 11) % 5) * (urban ? 2.6f : 1.4f);
            unsigned int col = building[(k + 12) % 6];
            if (amb_stadium == 3) { h = h * 1.9f + 6.0f; col = towers[(k + 12) % 3]; }
            if (amb_stadium == 1) h *= 0.8f;
            draw_building(x, zs - 9.5f, 6.6f, h, 4.0f, col, k + 12);
        }
    }
    if (amb_stadium == 1) {
        /* marche : etals couverts de baches colorees entre la tribune et les immeubles */
        for (int k = -n; k <= n; k++) {
            float x = k * 4.0f + 1.0f;
            unsigned int c = awnings[(k + 20) % 5];
            draw_box(x, 0.5f, zs - 6.0f, 3.0f, 1.0f, 1.6f, 0.0f, RGBA(150, 110, 70, 255));
            draw_box(x, 2.1f, zs - 6.0f, 3.4f, 0.12f, 2.2f, 0.0f, c);
            draw_box(x - 1.6f, 1.05f, zs - 5.0f, 0.08f, 2.1f, 0.08f, 0.0f, RGBA(90, 70, 50, 255));
            draw_box(x + 1.6f, 1.05f, zs - 5.0f, 0.08f, 2.1f, 0.08f, 0.0f, RGBA(90, 70, 50, 255));
        }
    }
    /* palmiers aux coins, plus nombreux en urbain */
    for (int sx = -1; sx <= 1; sx += 2) {
        draw_palm(sx * (hl * 0.8f + 2.0f), zs - 1.5f, sx * 0.8f, 5.5f);
        draw_palm(sx * (hl + 3.5f), -hw * 0.3f, -sx * 0.6f, 4.8f);
        if (urban) draw_palm(sx * (hl + 3.5f), hw * 0.6f, -sx * 0.5f, 4.2f);
    }
    if (pal->night)
        for (int sx = -1; sx <= 1; sx += 2) {
            draw_floodlight(sx * (hl + 4.0f), zs - 2.0f);
            draw_floodlight(sx * (hl + 4.0f), hw + 6.0f);
        }
}

/* Meteo par-dessus la scene : rideau de pluie, brume de poussiere qui derive, voile du soir. */
static void begin_2d(int textured);
static float weather_t;
static void draw_weather(float dt)
{
    weather_t += dt;
    if (cur_weather == WEATHER_CLEAR) return;
    begin_2d(0);
    sceGuShadeModel(GU_SMOOTH);
    if (cur_weather == WEATHER_RAIN) {
        /* voile gris puis gouttes : traits obliques qui tombent vite */
        CVtx *q = (CVtx *)sceGuGetMemory(4 * sizeof(CVtx));
        q[0] = (CVtx){ RGBA(110, 120, 138, 90), 0.0f, 0.0f, 0.0f };
        q[1] = (CVtx){ RGBA(110, 120, 138, 90), (float)SCR_WIDTH, 0.0f, 0.0f };
        q[2] = (CVtx){ RGBA(80, 90, 108, 40), 0.0f, (float)SCR_HEIGHT, 0.0f };
        q[3] = (CVtx){ RGBA(80, 90, 108, 40), (float)SCR_WIDTH, (float)SCR_HEIGHT, 0.0f };
        sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, 0, q);
        const int drops = 150;
        CVtx *v = (CVtx *)sceGuGetMemory((size_t)drops * 2 * sizeof(CVtx));
        for (int k = 0; k < drops; k++) {
            unsigned int h = (unsigned int)k * 2654435761u;
            float speed = 380.0f + (float)(h % 160u);
            float x0 = (float)((h >> 8) % (unsigned int)(SCR_WIDTH + 80));
            float y = fmodf((float)((h >> 16) % 272u) + weather_t * speed, (float)SCR_HEIGHT + 30.0f) - 15.0f;
            float x = x0 - (y + 15.0f) * 0.25f;
            float len = 14.0f + (float)(h % 9u);
            v[k * 2] = (CVtx){ RGBA(210, 220, 240, 0), x, y, 0.0f };
            v[k * 2 + 1] = (CVtx){ RGBA(230, 238, 255, 210), x - len * 0.25f, y + len, 0.0f };
        }
        sceGuDrawArray(GU_LINES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, drops * 2, 0, v);
    } else if (cur_weather == WEATHER_DUST) {
        /* brume ocre plus dense en haut, et volutes qui traversent l'ecran */
        CVtx *q = (CVtx *)sceGuGetMemory(4 * sizeof(CVtx));
        q[0] = (CVtx){ RGBA(214, 168, 108, 150), 0.0f, 0.0f, 0.0f };
        q[1] = (CVtx){ RGBA(214, 168, 108, 150), (float)SCR_WIDTH, 0.0f, 0.0f };
        q[2] = (CVtx){ RGBA(200, 150, 90, 70), 0.0f, (float)SCR_HEIGHT, 0.0f };
        q[3] = (CVtx){ RGBA(200, 150, 90, 70), (float)SCR_WIDTH, (float)SCR_HEIGHT, 0.0f };
        sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, 0, q);
        for (int k = 0; k < 5; k++) {
            float w = 160.0f + k * 30.0f;
            float x = fmodf(weather_t * (40.0f + k * 12.0f) + k * 137.0f, (float)SCR_WIDTH + w) - w;
            float y = 40.0f + k * 44.0f + 8.0f * sinf(weather_t * 0.7f + k);
            CVtx *s2 = (CVtx *)sceGuGetMemory(4 * sizeof(CVtx));
            unsigned int c0 = RGBA(236, 196, 136, 0), c1 = RGBA(236, 196, 136, 95);
            s2[0] = (CVtx){ c0, x, y, 0.0f };
            s2[1] = (CVtx){ c1, x + w * 0.5f, y - 10.0f, 0.0f };
            s2[2] = (CVtx){ c0, x + 10.0f, y + 26.0f, 0.0f };
            s2[3] = (CVtx){ c0, x + w, y + 14.0f, 0.0f };
            sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, 0, s2);
        }
    } else if (cur_weather == WEATHER_EVENING) {
        /* vignettage bleute sur les bords */
        CVtx *q = (CVtx *)sceGuGetMemory(8 * sizeof(CVtx));
        unsigned int e = RGBA(8, 10, 40, 180), c = RGBA(20, 18, 60, 70);
        q[0] = (CVtx){ e, 0.0f, 0.0f, 0.0f };
        q[1] = (CVtx){ e, (float)SCR_WIDTH, 0.0f, 0.0f };
        q[2] = (CVtx){ c, 0.0f, 60.0f, 0.0f };
        q[3] = (CVtx){ c, (float)SCR_WIDTH, 60.0f, 0.0f };
        q[4] = (CVtx){ c, 0.0f, (float)SCR_HEIGHT - 50.0f, 0.0f };
        q[5] = (CVtx){ c, (float)SCR_WIDTH, (float)SCR_HEIGHT - 50.0f, 0.0f };
        q[6] = (CVtx){ e, 0.0f, (float)SCR_HEIGHT, 0.0f };
        q[7] = (CVtx){ e, (float)SCR_WIDTH, (float)SCR_HEIGHT, 0.0f };
        sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, 0, q);
        sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, 0, q + 4);
    }
    sceGuShadeModel(GU_FLAT);
    sceGuEnable(GU_DEPTH_TEST);
}

static int replay_cam, replay_cut;

void render_set_replay_camera(int mode)
{
    if (mode && mode != replay_cam) replay_cut = 1;     /* changement de plan net */
    replay_cam = mode;
}

void render_set_cine(const RenderCine *c)
{
    cine_on = c != (const RenderCine *)0;
    if (c) cine = *c;
}

/* Trophee en volumes simples : socle, pied, coupe et anses (ou bouclier de championnat). */
static void draw_trophy(void)
{
    float x = cine.trophy_pos[0], y = cine.trophy_pos[1], z = cine.trophy_pos[2], k = cine.trophy_scale;
    unsigned int metal = render_rgb(cine.trophy_color), base = RGBA(40, 30, 24, 255);
    unsigned int shine = scale_rgb(metal, 1.2f), inner = shade(metal, 0.55f);
    draw_soft_shadow(x + 0.1f * k, z - 0.1f * k, 0.5f * k, 0.4f * k, 120);
    if (y < 0.05f) draw_box(x, y + 0.12f * k, z, 0.5f * k, 0.24f * k, 0.5f * k, anim_time * 0.4f, base);
    float y0 = y + (y < 0.05f ? 0.24f * k : 0.0f);
    if (cine.trophy == 2) {
        /* bouclier : grand disque vertical sur un pied */
        /* bouclier : disque plein (deux cones tres plats), tranche et embleme */
        float yc = y0 + 0.75f * k;
        draw_tube(x, y0, z, x, y0 + 0.35f * k, z, 0.08f * k, 0.06f * k, metal);
        draw_tube(x, yc, z - 0.04f * k, x, yc, z + 0.04f * k, 0.42f * k, 0.42f * k, shade(metal, 0.8f));
        draw_tube(x, yc, z + 0.04f * k, x, yc, z + 0.09f * k, 0.42f * k, 0.0f, metal);
        draw_tube(x, yc, z - 0.04f * k, x, yc, z - 0.09f * k, 0.42f * k, 0.0f, metal);
        draw_tube(x, yc, z + 0.08f * k, x, yc, z + 0.12f * k, 0.22f * k, 0.0f, shine);
        return;
    }
    draw_tube(x, y0, z, x, y0 + 0.08f * k, z, 0.2f * k, 0.16f * k, metal);
    draw_tube(x, y0 + 0.08f * k, z, x, y0 + 0.42f * k, z, 0.05f * k, 0.07f * k, metal);
    draw_tube(x, y0 + 0.42f * k, z, x, y0 + 0.62f * k, z, 0.07f * k, 0.24f * k, metal);
    draw_tube(x, y0 + 0.62f * k, z, x, y0 + 0.86f * k, z, 0.24f * k, 0.3f * k, shine);
    draw_tube(x, y0 + 0.86f * k, z, x, y0 + 0.74f * k, z, 0.29f * k, 0.0f, inner);    /* fond de la coupe */
    float ca = cosf(anim_time * 0.4f), sa = sinf(anim_time * 0.4f);
    for (int s = -1; s <= 1; s += 2) {
        float hx = x + s * 0.3f * k * ca, hz = z - s * 0.3f * k * sa;
        float ox = x + s * 0.45f * k * ca, oz = z - s * 0.45f * k * sa;
        draw_tube(hx, y0 + 0.82f * k, hz, ox, y0 + 0.74f * k, oz, 0.03f * k, 0.03f * k, metal);
        draw_tube(ox, y0 + 0.74f * k, oz, hx, y0 + 0.58f * k, hz, 0.03f * k, 0.03f * k, metal);
    }
}

/* Pluie de confettis : positions pseudo-aleatoires stables, chute et tourbillon. */
static void draw_confetti(void)
{
    int n = cine.confetti > 96 ? 96 : cine.confetti;
    unsigned int c0 = render_rgb(cine.confetti_col[0]), c1 = render_rgb(cine.confetti_col[1]);
    unsigned int c2 = RGBA(250, 245, 230, 255);
    for (int i = 0; i < n; i++) {
        unsigned int h = (unsigned int)i * 2654435761u;
        float rx = ((h >> 4) & 1023) / 1023.0f - 0.5f, rz = ((h >> 14) & 1023) / 1023.0f - 0.5f;
        float sp = 0.6f + ((h >> 24) & 255) / 255.0f * 0.8f;
        float fall = fmodf(anim_time * sp + rx * 7.0f + 8.0f, 6.0f);
        float px = cine.at[0] + rx * 14.0f + sinf(anim_time * 2.0f + i) * 0.4f;
        float pz = cine.at[2] + rz * 10.0f + cosf(anim_time * 1.7f + i) * 0.4f;
        unsigned int c = i % 3 == 0 ? c0 : i % 3 == 1 ? c1 : c2;
        draw_box(px, 6.0f - fall, pz, 0.09f, 0.02f, 0.06f, anim_time * 3.0f + i, c);
    }
}

/* Joueur le plus proche du ballon (gros plan du ralenti). */
static int nearest_to_ball(const Match *m)
{
    int best = -1;
    float bd = 1e9f;
    for (int i = 0; i < m->num_players; i++) {
        float dx = m->players[i].x - m->ball.x, dz = m->players[i].z - m->ball.z, d = dx * dx + dz * dz;
        if (d < bd) { bd = d; best = i; }
    }
    return best;
}

static void update_camera(const Match *m, float dt)
{
    if (cine_on) {
        cam_eye = (ScePspFVector3){ cine.eye[0], cine.eye[1], cine.eye[2] };
        cam_at = (ScePspFVector3){ cine.at[0], cine.at[1], cine.at[2] };
        return;
    }
    if (replay_cam) {
        float side = m->ball.x >= 0.0f ? 1.0f : -1.0f;
        float a = replay_cut ? 1.0f : fminf(1.0f, 3.0f * dt + 0.02f);
        replay_cut = 0;
        float tx = m->ball.x, ty = fminf(m->ball.y, 1.5f) * 0.5f + 0.6f, tz = m->ball.z;
        float ex, ey, ez;
        switch (replay_cam) {
        case REPLAY_CAM_GOAL:      /* derriere le but, a hauteur d'homme : le tir arrive vers la camera */
            ex = side * (m->hl + 5.5f); ey = 2.6f; ez = m->ball.z * 0.35f;
            break;
        case REPLAY_CAM_HIGH:      /* plan large en hauteur : toute l'action */
            tx = m->ball.x * 0.6f; ty = 0.0f; tz = m->ball.z * 0.5f;
            ex = tx * 0.7f; ey = 10.5f; ez = tz + 12.0f;
            break;
        case REPLAY_CAM_CLOSE: {   /* gros plan sur le joueur au ballon */
            int k = nearest_to_ball(m);
            if (k >= 0) { tx = (m->players[k].x + m->ball.x) * 0.5f; tz = (m->players[k].z + m->ball.z) * 0.5f; }
            ty = 1.0f;
            ex = tx - side * 2.6f; ey = 1.7f; ez = tz + 4.2f;
            break;
        }
        default:                   /* basse et proche, en diagonale depuis le cote du but */
            ex = tx + side * 5.5f; ey = 3.2f; ez = tz + 8.5f;
            break;
        }
        cam_at.x += (tx - cam_at.x) * a;
        cam_at.y += (ty - cam_at.y) * a;
        cam_at.z += (tz - cam_at.z) * a;
        if (replay_cam == REPLAY_CAM_SIDE) { ex = cam_at.x + side * 5.5f; ez = cam_at.z + 8.5f; }
        cam_eye.x += (ex - cam_eye.x) * a;
        cam_eye.y += (ey - cam_eye.y) * a;
        cam_eye.z += (ez - cam_eye.z) * a;
        return;
    }
    /* Camera laterale qui suit le ballon (§6.5), lissee ; plus proche sur les petits terrains.
     * Distance, hauteur et reactivite reglables dans les options. */
    float k = fmaxf(0.75f, fminf(1.1f, m->hl / 20.0f)) * (0.8f + 0.1f * cam_distance);
    float lim = fmaxf(0.0f, m->hl - 6.0f * k);
    float tx = fmaxf(-lim, fminf(lim, m->ball.x));
    float tz = m->ball.z * 0.45f;
    float a = fminf(1.0f, (1.5f + 0.8f * cam_speed) * dt);
    cam_at.x += (tx - cam_at.x) * a;
    cam_at.y = 0.0f;
    cam_at.z += (tz - cam_at.z) * a;
    cam_eye.x = cam_at.x;
    cam_eye.y = (6.4f + 1.6f * cam_height) * k;
    cam_eye.z = cam_at.z + 14.0f * k;
}

void render_set_camera(int distance, int height, int speed)
{
    cam_distance = distance;
    cam_height = height;
    cam_speed = speed;
}

static void begin_2d(int textured);

/* ---------- API ---------- */

void render_init(void)
{
    build_cube();
    mesh_build_all();
    build_font();
    scenery_ads(ad_tex);
    scenery_crowd(crowd_tex, 1234u);
    scenery_facade(facade_tex);
    sceKernelDcacheWritebackAll();

    sceGuInit();
    sceGuStart(GU_DIRECT, gu_list);
    sceGuDrawBuffer(GU_PSM_8888, (void *)0, BUF_WIDTH);
    sceGuDispBuffer(SCR_WIDTH, SCR_HEIGHT, (void *)0x88000, BUF_WIDTH);
    sceGuDepthBuffer((void *)0x110000, BUF_WIDTH);
    sceGuOffset(2048 - (SCR_WIDTH / 2), 2048 - (SCR_HEIGHT / 2));
    sceGuViewport(2048, 2048, SCR_WIDTH, SCR_HEIGHT);
    sceGuDepthRange(65535, 0);
    sceGuScissor(0, 0, SCR_WIDTH, SCR_HEIGHT);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuDepthFunc(GU_GEQUAL);
    sceGuDisable(GU_CULL_FACE);
    sceGuShadeModel(GU_FLAT);
    sceGuEnable(GU_CLIP_PLANES);
    sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
    sceGuTexMode(GU_PSM_8888, 0, 0, 0);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuTexFilter(GU_NEAREST, GU_NEAREST);
    sceGuTexWrap(GU_CLAMP, GU_CLAMP);
    /* eclairage des joueurs et du ballon : soleil oblique + lumiere ambiante */
    ScePspFVector3 sun = { -0.338f, 0.845f, 0.507f };
    sceGuLight(0, GU_DIRECTIONAL, GU_DIFFUSE, &sun);
    sceGuLightColor(0, GU_DIFFUSE, RGBA(200, 195, 185, 255));
    sceGuAmbient(RGBA(95, 95, 105, 255));
    /* contre-jour froid : detache les joueurs du sol */
    ScePspFVector3 back = { 0.35f, 0.45f, -0.82f };
    sceGuLight(1, GU_DIRECTIONAL, GU_DIFFUSE, &back);
    sceGuLightColor(1, GU_DIFFUSE, RGBA(70, 85, 120, 255));
    sceGuColorMaterial(0);
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);
    draw_buffer = (void *)0;
}

void render_begin(void)
{
    sceGuStart(GU_DIRECT, gu_list);
    sceGuClearColor(pal->sky);
    sceGuClearDepth(0);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);
}

void render_scene(const Match *m, float dt)
{
    anim_time += dt;
    ensure_field(m);
    update_camera(m, dt);
    draw_sky();

    sceGuEnable(GU_DEPTH_TEST);
    sceGuEnable(GU_BLEND);          /* ombres semi-transparentes */
    sceGuDisable(GU_TEXTURE_2D);

    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(50.0f, (float)SCR_WIDTH / (float)SCR_HEIGHT, 1.0f, 120.0f);
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    ScePspFVector3 up = { 0.0f, 1.0f, 0.0f };
    sceGumLookAt(&cam_eye, &cam_at, &up);
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();

    bind_tex(ground_tex, GROUND_TEX, GROUND_TEX, GU_REPEAT, GU_REPEAT);
    sceGuShadeModel(GU_SMOOTH);
    sceGumDrawArray(GU_TRIANGLES, GU_TEXTURE_32BITF | GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                    ground_count, 0, ground_vtx);
    sceGuShadeModel(GU_FLAT);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuColor(pal->line);
    sceGumDrawArray(GU_TRIANGLES, GU_VERTEX_32BITF | GU_TRANSFORM_3D, line_count, 0, line_vtx);

    draw_decor(m);
    if (m->settings.bounds == BOUNDS_WALLS) draw_walls(m);
    draw_goal(m, -m->hl);
    draw_goal(m, m->hl);
    uint32_t keepers[2];
    keeper_colors(m, keepers);
    next_switch = m->state == STATE_PLAYING && !m->setpiece && !cine_on ? match_switch_candidate(m) : -1;
    if (!cine_on) draw_aim_arrow(m);
    for (int i = 0; i < m->num_players; i++)
        draw_player(m, i, keepers, dt);

    if (cine_on) {
        if (cine.trophy) draw_trophy();
        if (cine.confetti) draw_confetti();
        if (cine.hide_ball) return;
    }
    const Ball *b = &m->ball;
    float bs = fmaxf(0.12f, 0.26f - b->y * 0.03f);
    draw_soft_shadow(b->x + b->y * 0.3f, b->z - b->y * 0.45f, bs, bs * 0.85f, (int)fmaxf(50.0f, 170.0f - b->y * 30.0f));
    update_trail(b);
    if (m->events & (EV_CHANCE | EV_POST)) crowd_excite = 1.0f;
    crowd_excite *= 1.0f - fminf(1.0f, 0.9f * dt);
    draw_trail();
    update_ball_rotation(b, dt);
    draw_ball(b);
    draw_weather(dt);
}

void render_player_preview_pose(const PlayerData *d, uint32_t shirt, uint32_t shorts, float angle, int pose,
                                float shift)
{
    static float preview_phase;
    sceGuEnable(GU_DEPTH_TEST);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuClearDepth(0);
    sceGuClear(GU_DEPTH_BUFFER_BIT);
    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(40.0f, (float)SCR_WIDTH / (float)SCR_HEIGHT, 0.5f, 50.0f);
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    ScePspFVector3 eye = { 0.0f, 1.4f, 4.6f }, at = { -shift, 1.05f, 0.0f }, up = { 0.0f, 1.0f, 0.0f };
    sceGumLookAt(&eye, &at, &up);
    draw_disc(0.0f, 0.0f, 0.6f, COL_SHADOW);
    AnimInput a;
    memset(&a, 0, sizeof a);
    a.kick = a.tackle = a.skill = a.dive = -1.0f;
    a.celebrate = -1;
    a.time = anim_time;
    anim_time += 1.0f / 60.0f;
    float cyc = fmodf(anim_time, 2.4f);
    switch (pose) {
    case PREVIEW_RUN:
        a.speed = 5.5f;
        preview_phase += 5.5f / 60.0f * 6.2832f / anim_stride(5.5f);
        a.phase = preview_phase;
        break;
    case PREVIEW_KICK:      if (cyc < 0.6f) { a.kick = cyc / 0.6f; a.kick_left = d->foot == 1; } break;
    case PREVIEW_CELEBRATE: a.celebrate = 0; a.celebrate_t = fmodf(anim_time, 2.8f); break;
    case PREVIEW_AIRPLANE:  a.celebrate = 1; a.celebrate_t = 1.0f + fmodf(anim_time, 1.5f); break;
    case PREVIEW_SKILL:     if (cyc < 0.6f) a.skill = cyc / 0.6f; break;
    case PREVIEW_KEEPER:    a.keeper = 1; break;
    default: break;
    }
    KitInfo ki = { shirt, preview_second, preview_pattern, d->number, MAX_PLAYERS };
    lighting(1);
    draw_body(0.0f, 0.0f, angle, &a, d, pose == PREVIEW_KEEPER, render_rgb(shirt), render_rgb(shorts), &ki);
    lighting(0);
    preview_pattern = 0;
    preview_second = 0xF2F2F2;
}

void render_player_preview(const PlayerData *d, uint32_t shirt, uint32_t shorts, float angle)
{
    render_player_preview_pose(d, shirt, shorts, angle, PREVIEW_IDLE, 1.6f);
}

/* Logo de club (§8.2) : forme pleine couleur 1, motif central couleur 2. */
static void fan_2d(float cx, float cy, const float *px, const float *py, int n, unsigned int color)
{
    SVtx *v = (SVtx *)sceGuGetMemory((n + 2) * sizeof(SVtx));
    v[0] = (SVtx){ (short)cx, (short)cy, 0 };
    for (int k = 0; k <= n; k++) v[k + 1] = (SVtx){ (short)px[k % n], (short)py[k % n], 0 };
    sceGuColor(color);
    sceGuDrawArray(GU_TRIANGLE_FAN, GU_VERTEX_16BIT | GU_TRANSFORM_2D, n + 2, 0, v);
}

static void shape_points(int shape, float cx, float cy, float r, float *px, float *py, int *n)
{
    switch (shape) {
    case 1: {   /* ecusson */
        static const float sx[6] = { -1, 1, 1, 0.6f, 0, -0.6f }, sy[6] = { -1, -1, 0.2f, 0.75f, 1, 0.75f };
        for (int k = 0; k < 6; k++) { px[k] = cx + sx[k] * r; py[k] = cy + sy[k] * r; }
        *n = 6;
        break;
    }
    case 2:     /* etoile */
        for (int k = 0; k < 10; k++) {
            float a = -1.5708f + k * 0.6283f, rr = (k & 1) ? r * 0.45f : r;
            px[k] = cx + cosf(a) * rr; py[k] = cy + sinf(a) * rr;
        }
        *n = 10;
        break;
    case 3:     /* losange */
        px[0] = cx; py[0] = cy - r; px[1] = cx + r; py[1] = cy; px[2] = cx; py[2] = cy + r; px[3] = cx - r; py[3] = cy;
        *n = 4;
        break;
    default:    /* rond */
        for (int k = 0; k < 16; k++) { px[k] = cx + cosf(k * 0.3927f) * r; py[k] = cy + sinf(k * 0.3927f) * r; }
        *n = 16;
        break;
    }
}

void render_logo(int x, int y, int size, int shape, uint32_t c1, uint32_t c2)
{
    begin_2d(0);
    float px[16], py[16];
    int n;
    float cx = x + size * 0.5f, cy = y + size * 0.5f, r = size * 0.5f;
    shape_points(shape, cx, cy, r, px, py, &n);
    fan_2d(cx, cy, px, py, n, RGBA(20, 20, 20, 255));
    shape_points(shape, cx, cy, r - 2.0f, px, py, &n);
    fan_2d(cx, cy, px, py, n, render_rgb(c1));
    shape_points(shape, cx, cy, r * 0.45f, px, py, &n);
    fan_2d(cx, cy, px, py, n, render_rgb(c2));
}

static void begin_2d(int textured)
{
    sceGuDisable(GU_DEPTH_TEST);
    sceGuEnable(GU_BLEND);
    if (textured) {
        sceGuEnable(GU_TEXTURE_2D);
    } else {
        sceGuDisable(GU_TEXTURE_2D);
    }
}

void render_rect(int x, int y, int w, int h, unsigned int color)
{
    begin_2d(0);
    SVtx *v = (SVtx *)sceGuGetMemory(2 * sizeof(SVtx));
    v[0] = (SVtx){ (short)x, (short)y, 0 };
    v[1] = (SVtx){ (short)(x + w), (short)(y + h), 0 };
    sceGuColor(color);
    sceGuDrawArray(GU_SPRITES, GU_VERTEX_16BIT | GU_TRANSFORM_2D, 2, 0, v);
}

/* Quadrilatere 2D a couleurs par sommet (degrades, bandeaux inclines). Ordre : haut-gauche, haut-droit,
 * bas-droit, bas-gauche. */
void render_quad(const float xy[8], const unsigned int col[4])
{
    begin_2d(0);
    CVtx *v = (CVtx *)sceGuGetMemory(4 * sizeof(CVtx));
    static const int order[4] = { 0, 1, 3, 2 };     /* bande de deux triangles */
    for (int k = 0; k < 4; k++) {
        int i = order[k];
        v[k] = (CVtx){ col[i], xy[i * 2], xy[i * 2 + 1], 0.0f };
    }
    sceGuShadeModel(GU_SMOOTH);
    sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, 0, v);
    sceGuShadeModel(GU_FLAT);
}

/* Position a l'ecran d'un point du terrain (camera du match) ; 0 si derriere la camera. */
int render_project(float x, float y, float z, float *sx, float *sy)
{
    float fx = cam_at.x - cam_eye.x, fy = cam_at.y - cam_eye.y, fz = cam_at.z - cam_eye.z;
    float l = sqrtf(fx * fx + fy * fy + fz * fz);
    fx /= l; fy /= l; fz /= l;
    float rx = -fz, rz = fx;                       /* droite = avant x haut */
    float rl = sqrtf(rx * rx + rz * rz);
    rx /= rl; rz /= rl;
    float ux = -rz * fy, uy = rz * fx - rx * fz, uz = rx * fy;   /* haut = droite x avant */
    float dx = x - cam_eye.x, dy = y - cam_eye.y, dz = z - cam_eye.z;
    float d = dx * fx + dy * fy + dz * fz;
    if (d < 0.5f) return 0;
    float f = SCR_HEIGHT * 0.5f / tanf(25.0f * GU_PI / 180.0f);
    *sx = SCR_WIDTH * 0.5f + (dx * rx + dz * rz) * f / d;
    *sy = SCR_HEIGHT * 0.5f - (dx * ux + dy * uy + dz * uz) * f / d;
    return 1;
}

int render_text_width(const char *s, int scale)
{
    return font_text_width(s, scale);
}

/* Texte lisse : chaque glyphe est un sprite de la planche 4 bits (palette blanc -> transparent).
 * y est le haut des majuscules, comme avec l'ancienne police 8x8. */
static void text_pass(float x, float y, int scale, unsigned int color, const char *s, int n)
{
    float f;
    const FontFace *face = font_face(scale, &f);
    TVtx *v = (TVtx *)sceGuGetMemory(n * 2 * sizeof(TVtx));
    float base = y + face->cap * f, cx = x;
    int k = 0;
    while (*s && k < n) {
        const FontGlyph *g = &face->glyphs[font_index(font_next_cp(&s))];
        float gx = cx + g->ox * f, gy = base + g->oy * f;
        v[k * 2]     = (TVtx){ g->x, g->y, (short)(gx + 0.5f), (short)(gy + 0.5f), 0 };
        v[k * 2 + 1] = (TVtx){ (unsigned short)(g->x + g->w), (unsigned short)(g->y + g->h),
                               (short)(gx + g->w * f + 0.5f), (short)(gy + g->h * f + 0.5f), 0 };
        cx += g->adv4 * f * 0.25f;
        k++;
    }
    sceGuClutMode(GU_PSM_8888, 0, 0x0F, 0);
    sceGuClutLoad(2, font_clut);
    sceGuTexMode(GU_PSM_T4, 0, 0, 0);
    sceGuTexImage(0, face->tex_w, face->tex_h, face->tex_w, face->tex);
    sceGuTexFunc(GU_TFX_MODULATE, GU_TCC_RGBA);
    sceGuTexFilter(f == 1.0f ? GU_NEAREST : GU_LINEAR, f == 1.0f ? GU_NEAREST : GU_LINEAR);
    sceGuTexWrap(GU_CLAMP, GU_CLAMP);
    sceGuColor(color);
    sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_VERTEX_16BIT | GU_TRANSFORM_2D, k * 2, 0, v);
}

void render_text(int x, int y, int scale, unsigned int color, const char *s)
{
    int n = 0;
    for (const char *p = s; *p; n++) font_next_cp(&p);
    if (n == 0) return;
    begin_2d(1);
    unsigned int shadow = RGBA(0, 0, 0, (int)(((color >> 24) & 255) * 0.7f));
    text_pass(x + 1.0f, y + 1.0f, scale, shadow, s, n);   /* ombre */
    text_pass(x, y, scale, color, s, n);
}

void render_text_centered(int y, int scale, unsigned int color, const char *s)
{
    render_text((SCR_WIDTH - render_text_width(s, scale)) / 2, y, scale, color, s);
}

void render_end(void)
{
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    draw_buffer = sceGuSwapBuffers();
}

void render_shutdown(void)
{
    sceGuTerm();
}

void render_clear(unsigned int color)
{
    render_rect(0, 0, SCR_WIDTH, SCR_HEIGHT, color);
}
