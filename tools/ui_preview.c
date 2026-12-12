/*
 * Apercu sur PC des ecrans du jeu (menu principal, exhibition, options, match, pause) :
 * le vrai code de l'interface dessine dans une image grace a un rendu logiciel
 * (rectangles avec transparence, police lissee du jeu, joueur 3D de la fenetre du menu).
 * La scene 3D du match est remplacee par un terrain uni.
 *
 * Usage : build-tests/ui_preview dossier_de_sortie   (images PPM)
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/ui_career_internal.h"
#include "../src/anim.h"
#include "../src/mesh.h"
#include "../src/font.h"
#include "../src/kit.h"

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
void render_set_ambience(int a, int b, uint32_t c) { (void)a; (void)b; (void)c; }
void render_set_ball_style(int s) { (void)s; }
void render_set_replay_camera(int on) { (void)on; }
void render_set_cine(const RenderCine *c) { (void)c; }
void render_set_flyover(int on) { (void)on; }
void input_set_preset(int p) { (void)p; }
unsigned int render_rgb(uint32_t rgb) { return RGBA((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255, 255); }

void render_rect(int x, int y, int w, int h, unsigned int c)
{
    for (int j = y; j < y + h; j++) for (int i = x; i < x + w; i++) blend_px(i, j, c);
}

static void soft_tri(const float *a, const float *b, const float *c, unsigned ca, unsigned cb, unsigned cc)
{
    float area = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
    if (fabsf(area) < 1e-6f) return;
    int x0 = (int)floorf(fminf(a[0], fminf(b[0], c[0]))), x1 = (int)ceilf(fmaxf(a[0], fmaxf(b[0], c[0])));
    int y0 = (int)floorf(fminf(a[1], fminf(b[1], c[1]))), y1 = (int)ceilf(fmaxf(a[1], fmaxf(b[1], c[1])));
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            float px = x + 0.5f, py = y + 0.5f;
            float w0 = ((b[0] - px) * (c[1] - py) - (b[1] - py) * (c[0] - px)) / area;
            float w1 = ((c[0] - px) * (a[1] - py) - (c[1] - py) * (a[0] - px)) / area;
            float w2 = 1.0f - w0 - w1;
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            unsigned out = 0;
            for (int k = 0; k < 4; k++) {
                float v = w0 * ((ca >> (k * 8)) & 255) + w1 * ((cb >> (k * 8)) & 255) + w2 * ((cc >> (k * 8)) & 255);
                out |= (unsigned)(v + 0.5f) << (k * 8);
            }
            blend_px(x, y, out);
        }
}

void render_quad(const float xy[8], const unsigned int col[4])
{
    soft_tri(&xy[0], &xy[2], &xy[4], col[0], col[1], col[2]);
    soft_tri(&xy[0], &xy[4], &xy[6], col[0], col[2], col[3]);
}

int render_project(float x, float y, float z, float *sx, float *sy)
{
    /* camera fixe approximative du terrain de remplacement */
    *sx = SCR_WIDTH * 0.5f + x * 9.0f;
    *sy = 175.0f + z * 5.0f - y * 9.0f;
    return 1;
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

int render_text_width(const char *s, int scale) { return font_text_width(s, scale); }

static int tex_alpha(const FontFace *f, int x, int y)
{
    if (x < 0 || y < 0 || x >= f->tex_w || y >= f->tex_h) return 0;
    unsigned char b = f->tex[(y * f->tex_w + x) / 2];
    return ((x & 1) ? (b >> 4) : (b & 15)) * 17;
}

static void text_pass(float x, float y, int scale, unsigned int color, const char *s)
{
    float fct;
    const FontFace *face = font_face(scale, &fct);
    float base = y + face->cap * fct, cx = x;
    while (*s) {
        const FontGlyph *g = &face->glyphs[font_index(font_next_cp(&s))];
        int x0 = (int)(cx + g->ox * fct + 0.5f), y0 = (int)(base + g->oy * fct + 0.5f);
        int w = (int)(g->w * fct + 0.5f), h = (int)(g->h * fct + 0.5f);
        for (int j = 0; j < h; j++)
            for (int i = 0; i < w; i++) {
                /* echantillonnage bilineaire */
                float u = g->x + (i + 0.5f) / fct - 0.5f, v = g->y + (j + 0.5f) / fct - 0.5f;
                int iu = (int)floorf(u), iv = (int)floorf(v);
                float fu = u - iu, fv = v - iv;
                float a = tex_alpha(face, iu, iv) * (1 - fu) * (1 - fv) + tex_alpha(face, iu + 1, iv) * fu * (1 - fv) +
                          tex_alpha(face, iu, iv + 1) * (1 - fu) * fv + tex_alpha(face, iu + 1, iv + 1) * fu * fv;
                if (a <= 0.0f) continue;
                unsigned int ca = (unsigned int)(((color >> 24) & 255) * a / 255.0f);
                blend_px(x0 + i, y0 + j, (color & 0x00FFFFFFu) | (ca << 24));
            }
        cx += g->adv4 * fct * 0.25f;
    }
}

void render_text(int x, int y, int scale, unsigned int color, const char *s)
{
    unsigned int shadow = RGBA(0, 0, 0, (int)(((color >> 24) & 255) * 0.7f));
    text_pass(x + 1.0f, y + 1.0f, scale, shadow, s);
    text_pass((float)x, (float)y, scale, color, s);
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

static const unsigned int *cur_tex;
static float tuv[3][2];
static int pv_pattern;
static uint32_t pv_second = 0xF5F5F5;
static unsigned int pv_kit[KIT_TEX * KIT_TEX];

void render_set_preview_kit(int pattern, uint32_t second) { pv_pattern = pattern; pv_second = second; }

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
            if (cur_tex) {
                float u = w0 * tuv[0][0] + w1 * tuv[1][0] + w2 * tuv[2][0];
                float v = w0 * tuv[0][1] + w1 * tuv[1][1] + w2 * tuv[2][1];
                int tx = ((int)floorf(u * KIT_TEX) % KIT_TEX + KIT_TEX) % KIT_TEX;
                int ty = (int)fminf(KIT_TEX - 1, fmaxf(0.0f, v * KIT_TEX));
                unsigned int t = cur_tex[ty * KIT_TEX + tx];
                rgb[0] = t & 255; rgb[1] = (t >> 8) & 255; rgb[2] = (t >> 16) & 255;
            }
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
    BodyPart parts[56];
    int n = mesh_body_parts(d->hair, d->accessory, 0, parts, 56);
    Mat4 root;
    mat_rot_y(&root, angle);
    V3 light = norm3((V3){ -0.4f, 1.0f, 0.6f });
    for (int i = 0; i < n; i++) {
        Mat4 m;
        mat_mul(&m, &root, &sk.bone[parts[i].bone]);
        const Mesh *me = mesh_get(parts[i].mesh);
        if (parts[i].mesh == M_TORSO) {
            int cnt;
            const TNVtx *tv = mesh_torso_tex(&cnt);
            kit_texture(pv_kit, shirt, pv_second, pv_pattern, d->number);
            cur_tex = pv_kit;
            for (int k = 2; k < cnt; k++) {
                V3 p[3]; float l[3];
                for (int q = 0; q < 3; q++) {
                    const TNVtx *v = &tv[k - 2 + q];
                    float in[3] = { v->x, v->y, v->z }, out[3], nin[3] = { v->nx, v->ny, v->nz }, nout[3];
                    mat_apply(&m, in, out, 0);
                    mat_apply(&m, nin, nout, 1);
                    p[q] = (V3){ out[0], out[1], out[2] };
                    l[q] = 0.42f + 0.68f * fmaxf(0.0f, dot3((V3){ nout[0], nout[1], nout[2] }, light));
                    tuv[q][0] = v->u; tuv[q][1] = v->v;
                }
                if (fabsf(tuv[0][0] - tuv[1][0]) > 0.5f || fabsf(tuv[1][0] - tuv[2][0]) > 0.5f) continue;
                tri3(p[0], p[1], p[2], l[0], l[1], l[2], 0xFFFFFFFFu);
            }
            cur_tex = NULL;
            pv_pattern = 0; pv_second = 0xF5F5F5;
            continue;
        }
        unsigned int col;
        switch (parts[i].color) {
        case C_SHIRT: case C_SOCK: col = render_rgb(shirt); break;
        case C_SHORTS: case C_TRIM: col = render_rgb(shorts); break;
        case C_SKIN: col = render_rgb(skin_rgb(d->skin)); break;
        case C_HAIR: col = render_rgb(hair_rgb(d->hair)); break;
        case C_HAIR2: col = render_rgb(hair2_rgb(d->hair)); break;
        case C_BAND: col = RGBA(250, 200, 30, 255); break;
        case C_WHITE: col = RGBA(240, 240, 240, 255); break;
        case C_BOOT2: col = render_rgb(kit_boot_accent(d->number, d->skin, d->hair)); break;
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

static void shot(const char *dir, const char *name, InputState *in, int frames)
{
    for (int k = 0; k < frames; k++) step(in);
    snap(dir, name);
}

/* Ecrans des carrieres, avec un monde qui a deja vecu quelques semaines. */
static void career_captures(const char *dir, InputState *in)
{
    cursor = 0; in->up = 1; step(in); in->confirm = 1; step(in);   /* pause : quitter */
    cursor = MAIN_TEAM_CAREER; in->confirm = 1; step(in);
    shot(dir, "carriere_emplacements", in, 5);
    in->confirm = 1; step(in);
    shot(dir, "carriere_choix_club", in, 5);
    in->confirm = 1; step(in);
    for (int w = 0; w < 4; w++) {
        MatchReport r; SimEvent ev[SIM_EVENTS]; int nev; WeekSummary ws;
        career_simulate_match(&career, &r, ev, &nev);
        career_play_week(&career, &r, &ws);
    }
    career.event_id = 0;
    go(SCREEN_CAREER_HUB); cursor = 0;
    shot(dir, "carriere_hub", in, 5);
    {   /* reunion du president de mi-saison (11.0), sur une copie de la carriere */
        static Career keep;
        keep = career;
        MatchReport r; SimEvent ev[SIM_EVENTS]; int nev; WeekSummary ws;
        career_simulate_match(&career, &r, ev, &nev);
        career_play_week(&career, &r, &ws);
        go(SCREEN_CAREER_EVENT); cursor = 1;
        shot(dir, "carriere_reunion_president", in, 5);
        career = keep;
        go(SCREEN_CAREER_HUB); cursor = 0; step(in);
    }
    in->confirm = 1; step(in);
    {
        Fixture fx;
        career_next_fixture(&career, &fx);
        career_set_talk(&career, &fx, TALK_FIRE);
    }
    cursor = 0;
    shot(dir, "carriere_avant_match", in, 5);
    cursor = 1; in->confirm = 1; step(in);
    shot(dir, "carriere_rapport_adverse", in, 3);
    in->confirm = 1; step(in);
    cursor = 3; in->confirm = 1; step(in);
    career.event_id = 0;
    shot(dir, "carriere_apres_match", in, 5);
    in->confirm = 1; step(in);
    cursor = 1;
    shot(dir, "carriere_conference_presse", in, 40);
    in->confirm = 1; step(in);
    shot(dir, "carriere_conference_reponse", in, 3);
    in->confirm = 1; step(in);
    static const struct { Screen s; const char *name; } screens[] = {
        { SCREEN_CAREER_TABLE, "carriere_classement" }, { SCREEN_CAREER_SQUAD, "carriere_effectif" },
        { SCREEN_CAREER_TACTICS, "carriere_tactique" }, { SCREEN_CAREER_OFFERS, "carriere_offres" },
        { SCREEN_CAREER_CLUB, "carriere_club" }, { SCREEN_CAREER_SCOUT, "carriere_recrutement" },
        { SCREEN_CAREER_TRAINING, "carriere_entrainement" }, { SCREEN_CAREER_INBOX, "carriere_messages" },
        { SCREEN_CAREER_HISTORY, "carriere_palmares" },
    };
    for (unsigned i = 0; i < sizeof screens / sizeof screens[0]; i++) {
        go(screens[i].s); cursor = 0; sub_cursor = -1; list_scroll = 0;
        shot(dir, screens[i].name, in, 3);
    }
    career.week = 0;
    market_open();
    shot(dir, "carriere_transferts", in, 3);
    while (career.phase == PHASE_SEASON) {
        MatchReport r; SimEvent ev[SIM_EVENTS]; int nev; WeekSummary ws;
        career_simulate_match(&career, &r, ev, &nev);
        career_play_week(&career, &r, &ws);
    }
    career.event_id = 0;
    go(SCREEN_CAREER_SEASON_END); cursor = 0;
    shot(dir, "carriere_fin_de_saison", in, 3);

    /* carriere joueur */
    PlayerData av;
    memset(&av, 0, sizeof av);
    snprintf(av.name, NAME_LEN, "Deki");
    av.number = 10; av.position = POS_ATT; av.skin = 2; av.age = 17;
    for (int a = 0; a < ATTR_COUNT; a++) av.attr[a] = 50;
    career_new_player(&career, &av, 1, 77);
    for (int w = 0; w < 3; w++) {
        MatchReport r; SimEvent ev[SIM_EVENTS]; int nev; WeekSummary ws;
        career_simulate_match(&career, &r, ev, &nev);
        career_play_week(&career, &r, &ws);
    }
    career.event_id = 0;
    go(SCREEN_CAREER_HUB); cursor = 0;
    shot(dir, "carriere_joueur_hub", in, 3);
    go(SCREEN_CAREER_PREMATCH); cursor = 0;
    shot(dir, "carriere_joueur_avant_match", in, 3);
    go(SCREEN_CAREER_PROGRESS); cursor = 0;
    shot(dir, "carriere_joueur_progression", in, 3);
    go(SCREEN_CAREER_AMBITION); cursor = 0;
    shot(dir, "carriere_joueur_ambitions", in, 12);
    {
        int wk = career.week;
        career.week = 0;
        cursor = 1;
        shot(dir, "carriere_joueur_ambitions_choix", in, 12);
        career.week = (uint8_t)wk;
    }
    go(SCREEN_CAREER_TRAINING); cursor = 0;
    shot(dir, "carriere_joueur_ateliers", in, 3);
    go(SCREEN_CAREER_SHOP); cursor = 0;
    shot(dir, "carriere_joueur_boutique", in, 3);
    career.c_goals = 212; career.c_matches = 340; career.won_league = 3; career.won_cup = 2; career.caps = 40;
    career_retire(&career);
    go(SCREEN_CAREER_LEGEND); cursor = 0;
    shot(dir, "carriere_joueur_legende", in, 3);
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage : %s dossier\n", argv[0]); return 1; }
    mesh_build_all();
    InputState in;
    memset(&in, 0, sizeof in);
    ui_init(7);
    options.home_club = 3;
    for (int k = 0; k < 200; k++) step(&in);
    snap(argv[1], "menu_exhibition");
    cursor = MAIN_PLAYER_CAREER;
    for (int k = 0; k < 30; k++) step(&in);
    snap(argv[1], "menu_carriere_joueur");
    cursor = MAIN_EXHIBITION;
    in.confirm = 1; step(&in);
    for (int k = 0; k < 5; k++) step(&in);
    snap(argv[1], "exhibition");
    in.back = 1; step(&in);
    cursor = MAIN_OPTIONS; in.confirm = 1; step(&in);
    for (int k = 0; k < 40; k++) step(&in);
    snap(argv[1], "options");
    in.back = 1; step(&in);
    cursor = MAIN_CONTROLS; in.confirm = 1; step(&in);
    for (int k = 0; k < 40; k++) step(&in);
    snap(argv[1], "commandes");
    in.back = 1; step(&in);
    cursor = MAIN_EXHIBITION; in.confirm = 1; step(&in);
    in.start = 1; step(&in);                 /* lancer le match */
    in.confirm = 1; step(&in);               /* passer l'avant-match */
    int saved = 0, shot = 0;
    for (int fr = 0; fr < 60 * 60 * 6 && screen == SCREEN_MATCH; fr++) {
        in.move_x = 1.0f;
        if (!shot && game.ball.controller == game.human) { in.shoot = 1; in.shoot_held = 1; shot = 1; }
        else if (shot && shot < 20) { in.shoot_held = 1; shot++; }
        else if (shot >= 20) { if (shot == 20) snap(argv[1], "match_jauge"); shot = shot == 20 ? 21 : 21; }
        step(&in);
        if (game.events & EV_SAVE) saved = fr;
        if (saved && fr == saved + 14) { snap(argv[1], "match_parade"); break; }
    }
    /* jusqu'au prochain but : bandeau puis ralenti */
    int goal_fr = -1;
    for (int fr = 0; fr < 60 * 60 * 10 && screen == SCREEN_MATCH; fr++) {
        in.move_x = (fr / 120) % 2 ? 1.0f : -1.0f;
        in.move_z = (fr / 75) % 3 - 1.0f;
        if (fr % 40 == 0) in.shoot = 1;
        step(&in);
        if (goal_fr < 0 && game.state == STATE_GOAL && game.state_timer < GOAL_PAUSE - 0.5f) {
            goal_fr = fr;
            snap(argv[1], "match_but");
        }
        if (goal_fr >= 0 && fr == goal_fr + 160) { snap(argv[1], "match_ralenti"); break; }
    }
    in.start = 1; step(&in);
    step(&in);
    snap(argv[1], "pause");
    /* modes 6.0 : menu des modes et tableau des divisions en cours de saison */
    memset(&in, 0, sizeof in);
    go(SCREEN_MODES); cursor = 0;
    for (int k = 0; k < 40; k++) step(&in);
    snap(argv[1], "modes");
    options.div_club = 3; options.div_level = 7; options.div_best = 6; options.div_titles = 0; options.div_seasons = 3;
    options.div_played = 6; options.div_w = 4; options.div_d = 1; options.div_l = 1; options.div_pts = 13;
    options.div_gf = 14; options.div_ga = 7;
    options.div_results = 1 | 1 << 2 | 3 << 4 | 1 << 6 | 2 << 8 | 1 << 10;
    go(SCREEN_DIVISIONS); cursor = 0;
    for (int k = 0; k < 40; k++) step(&in);
    snap(argv[1], "divisions");
    /* 7.0 : classement, buteurs, coupe, palmares et succes */
    for (int k = 0; k < SQUAD_SIZE; k++) { options.div_goals[k] = (k * 5 + 3) % 9; options.div_assists[k] = (k * 3 + 1) % 6; }
    in.square = 1; step(&in); in.square = 0;
    for (int k = 0; k < 40; k++) step(&in);
    snap(argv[1], "divisions-classement");
    in.square = 1; step(&in); in.square = 0;
    for (int k = 0; k < 40; k++) step(&in);
    snap(argv[1], "divisions-buteurs");
    in.square = 1; step(&in); in.square = 0;
    go(SCREEN_MODES); cursor = 9;
    in.confirm = 1; step(&in); in.confirm = 0; step(&in);
    in.start = 1; step(&in); in.start = 0;
    for (int k = 0; k < 40; k++) step(&in);
    snap(argv[1], "coupe");
    options.stat_matches = 64; options.stat_w = 38; options.stat_d = 11; options.stat_l = 15;
    options.stat_gf = 171; options.stat_ga = 98; options.stat_best_win = 6; options.cup_wins = 1;
    options.tourney_wins = 2; options.koth_best = 4; options.challenge_total = 7;
    options.achievements = 0x0D2Fu;
    go(SCREEN_MODES); cursor = 10;
    in.confirm = 1; step(&in); in.confirm = 0;
    for (int k = 0; k < 2; k++) { in.down = 1; step(&in); in.down = 0; step(&in); }
    for (int k = 0; k < 40; k++) step(&in);
    snap(argv[1], "palmares");
    /* apres-match detaille (7.0) : le match des captures precedentes */
    memset(&in, 0, sizeof in);
    go(SCREEN_RESULT);
    in.square = 1; step(&in); in.square = 0;
    for (int k = 0; k < 40; k++) step(&in);
    snap(argv[1], "resultat-details");
    career_captures(argv[1], &in);
    return 0;
}
