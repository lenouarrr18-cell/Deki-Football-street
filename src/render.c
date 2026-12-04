/*
 * Rendu avec la libgu de PSPSDK : scene 3D low-poly sans texture, texte et panneaux 2D.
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
    /* urbain amenage : terrain peint au pied des immeubles */
    { RGBA(52, 92, 150, 255), RGBA(46, 84, 140, 255), RGBA(150, 70, 50, 255),
      RGBA(60, 60, 66, 255), RGBA(255, 220, 60, 255), RGBA(240, 150, 80, 255) },
};

#define COL_POST    RGBA(255, 255, 255, 255)
#define COL_NET     RGBA(176, 176, 176, 255)
#define COL_BOOT    RGBA(32, 32, 32, 255)
#define COL_SHADOW  RGBA(40, 40, 40, 160)
#define COL_MARKER  RGBA(0, 230, 255, 255)   /* cyan : joueur controle */

unsigned int render_rgb(uint32_t rgb)
{
    return RGBA((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255, 255);
}

/* Maillots des gardiens : les couleurs de la liste les plus eloignees des deux equipes. */
static int color_dist2(uint32_t a, uint32_t b)
{
    int dr = (int)((a >> 16) & 255) - (int)((b >> 16) & 255);
    int dg = (int)((a >> 8) & 255) - (int)((b >> 8) & 255);
    int db = (int)(a & 255) - (int)(b & 255);
    return dr * dr + dg * dg + db * db;
}

static void keeper_colors(const Match *m, uint32_t out[2])
{
    static const uint32_t cand[5] = { 0x102D5A, 0xA81A3A, 0x30C0C0, 0xE0E040, 0x9040C0 };
    int used = -1;
    for (int t = 0; t < 2; t++) {
        int best = 0, bd = -1;
        for (int k = 0; k < 5; k++) {
            if (k == used) continue;
            int d0 = color_dist2(cand[k], m->teams[0].shirt), d1 = color_dist2(cand[k], m->teams[1].shirt);
            int d = d0 < d1 ? d0 : d1;
            if (d > bd) { bd = d; best = k; }
        }
        out[t] = cand[best];
        used = best;
    }
}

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
static int cam_distance = 2, cam_height = 2, cam_speed = 2;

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

typedef struct { unsigned int c[C_BAND + 1]; } Kit;

static void make_kit(Kit *k, const PlayerData *d, unsigned int shirt, unsigned int shorts)
{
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
        sceGuShadeModel(GU_SMOOTH);
    } else {
        sceGuDisable(GU_LIGHT0);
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
                      unsigned int shirt, unsigned int shorts)
{
    Skeleton sk;
    BodyPart parts[40];
    Kit kit;
    Mat4 t, r, root, w;
    anim_skeleton(a, &sk);
    int n = mesh_body_parts(d->hair, d->accessory, keeper, parts, 40);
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
    a.tackle = p->tackle_timer > 0.0f ? 1.0f - p->tackle_timer / 0.3f : -1.0f;
    a.skill = p->skill_timer > 0.0f ? 1.0f - p->skill_timer / 0.3f : -1.0f;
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
        a.celebrate_t = 2.8f - m->state_timer;
        if (a.celebrate_t < 0.0f) a.celebrate_t = 0.0f;
        if (a.celebrate == 1) *face = p->face + a.celebrate_t * 2.5f;   /* l'avion tourne */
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
    if (i == m->human) draw_disc(p->x, p->z, 0.55f, COL_MARKER);
    else draw_disc(p->x, p->z, 0.4f, COL_SHADOW);
    lighting(1);
    draw_body(p->x, p->z, face, &a, &p->data, keeper, shirt, shorts);
    lighting(0);

    if (i == m->human) {
        /* curseur : losange qui tourne ; il grossit un instant apres un changement de joueur */
        float pop = m->switch_flash < 0.3f ? 1.0f + 1.2f * (0.3f - m->switch_flash) : 1.0f;
        float y = 2.45f + sinf(anim_time * 5.0f) * 0.08f + (pop - 1.0f) * 0.4f;
        float sz = 0.25f * pop;
        draw_box(p->x, y, p->z, sz, sz, sz, anim_time * 3.0f, COL_MARKER);
    } else if (i == next_switch) {
        /* prochain joueur selectionnable avec L : petit repere blanc */
        draw_box(p->x, 2.3f + sinf(anim_time * 4.0f) * 0.05f, p->z, 0.14f, 0.14f, 0.14f, 0.785f, COL_NEXT);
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

static void draw_ball(const Ball *b)
{
    int count;
    const CNVtx *v = mesh_ball(&count);
    Mat4 t, r, w;
    mat_translate(&t, b->x, b->y, b->z);
    mat_rot_x(&r, b->roll);
    mat_mul(&w, &t, &r);
    lighting(1);
    sceGuColorMaterial(GU_AMBIENT | GU_DIFFUSE);
    load_model(&w);
    sceGumDrawArray(GU_TRIANGLE_STRIP, GU_COLOR_8888 | GU_NORMAL_32BITF | GU_VERTEX_32BITF | GU_TRANSFORM_3D,
                    count, 0, v);
    sceGuColorMaterial(0);
    lighting(0);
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

/* Decor autour du terrain (§5) : immeubles, public, palmiers ; plus riche en urbain amenage. */
static void draw_decor(const Match *m)
{
    static const unsigned int building[4] = {
        RGBA(200, 170, 120, 255), RGBA(170, 110, 80, 255), RGBA(220, 210, 190, 255), RGBA(120, 140, 160, 255)
    };
    static const unsigned int crowd[5] = {
        RGBA(230, 60, 40, 255), RGBA(250, 210, 40, 255), RGBA(40, 160, 70, 255),
        RGBA(240, 240, 240, 255), RGBA(40, 90, 200, 255)
    };
    float hl = m->hl, hw = m->hw;
    int urban = m->settings.surface == SURFACE_URBAN;
    int n = (int)(hl / 4.0f) + 1;
    /* immeubles derriere le terrain */
    for (int k = -n; k <= n; k++) {
        float x = k * 8.0f;
        float h = 4.0f + (float)((k * 7 + 11) % 5) * (urban ? 2.2f : 1.0f);
        draw_box(x, h * 0.5f, -hw - 7.0f, 6.5f, h, 4.0f, 0.0f, building[(k + 8) % 4]);
    }
    /* public le long du muret du fond, avec un leger mouvement */
    float spacing = urban ? 1.2f : 2.2f;
    int cn = (int)(hl * 2.0f / spacing);
    for (int k = 0; k < cn; k++) {
        float x = -hl + spacing * (k + 0.5f);
        float jump = m->state == STATE_GOAL ? fabsf(sinf(anim_time * 9.0f + k)) * 0.3f : 0.0f;
        draw_box(x, 0.75f + jump, -hw - 1.5f - (k % 2) * 0.7f, 0.45f, 1.5f, 0.35f, 0.0f, crowd[(k * 3) % 5]);
    }
    /* palmiers aux quatre coins */
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sz = -1; sz <= 1; sz += 2) {
            float x = sx * (hl + 3.0f), z = sz * (hw + 2.5f);
            if (sz > 0 && !urban) continue;   /* pas devant la camera */
            draw_box(x, 2.0f, z, 0.35f, 4.0f, 0.35f, 0.0f, RGBA(120, 85, 50, 255));
            draw_box(x, 4.1f, z, 2.2f, 0.35f, 2.2f, 0.7f, RGBA(40, 140, 50, 255));
        }
}

static void update_camera(const Match *m, float dt)
{
    /* Camera laterale qui suit le ballon (§6.5), lissee ; plus proche sur les petits terrains.
     * Distance, hauteur et reactivite reglables dans les options. */
    float k = fmaxf(0.75f, fminf(1.1f, m->hl / 20.0f)) * (0.8f + 0.1f * cam_distance);
    float lim = fmaxf(0.0f, m->hl - 7.0f * k);
    float tx = fmaxf(-lim, fminf(lim, m->ball.x));
    float tz = m->ball.z * 0.25f;
    float a = fminf(1.0f, (1.5f + 0.8f * cam_speed) * dt);
    cam_at.x += (tx - cam_at.x) * a;
    cam_at.y = 0.0f;
    cam_at.z += (tz - cam_at.z) * a;
    cam_eye.x = cam_at.x;
    cam_eye.y = (9.0f + 2.0f * cam_height) * k;
    cam_eye.z = cam_at.z + 17.0f * k;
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
    sceGuAmbient(RGBA(105, 105, 115, 255));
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

    draw_decor(m);
    if (m->settings.bounds == BOUNDS_WALLS) draw_walls(m);
    draw_goal(m, -m->hl);
    draw_goal(m, m->hl);
    uint32_t keepers[2];
    keeper_colors(m, keepers);
    next_switch = m->state == STATE_PLAYING ? match_switch_candidate(m) : -1;
    for (int i = 0; i < m->num_players; i++)
        draw_player(m, i, keepers, dt);

    const Ball *b = &m->ball;
    draw_disc(b->x, b->z, fmaxf(0.1f, 0.22f - b->y * 0.04f), COL_SHADOW);
    update_trail(b);
    draw_trail();
    draw_ball(b);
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
    lighting(1);
    draw_body(0.0f, 0.0f, angle, &a, d, pose == PREVIEW_KEEPER, render_rgb(shirt), render_rgb(shorts));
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

void render_clear(unsigned int color)
{
    render_rect(0, 0, SCR_WIDTH, SCR_HEIGHT, color);
}
