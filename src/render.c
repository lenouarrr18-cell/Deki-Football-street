/*
 * Rendu avec la libgu de PSPSDK : scene 3D low-poly sans texture, texte et panneaux 2D.
 * Tout passe par le GPU : PPSSPP n'affiche pas les ecritures directes du CPU dans le framebuffer.
 */
#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspgu.h>
#include <pspgum.h>
#include <math.h>
#include "render.h"

typedef struct { float x, y, z; } Vtx;
typedef struct { unsigned int color; float x, y, z; } CVtx;
typedef struct { unsigned short u, v; short x, y, z; } TVtx;
typedef struct { short x, y, z; } SVtx;

/* ---------- palettes de terrains (§5.1) ---------- */

typedef struct {
    unsigned int tile_a, tile_b, outside, wall, line, sky;
} Palette;

static const Palette palettes[SURFACE_COUNT] = {
    /* beton / asphalte de quartier */
    { RGBA(132, 127, 122, 255), RGBA(120, 115, 110, 255), RGBA(120, 90, 60, 255),
      RGBA(184, 111, 47, 255), RGBA(240, 240, 240, 255), RGBA(30, 62, 107, 255) },
    /* terre battue (laterite) */
    { RGBA(176, 104, 58, 255), RGBA(164, 96, 52, 255), RGBA(110, 78, 50, 255),
      RGBA(205, 200, 185, 255), RGBA(250, 245, 230, 255), RGBA(90, 140, 190, 255) },
    /* synthetique */
    { RGBA(46, 140, 60, 255), RGBA(40, 126, 54, 255), RGBA(70, 70, 75, 255),
      RGBA(40, 70, 60, 255), RGBA(245, 245, 245, 255), RGBA(20, 24, 48, 255) },
};

#define COL_POST    RGBA(255, 255, 255, 255)
#define COL_NET     RGBA(176, 176, 176, 255)
#define COL_SKIN    RGBA(110, 75, 46, 255)
#define COL_SHORTS  RGBA(32, 32, 32, 255)
#define COL_BALL    RGBA(250, 250, 250, 255)
#define COL_SHADOW  RGBA(40, 40, 40, 160)
#define COL_MARKER  RGBA(0, 230, 255, 255)   /* cyan : joueur controle */

static const unsigned int team_colors[2] = { RGBA(46, 156, 30, 255), RGBA(242, 200, 31, 255) };
static const unsigned int keeper_colors[2] = { RGBA(16, 45, 90, 255), RGBA(168, 26, 58, 255) };

unsigned int render_team_color(int team) { return team_colors[team & 1]; }

/* ---------- memoire ---------- */

static unsigned int __attribute__((aligned(16))) gu_list[262144];

#define TILE 2.0f
#define MAX_GRID_X 26
#define MAX_GRID_Z 18
static CVtx __attribute__((aligned(16))) ground_vtx[MAX_GRID_X * MAX_GRID_Z * 6];
static int ground_count = 0;
static Vtx  __attribute__((aligned(16))) cube_vtx[6][6];
#define MAX_LINE_VTX 1024
static Vtx  __attribute__((aligned(16))) line_vtx[MAX_LINE_VTX];
static int line_count = 0;
static unsigned int __attribute__((aligned(16))) font_tex[128 * 128];
extern unsigned char msx[];   /* police 8x8 de libpspdebug, jeu de caracteres CP437 */

/* terrain actuellement construit */
static float built_hl = -1.0f, built_hw = -1.0f;
static int built_surface = -1, built_keeper = -1;
static const Palette *pal = &palettes[0];

static void *draw_buffer = (void *)0;
static ScePspFVector3 cam_eye = { 0.0f, 14.0f, 18.0f };
static ScePspFVector3 cam_at = { 0.0f, 0.0f, 0.0f };
static float anim_time = 0.0f;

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
    for (int c = 0; c < 256; c++) {
        int gx = (c % 16) * 8, gy = (c / 16) * 8;
        for (int r = 0; r < 8; r++) {
            unsigned char bits = msx[c * 8 + r];
            for (int k = 0; k < 8; k++)
                font_tex[(gy + r) * 128 + gx + k] = (bits & (0x80 >> k)) ? 0xFFFFFFFF : 0x00FFFFFF;
        }
    }
}

static void build_ground(float hl, float hw)
{
    /* Grille de petites tuiles : evite les gros triangles mal clippes par le GE de la PSP. */
    int gx = (int)ceilf(hl / TILE) * 2 + 4;
    int gz = (int)ceilf(hw / TILE) * 2 + 4;
    if (gx > MAX_GRID_X) gx = MAX_GRID_X;
    if (gz > MAX_GRID_Z) gz = MAX_GRID_Z;
    float x0 = -gx * TILE * 0.5f, z0 = -gz * TILE * 0.5f;
    static const int idx[6] = { 0, 1, 2, 0, 2, 3 };
    int n = 0;
    for (int i = 0; i < gx; i++) {
        for (int j = 0; j < gz; j++) {
            float ax = x0 + i * TILE, az = z0 + j * TILE;
            float cx = ax + TILE * 0.5f, cz = az + TILE * 0.5f;
            unsigned int c;
            if (fabsf(cx) < hl && fabsf(cz) < hw) c = ((i + j) & 1) ? pal->tile_a : pal->tile_b;
            else c = pal->outside;
            float qx[4] = { ax, ax + TILE, ax + TILE, ax };
            float qz[4] = { az, az, az + TILE, az + TILE };
            for (int k = 0; k < 6; k++) {
                ground_vtx[n].color = c;
                ground_vtx[n].x = qx[idx[k]];
                ground_vtx[n].y = 0.0f;
                ground_vtx[n].z = qz[idx[k]];
                n++;
            }
        }
    }
    ground_count = n;
}

static void add_segment(float x0, float z0, float x1, float z1)
{
    float dx = x1 - x0, dz = z1 - z0;
    int parts = (int)(sqrtf(dx * dx + dz * dz)) + 1;
    for (int k = 0; k < parts && line_count + 2 <= MAX_LINE_VTX; k++) {
        float t0 = (float)k / parts, t1 = (float)(k + 1) / parts;
        line_vtx[line_count++] = (Vtx){ x0 + dx * t0, 0.02f, z0 + dz * t0 };
        line_vtx[line_count++] = (Vtx){ x0 + dx * t1, 0.02f, z0 + dz * t1 };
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
}

static void ensure_field(const Match *m)
{
    int surf = m->settings.surface;
    if (surf < 0 || surf >= SURFACE_COUNT) surf = 0;
    if (m->hl == built_hl && m->hw == built_hw && surf == built_surface && m->has_keeper == built_keeper)
        return;
    pal = &palettes[surf];
    build_ground(m->hl, m->hw);
    build_lines(m->hl, m->hw, m->has_keeper);
    built_hl = m->hl; built_hw = m->hw; built_surface = surf; built_keeper = m->has_keeper;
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
    for (int f = 0; f < 6; f++) {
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

static void draw_player(const Match *m, int i)
{
    const Player *p = &m->players[i];
    unsigned int shirt = p->role == ROLE_GOALKEEPER ? keeper_colors[p->team] : team_colors[p->team];
    float t = anim_time;
    float speed = sqrtf(p->vx * p->vx + p->vz * p->vz);
    float bob = speed > 0.5f ? fabsf(sinf(t * 12.0f + i)) * 0.06f : 0.0f;
    float lean = p->tackle_timer > 0.0f ? -0.5f : 0.0f;
    float face = p->face;
    if (p->skill_timer > 0.0f)   /* geste technique : rotation du buste */
        face += sinf(p->skill_timer * 40.0f) * 0.8f;

    if (i == m->human) draw_disc(p->x, p->z, 0.55f, COL_MARKER);
    else draw_disc(p->x, p->z, 0.4f, COL_SHADOW);

    draw_box(p->x, 0.45f + lean * 0.3f, p->z, 0.5f, 0.9f + lean, 0.4f, p->face, COL_SHORTS);
    draw_box(p->x, 1.2f + bob + lean, p->z, 0.6f, 0.65f, 0.4f, face, shirt);
    draw_box(p->x, 1.72f + bob + lean, p->z, 0.32f, 0.34f, 0.32f, face, COL_SKIN);
    draw_box(p->x + sinf(p->face) * 0.25f, 0.06f, p->z + cosf(p->face) * 0.25f,
             0.18f, 0.12f, 0.3f, p->face, COL_SHORTS);

    if (i == m->human) {
        float y = 2.35f + sinf(t * 5.0f) * 0.08f;
        draw_box(p->x, y, p->z, 0.25f, 0.25f, 0.25f, t * 3.0f, COL_MARKER);
    }
}

static void draw_goal(const Match *m, float gx)
{
    float hw = m->goal_hw, h = m->goal_h;
    float th = m->has_keeper ? 0.12f : 0.08f;
    float back = (gx > 0 ? 1.0f : -1.0f) * (m->has_keeper ? 0.8f : 0.4f);
    draw_box(gx, h * 0.5f, -hw, th, h, th, 0.0f, COL_POST);
    draw_box(gx, h * 0.5f,  hw, th, h, th, 0.0f, COL_POST);
    draw_box(gx, h, 0.0f, th, th, hw * 2.0f + th, 0.0f, COL_POST);
    draw_box(gx + back, h * 0.5f, 0.0f, 0.04f, h, hw * 2.0f, 0.0f, COL_NET);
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
}

static void update_camera(const Match *m, float dt)
{
    /* Camera laterale qui suit le ballon (§6.5), lissee ; plus proche sur les petits terrains. */
    float k = fmaxf(0.75f, fminf(1.1f, m->hl / 20.0f));
    float lim = fmaxf(0.0f, m->hl - 7.0f * k);
    float tx = fmaxf(-lim, fminf(lim, m->ball.x));
    float tz = m->ball.z * 0.25f;
    float a = fminf(1.0f, 3.0f * dt);
    cam_at.x += (tx - cam_at.x) * a;
    cam_at.y = 0.0f;
    cam_at.z += (tz - cam_at.z) * a;
    cam_eye.x = cam_at.x;
    cam_eye.y = 13.0f * k;
    cam_eye.z = cam_at.z + 17.0f * k;
}

/* ---------- API ---------- */

void render_init(void)
{
    build_cube();
    build_font();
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

    sceGumDrawArray(GU_TRIANGLES, GU_COLOR_8888 | GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                    ground_count, 0, ground_vtx);
    sceGuColor(pal->line);
    sceGumDrawArray(GU_LINES, GU_VERTEX_32BITF | GU_TRANSFORM_3D, line_count, 0, line_vtx);

    draw_walls(m);
    draw_goal(m, -m->hl);
    draw_goal(m, m->hl);
    for (int i = 0; i < m->num_players; i++)
        draw_player(m, i);

    const Ball *b = &m->ball;
    draw_disc(b->x, b->z, fmaxf(0.1f, 0.22f - b->y * 0.04f), COL_SHADOW);
    draw_box(b->x, b->y, b->z, BALL_RADIUS * 2.0f, BALL_RADIUS * 2.0f, BALL_RADIUS * 2.0f, b->roll, COL_BALL);
}

static void begin_2d(int textured)
{
    sceGuDisable(GU_DEPTH_TEST);
    sceGuEnable(GU_BLEND);
    if (textured) {
        sceGuEnable(GU_TEXTURE_2D);
        sceGuTexImage(0, 128, 128, 128, font_tex);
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

/* Decode un caractere UTF-8 et le convertit en CP437 (police msx). Avance *s. */
static unsigned char next_glyph(const char **s)
{
    const unsigned char *p = (const unsigned char *)*s;
    unsigned int cp = p[0];
    int len = 1;
    if (cp >= 0xC0 && cp < 0xE0 && p[1]) { cp = ((cp & 0x1F) << 6) | (p[1] & 0x3F); len = 2; }
    else if (cp >= 0xE0 && p[1] && p[2]) { cp = ((cp & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F); len = 3; }
    *s += len;
    if (cp < 0x80) return (unsigned char)cp;
    switch (cp) {
    case 0xE9: return 0x82; /* é */  case 0xE8: return 0x8A; /* è */
    case 0xEA: return 0x88; /* ê */  case 0xEB: return 0x89; /* ë */
    case 0xE0: return 0x85; /* à */  case 0xE2: return 0x83; /* â */
    case 0xE7: return 0x87; /* ç */  case 0xEE: return 0x8C; /* î */
    case 0xEF: return 0x8B; /* ï */  case 0xF4: return 0x93; /* ô */
    case 0xF9: return 0x97; /* ù */  case 0xFB: return 0x96; /* û */
    case 0xFC: return 0x81; /* ü */  case 0xC9: return 0x90; /* É */
    case 0xC7: return 0x80; /* Ç */  case 0xC0: return 'A';
    case 0xC8: return 'E';           case 0xAB: return 0xAE; /* « */
    case 0xBB: return 0xAF; /* » */  case 0xB0: return 0xF8; /* ° */
    default: return '?';
    }
}

static int glyph_count(const char *s)
{
    int n = 0;
    while (*s) { next_glyph(&s); n++; }
    return n;
}

int render_text_width(const char *s, int scale)
{
    return glyph_count(s) * 8 * scale;
}

static void text_pass(int x, int y, int scale, unsigned int color, const char *s, int n)
{
    TVtx *v = (TVtx *)sceGuGetMemory(n * 2 * sizeof(TVtx));
    int k = 0, cx = x, sz = 8 * scale;
    while (*s && k < n) {
        unsigned char c = next_glyph(&s);
        unsigned short u = (c % 16) * 8, vv = (c / 16) * 8;
        v[k * 2]     = (TVtx){ u, vv, (short)cx, (short)y, 0 };
        v[k * 2 + 1] = (TVtx){ (unsigned short)(u + 8), (unsigned short)(vv + 8), (short)(cx + sz), (short)(y + sz), 0 };
        cx += sz;
        k++;
    }
    sceGuColor(color);
    sceGuDrawArray(GU_SPRITES, GU_TEXTURE_16BIT | GU_VERTEX_16BIT | GU_TRANSFORM_2D, k * 2, 0, v);
}

void render_text(int x, int y, int scale, unsigned int color, const char *s)
{
    int n = glyph_count(s);
    if (n == 0) return;
    begin_2d(1);
    text_pass(x + scale, y + scale, scale, RGBA(0, 0, 0, 200), s, n);   /* ombre */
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
