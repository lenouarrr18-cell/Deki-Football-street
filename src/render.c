/*
 * Rendu 3D avec la libgu de PSPSDK.
 * Tout est en geometrie low-poly sans texture (cubes ombres a la main) pour valider la faisabilite
 * et les performances avant d'investir dans des modeles et textures (§12.3).
 */
#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspgu.h>
#include <pspgum.h>
#include <pspdebug.h>
#include <math.h>
#include <stdio.h>
#include "render.h"

#define L FIELD_HALF_LENGTH
#define W FIELD_HALF_WIDTH

/* Couleurs au format GU 8888 : 0xAABBGGRR */
#define COL_SKY        0xFF6B3E1E
#define COL_CONCRETE_A 0xFF7A7F84
#define COL_CONCRETE_B 0xFF6E7378
#define COL_GROUND     0xFF3C5A78   /* terre autour du terrain */
#define COL_LINE       0xFFF0F0F0
#define COL_WALL       0xFF2F6FB8   /* muret peint (ocre) */
#define COL_POST       0xFFFFFFFF
#define COL_TEAM0      0xFF1E9C2E   /* vert */
#define COL_TEAM1      0xFF1FC8F2   /* jaune */
#define COL_KEEPER0    0xFF5A2D10
#define COL_KEEPER1    0xFF3A1AA8
#define COL_SKIN       0xFF2E4B6E
#define COL_SHORTS     0xFF202020
#define COL_BALL       0xFFFAFAFA
#define COL_SHADOW     0xFF404448
#define COL_MARKER     0xFF00E6FF

typedef struct { float x, y, z; } Vtx;
typedef struct { unsigned int color; float x, y, z; } CVtx;

static unsigned int __attribute__((aligned(16))) gu_list[262144];

/* Geometrie statique generee au demarrage */
#define TILE 2.0f
#define GRID_X 22
#define GRID_Z 14
static CVtx __attribute__((aligned(16))) ground_vtx[GRID_X * GRID_Z * 6];
static Vtx  __attribute__((aligned(16))) cube_vtx[6][6];
#define MAX_LINE_VTX 1024
static Vtx  __attribute__((aligned(16))) line_vtx[MAX_LINE_VTX];
static int line_count = 0;

static void *draw_buffer = (void *)0;
static ScePspFVector3 cam_eye = { 0.0f, 14.0f, 18.0f };
static ScePspFVector3 cam_at = { 0.0f, 0.0f, 0.0f };

/* ---------- generation de la geometrie ---------- */

static void build_cube(void)
{
    /* cube unitaire centre, 6 faces x 2 triangles */
    static const float f[6][4][3] = {
        { {-.5f, .5f,-.5f}, { .5f, .5f,-.5f}, { .5f, .5f, .5f}, {-.5f, .5f, .5f} }, /* haut */
        { {-.5f,-.5f, .5f}, { .5f,-.5f, .5f}, { .5f, .5f, .5f}, {-.5f, .5f, .5f} }, /* avant +z */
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

static void build_ground(void)
{
    /* Grille de petites tuiles : evite les gros triangles mal clippes par le GE de la PSP. */
    int n = 0;
    float x0 = -GRID_X * TILE * 0.5f, z0 = -GRID_Z * TILE * 0.5f;
    for (int i = 0; i < GRID_X; i++) {
        for (int j = 0; j < GRID_Z; j++) {
            float ax = x0 + i * TILE, az = z0 + j * TILE;
            float cx = ax + TILE * 0.5f, cz = az + TILE * 0.5f;
            unsigned int c;
            if (fabsf(cx) < L && fabsf(cz) < W)
                c = ((i + j) & 1) ? COL_CONCRETE_A : COL_CONCRETE_B;
            else
                c = COL_GROUND;
            float qx[4] = { ax, ax + TILE, ax + TILE, ax };
            float qz[4] = { az, az, az + TILE, az + TILE };
            static const int idx[6] = { 0, 1, 2, 0, 2, 3 };
            for (int k = 0; k < 6; k++) {
                ground_vtx[n].color = c;
                ground_vtx[n].x = qx[idx[k]];
                ground_vtx[n].y = 0.0f;
                ground_vtx[n].z = qz[idx[k]];
                n++;
            }
        }
    }
}

static void add_segment(float x0, float z0, float x1, float z1)
{
    /* decoupe en morceaux d'1 m environ (clipping) */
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

static void build_lines(void)
{
    float e = 0.15f;
    add_segment(-L + e, -W + e,  L - e, -W + e);
    add_segment(-L + e,  W - e,  L - e,  W - e);
    add_segment(-L + e, -W + e, -L + e,  W - e);
    add_segment( L - e, -W + e,  L - e,  W - e);
    add_segment(0.0f, -W + e, 0.0f, W - e);
    add_arc(0.0f, 0.0f, 3.0f, 0.0f, 6.2832f, 24);
    /* zones de but facon handball (rayon 5 m) */
    add_arc(-L, 0.0f, 5.0f, -1.5708f, 1.5708f, 16);
    add_arc( L, 0.0f, 5.0f,  1.5708f, 4.7124f, 16);
}

/* ---------- primitives ---------- */

static unsigned int shade(unsigned int c, float f)
{
    unsigned int r = (unsigned int)((c & 0xFF) * f);
    unsigned int g = (unsigned int)(((c >> 8) & 0xFF) * f);
    unsigned int b = (unsigned int)(((c >> 16) & 0xFF) * f);
    return (c & 0xFF000000) | (b << 16) | (g << 8) | r;
}

/* Boite orientee : centre (x,y,z), dimensions (sx,sy,sz), rotation autour de Y. */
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

static void draw_player(const Match *m, int i, float t)
{
    const Player *p = &m->players[i];
    unsigned int shirt;
    if (p->role == ROLE_GOALKEEPER) shirt = p->team == 0 ? COL_KEEPER0 : COL_KEEPER1;
    else shirt = p->team == 0 ? COL_TEAM0 : COL_TEAM1;

    float speed = sqrtf(p->vx * p->vx + p->vz * p->vz);
    float bob = speed > 0.5f ? fabsf(sinf(t * 12.0f)) * 0.06f : 0.0f;
    float lean = p->tackle_timer > 0.0f ? -0.5f : 0.0f;

    /* ombre */
    draw_box(p->x, 0.01f, p->z, 0.7f, 0.01f, 0.7f, 0.0f, COL_SHADOW);
    /* jambes (short) */
    draw_box(p->x, 0.45f + lean * 0.3f, p->z, 0.5f, 0.9f + lean, 0.4f, p->face, COL_SHORTS);
    /* torse (maillot) */
    draw_box(p->x, 1.2f + bob + lean, p->z, 0.6f, 0.65f, 0.4f, p->face, shirt);
    /* tete */
    draw_box(p->x, 1.72f + bob + lean, p->z, 0.32f, 0.34f, 0.32f, p->face, COL_SKIN);
    /* pied avant : indique l'orientation */
    draw_box(p->x + sinf(p->face) * 0.25f, 0.06f, p->z + cosf(p->face) * 0.25f,
             0.18f, 0.12f, 0.3f, p->face, COL_SHORTS);

    if (i == m->human) {
        float y = 2.35f + sinf(t * 5.0f) * 0.08f;
        draw_box(p->x, y, p->z, 0.25f, 0.25f, 0.25f, t * 3.0f, COL_MARKER);
    }
}

static void draw_goal(float gx)
{
    float back = gx > 0 ? 0.8f : -0.8f;
    draw_box(gx, GOAL_HEIGHT * 0.5f, -GOAL_HALF_WIDTH, 0.12f, GOAL_HEIGHT, 0.12f, 0.0f, COL_POST);
    draw_box(gx, GOAL_HEIGHT * 0.5f,  GOAL_HALF_WIDTH, 0.12f, GOAL_HEIGHT, 0.12f, 0.0f, COL_POST);
    draw_box(gx, GOAL_HEIGHT, 0.0f, 0.12f, 0.12f, GOAL_HALF_WIDTH * 2.0f + 0.12f, 0.0f, COL_POST);
    /* fond de filet stylise */
    draw_box(gx + back, GOAL_HEIGHT * 0.5f, 0.0f, 0.04f, GOAL_HEIGHT, GOAL_HALF_WIDTH * 2.0f, 0.0f, 0xFFB0B0B0);
}

static void draw_walls(void)
{
    const float h = 0.9f, th = 0.3f;
    draw_box(0.0f, h * 0.5f, -W - th * 0.5f, L * 2.0f + th * 2.0f, h, th, 0.0f, COL_WALL);
    draw_box(0.0f, h * 0.5f,  W + th * 0.5f, L * 2.0f + th * 2.0f, h, th, 0.0f, COL_WALL);
    /* murs de fond, interrompus par les buts */
    float seg = W - GOAL_HALF_WIDTH;
    float zc = GOAL_HALF_WIDTH + seg * 0.5f;
    for (int s = -1; s <= 1; s += 2) {
        float x = s * (L + th * 0.5f);
        draw_box(x, h * 0.5f, -zc, th, h, seg, 0.0f, COL_WALL);
        draw_box(x, h * 0.5f,  zc, th, h, seg, 0.0f, COL_WALL);
    }
}

/* ---------- camera ---------- */

static void update_camera(const Match *m, float dt)
{
    /* Camera dynamique laterale qui suit le ballon (§6.5), lissee pour rester stable. */
    float bx = m->ball.x, bz = m->ball.z;
    float tx = fmaxf(-L + 7.0f, fminf(L - 7.0f, bx));
    float tz = bz * 0.25f;   /* garde la camera devant le muret proche (z = +W) */
    float k = fminf(1.0f, 3.0f * dt);
    cam_at.x += (tx - cam_at.x) * k;
    cam_at.y = 0.0f;
    cam_at.z += (tz - cam_at.z) * k;
    cam_eye.x = cam_at.x;
    cam_eye.y = 13.0f;
    cam_eye.z = cam_at.z + 17.0f;
}

/* ---------- API ---------- */

void render_init(void)
{
    build_cube();
    build_ground();
    build_lines();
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
    sceGuEnable(GU_DEPTH_TEST);
    sceGuDisable(GU_CULL_FACE);
    sceGuDisable(GU_TEXTURE_2D);
    sceGuShadeModel(GU_FLAT);
    sceGuEnable(GU_CLIP_PLANES);
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);

    draw_buffer = (void *)0;
    pspDebugScreenInitEx((void *)0x44000000, PSP_DISPLAY_PIXEL_FORMAT_8888, 0);
    pspDebugScreenEnableBackColor(0);
}

static void hud_text(int col, int row, unsigned int color, const char *s)
{
    pspDebugScreenSetXY(col, row);
    pspDebugScreenSetTextColor(color);
    pspDebugScreenPuts(s);
}

static void draw_hud(const Match *m, float fps)
{
    char buf[96];
    int secs = (int)(m->time_left + 0.999f);
    pspDebugScreenSetOffset((int)draw_buffer);

    snprintf(buf, sizeof buf, " VERTS %d - %d JAUNES   %d:%02d ", m->score[0], m->score[1], secs / 60, secs % 60);
    hud_text(14, 1, 0xFFFFFFFF, buf);
    snprintf(buf, sizeof buf, "%2.0f fps", fps);
    hud_text(52, 33, 0xFF80FF80, buf);
    hud_text(1, 33, 0xFFC0C0C0, "DEKI FOOTBALL STREET - prototype");

    switch (m->state) {
    case STATE_GOAL:
        hud_text(26, 12, 0xFF00FFFF, "B U T  !");
        break;
    case STATE_PAUSED:
        hud_text(26, 11, 0xFFFFFFFF, "PAUSE");
        hud_text(11, 14, 0xFFFFFFFF, "START : reprendre    SELECT : recommencer");
        hud_text(6, 17, 0xFFC0C0C0, "Stick : courir  R : sprint  X : passe  Carre : tir");
        hud_text(6, 18, 0xFFC0C0C0, "Rond : lob  L : changer de joueur  Carre sans ballon : tacle");
        break;
    case STATE_ENDED:
        hud_text(23, 12, 0xFFFFFFFF, "FIN DU MATCH");
        hud_text(18, 15, 0xFFFFFFFF, "START : nouveau match");
        break;
    default:
        break;
    }
}

void render_frame(const Match *m, float dt, float fps)
{
    static float t = 0.0f;
    t += dt;
    update_camera(m, dt);

    sceGuStart(GU_DIRECT, gu_list);
    sceGuClearColor(COL_SKY);
    sceGuClearDepth(0);
    sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);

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
                    GRID_X * GRID_Z * 6, 0, ground_vtx);
    sceGuColor(COL_LINE);
    sceGumDrawArray(GU_LINES, GU_VERTEX_32BITF | GU_TRANSFORM_3D, line_count, 0, line_vtx);

    draw_walls();
    draw_goal(-L);
    draw_goal(L);

    for (int i = 0; i < NUM_PLAYERS; i++)
        draw_player(m, i, t);

    /* ballon + ombre */
    const Ball *b = &m->ball;
    float sh = fmaxf(0.15f, 0.4f - b->y * 0.08f);
    draw_box(b->x, 0.015f, b->z, sh, 0.01f, sh, 0.0f, COL_SHADOW);
    draw_box(b->x, b->y, b->z, BALL_RADIUS * 2.0f, BALL_RADIUS * 2.0f, BALL_RADIUS * 2.0f, b->roll, COL_BALL);

    sceGuFinish();
    sceGuSync(0, 0);

    draw_hud(m, fps);

    sceDisplayWaitVblankStart();
    draw_buffer = sceGuSwapBuffers();
}

void render_shutdown(void)
{
    sceGuTerm();
}
