/*
 * Apercu sur PC des ecrans du jeu (menu principal, exhibition, options, match, pause) :
 * le vrai code de l'interface dessine dans une image grace a un rendu logiciel
 * (rectangles avec transparence, police 8x8 de la PSP, joueur 3D de la fenetre du menu).
 * La scene 3D du match est remplacee par un terrain uni.
 *
 * Police : extraire le tableau msx de libpspdebug (2048 octets) :
 *   psp-ar x $PSPDEV/psp/sdk/lib/libpspdebug.a font.o
 *   psp-objcopy -O binary --only-section=.data font.o msx.bin
 * Usage : build-tests/ui_preview msx.bin dossier_de_sortie
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/ui_internal.h"
#include "../src/anim.h"
#include "../src/mesh.h"

static unsigned char font[2048];
static unsigned char fb[SCR_HEIGHT][SCR_WIDTH][3];
static float zb[SCR_HEIGHT][SCR_WIDTH];

static void blend_px(int x, int y, unsigned int c)
{
    if (x < 0 || y < 0 || x >= SCR_WIDTH || y >= SCR_HEIGHT) return;
    unsigned a = c >> 24;
    unsigned rgb[3] = { c & 255, (c >> 8) & 255, (c >> 16) & 255 };
    for (int k = 0; k < 3; k++) fb[y][x][k] = (unsigned char)((rgb[k] * a + fb[y][x][k] * (255 - a)) / 255);
}

void render_begin(void) {}
void render_end(void) {}
void render_clear(unsigned int c) { for (int y = 0; y < SCR_HEIGHT; y++) for (int x = 0; x < SCR_WIDTH; x++) blend_px(x, y, c | 0xFF000000u); }
void render_set_camera(int a, int b, int c) { (void)a; (void)b; (void)c; }
void input_set_preset(int p) { (void)p; }
unsigned int render_rgb(uint32_t rgb) { return RGBA((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255, 255); }

void render_rect(int x, int y, int w, int h, unsigned int c)
{
    for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) blend_px(i, j, c);
}

/* terrain de remplacement : degrade de laterite et lignes */
void render_scene(const Match *m, float dt)
{
    (void)m; (void)dt;
    for (int y = 0; y < SCR_HEIGHT; y++)
        for (int x = 0; x < SCR_WIDTH; x++) {
            int sky = y < 60;
            fb[y][x][0] = sky ? 90 : (unsigned char)(150 + ((x / 40 + y / 30) & 1) * 10);
            fb[y][x][1] = sky ? 140 : 92;
            fb[y][x][2] = sky ? 190 : 52;
        }
    render_rect(0, 160, SCR_WIDTH, 2, RGBA(250, 245, 230, 255));
}

static unsigned char glyph_of(const char **s)
{
    const unsigned char *p = (const unsigned char *)*s;
    unsigned int cp = p[0];
    int len = 1;
    if (cp >= 0xC0 && cp < 0xE0 && p[1]) { cp = ((cp & 0x1F) << 6) | (p[1] & 0x3F); len = 2; }
    else if (cp >= 0xE0 && p[1] && p[2]) { cp = ((cp & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F); len = 3; }
    *s += len;
    if (cp < 0x80) return (unsigned char)cp;
    switch (cp) {
    case 0xE9: return 0x82; case 0xE8: return 0x8A; case 0xEA: return 0x88; case 0xEB: return 0x89;
    case 0xE0: return 0x85; case 0xE2: return 0x83; case 0xE7: return 0x87; case 0xEE: return 0x8C;
    case 0xEF: return 0x8B; case 0xF4: return 0x93; case 0xF9: return 0x97; case 0xFB: return 0x96;
    case 0xFC: return 0x81; case 0xC9: return 0x90; case 0xC7: return 0x80; case 0xC0: return 'A';
    case 0xC8: return 'E'; case 0xCA: return 'E';
    default: return '?';
    }
}

int render_text_width(const char *s, int scale)
{
    int n = 0;
    while (*s) { glyph_of(&s); n++; }
    return n * 8 * scale;
}

void render_text(int x, int y, int scale, unsigned int color, const char *s)
{
    while (*s) {
        unsigned char c = glyph_of(&s);
        for (int r = 0; r < 8; r++)
            for (int k = 0; k < 8; k++)
                if (font[c * 8 + r] & (0x80 >> k))
                    render_rect(x + k * scale, y + r * scale, scale, scale, color);
        x += 8 * scale;
    }
}

void render_text_centered(int y, int scale, unsigned int c, const char *s)
{
    render_text((SCR_WIDTH - render_text_width(s, scale)) / 2, y, scale, c, s);
}

void render_logo(int x, int y, int size, int shape, uint32_t c1, uint32_t c2)
{
    (void)shape;
    int r = size / 2;
    for (int j = -r; j <= r; j++)
        for (int i = -r; i <= r; i++)
            if (i * i + j * j <= r * r) blend_px(x + i, y + j, render_rgb(i * i + j * j <= r * r / 5 ? c2 : c1));
}

/* ---------- joueur 3D (meme camera que render_player_preview_pose) ---------- */

typedef struct { float x, y, z; } V3;
static V3 sub3(V3 a, V3 b) { return (V3){ a.x - b.x, a.y - b.y, a.z - b.z }; }
static float dot3(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static V3 cross3(V3 a, V3 b) { return (V3){ a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
static V3 norm3(V3 a) { float l = sqrtf(dot3(a, a)); return (V3){ a.x / l, a.y / l, a.z / l }; }
static V3 eye, fw, rt, upv;
static float t_anim;

static int proj(V3 p, float *sx, float *sy, float *sz)
{
    V3 d = sub3(p, eye);
    float z = dot3(d, fw);
    if (z < 0.1f) return 0;
    float f = SCR_HEIGHT * 0.5f / tanf(20.0f * 3.14159f / 180.0f);
    *sx = SCR_WIDTH * 0.5f + dot3(d, rt) * f / z;
    *sy = SCR_HEIGHT * 0.5f - dot3(d, upv) * f / z;
    *sz = z;
    return 1;
}

static void tri3(V3 a, V3 b, V3 c, float la, float lb, float lc, unsigned int col)
{
    float ax, ay, az, bx, by, bz, cx, cy, cz;
    if (!proj(a, &ax, &ay, &az) || !proj(b, &bx, &by, &bz) || !proj(c, &cx, &cy, &cz)) return;
    float area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
    if (fabsf(area) < 1e-6f) return;
    int x0 = (int)fmaxf(0, floorf(fminf(ax, fminf(bx, cx)))), x1 = (int)fminf(SCR_WIDTH - 1, ceilf(fmaxf(ax, fmaxf(bx, cx))));
    int y0 = (int)fmaxf(0, floorf(fminf(ay, fminf(by, cy)))), y1 = (int)fminf(SCR_HEIGHT - 1, ceilf(fmaxf(ay, fmaxf(by, cy))));
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            float px = x + 0.5f, py = y + 0.5f;
            float w0 = ((bx - px) * (cy - py) - (by - py) * (cx - px)) / area;
            float w1 = ((cx - px) * (ay - py) - (cy - py) * (ax - px)) / area;
            float w2 = 1.0f - w0 - w1;
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            float z = w0 * az + w1 * bz + w2 * cz;
            if (z >= zb[y][x]) continue;
            zb[y][x] = z;
            float l = w0 * la + w1 * lb + w2 * lc;
            unsigned rgb[3] = { col & 255, (col >> 8) & 255, (col >> 16) & 255 };
            for (int k = 0; k < 3; k++) fb[y][x][k] = (unsigned char)fminf(255.0f, rgb[k] * l);
        }
}

void render_player_preview_pose(const PlayerData *d, uint32_t shirt, uint32_t shorts, float angle, int pose, float shift)
{
    for (int y = 0; y < SCR_HEIGHT; y++) for (int x = 0; x < SCR_WIDTH; x++) zb[y][x] = 1e9f;
    eye = (V3){ 0.0f, 1.4f, 4.6f };
    fw = norm3(sub3((V3){ -shift, 1.05f, 0.0f }, eye));
    rt = norm3(cross3(fw, (V3){ 0, 1, 0 }));
    upv = cross3(rt, fw);
    AnimInput a;
    memset(&a, 0, sizeof a);
    a.kick = a.tackle = a.skill = a.dive = -1.0f;
    a.celebrate = -1;
    t_anim += 1.0f / 60.0f;
    a.time = t_anim;
    if (pose == PREVIEW_RUN) { a.speed = 5.5f; a.phase = t_anim * 7.0f; }
    if (pose == PREVIEW_KICK) a.kick = 0.45f;
    if (pose == PREVIEW_CELEBRATE) { a.celebrate = 0; a.celebrate_t = 0.3f; }
    if (pose == PREVIEW_AIRPLANE) { a.celebrate = 1; a.celebrate_t = 1.2f; }
    Skeleton sk;
    anim_skeleton(&a, &sk);
    BodyPart parts[40];
    int n = mesh_body_parts(d->hair, d->accessory, 0, parts, 40);
    Mat4 root;
    mat_rot_y(&root, angle);
    V3 light = norm3((V3){ -0.4f, 1.0f, 0.6f });
    for (int i = 0; i < n; i++) {
        Mat4 m;
        mat_mul(&m, &root, &sk.bone[parts[i].bone]);
        const Mesh *me = mesh_get(parts[i].mesh);
        unsigned int col;
        switch (parts[i].color) {
        case C_SHIRT: case C_SOCK: col = render_rgb(shirt); break;
        case C_SHORTS: case C_TRIM: col = render_rgb(shorts); break;
        case C_SKIN: col = render_rgb(skin_rgb(d->skin)); break;
        case C_HAIR: col = render_rgb(hair_rgb(d->hair)); break;
        case C_BAND: col = RGBA(250, 200, 30, 255); break;
        case C_WHITE: col = RGBA(240, 240, 240, 255); break;
        default: col = RGBA(30, 30, 34, 255); break;
        }
        for (int k = 2; k < me->count; k++) {
            V3 p[3]; float l[3];
            for (int q = 0; q < 3; q++) {
                const NVtx *v = &me->v[k - 2 + q];
                float in[3] = { v->x, v->y, v->z }, out[3], nin[3] = { v->nx, v->ny, v->nz }, nout[3];
                mat_apply(&m, in, out, 0);
                mat_apply(&m, nin, nout, 1);
                p[q] = (V3){ out[0], out[1], out[2] };
                l[q] = (0.42f + 0.68f * fmaxf(0.0f, dot3((V3){ nout[0], nout[1], nout[2] }, light))) / 255.0f * 255.0f;
            }
            tri3(p[0], p[1], p[2], l[0], l[1], l[2], col);
        }
    }
}

void render_player_preview(const PlayerData *d, uint32_t a, uint32_t b, float r)
{
    render_player_preview_pose(d, a, b, r, PREVIEW_IDLE, 1.6f);
}

/* ---------- sauvegardes en memoire ---------- */
SaveResult save_load_options(Options *o) { options_default(o); return SAVE_NONE; }
SaveResult save_write_options(const Options *o) { (void)o; return SAVE_OK; }
SaveResult save_load_clubs(CustomClubs *c) { c->count = 0; return SAVE_NONE; }
SaveResult save_write_clubs(const CustomClubs *c) { (void)c; return SAVE_OK; }
SaveResult save_load_career(int s, Career *c) { (void)s; (void)c; return SAVE_NONE; }
SaveResult save_write_career(int s, const Career *c) { (void)s; (void)c; return SAVE_OK; }
void save_delete_career(int s) { (void)s; }

/* ---------- pilotage ---------- */

static void step(InputState *in)
{
    ui_update(in, 1.0f / 60.0f);
    ui_draw(1.0f / 60.0f, 60.0f);
    memset(in, 0, sizeof *in);
}

static void snap(const char *dir, const char *name)
{
    char path[512];
    snprintf(path, sizeof path, "%s/%s.ppm", dir, name);
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", SCR_WIDTH, SCR_HEIGHT);
    fwrite(fb, 1, sizeof fb, f);
    fclose(f);
    printf("%s\n", path);
}

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "usage : %s msx.bin dossier\n", argv[0]); return 1; }
    FILE *f = fopen(argv[1], "rb");
    if (!f || fread(font, 1, sizeof font, f) != sizeof font) { fprintf(stderr, "police illisible\n"); return 1; }
    fclose(f);
    mesh_build_all();
    InputState in;
    memset(&in, 0, sizeof in);
    ui_init(7);
    options.home_club = 3;
    for (int k = 0; k < 200; k++) step(&in);
    snap(argv[2], "menu_exhibition");
    cursor = MAIN_PLAYER_CAREER;
    for (int k = 0; k < 30; k++) step(&in);
    snap(argv[2], "menu_carriere_joueur");
    cursor = MAIN_EXHIBITION;
    in.confirm = 1; step(&in);
    for (int k = 0; k < 5; k++) step(&in);
    snap(argv[2], "exhibition");
    in.back = 1; step(&in);
    cursor = MAIN_OPTIONS; in.confirm = 1; step(&in);
    for (int k = 0; k < 5; k++) step(&in);
    snap(argv[2], "options");
    in.back = 1; step(&in);
    cursor = MAIN_EXHIBITION; in.confirm = 1; step(&in);
    in.start = 1; step(&in);                 /* lancer le match */
    int saved = 0, shot = 0;
    for (int fr = 0; fr < 60 * 60 * 6 && screen == SCREEN_MATCH; fr++) {
        in.move_x = 1.0f;
        if (!shot && game.ball.controller == game.human) { in.shoot = 1; in.shoot_held = 1; shot = 1; }
        else if (shot && shot < 20) { in.shoot_held = 1; shot++; }
        else if (shot >= 20) { if (shot == 20) snap(argv[2], "match_jauge"); shot = shot == 20 ? 21 : 21; }
        step(&in);
        if (game.events & EV_SAVE) saved = fr;
        if (saved && fr == saved + 14) { snap(argv[2], "match_parade"); break; }
    }
    in.start = 1; step(&in);
    step(&in);
    snap(argv[2], "pause");
    return 0;
}
