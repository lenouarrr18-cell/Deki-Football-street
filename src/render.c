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
#include "skin.h"
#include "player_assets.h"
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
    amb_stadium = stadium < 0 || stadium > 4 ? 0 : stadium;
    amb_crowd = crowd < 0 || crowd > 2 ? 1 : crowd;
    amb_banner = stadium == 4 ? 0xFFC83Cu : banner & 0xFFFFFFu;   /* stade des champions : banderoles dorees */
}

void render_set_ball_style(int style)
{
    mesh_ball_style(style);
    sceKernelDcacheWritebackAll();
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
static ScePspFVector3 view_eye = { 0.0f, 14.0f, 18.0f };   /* oeil de la vue en cours (choix du LOD) */
static ScePspFVector3 cam_at = { 0.0f, 0.0f, 0.0f };
static float cam_fov = 50.0f;       /* champ vertical (degres), varie avec le zoom de la camera tele */
static float cam_near = 1.0f;       /* plan proche : recule en plan large pour la precision du z */
static float cam_lead_x, cam_lead_z;    /* anticipation du jeu (vitesse du ballon lissee) */
static float cam_shake;             /* tremblement sur les buts, poteaux et frappes lourdes */
static float cam_zoom = 1.0f;       /* zoom lisse */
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

/* Usure du terrain : herbe pelee devant les buts et au rond central, irreguliere (bruit de valeur). */
static unsigned int shade(unsigned int c, float f);
static float hashf2(int x, int z)
{
    unsigned int h = (unsigned int)(x * 73856093) ^ (unsigned int)(z * 19349663);
    h ^= h >> 13; h *= 1274126177u; h ^= h >> 16;
    return (float)(h & 0xFFFF) / 65535.0f;
}

static float ground_wear(float x, float z, float hl)
{
    float gx = hl - fabsf(x), w = 0.0f;
    float g = expf(-(gx * gx) / 10.0f - (z * z) / 6.0f);           /* surface de but */
    float c = expf(-(x * x + z * z) / 7.0f) * 0.5f;                 /* rond central */
    float lane = expf(-(z * z) / 3.0f) * 0.18f;                     /* axe du terrain, tres pietine */
    w = g + c + lane;
    w *= 0.65f + 0.7f * hashf2((int)floorf(x * 1.3f), (int)floorf(z * 1.3f));
    return fminf(0.85f, w);
}

static int built_wear_surface;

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
                unsigned int cc = c;
                if (inside) {
                    /* synthetique et terre : la matiere apparait ; beton et urbain : traces sombres */
                    float w = ground_wear(vx, vz, hl);
                    unsigned int worn = built_wear_surface == SURFACE_SYNTHETIC ? RGBA(150, 132, 84, 255)
                                      : built_wear_surface == SURFACE_DIRT ? RGBA(160, 92, 52, 255)
                                      : shade(c, 0.82f);
                    cc = mix_col(c, worn, w * (built_wear_surface == SURFACE_SYNTHETIC ? 0.55f : 0.45f));
                }
                v->color = scale_rgb(cc, boost * (inside ? ground_light(vx, vz, hl, hw, walls) : 0.8f));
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
    built_wear_surface = surf;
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

/* Ciel : degrade plein ecran dessine avant la scene, en trois teintes (zenith, milieu, lueur d'horizon).
 * La ligne d'horizon suit la camera (inclinaison et zoom) pour coller au paysage 3D. */
int render_project(float x, float y, float z, float *sx, float *sy);
static void draw_sky(void)
{
    float fx = cam_at.x - cam_eye.x, fz = cam_at.z - cam_eye.z, fl = sqrtf(fx * fx + fz * fz) + 1e-5f;
    float sx, hy = 150.0f;
    if (render_project(cam_eye.x + fx / fl * 2000.0f, cam_eye.y, cam_eye.z + fz / fl * 2000.0f, &sx, &hy) == 0) hy = 150.0f;
    hy = fmaxf(-40.0f, fminf((float)SCR_HEIGHT, hy));
    unsigned int mid = mix_col(pal->sky, pal->horizon, 0.45f);
    unsigned int glow = mix_col(pal->horizon, RGBA(255, 255, 255, 255), pal->night ? 0.05f : 0.25f);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuDisable(GU_TEXTURE_2D);
    float ys[4] = { 0.0f, hy * 0.55f, hy, (float)SCR_HEIGHT };
    unsigned int cs[4] = { pal->sky, mid, glow, pal->horizon };
    sceGuShadeModel(GU_SMOOTH);
    for (int k = 0; k < 3; k++) {
        if (ys[k + 1] <= ys[k]) continue;
        CVtx *v = (CVtx *)sceGuGetMemory(4 * sizeof(CVtx));
        v[0] = (CVtx){ cs[k], 0.0f, ys[k], 0.0f };
        v[1] = (CVtx){ cs[k], (float)SCR_WIDTH, ys[k], 0.0f };
        v[2] = (CVtx){ cs[k + 1], 0.0f, ys[k + 1], 0.0f };
        v[3] = (CVtx){ cs[k + 1], (float)SCR_WIDTH, ys[k + 1], 0.0f };
        sceGuDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_2D, 4, 0, v);
    }
    sceGuShadeModel(GU_FLAT);
    sceGuEnable(GU_DEPTH_TEST);
}

/* Brouillard de profondeur (perspective atmospherique) : les plans lointains se fondent dans la couleur
 * de l'horizon. Plus dense sous la pluie et dans la poussiere. */
static void fog_on(void)
{
    float n = 32.0f, f = 165.0f;
    if (cur_weather == WEATHER_RAIN) { n = 14.0f; f = 95.0f; }
    else if (cur_weather == WEATHER_DUST) { n = 16.0f; f = 100.0f; }
    else if (pal->night) { n = 30.0f; f = 150.0f; }
    sceGuFog(n, f, pal->horizon);
    sceGuEnable(GU_FOG);
}

static float hash1(int k)
{
    unsigned int h = (unsigned int)k * 2654435761u;
    h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
    return (float)(h & 0xFFFF) / 65535.0f;
}

/* Arriere-plans lointains : collines (ou montagnes) a 120 m, ville a 70 m, nuages a 170 m.
 * Ils defilent moins vite que le stade quand la camera pivote : c'est la parallaxe. */
static void draw_far_scenery(const Match *m)
{
    int urban = m->settings.surface == SURFACE_URBAN || amb_stadium == 3;
    unsigned int hill = pal->night ? RGBA(20, 28, 44, 255) : (urban ? RGBA(110, 118, 128, 255) : RGBA(88, 120, 96, 255));
    unsigned int hill_top = mix_col(hill, pal->horizon, 0.25f);
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGuShadeModel(GU_SMOOTH);
    /* collines : bande en arc de cercle derriere le stade, de -170 a +170 degres autour de l'arriere */
    {
        const int N = 48;
        CVtx *v = (CVtx *)sceGuGetMemory((N + 1) * 2 * sizeof(CVtx));
        for (int k = 0; k <= N; k++) {
            float a = 3.1416f * (0.06f + 0.88f * k / N);          /* angle depuis +x vers -z */
            float r = 125.0f;
            float x = cosf(a) * r, z = -sinf(a) * r + 10.0f;
            float h = 9.0f + 7.0f * sinf(k * 0.7f) * sinf(k * 0.23f + 1.0f) + 5.0f * hash1(k + 7);
            if (amb_stadium == 2 && fabsf(a - 1.5708f) < 0.7f) h = 1.0f;   /* la mer devant : horizon degage */
            v[k * 2] = (CVtx){ hill_top, x, h, z };
            v[k * 2 + 1] = (CVtx){ hill, x, -1.0f, z };
        }
        sceGumDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, (N + 1) * 2, 0, v);
    }
    /* ville lointaine : blocs plats face au terrain, fenetres allumees la nuit */
    {
        const int N = 26;
        CVtx *v = (CVtx *)sceGuGetMemory(N * 6 * sizeof(CVtx));
        int n = 0;
        for (int k = 0; k < N; k++) {
            float x = -95.0f + k * 7.6f + hash1(k * 3) * 3.0f;
            float w = 4.0f + hash1(k * 5) * 5.0f;
            float h = (urban ? 16.0f : 8.0f) + hash1(k * 11) * (urban ? 30.0f : 14.0f);
            if (amb_stadium == 2 && fabsf(x) < 60.0f) continue;          /* front de mer */
            float z = -72.0f - hash1(k * 13) * 12.0f;
            unsigned int c = mix_col(pal->night ? RGBA(30, 34, 50, 255) : RGBA(150, 146, 140, 255),
                                     pal->night ? RGBA(40, 44, 64, 255) : RGBA(196, 186, 170, 255), hash1(k * 17));
            unsigned int ct = shade(c, 1.08f);
            v[n++] = (CVtx){ c, x, 0.0f, z };  v[n++] = (CVtx){ c, x + w, 0.0f, z };  v[n++] = (CVtx){ ct, x + w, h, z };
            v[n++] = (CVtx){ c, x, 0.0f, z };  v[n++] = (CVtx){ ct, x + w, h, z };    v[n++] = (CVtx){ ct, x, h, z };
        }
        sceGumDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, n, 0, v);
        if (pal->night) {
            CVtx *w = (CVtx *)sceGuGetMemory(N * 8 * 6 * sizeof(CVtx));
            int q = 0;
            for (int k = 0; k < N; k++) {
                float x = -95.0f + k * 7.6f + hash1(k * 3) * 3.0f, bw = 4.0f + hash1(k * 5) * 5.0f;
                float h = (urban ? 16.0f : 8.0f) + hash1(k * 11) * (urban ? 30.0f : 14.0f);
                if (amb_stadium == 2 && fabsf(x) < 60.0f) continue;
                float z = -72.0f - hash1(k * 13) * 12.0f + 0.1f;
                for (int j = 0; j < 8; j++) {
                    if (hash1(k * 31 + j) < 0.45f) continue;
                    float wx = x + 0.6f + hash1(k * 7 + j) * (bw - 1.6f), wy = 1.5f + hash1(k * 19 + j * 3) * (h - 3.0f);
                    unsigned int lc = RGBA(255, 214, 140, 255);
                    w[q++] = (CVtx){ lc, wx, wy, z }; w[q++] = (CVtx){ lc, wx + 0.9f, wy, z }; w[q++] = (CVtx){ lc, wx + 0.9f, wy + 0.9f, z };
                    w[q++] = (CVtx){ lc, wx, wy, z }; w[q++] = (CVtx){ lc, wx + 0.9f, wy + 0.9f, z }; w[q++] = (CVtx){ lc, wx, wy + 0.9f, z };
                }
            }
            if (q) sceGumDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, q, 0, w);
        }
    }
    /* nuages (de jour) : grappes de disques doux, hors brouillard, qui derivent lentement */
    if (!pal->night && cur_weather != WEATHER_DUST) {
        sceGuDisable(GU_FOG);
        unsigned int cc = cur_weather == WEATHER_RAIN ? RGBA(120, 124, 132, 0) : RGBA(255, 255, 255, 0);
        int alpha = cur_weather == WEATHER_RAIN ? 200 : 150;
        for (int c = 0; c < 7; c++) {
            float cx = -180.0f + fmodf(c * 61.0f + anim_time * 0.8f, 360.0f);
            float cz = -160.0f - hash1(c) * 20.0f, cy = 42.0f + hash1(c + 9) * 22.0f;
            for (int b = 0; b < 4; b++) {
                float bx = cx + (b - 1.5f) * 9.0f, by = cy + hash1(c * 4 + b) * 4.0f, r = 9.0f + hash1(c * 5 + b) * 6.0f;
                CVtx *v = (CVtx *)sceGuGetMemory(14 * sizeof(CVtx));
                v[0] = (CVtx){ (cc & 0xFFFFFFu) | ((unsigned)alpha << 24), bx, by, cz };
                for (int k = 0; k <= 12; k++) {
                    float a = k * 6.2832f / 12.0f;
                    v[k + 1] = (CVtx){ cc, bx + cosf(a) * r * 1.6f, by + sinf(a) * r * 0.55f, cz };
                }
                sceGumDrawArray(GU_TRIANGLE_FAN, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, 14, 0, v);
            }
        }
        sceGuEnable(GU_FOG);
    }
    sceGuShadeModel(GU_FLAT);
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
/* 9.0 : mouvement humain. Etat par joueur : vitesse, elan et orientation lisses, fondu des postures,
 * melange inertiel des poses (anim_skeleton_ex). */
typedef struct {
    float speed, accel, face, lean, back, w_shield, w_jockey;
    float look_yaw, look_pitch, receive;   /* 9.1 : regard lisse, reception */
    int init;
    AnimState st;
} BodyMotion;
static BodyMotion motion[MAX_PLAYERS];
static Skeleton frame_skel[MAX_PLAYERS];

static float clamp01r(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

static float approach(float cur, float target, float rate, float dt)
{
    return cur + (target - cur) * (1.0f - expf(-rate * dt));
}

static float wrap_pi(float a)
{
    while (a > 3.14159265f) a -= 6.2831853f;
    while (a < -3.14159265f) a += 6.2831853f;
    return a;
}
static int next_switch = -1;
#define COL_NEXT   RGBA(255, 255, 255, 230)

typedef struct { unsigned int c[C_COUNT]; } Kit;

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
    k->c[C_HAIR2] = render_rgb(hair2_rgb(d->hair));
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
        sceGuEnable(GU_LIGHT2);
        sceGuShadeModel(GU_SMOOTH);
    } else {
        sceGuDisable(GU_LIGHT0);
        sceGuDisable(GU_LIGHT1);
        sceGuDisable(GU_LIGHT2);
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
/* Matrice d'ombre portee : ecrase la geometrie sur le sol (y = SHADOW_Y) le long de la lumiere.
 * (sx, sz) = deplacement de l'ombre par metre de hauteur. */
#define SHADOW_Y 0.04f
static void shadow_matrix(Mat4 *o, float sx, float sz)
{
    mat_identity(o);
    o->m[4] = sx; o->m[5] = 0.0f; o->m[6] = sz;
    o->m[13] = SHADOW_Y;
}

/* Debut / fin d'une passe d'ombres portees : noir translucide, et le test de profondeur strict empeche
 * deux triangles d'ombre de se superposer (pas de zones plus sombres aux recouvrements). */
static void shadow_begin(int alpha)
{
    lighting(0);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuEnable(GU_BLEND);
    sceGuDepthFunc(GU_GREATER);
    sceGuColor(RGBA(6, 8, 14, alpha));
}

static void shadow_end(void)
{
    sceGuDepthFunc(GU_GEQUAL);
}

/* Gabarit d'un joueur : hauteur (0,94..1,07) et carrure (0,94..1,08) selon une empreinte de son nom,
 * son poste (defenseurs plus costauds, ailiers plus fins) et sa puissance. */
static void player_build(const PlayerData *d, int keeper, float *hs, float *ws)
{
    unsigned h = 2166136261u;
    for (int i = 0; i < NAME_LEN && d->name[i]; i++) h = (h ^ (unsigned char)d->name[i]) * 16777619u;
    h ^= (unsigned)d->number * 2654435761u;
    float r1 = (float)(h & 1023u) / 1023.0f, r2 = (float)((h >> 10) & 1023u) / 1023.0f;
    float pw = (float)d->attr[ATTR_POWER] / 99.0f;
    *hs = 0.94f + 0.11f * r1 + (keeper ? 0.03f : 0.0f);
    *ws = 0.95f + 0.06f * r2 + 0.06f * pw + (d->position == POS_DEF ? 0.02f : 0.0f);
    if (*hs > 1.08f) *hs = 1.08f;
    if (*ws > 1.09f) *ws = 1.09f;
}

/* Pieces de l'ancien modele encore dessinees avec le corps realiste : bandeau et brassard. */
static int part_kept(MeshId m)
{
    return m == M_HEADBAND || m == M_ARMBAND;
}

/* Visage d'un joueur (0..SKIN_FACES-1), stable : empreinte du nom et du numero. */
static int player_face(const PlayerData *d)
{
    unsigned h = 2166136261u;
    for (int i = 0; i < NAME_LEN && d->name[i]; i++) h = (h ^ (unsigned char)d->name[i]) * 16777619u;
    h ^= (unsigned)d->skin * 40503u;
    return (int)((h >> 7) % SKIN_FACES);
}

/* Dessine un joueur complet a la position (x, z), oriente selon face.
 * Avec proj (matrice d'ombre), dessine seulement sa silhouette ecrasee au sol, sans couleur ni texture. */
static void draw_body_ex(float x, float z, float face, const AnimInput *a, const PlayerData *d, int keeper,
                         unsigned int shirt, unsigned int shorts, const KitInfo *ki, const Mat4 *proj)
{
    Skeleton sk;
    BodyPart parts[56];
    Kit kit;
    Mat4 t, r, root, w, base;
    if (a->pre) sk = *a->pre; else anim_skeleton(a, &sk);
    int n = mesh_body_parts(d->hair, d->accessory, keeper, parts, 56);
    make_kit(&kit, d, shirt, shorts);
    mat_translate(&t, x, 0.0f, z);
    mat_rot_y(&r, face);
    mat_mul(&base, &t, &r);
    {
        /* gabarit (8.0) : taille et carrure propres a chaque joueur, stables d'un match a l'autre */
        Mat4 sc, tmp;
        float hs, ws;
        player_build(d, keeper, &hs, &ws);
        mat_identity(&sc);
        sc.m[0] = ws; sc.m[5] = hs; sc.m[10] = 0.5f * (ws + 1.0f);
        tmp = base;
        mat_mul(&base, &tmp, &sc);
    }
    if (proj) mat_mul(&root, proj, &base);
    else root = base;
    /* 12.0 : corps realiste (maillage humain, skinning materiel) */
    {
        SkinLook lk;
        memset(&lk, 0, sizeof lk);
        lk.face = player_face(d);
        lk.skin = kit.c[C_SKIN];
        lk.kit = (ki && !proj) ? kit_get(ki->slot, ki->shirt, ki->second, ki->pattern, ki->number) : (const unsigned int *)0;
        lk.shirt = kit.c[C_SHIRT];
        lk.shorts = kit.c[C_SHORTS];
        lk.socks = kit.c[C_SOCK];
        lk.boots = kit.c[C_BOOT];
        lk.gloves = kit.c[C_GLOVE];
        lk.keeper = keeper;
        lk.hair = kit.c[C_HAIR];
        lk.hair2 = kit.c[C_HAIR2];
        lk.hair_style = d->hair;
        float dx = base.m[12] - view_eye.x, dy = base.m[13] - view_eye.y, dz = base.m[14] - view_eye.z;
        lk.lod = dx * dx + dy * dy + dz * dz > SKIN_LOD_DIST * SKIN_LOD_DIST;
        skin_draw(&root, &sk, &lk, proj != (const Mat4 *)0);
    }
    /* coiffures et accessoires : pieces de l'ancienne tete, recalees sur la nouvelle */
    Mat4 fit;
    skin_head_fit(&fit);
    int bone = -1;
    for (int i = 0; i < n; i++) {
        if (!part_kept(parts[i].mesh)) continue;
        if ((int)parts[i].bone != bone) {
            bone = parts[i].bone;
            mat_mul(&w, &root, &sk.bone[bone]);
            if (bone == B_HEAD) {
                Mat4 tmp = w;
                mat_mul(&w, &tmp, &fit);
            }
            load_model(&w);
        }
        const Mesh *me = mesh_get(parts[i].mesh);
        if (!proj) sceGuColor(kit.c[parts[i].color]);
        sceGumDrawArray(GU_TRIANGLE_STRIP, GU_NORMAL_32BITF | GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                        me->count, 0, me->v);
    }
    if (!proj) sceGuDisable(GU_TEXTURE_2D);
}

static void draw_body(float x, float z, float face, const AnimInput *a, const PlayerData *d, int keeper,
                      unsigned int shirt, unsigned int shorts, const KitInfo *ki)
{
    draw_body_ex(x, z, face, a, d, keeper, shirt, shorts, ki, (const Mat4 *)0);
}

static AnimInput anim_from_match(const Match *m, int i, float dt, float *face)
{
    const Player *p = &m->players[i];
    AnimInput a;
    memset(&a, 0, sizeof a);
    float raw_speed = sqrtf(p->vx * p->vx + p->vz * p->vz);
    BodyMotion *bm = &motion[i];
    if (!bm->init || dt > 0.25f) {
        /* premiere image ou saut (chargement, ralenti) : on se recale sans transition */
        bm->speed = raw_speed; bm->accel = 0.0f; bm->face = p->face; bm->lean = 0.0f; bm->back = 0.0f;
        bm->w_shield = (float)p->shielding; bm->w_jockey = (float)p->jockey;
        bm->init = 1;
    } else if (dt > 0.0f) {
        float prev = bm->speed;
        bm->speed = approach(bm->speed, raw_speed, 9.0f, dt);
        bm->accel = approach(bm->accel, (bm->speed - prev) / dt, 6.0f, dt);
        /* le corps pivote vite mais pas instantanement (le moteur peut retourner un joueur d'une image a
         * l'autre) ; pendant une frappe ou un tacle, il suit le moteur de pres */
        float rate = (p->kick_anim > 0.0f || p->tackle_timer > 0.0f || p->dive_timer > 0.0f) ? 30.0f : 13.0f;
        bm->face = wrap_pi(bm->face + wrap_pi(p->face - bm->face) * (1.0f - expf(-rate * dt)));
        bm->lean = approach(bm->lean, -p->turn_rate * fminf(raw_speed, 8.0f) * 0.012f, 7.0f, dt);
        bm->w_shield = approach(bm->w_shield, (float)p->shielding, 9.0f, dt);
        bm->w_jockey = approach(bm->w_jockey, (float)p->jockey, 8.0f, dt);
        /* course arriere : deplacement oppose a l'orientation du corps */
        float fwd = raw_speed > 0.3f ? (p->vx * sinf(p->face) + p->vz * cosf(p->face)) / raw_speed : 0.0f;
        bm->back = approach(bm->back, fwd < -0.3f ? clamp01r(-fwd, 0.0f, 1.0f) : 0.0f, 8.0f, dt);
    }
    a.speed = bm->speed;
    a.accel = bm->accel;
    a.back = bm->back;
    a.fade = 1;
    a.w_shield = bm->w_shield;
    a.w_jockey = bm->w_jockey;
    /* la foulee recule quand le joueur recule */
    float dir = 1.0f - 2.0f * bm->back;
    run_phase[i] += dir * a.speed * dt * 6.2832f / anim_stride(a.speed);
    if (run_phase[i] > 62.832f) run_phase[i] -= 62.832f;
    if (run_phase[i] < 0.0f) run_phase[i] += 62.832f;
    a.phase = run_phase[i];
    a.time = anim_time + i * 0.37f;
    a.kick = p->kick_anim > 0.0f ? 1.0f - p->kick_anim / 0.3f : -1.0f;
    a.kick_left = p->data.foot == 1;
    a.acro = p->acro_timer > 0.0f ? 1.0f - p->acro_timer / (p->acro_kind == 3 ? CHEST_ANIM : ACRO_ANIM) : -1.0f;
    a.acro_kind = p->acro_kind;
    a.kick_type = p->kick_type == KICK_HEADER ? 1 : p->kick_type == KICK_VOLLEY ? 2 : p->kick_type == KICK_CHIP ? 3 : 0;
    a.tackle_kind = p->tackle_kind;
    a.tackle = p->tackle_timer > 0.0f ? 1.0f - p->tackle_timer / (p->tackle_kind ? 0.45f : 0.3f) : -1.0f;
    float skill_len = p->skill_type == SKILL_ROULETTE ? 0.4f : p->skill_type == SKILL_FAKE ? 0.35f : 0.3f;
    a.skill = p->skill_timer > 0.0f ? 1.0f - p->skill_timer / skill_len : -1.0f;
    a.skill_type = p->skill_type;
    a.stumble = p->stumble_timer > 0.0f ? 1.0f - fminf(1.0f, p->stumble_timer / 0.5f) : -1.0f;
    a.jockey = p->jockey;
    a.lean = bm->lean;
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
    /* 9.1 : la tete suit le ballon (le porteur leve la tete par moments pour voir le jeu), et le receveur
     * d'une passe se prepare a la recevoir */
    {
        const Ball *b = &m->ball;
        float f = bm->face, dx = b->x - p->x, dz = b->z - p->z;
        float lx = dx * cosf(f) - dz * sinf(f), lz = dx * sinf(f) + dz * cosf(f);
        float hd = sqrtf(dx * dx + dz * dz);
        float ty = atan2f(lx, lz), tp = atan2f(1.6f - b->y, hd + 0.3f);
        if (b->controller == i) {
            /* conduite : coups d'oeil au ballon, puis tete relevee */
            float scan = 0.5f + 0.5f * sinf(anim_time * 1.7f + (float)i);
            tp *= 0.35f + 0.5f * scan;
            ty *= 0.3f;
        }
        if (!bm->init || dt > 0.25f) { bm->look_yaw = ty; bm->look_pitch = tp; bm->receive = 0.0f; }
        else if (dt > 0.0f) {
            bm->look_yaw = wrap_pi(bm->look_yaw + wrap_pi(ty - bm->look_yaw) * (1.0f - expf(-9.0f * dt)));
            bm->look_pitch = approach(bm->look_pitch, tp, 9.0f, dt);
            float rv = 0.0f;
            if (b->receiver == i && b->controller < 0 && b->held_by < 0) {
                float bs = sqrtf(b->vx * b->vx + b->vz * b->vz);
                float ta = bs > 0.5f ? hd / bs : 9.0f;
                rv = clamp01r(1.0f - (ta - 0.15f) / 0.8f, 0.0f, 1.0f);
            }
            bm->receive = approach(bm->receive, rv, 10.0f, dt);
        }
        a.look_yaw = bm->look_yaw;
        a.look_pitch = bm->look_pitch;
        a.look_w = (m->state == STATE_PLAYING || m->state == STATE_RESTART || m->state == STATE_GOAL) ? 1.0f : 0.6f;
        a.receive = bm->receive;
    }
    a.celebrate = -1;
    *face = bm->face;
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

/* Poses de l'image calculees une seule fois (l'ombre et le corps doivent partager la meme pose). */
static AnimInput frame_anim[MAX_PLAYERS];
static float frame_face[MAX_PLAYERS];

/* Soleil : direction vers la lumiere (meme valeur que l'eclairage). L'ombre part a l'oppose. */
#define SUN_X (-0.338f)
#define SUN_Y 0.845f
#define SUN_Z 0.507f

/* Projecteurs (nuit) : deux pylones par cote, comme dans draw_decor. */
static void floodlight_pos(const Match *m, int k, float *x, float *z)
{
    float zs = m->settings.bounds == BOUNDS_OUTS ? -m->hw - 2.6f : -m->hw - 0.5f;
    *x = (k & 1 ? 1.0f : -1.0f) * (m->hl + 5.0f);
    *z = k & 2 ? m->hw + 5.0f : zs - 3.0f;
}

/* Ombres portees des joueurs, du ballon et des buts : de jour, une ombre nette vers l'arriere-droite ;
 * de nuit, une ombre plus claire par projecteur proche (les deux plus proches). */
static void draw_cast_shadows(const Match *m, const uint32_t keepers[2])
{
    Mat4 sm;
    int night = pal->night;
    int alpha = night ? 62 : (cur_weather == WEATHER_RAIN ? 60 : 105);
    shadow_begin(alpha);
    for (int i = 0; i < m->num_players; i++) {
        const Player *p = &m->players[i];
        if (p->x < -m->hl - 30.0f) continue;          /* joueur hors du terrain (banc) */
        int keeper = p->role == ROLE_GOALKEEPER;
        if (!night) {
            shadow_matrix(&sm, -SUN_X / SUN_Y, -SUN_Z / SUN_Y);
            draw_body_ex(p->x, p->z, frame_face[i], &frame_anim[i], &p->data, keeper, 0, 0, (const KitInfo *)0, &sm);
        } else {
            /* les deux projecteurs les plus proches */
            float best[2] = { 1e9f, 1e9f };
            int bi[2] = { 0, 1 };
            for (int k = 0; k < 4; k++) {
                float lx, lz;
                floodlight_pos(m, k, &lx, &lz);
                float d = (lx - p->x) * (lx - p->x) + (lz - p->z) * (lz - p->z);
                if (d < best[0]) { best[1] = best[0]; bi[1] = bi[0]; best[0] = d; bi[0] = k; }
                else if (d < best[1]) { best[1] = d; bi[1] = k; }
            }
            for (int q = 0; q < 2; q++) {
                float lx, lz;
                floodlight_pos(m, bi[q], &lx, &lz);
                /* pylones de 16 m : ombre allongee mais bornee pour rester lisible */
                float ox = (p->x - lx) / 16.0f, oz = (p->z - lz) / 16.0f, ol = sqrtf(ox * ox + oz * oz);
                if (ol > 0.9f) { ox *= 0.9f / ol; oz *= 0.9f / ol; }
                shadow_matrix(&sm, ox, oz);
                draw_body_ex(p->x, p->z, frame_face[i], &frame_anim[i], &p->data, keeper, 0, 0, (const KitInfo *)0, &sm);
            }
        }
    }
    (void)keepers;
    /* poteaux et barre du but : bandes sombres projetees */
    if (!night) {
        float ox = -SUN_X / SUN_Y, oz = -SUN_Z / SUN_Y;
        for (int side = -1; side <= 1; side += 2) {
            float gx = side * m->hl, hw = m->goal_hw, h = m->goal_h, r = m->has_keeper ? 0.07f : 0.05f;
            float px[3][2] = { { gx, -hw }, { gx, hw }, { gx + ox * h, -hw + oz * h } };
            float tx = gx + ox * h;
            float seg[3][4] = { { gx, -hw, tx, -hw + oz * h }, { gx, hw, tx, hw + oz * h },
                                { tx, -hw + oz * h, tx, hw + oz * h } };
            (void)px;
            sceGumMatrixMode(GU_MODEL);
            sceGumLoadIdentity();
            for (int k = 0; k < 3; k++) {
                float dx = seg[k][2] - seg[k][0], dz = seg[k][3] - seg[k][1], l = sqrtf(dx * dx + dz * dz) + 1e-5f;
                float nx = -dz / l * r * 1.2f, nz = dx / l * r * 1.2f;
                Vtx *v = (Vtx *)sceGuGetMemory(4 * sizeof(Vtx));
                v[0] = (Vtx){ seg[k][0] - nx, SHADOW_Y, seg[k][1] - nz };
                v[1] = (Vtx){ seg[k][0] + nx, SHADOW_Y, seg[k][1] + nz };
                v[2] = (Vtx){ seg[k][2] - nx, SHADOW_Y, seg[k][3] - nz };
                v[3] = (Vtx){ seg[k][2] + nx, SHADOW_Y, seg[k][3] + nz };
                sceGumDrawArray(GU_TRIANGLE_STRIP, GU_VERTEX_32BITF | GU_TRANSFORM_3D, 4, 0, v);
            }
        }
    }
    shadow_end();
}

static void draw_player(const Match *m, int i, const uint32_t keepers[2], float dt)
{
    const Player *p = &m->players[i];
    const MatchTeam *t = &m->teams[p->team];
    int keeper = p->role == ROLE_GOALKEEPER;
    unsigned int shirt = render_rgb(keeper ? keepers[p->team] : t->shirt);
    unsigned int shorts = render_rgb(t->shorts);
    float face = frame_face[i];
    AnimInput a = frame_anim[i];
    (void)dt;

    lighting(0);
    /* ombre de contact (occlusion au pied du joueur) ; l'ombre portee est dessinee a part */
    draw_soft_shadow(p->x + 0.05f, p->z - 0.06f, 0.42f, 0.34f, pal->night ? 110 : 120);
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

/* ---------- Stade : tribunes a gradins et public en 3D (5.0) ---------- */
/* Excitation du public : monte sur les occasions, retombe doucement. */
static float crowd_excite;
static float stand_depth = 4.2f;    /* profondeur de la tribune principale (pour reculer le decor) */

/* Quadrilatere colore ajoute a un tableau de triangles (4 coins dans l'ordre du contour). */
static int quad_cv(CVtx *v, int n, const float a[3], const float b[3], const float c[3], const float d[3],
                   unsigned int ca, unsigned int cb)
{
    v[n++] = (CVtx){ ca, a[0], a[1], a[2] }; v[n++] = (CVtx){ ca, b[0], b[1], b[2] }; v[n++] = (CVtx){ cb, c[0], c[1], c[2] };
    v[n++] = (CVtx){ ca, a[0], a[1], a[2] }; v[n++] = (CVtx){ cb, c[0], c[1], c[2] }; v[n++] = (CVtx){ cb, d[0], d[1], d[2] };
    return n;
}

static void draw_cv(const CVtx *v, int n)
{
    if (n <= 0) return;
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGuShadeModel(GU_SMOOTH);
    sceGumDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, n, 0, v);
    sceGuShadeModel(GU_FLAT);
}

/* Equipe que soutient le spectateur : 0, 1 ou -1 (neutre). bias : penchant vers l'equipe 0 (0..1). */
static int fan_team(int seat, float bias)
{
    float h = hash1(seat * 7 + 3);
    if (h < bias) return 0;
    if (h < bias + (1.0f - bias) * 0.7f) return 1;
    return -1;
}

typedef struct {
    float ox, oz;           /* origine de la tribune (bord avant, centre) */
    float fx, fz;           /* direction vers le terrain */
    float half;             /* demi-longueur */
    int rows;
    float rise, tread, base;    /* marche : hauteur, profondeur ; hauteur du premier rang */
    float bias0, bias_slope;    /* soutien de l'equipe 0 au centre, variation le long de la tribune */
    int seed;
} Stand;

/* Tribune a gradins : marches en beton, mur avant, et un supporter par siege occupe.
 * Les supporters (corps, tete, echarpe) sont des plans orientes vers la camera, regroupes en un seul
 * dessin par tribune. Ils ondulent, se levent sur les occasions, font la ola, et sautent echarpe tendue
 * quand leur equipe marque. */
static void draw_tiered_stand(const Match *m, const Stand *st)
{
    float rx = -st->fz, rz = st->fx;              /* droite de la tribune, vue du terrain : (-fz, fx) */
    float bx = -st->fx, bz = -st->fz;             /* vers l'arriere */
    int segs = (int)ceilf(st->half * 2.0f / 4.0f);
    /* marches */
    {
        int max = (st->rows + 2) * segs * 12;
        CVtx *v = (CVtx *)sceGuGetMemory(max * (int)sizeof(CVtx));
        int n = 0;
        unsigned int concrete = pal->night ? RGBA(78, 80, 92, 255) : RGBA(150, 146, 140, 255);
        for (int r = 0; r < st->rows; r++) {
            float d0 = 0.6f + r * st->tread, d1 = d0 + st->tread;
            float y0 = st->base + r * st->rise, y1 = y0 + st->rise;
            float sh = 1.0f - 0.35f * r / (float)st->rows;        /* l'arriere est a l'ombre du toit */
            unsigned int riser = shade(concrete, 0.72f * sh), top = shade(concrete, 0.95f * sh);
            for (int k = 0; k < segs; k++) {
                float sa = -st->half + k * 4.0f, sb = fminf(st->half, sa + 4.0f);
                float A[3] = { st->ox + rx * sa + bx * d0, y0, st->oz + rz * sa + bz * d0 };
                float B[3] = { st->ox + rx * sb + bx * d0, y0, st->oz + rz * sb + bz * d0 };
                float C[3] = { B[0], y1, B[2] }, D[3] = { A[0], y1, A[2] };
                n = quad_cv(v, n, D, C, B, A, riser, shade(riser, 0.85f));                       /* contremarche */
                float E[3] = { st->ox + rx * sb + bx * d1, y1, st->oz + rz * sb + bz * d1 };
                float F[3] = { st->ox + rx * sa + bx * d1, y1, st->oz + rz * sa + bz * d1 };
                n = quad_cv(v, n, D, C, E, F, top, top);                                        /* marche */
            }
        }
        /* mur avant (sous le premier rang) */
        unsigned int wallc = pal->night ? RGBA(40, 44, 60, 255) : RGBA(60, 64, 76, 255);
        for (int k = 0; k < segs; k++) {
            float sa = -st->half + k * 4.0f, sb = fminf(st->half, sa + 4.0f);
            float A[3] = { st->ox + rx * sa + bx * 0.6f, st->base, st->oz + rz * sa + bz * 0.6f };
            float B[3] = { st->ox + rx * sb + bx * 0.6f, st->base, st->oz + rz * sb + bz * 0.6f };
            float C[3] = { B[0], 0.0f, B[2] }, D[3] = { A[0], 0.0f, A[2] };
            n = quad_cv(v, n, A, B, C, D, wallc, shade(wallc, 0.7f));
        }
        draw_cv(v, n);
    }
    /* supporters */
    int per_row = (int)(st->half * 2.0f / 0.62f);
    static const float fill_rate[3] = { 0.45f, 0.75f, 0.95f };
    float fill = fill_rate[amb_crowd];
    int max = st->rows * per_row * 18;
    CVtx *v = (CVtx *)sceGuGetMemory(max * (int)sizeof(CVtx));
    int n = 0;
    /* plans tournes vers la camera (billboard horizontal) */
    float cx = cam_eye.x - st->ox, cz = cam_eye.z - st->oz, cl = sqrtf(cx * cx + cz * cz) + 1e-4f;
    float px = -cz / cl, pz = cx / cl;            /* axe horizontal des plans */
    if (px * rx + pz * rz < 0.0f) { px = -px; pz = -pz; }
    int goal = m->state == STATE_GOAL;
    int goal_team = m->scorer >= 0 ? m->players[m->scorer].team : m->last_scorer_team;
    float wave_t = fmodf(anim_time + st->seed * 3.0f, 26.0f);
    int wave = !goal && wave_t < 7.0f && crowd_excite < 0.25f && m->state == STATE_PLAYING;
    float wave_s = -st->half - 4.0f + wave_t / 7.0f * (st->half * 2.0f + 8.0f);
    uint32_t shirts[2] = { m->teams[0].shirt, m->teams[1].shirt };
    uint32_t seconds[2] = { m->teams[0].second, m->teams[1].second };
    static const unsigned int casual[6] = { RGBA(240, 240, 236, 255), RGBA(40, 40, 46, 255), RGBA(200, 60, 50, 255),
                                            RGBA(60, 110, 190, 255), RGBA(236, 190, 60, 255), RGBA(120, 160, 90, 255) };
    static const unsigned int skins[4] = { RGBA(92, 58, 38, 255), RGBA(120, 78, 50, 255), RGBA(70, 44, 30, 255),
                                           RGBA(150, 104, 70, 255) };
    float light = pal->night ? 0.78f : 1.0f;
    for (int r = 0; r < st->rows; r++) {
        float d = 0.6f + r * st->tread + st->tread * 0.45f;
        float y_seat = st->base + r * st->rise;
        float row_light = light * (1.0f - 0.3f * r / (float)st->rows);
        for (int k = 0; k < per_row; k++) {
            int seat = st->seed * 4099 + r * 211 + k;
            if (hash1(seat) > fill) continue;
            float s = -st->half + (k + 0.5f) * 0.62f + (hash1(seat + 1) - 0.5f) * 0.18f;
            float bias = fmaxf(0.05f, fminf(0.95f, st->bias0 + st->bias_slope * s / st->half));
            int team = fan_team(seat, bias);
            unsigned int shirt = team >= 0 ? render_rgb(hash1(seat + 5) < 0.75f ? shirts[team] : seconds[team])
                                           : casual[(int)(hash1(seat + 5) * 5.99f)];
            if (team < 0 && hash1(seat + 9) < 0.15f) shirt = render_rgb(amb_banner);
            unsigned int skin = skins[(int)(hash1(seat + 2) * 3.99f)];
            /* posture : assis, debout, sautant */
            float ph = hash1(seat + 3) * 6.2832f;
            float stand = hash1(seat + 4) < 0.25f + 0.5f * (amb_crowd == 2) ? 0.3f : 0.0f;   /* certains restent debout */
            float hop = 0.02f * sinf(anim_time * (1.6f + hash1(seat + 6)) + ph);
            int scarf = 0;
            if (goal) {
                if (team == goal_team) { stand = 0.3f; hop = fabsf(sinf(anim_time * 9.0f + ph)) * 0.35f; scarf = 1; }
                else if (team >= 0) { stand = 0.0f; hop = -0.05f; }                  /* abattus */
                else { stand = 0.3f; hop = fabsf(sinf(anim_time * 7.0f + ph)) * 0.12f; }
            } else if (crowd_excite > 0.05f) {
                stand = 0.3f;
                hop += crowd_excite * fabsf(sinf(anim_time * 8.0f + ph)) * 0.18f;
                scarf = crowd_excite > 0.6f && team >= 0 && hash1(seat + 8) < 0.5f;
            }
            if (wave) {
                float dw = s - wave_s, l = expf(-dw * dw / 5.0f);
                stand = fmaxf(stand, 0.3f * l);
                hop += 0.12f * l;
                if (l > 0.5f) scarf = 1;
            }
            float wx = st->ox + rx * s + bx * d, wz = st->oz + rz * s + bz * d;
            float y0 = y_seat + 0.12f + stand + hop, y1 = y0 + 0.5f + stand * 0.5f;
            /* buste en trapeze (epaules plus larges que la taille), tete plus petite : silhouette humaine */
            float hw = 0.16f + hash1(seat + 7) * 0.04f, ww = hw * 0.7f;
            float var = 0.85f + 0.25f * hash1(seat + 11);
            unsigned int c_top = shade(shirt, row_light * var), c_bot = shade(shirt, row_light * 0.65f * var);
            float A[3] = { wx - px * hw, y1, wz - pz * hw }, B[3] = { wx + px * hw, y1, wz + pz * hw };
            float C[3] = { wx + px * ww, y0, wz + pz * ww }, D[3] = { wx - px * ww, y0, wz - pz * ww };
            n = quad_cv(v, n, A, B, C, D, c_top, c_bot);
            float hs = 0.085f;
            float E[3] = { wx - px * hs, y1 + 0.2f, wz - pz * hs }, F[3] = { wx + px * hs, y1 + 0.2f, wz + pz * hs };
            float G[3] = { wx + px * hs, y1 + 0.03f, wz + pz * hs }, H[3] = { wx - px * hs, y1 + 0.03f, wz - pz * hs };
            unsigned int cs = shade(skin, row_light);
            n = quad_cv(v, n, E, F, G, H, cs, shade(cs, 0.85f));
            if (scarf) {
                /* echarpe tendue a bout de bras au-dessus de la tete */
                unsigned int sc = team >= 0 ? render_rgb(shirts[team]) : render_rgb(amb_banner);
                float sw = 0.34f, sy = y1 + 0.42f + 0.04f * sinf(anim_time * 12.0f + ph);
                float I[3] = { wx - px * sw, sy + 0.1f, wz - pz * sw }, J[3] = { wx + px * sw, sy + 0.1f, wz + pz * sw };
                float K[3] = { wx + px * sw, sy, wz + pz * sw }, L[3] = { wx - px * sw, sy, wz - pz * sw };
                n = quad_cv(v, n, I, J, K, L, shade(sc, row_light), shade(sc, row_light * 0.8f));
            }
        }
    }
    draw_cv(v, n);
}

/* Toit de la tribune principale : dalle en porte-a-faux, bandeau avant aux couleurs du stade, poteaux. */
static void draw_stand_roof(float z_front, float half, float depth, float top)
{
    unsigned int under = pal->night ? RGBA(40, 42, 52, 255) : RGBA(96, 98, 106, 255);
    unsigned int over = RGBA(214, 214, 220, 255);
    int segs = (int)ceilf(half * 2.0f / 4.0f);
    CVtx *v = (CVtx *)sceGuGetMemory(segs * 24 * (int)sizeof(CVtx));
    int n = 0;
    float zf = z_front - 1.4f, zb = z_front - depth - 0.6f, yf = top + 1.8f, yb = top + 1.2f;
    unsigned int band = render_rgb(amb_banner);
    for (int k = 0; k < segs; k++) {
        float a = -half - 0.5f + k * 4.0f, b = fminf(half + 0.5f, a + 4.0f);
        float A[3] = { a, yf, zf }, B[3] = { b, yf, zf }, C[3] = { b, yb, zb }, D[3] = { a, yb, zb };
        n = quad_cv(v, n, A, B, C, D, under, shade(under, 0.6f));                  /* dessous */
        float E[3] = { a, yf + 0.5f, zf }, F[3] = { b, yf + 0.5f, zf };
        n = quad_cv(v, n, E, F, B, A, band, shade(band, 0.75f));                   /* bandeau */
        float G[3] = { a, yb + 0.5f, zb }, Hh[3] = { b, yb + 0.5f, zb };
        n = quad_cv(v, n, E, F, Hh, G, over, shade(over, 0.85f));                   /* dessus */
        float I[3] = { a, 0.0f, zb }, J[3] = { b, 0.0f, zb };
        n = quad_cv(v, n, G, Hh, J, I, RGBA(70, 70, 78, 255), RGBA(50, 50, 56, 255)); /* mur du fond */
    }
    draw_cv(v, n);
    for (int k = 0; k <= (int)(half * 2.0f / 8.0f); k++) {
        float x = -half + k * 8.0f;
        draw_tube(x, 0.0f, zb + 0.3f, x, yb + 0.2f, zb + 0.3f, 0.12f, 0.12f, RGBA(180, 180, 186, 255));
    }
}

static void draw_stand(const Match *m, float z_front, float x_half)
{
    static const int rows_by_crowd[3] = { 5, 8, 11 };
    Stand st;
    memset(&st, 0, sizeof st);
    st.ox = 0.0f; st.oz = z_front; st.fx = 0.0f; st.fz = 1.0f;
    st.half = x_half;
    st.rows = rows_by_crowd[amb_crowd];
    st.rise = 0.42f; st.tread = 0.75f; st.base = 1.0f;
    st.bias0 = 0.55f; st.bias_slope = -0.3f;      /* les supporters de l'equipe 0 a gauche, ceux de l'equipe 1 a droite */
    st.seed = 1;
    stand_depth = 0.6f + st.rows * st.tread;
    draw_tiered_stand(m, &st);
    draw_stand_roof(z_front, x_half, stand_depth, st.base + st.rows * st.rise);
}

/* Tribunes derriere les buts (virages) : ultras de chaque equipe. */
static void draw_end_stands(const Match *m)
{
    if (amb_crowd == 0) return;
    float off = m->settings.bounds == BOUNDS_OUTS ? 3.4f : 1.6f;
    for (int side = -1; side <= 1; side += 2) {
        Stand st;
        memset(&st, 0, sizeof st);
        st.ox = side * (m->hl + off); st.oz = 0.0f;
        st.fx = (float)-side; st.fz = 0.0f;
        st.half = m->hw * (amb_crowd == 2 ? 0.95f : 0.6f);
        st.rows = amb_crowd == 2 ? 6 : 3;
        st.rise = 0.45f; st.tread = 0.75f; st.base = 0.9f;
        st.bias0 = side < 0 ? 0.88f : 0.12f;          /* virage gauche : equipe 0, droit : equipe 1 */
        st.seed = side < 0 ? 2 : 3;
        draw_tiered_stand(m, &st);
    }
}

/* Halo lumineux additif (projecteurs la nuit), tourne vers la camera. */
static void draw_glow(float x, float y, float z, float r, unsigned int color, int alpha)
{
    float cx = cam_eye.x - x, cy = cam_eye.y - y, cz = cam_eye.z - z, cl = sqrtf(cx * cx + cy * cy + cz * cz) + 1e-4f;
    cx /= cl; cy /= cl; cz /= cl;
    float ux = -cz, uz = cx, ul = sqrtf(ux * ux + uz * uz) + 1e-4f;   /* axe horizontal */
    ux /= ul; uz /= ul;
    float vx = cy * uz, vy = cz * ux - cx * uz, vz = -cy * ux;       /* axe vertical du plan */
    CVtx *v = (CVtx *)sceGuGetMemory(18 * sizeof(CVtx));
    v[0] = (CVtx){ (color & 0xFFFFFFu) | ((unsigned)alpha << 24), x, y, z };
    for (int k = 0; k <= 16; k++) {
        float a = k * 6.2832f / 16.0f, c = cosf(a) * r, s = sinf(a) * r;
        v[k + 1] = (CVtx){ color & 0xFFFFFFu, x + ux * c + vx * s, y + vy * s, z + uz * c + vz * s };
    }
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    sceGuShadeModel(GU_SMOOTH);
    sceGumDrawArray(GU_TRIANGLE_FAN, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D, 18, 0, v);
    sceGuShadeModel(GU_FLAT);
}

/* Immeuble : bloc colore, facade a fenetres texturee, toit avec reservoir ou antenne. */
static void draw_building(float x, float z, float w, float h, float d, unsigned int color, int variant)
{
    if (pal->night) color = mix_col(shade(color, 0.42f), RGBA(30, 36, 70, 255), 0.25f);    /* facades dans la nuit */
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

/* Pylone d'eclairage de 16 m : treillis, rampe de 12 projecteurs orientee vers le terrain ; la nuit,
 * les lampes brillent avec un halo additif. */
static void draw_floodlight(float x, float z, int lit)
{
    unsigned int steel = RGBA(150, 150, 158, 255);
    draw_tube(x - 0.25f, 0.0f, z, x - 0.08f, 15.6f, z, 0.1f, 0.06f, steel);
    draw_tube(x + 0.25f, 0.0f, z, x + 0.08f, 15.6f, z, 0.1f, 0.06f, steel);
    for (int k = 1; k < 8; k++) {
        float y = k * 1.95f, w = 0.25f - 0.17f * y / 15.6f;
        draw_tube(x - w, y, z, x + w, y + 1.9f, z, 0.03f, 0.03f, steel);
    }
    /* rampe tournee vers le centre */
    float a = atan2f(-z, -x);
    draw_box(x, 16.2f, z, 2.6f, 1.6f, 0.3f, -a + 1.5708f, RGBA(56, 56, 62, 255));
    float fx = cosf(a) * 0.17f, fz = sinf(a) * 0.17f, tx = -sinf(a), tz = cosf(a);
    for (int r = 0; r < 3; r++)
        for (int c = 0; c < 4; c++) {
            float lx = x + fx + tx * (c - 1.5f) * 0.6f, lz = z + fz + tz * (c - 1.5f) * 0.6f, ly = 15.7f + r * 0.5f;
            draw_box(lx, ly, lz, 0.42f, 0.36f, 0.06f, -a + 1.5708f, lit ? RGBA(255, 252, 228, 255) : RGBA(170, 176, 186, 255));
        }
    if (lit) {
        sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_FIX, 0, 0xFFFFFF);
        sceGuDepthMask(1);
        sceGuDisable(GU_FOG);
        draw_glow(x + fx * 3.0f, 16.2f, z + fz * 3.0f, 5.5f, RGBA(255, 240, 200, 255), 150);
        draw_glow(x + fx * 3.0f, 16.2f, z + fz * 3.0f, 2.2f, RGBA(255, 255, 240, 255), 230);
        sceGuEnable(GU_FOG);
        sceGuDepthMask(0);
        sceGuBlendFunc(GU_ADD, GU_SRC_ALPHA, GU_ONE_MINUS_SRC_ALPHA, 0, 0);
    }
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
    /* banderoles accrochees au mur avant de la tribune */
    {
        unsigned int bc = render_rgb(amb_banner);
        int nb = amb_crowd + 2;
        for (int k = 0; k < nb; k++) {
            float bx = (k - (nb - 1) * 0.5f) * hl * stand_len[amb_crowd] * 1.6f / nb;
            float sway = 0.03f * sinf(anim_time * 2.0f + k);
            draw_box(bx, 0.55f, zs - 0.55f + sway, 2.2f, 0.6f, 0.05f, 0.0f, (k & 1) ? bc : shade(bc, 0.75f));
            draw_box(bx, 0.55f, zs - 0.52f + sway, 1.4f, 0.14f, 0.06f, 0.0f, RGBA(250, 250, 250, 255));
        }
    }
    /* virages derriere les buts */
    draw_end_stands(m);
    float end_x = amb_crowd == 0 ? hl + 3.5f
                : hl + (m->settings.bounds == BOUNDS_OUTS ? 3.4f : 1.6f) + 0.6f + (amb_crowd == 2 ? 6 : 3) * 0.75f + 1.5f;
    /* le decor recule derriere une tribune profonde */
    float back = zs - fmaxf(0.0f, stand_depth + 0.6f - 4.2f) - 1.0f;
    int n = (int)(hl / 4.0f) + 2;
    if (amb_stadium == 4) {
        /* stade des champions : anneau superieur continu, bandeau dore et lumieres de toit */
        float w = hl * 2.0f + 40.0f;
        draw_box(0.0f, 7.0f, back - 7.0f, w, 14.0f, 5.0f, 0.0f, pal->night ? RGBA(18, 22, 52, 255) : RGBA(34, 44, 96, 255));
        draw_box(0.0f, 9.5f, back - 4.4f, w, 0.7f, 0.3f, 0.0f, RGBA(240, 196, 60, 255));
        draw_box(0.0f, 14.2f, back - 6.0f, w, 0.5f, 7.0f, 0.0f, RGBA(200, 204, 214, 255));
        for (int k = -n; k <= n; k++)
            draw_box(k * 6.0f, 13.6f, back - 3.2f, 1.2f, 0.25f, 0.25f, 0.0f,
                     pal->night ? RGBA(255, 250, 220, 255) : RGBA(220, 220, 210, 255));
    } else if (amb_stadium == 2) {
        /* front de mer : la mer et une digue a la place des immeubles */
        draw_box(0.0f, 0.05f, back - 30.0f, 200.0f, 0.1f, 40.0f, 0.0f, pal->night ? RGBA(16, 30, 70, 255) : RGBA(40, 120, 190, 255));
        draw_box(0.0f, 0.5f, back - 9.0f, hl * 2.0f + 30.0f, 1.0f, 1.2f, 0.0f, RGBA(206, 196, 170, 255));
        for (int k = -n; k <= n; k++) draw_palm(k * 6.0f + 2.0f, back - 8.0f, (k & 1) ? 0.7f : -0.6f, 5.0f + (k & 3) * 0.5f);
    } else {
        /* immeubles derriere la tribune (plus hauts et gris dans la cite) */
        for (int k = -n; k <= n; k++) {
            float x = k * 7.5f;
            float h = 7.0f + (float)((k * 7 + 11) % 5) * (urban ? 2.6f : 1.4f);
            unsigned int col = building[(k + 12) % 6];
            if (amb_stadium == 3) { h = h * 1.9f + 6.0f; col = towers[(k + 12) % 3]; }
            if (amb_stadium == 1) h *= 0.8f;
            draw_building(x, back - 9.5f, 6.6f, h, 4.0f, col, k + 12);
        }
    }
    if (amb_stadium == 1) {
        /* marche : etals couverts de baches colorees entre la tribune et les immeubles */
        for (int k = -n; k <= n; k++) {
            float x = k * 4.0f + 1.0f;
            unsigned int c = awnings[(k + 20) % 5];
            draw_box(x, 0.5f, back - 6.0f, 3.0f, 1.0f, 1.6f, 0.0f, RGBA(150, 110, 70, 255));
            draw_box(x, 2.1f, back - 6.0f, 3.4f, 0.12f, 2.2f, 0.0f, c);
            draw_box(x - 1.6f, 1.05f, back - 5.0f, 0.08f, 2.1f, 0.08f, 0.0f, RGBA(90, 70, 50, 255));
            draw_box(x + 1.6f, 1.05f, back - 5.0f, 0.08f, 2.1f, 0.08f, 0.0f, RGBA(90, 70, 50, 255));
        }
    }
    /* palmiers aux coins, plus nombreux en urbain */
    for (int sx = -1; sx <= 1; sx += 2) {
        draw_palm(sx * (hl * stand_len[amb_crowd] + 2.5f), zs - 2.0f, sx * 0.8f, 5.5f);
        draw_palm(sx * end_x, -hw * 0.3f, -sx * 0.6f, 4.8f);
        if (urban) draw_palm(sx * end_x, hw * 0.6f, -sx * 0.5f, 4.2f);
    }
    /* pylones d'eclairage aux quatre coins, allumes la nuit */
    for (int k = 0; k < 4; k++) {
        float lx, lz;
        floodlight_pos(m, k, &lx, &lz);
        draw_floodlight(lx, lz, pal->night);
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

/* Eclairage des joueurs selon l'heure et la meteo : soleil (chaud en fin de journee, blanc a midi,
 * projecteurs froids la nuit), contre-jour qui detache les silhouettes, et lumiere renvoyee par le sol
 * (le terrain teinte le dessous des corps : rouge sur la terre, vert sur le synthetique). */
static void setup_scene_lights(void)
{
    unsigned int sun = RGBA(205, 198, 186, 255), amb = RGBA(92, 92, 104, 255), rim = RGBA(70, 85, 120, 255);
    if (pal->night) { sun = RGBA(210, 214, 226, 255); amb = RGBA(70, 74, 96, 255); rim = RGBA(110, 120, 150, 255); }
    else if (cur_weather == WEATHER_RAIN) { sun = RGBA(150, 154, 162, 255); amb = RGBA(110, 112, 120, 255); rim = RGBA(60, 66, 80, 255); }
    else if (cur_weather == WEATHER_DUST) { sun = RGBA(214, 180, 130, 255); amb = RGBA(110, 96, 80, 255); }
    else if (pal->horizon != palettes[SURFACE_DIRT].horizon) { sun = RGBA(222, 186, 150, 255); rim = RGBA(90, 80, 130, 255); }
    sceGuLightColor(0, GU_DIFFUSE, sun);
    sceGuAmbient(amb);
    sceGuLightColor(1, GU_DIFFUSE, rim);
    ScePspFVector3 up = { 0.0f, -1.0f, 0.0f };
    sceGuLight(2, GU_DIRECTIONAL, GU_DIFFUSE, &up);
    sceGuLightColor(2, GU_DIFFUSE, shade(mix_col(pal->tile_a, RGBA(0, 0, 0, 255), 0.0f), 0.32f));
}

static int flyover_on;
static float flyover_t;
void render_set_flyover(int on) { flyover_on = on; }

static void update_camera(const Match *m, float dt)
{
    if (flyover_on && !cine_on && !replay_cam) {
        /* survol du stade : arc lent devant la tribune, grue qui monte et descend, toujours vers le jeu */
        flyover_t += dt;
        float a = 0.95f * sinf(flyover_t * 0.055f);
        float r = m->hl * 0.9f + 12.0f;
        cam_eye.x = sinf(a) * r;
        cam_eye.y = 5.5f + 2.5f * sinf(flyover_t * 0.09f + 1.0f);
        cam_eye.z = cosf(a) * r * 0.85f + 1.0f;
        float tx = m->ball.x * 0.35f, tz = m->ball.z * 0.25f - 3.0f;
        float k = fminf(1.0f, 1.2f * dt);
        cam_at.x += (tx - cam_at.x) * k;
        cam_at.y = 1.5f;
        cam_at.z += (tz - cam_at.z) * k;
        cam_fov = 52.0f;
        cam_near = 1.5f;
        return;
    }
    cam_near = cine_on || replay_cam ? 1.0f : 2.5f;
    if (cine_on || replay_cam) cam_fov = 50.0f;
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
        case REPLAY_CAM_SPIDER:    /* camera suspendue au-dessus de l'action, presque a la verticale */
            ty = 0.3f;
            ex = tx - side * 1.5f; ey = 13.0f; ez = tz + 3.5f;
            break;
        case REPLAY_CAM_KEEPER:    /* sur la ligne de but, a hauteur du gardien : la frappe arrive droit dessus */
            /* decale d'un poteau pour ne pas filmer le dos du gardien, place sur l'axe ballon-but */
            ex = side * (m->hl - 0.25f); ey = 1.7f; ez = (m->ball.z >= 0.0f ? -1.0f : 1.0f) * m->goal_hw * 0.8f;
            break;
        case REPLAY_CAM_ORBIT: {   /* tourne lentement autour du ballon */
            static float orbit;
            orbit += dt * 0.7f;
            if (orbit > 6.2832f) orbit -= 6.2832f;
            ex = tx + cosf(orbit) * 6.0f; ey = 2.6f; ez = tz + sinf(orbit) * 6.0f;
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
    /* Camera tele (§6.5) : posee en tribune, elle PIVOTE et ZOOME pour suivre le jeu au lieu de glisser
     * parallelement au terrain. Le pivot fait defiler les plans a des vitesses differentes (parallaxe) :
     * c'est ce qui donne la sensation de vraie 3D. Distance, hauteur et reactivite reglables. */
    float k = fmaxf(0.75f, fminf(1.1f, m->hl / 20.0f)) * (0.8f + 0.1f * cam_distance);
    float a = fminf(1.0f, (1.5f + 0.8f * cam_speed) * dt);
    /* anticipation : la camera regarde la ou le jeu va, pas la ou il est */
    const Ball *b = &m->ball;
    float lx = fmaxf(-4.0f, fminf(4.0f, b->vx * 0.32f)), lz = fmaxf(-2.0f, fminf(2.0f, b->vz * 0.18f));
    if (m->state != STATE_PLAYING || m->setpiece) { lx = 0.0f; lz = 0.0f; }
    float la = fminf(1.0f, 1.2f * dt);
    cam_lead_x += (lx - cam_lead_x) * la;
    cam_lead_z += (lz - cam_lead_z) * la;
    float lim = fmaxf(0.0f, m->hl - 3.5f * k);
    float tx = fmaxf(-lim, fminf(lim, b->x + cam_lead_x));
    float tz = (b->z + cam_lead_z) * 0.45f - 1.6f * k;    /* cadre decale vers le fond : on voit la tribune */
    cam_at.x += (tx - cam_at.x) * a;
    cam_at.y = 0.0f;
    cam_at.z += (tz - cam_at.z) * a;
    /* la camera ne suit qu'en partie (travelling a 45 %) : le reste est un panoramique */
    float back = 14.0f * k;
    cam_eye.x = cam_at.x * 0.45f;
    cam_eye.y = (6.4f + 1.6f * cam_height) * k;
    cam_eye.z = (cam_at.z + 1.6f * k) * 0.3f + back;
    /* zoom : compense l'eloignement quand le jeu part vers un but, se resserre sur les balles arretees,
     * s'ouvre quand le ballon file */
    float dx = cam_at.x - cam_eye.x, dz = cam_at.z - cam_eye.z;
    float dist = sqrtf(dx * dx + dz * dz + cam_eye.y * cam_eye.y);
    float dist0 = sqrtf((back + 1.6f * k) * (back + 1.6f * k) + cam_eye.y * cam_eye.y);
    float spd = sqrtf(b->vx * b->vx + b->vz * b->vz);
    float zoom = dist / dist0;
    if (m->setpiece) zoom *= 1.12f;
    zoom *= 1.0f - fminf(0.1f, spd * 0.006f);
    cam_zoom += (zoom - cam_zoom) * fminf(1.0f, 1.5f * dt);
    cam_fov = 2.0f * atanf(tanf(26.0f * GU_PI / 180.0f) / cam_zoom) * 180.0f / GU_PI;
    cam_fov = fmaxf(32.0f, fminf(56.0f, cam_fov));
    /* tremblement : poteau, but, frappe tres puissante */
    if (m->events & EV_GOAL) cam_shake = 0.35f;
    else if (m->events & EV_POST) cam_shake = fmaxf(cam_shake, 0.22f);
    else if ((m->events & EV_KICK) && spd > 22.0f) cam_shake = fmaxf(cam_shake, 0.08f);
    if (cam_shake > 0.0f) {
        float sa = cam_shake * cam_shake;
        cam_at.x += sinf(anim_time * 47.0f) * sa * 0.5f;
        cam_at.y += sinf(anim_time * 61.0f + 1.3f) * sa * 0.35f;
        cam_shake = fmaxf(0.0f, cam_shake - dt);
    }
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
    /* lumiere renvoyee par le sol (reglee a chaque image par setup_scene_lights) */
    ScePspFVector3 below = { 0.0f, -1.0f, 0.0f };
    sceGuLight(2, GU_DIRECTIONAL, GU_DIFFUSE, &below);
    sceGuLightColor(2, GU_DIFFUSE, RGBA(40, 40, 40, 255));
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
    setup_scene_lights();
    draw_sky();

    sceGuEnable(GU_DEPTH_TEST);
    sceGuEnable(GU_BLEND);          /* ombres semi-transparentes */
    sceGuDisable(GU_TEXTURE_2D);

    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(cam_fov, (float)SCR_WIDTH / (float)SCR_HEIGHT, cam_near, 220.0f);
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    ScePspFVector3 up = { 0.0f, 1.0f, 0.0f };
    sceGumLookAt(&cam_eye, &cam_at, &up);
    view_eye = cam_eye;
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();

    fog_on();
    sceGuDepthMask(1);              /* lointains : n'ecrivent pas la profondeur, tout passe devant */
    draw_far_scenery(m);
    sceGuDepthMask(0);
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
    for (int i = 0; i < m->num_players; i++) {
        frame_anim[i] = anim_from_match(m, i, dt, &frame_face[i]);
        anim_skeleton_ex(&frame_anim[i], &motion[i].st, dt, &frame_skel[i]);
        frame_anim[i].pre = &frame_skel[i];
    }
    draw_cast_shadows(m, keepers);
    if (!cine_on) draw_aim_arrow(m);
    for (int i = 0; i < m->num_players; i++)
        draw_player(m, i, keepers, dt);

    if (cine_on) {
        if (cine.trophy) draw_trophy();
        if (cine.confetti) draw_confetti();
        if (cine.hide_ball) { sceGuDisable(GU_FOG); return; }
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
    sceGuDisable(GU_FOG);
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
    view_eye = eye;
    draw_disc(0.0f, 0.0f, 0.6f, COL_SHADOW);
    AnimInput a;
    memset(&a, 0, sizeof a);
    a.kick = a.tackle = a.skill = a.dive = a.acro = -1.0f;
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

void render_player_closeup(const PlayerData *d, uint32_t shirt, uint32_t shorts, float angle, float dist, float at_y,
                           int pose)
{
    sceGuEnable(GU_DEPTH_TEST);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuClearDepth(0);
    sceGuClear(GU_DEPTH_BUFFER_BIT);
    sceGumMatrixMode(GU_PROJECTION);
    sceGumLoadIdentity();
    sceGumPerspective(40.0f, (float)SCR_WIDTH / (float)SCR_HEIGHT, 0.1f, 50.0f);
    sceGumMatrixMode(GU_VIEW);
    sceGumLoadIdentity();
    ScePspFVector3 eye = { 0.0f, at_y + 0.05f * dist, dist }, at = { 0.0f, at_y, 0.0f }, up = { 0.0f, 1.0f, 0.0f };
    sceGumLookAt(&eye, &at, &up);
    view_eye = eye;
    AnimInput a;
    memset(&a, 0, sizeof a);
    a.kick = a.tackle = a.skill = a.dive = a.acro = a.stumble = -1.0f;
    a.celebrate = -1;
    a.time = 0.4f;
    a.keeper = pose == PREVIEW_KEEPER;
    KitInfo ki = { shirt, preview_second, preview_pattern, d->number, MAX_PLAYERS };
    lighting(1);
    draw_body(0.0f, 0.0f, angle, &a, d, pose == PREVIEW_KEEPER, render_rgb(shirt), render_rgb(shorts), &ki);
    lighting(0);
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
    sceGuDisable(GU_FOG);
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
    float f = SCR_HEIGHT * 0.5f / tanf(cam_fov * 0.5f * GU_PI / 180.0f);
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
