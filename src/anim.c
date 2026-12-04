/*
 * Animations procedurales : course, repos, frappe, tacle glisse, geste technique, protection,
 * posture et plongeon du gardien, celebrations. Les angles sont combines puis convertis
 * en matrices par cinematique directe.
 */
#include <math.h>
#include <string.h>
#include "anim.h"

#define PI 3.14159265f

/* ---------- matrices ---------- */

void mat_identity(Mat4 *o)
{
    memset(o, 0, sizeof *o);
    o->m[0] = o->m[5] = o->m[10] = o->m[15] = 1.0f;
}

void mat_mul(Mat4 *o, const Mat4 *a, const Mat4 *b)
{
    Mat4 r;
    for (int c = 0; c < 4; c++)
        for (int row = 0; row < 4; row++) {
            float s = 0.0f;
            for (int k = 0; k < 4; k++) s += a->m[k * 4 + row] * b->m[c * 4 + k];
            r.m[c * 4 + row] = s;
        }
    *o = r;
}

void mat_translate(Mat4 *o, float x, float y, float z)
{
    mat_identity(o);
    o->m[12] = x; o->m[13] = y; o->m[14] = z;
}

void mat_rot_x(Mat4 *o, float a)
{
    float c = cosf(a), s = sinf(a);
    mat_identity(o);
    o->m[5] = c; o->m[6] = s;
    o->m[9] = -s; o->m[10] = c;
}

void mat_rot_y(Mat4 *o, float a)
{
    float c = cosf(a), s = sinf(a);
    mat_identity(o);
    o->m[0] = c; o->m[2] = -s;
    o->m[8] = s; o->m[10] = c;
}

void mat_rot_z(Mat4 *o, float a)
{
    float c = cosf(a), s = sinf(a);
    mat_identity(o);
    o->m[0] = c; o->m[1] = s;
    o->m[4] = -s; o->m[5] = c;
}

void mat_apply(const Mat4 *m, const float in[3], float out[3], int is_dir)
{
    float w = is_dir ? 0.0f : 1.0f;
    for (int r = 0; r < 3; r++)
        out[r] = m->m[r] * in[0] + m->m[4 + r] * in[1] + m->m[8 + r] * in[2] + m->m[12 + r] * w;
}

/* o = parent * T(x,y,z) * Ry(yaw) * Rx(pitch) * Rz(roll) */
static void joint(Mat4 *o, const Mat4 *parent, float x, float y, float z, float yaw, float pitch, float roll)
{
    Mat4 t, r;
    mat_translate(&t, x, y, z);
    mat_mul(o, parent, &t);
    if (yaw != 0.0f)   { mat_rot_y(&r, yaw); mat_mul(o, o, &r); }
    if (pitch != 0.0f) { mat_rot_x(&r, pitch); mat_mul(o, o, &r); }
    if (roll != 0.0f)  { mat_rot_z(&r, roll); mat_mul(o, o, &r); }
}

/* ---------- angles articulaires ---------- */

/* index 0 = cote gauche (+x), 1 = cote droit (-x) */
typedef struct {
    float pelvis_x, pelvis_y, pelvis_pitch, pelvis_roll, pelvis_yaw;
    float torso_lean, torso_twist, torso_roll, head_pitch;
    float arm_swing[2], arm_abd[2], elbow[2];
    float thigh[2], spread[2], knee[2], ankle[2];
} Joints;

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static float smooth(float t) { t = clampf(t, 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }

static void blend(Joints *a, const Joints *b, float w)
{
    float *pa = (float *)a;
    const float *pb = (const float *)b;
    for (unsigned i = 0; i < sizeof(Joints) / sizeof(float); i++) pa[i] = lerpf(pa[i], pb[i], w);
}

float anim_stride(float speed) { return 1.2f + 0.16f * speed; }

static void pose_idle(Joints *j, float t)
{
    memset(j, 0, sizeof *j);
    j->pelvis_y = SK_PELVIS_Y - 0.03f + 0.006f * sinf(t * 1.7f);
    for (int s = 0; s < 2; s++) {
        j->thigh[s] = 0.10f;
        j->knee[s] = 0.20f;
        j->ankle[s] = -0.10f;
        j->arm_abd[s] = 0.14f;
        j->elbow[s] = 0.30f;
        j->spread[s] = 0.05f;
    }
    j->torso_lean = 0.04f;
}

static void pose_run(Joints *j, float v, float phase)
{
    memset(j, 0, sizeof *j);
    float amp = clampf(0.30f + 0.065f * v, 0.30f, 0.85f);
    for (int s = 0; s < 2; s++) {
        float ph = phase + s * PI;
        j->thigh[s] = amp * sinf(ph);
        j->knee[s] = 0.15f + amp * 1.5f * fmaxf(0.0f, cosf(ph)) + 0.25f * amp;
        j->ankle[s] = -0.2f * amp * cosf(ph);
        j->arm_swing[s] = -0.9f * amp * sinf(ph);
        j->elbow[s] = 0.55f + 0.7f * amp;
        j->arm_abd[s] = 0.12f;
        j->spread[s] = 0.02f;
    }
    j->pelvis_y = SK_PELVIS_Y - 0.05f * amp + 0.035f * amp * fabsf(cosf(phase));
    j->pelvis_yaw = 0.12f * amp * sinf(phase);
    j->torso_twist = -0.25f * amp * sinf(phase);
    j->torso_lean = 0.05f + 0.035f * v;
}

/* Frappe : armer la jambe, frapper, accompagner. k = jambe de frappe. */
static void pose_kick(Joints *j, float t, int k)
{
    int o = 1 - k;
    float th, kn;
    if (t < 0.35f) { float u = smooth(t / 0.35f); th = lerpf(0.0f, -0.65f, u); kn = lerpf(0.3f, 1.5f, u); }
    else if (t < 0.6f) { float u = smooth((t - 0.35f) / 0.25f); th = lerpf(-0.65f, 1.15f, u); kn = lerpf(1.5f, 0.1f, u); }
    else { float u = smooth((t - 0.6f) / 0.4f); th = lerpf(1.15f, 0.25f, u); kn = lerpf(0.1f, 0.35f, u); }
    j->thigh[k] = th;
    j->knee[k] = kn;
    j->ankle[k] = 0.3f;
    j->thigh[o] = 0.15f;
    j->knee[o] = 0.35f;
    j->spread[o] = 0.06f;
    j->arm_abd[0] = j->arm_abd[1] = 0.6f;
    j->arm_swing[o] = 0.5f;
    j->arm_swing[k] = -0.4f;
    j->elbow[0] = j->elbow[1] = 0.4f;
    j->torso_lean = -0.12f + 0.1f * (t > 0.5f);
    j->torso_twist = (k == 1 ? 1.0f : -1.0f) * (t < 0.4f ? 0.25f : -0.2f);
    j->pelvis_y = SK_PELVIS_Y - 0.06f;
}

/* Tacle glisse : le joueur se couche sur le cote, jambe d'attaque tendue vers l'avant. */
static void pose_tackle(Joints *j, float t)
{
    float e = smooth(t / 0.3f);
    memset(j, 0, sizeof *j);
    j->pelvis_y = lerpf(SK_PELVIS_Y - 0.1f, 0.30f, e);
    j->pelvis_pitch = -1.0f * e;
    j->pelvis_roll = 0.25f * e;
    j->torso_lean = 0.55f * e;
    j->thigh[1] = 0.75f * e;
    j->knee[1] = 0.1f;
    j->ankle[1] = 0.3f;
    j->thigh[0] = 0.75f * e;
    j->knee[0] = 1.6f * fminf(1.0f, e * 2.5f);   /* la jambe d appui plie avant que le bassin descende */
    j->arm_abd[0] = 0.9f; j->arm_swing[0] = -0.6f; j->elbow[0] = 0.2f;
    j->arm_abd[1] = 0.5f; j->arm_swing[1] = 0.6f; j->elbow[1] = 0.8f;
}

/* Geste technique : passement de jambe autour du ballon. */
static void pose_skill(Joints *j, float t)
{
    int k = t < 0.5f ? 1 : 0;
    float u = t < 0.5f ? t / 0.5f : (t - 0.5f) / 0.5f;
    float circ = sinf(u * PI);
    j->thigh[k] = 0.45f * circ;
    j->spread[k] = 0.55f * circ;
    j->knee[k] = 0.6f * circ + 0.2f;
    j->knee[1 - k] = 0.45f;
    j->pelvis_y = SK_PELVIS_Y - 0.08f;
    j->torso_twist = (k ? 0.45f : -0.45f) * circ;
    j->pelvis_roll = (k ? -0.12f : 0.12f) * circ;
    j->arm_abd[0] = j->arm_abd[1] = 0.75f;
    j->elbow[0] = j->elbow[1] = 0.5f;
}

static void pose_shield(Joints *j)
{
    for (int s = 0; s < 2; s++) {
        j->spread[s] = 0.28f;
        j->thigh[s] = 0.35f;
        j->knee[s] = 0.75f;
        j->ankle[s] = -0.2f;
        j->arm_abd[s] = 0.95f;
        j->arm_swing[s] = -0.35f;
        j->elbow[s] = 0.6f;
    }
    j->pelvis_y = SK_PELVIS_Y - 0.13f;
    j->torso_lean = 0.35f;
}

static void pose_keeper(Joints *j)
{
    for (int s = 0; s < 2; s++) {
        j->spread[s] = 0.16f;
        j->thigh[s] = 0.5f;
        j->knee[s] = 0.85f;
        j->ankle[s] = -0.3f;
        j->arm_swing[s] = 0.75f;
        j->arm_abd[s] = 0.45f;
        j->elbow[s] = 0.7f;
    }
    j->pelvis_y = SK_PELVIS_Y - 0.15f;
    j->torso_lean = 0.4f;
    j->head_pitch = -0.25f;
}

static void pose_holding(Joints *j)
{
    for (int s = 0; s < 2; s++) {
        j->arm_swing[s] = 1.05f;
        j->arm_abd[s] = 0.15f;
        j->elbow[s] = 1.45f;
        j->knee[s] = 0.2f;
        j->thigh[s] = 0.1f;
    }
    j->pelvis_y = SK_PELVIS_Y - 0.03f;
    j->torso_lean = 0.1f;
}

/* Plongeon : le corps bascule sur le cote, bras tendus au-dessus de la tete. */
static void pose_dive(Joints *j, float t, float side)
{
    float e = smooth(t / 0.45f);
    memset(j, 0, sizeof *j);
    float lift = t < 0.35f ? sinf(t / 0.35f * PI * 0.5f) * 0.25f : 0.25f * (1.0f - smooth((t - 0.35f) / 0.45f));
    j->pelvis_y = lerpf(SK_PELVIS_Y - 0.15f, 0.36f, smooth((t - 0.2f) / 0.6f)) + lift;
    j->pelvis_roll = -side * 1.35f * e;
    j->pelvis_x = side * 0.25f * e;
    int near = side > 0 ? 0 : 1;
    for (int s = 0; s < 2; s++) {
        j->arm_abd[s] = 2.7f * e;
        j->elbow[s] = 0.15f;
        j->arm_swing[s] = 0.3f;
    }
    j->spread[near] = -0.22f * e;   /* jambe cote sol rapprochee : elle reste au-dessus du sol */
    j->spread[1 - near] = 0.3f * e;
    j->knee[near] = 0.2f;
    j->knee[1 - near] = 0.9f * e;
    j->thigh[1 - near] = 0.4f * e;
    j->head_pitch = -0.2f;
}

static void pose_celebrate(Joints *j, int type, float t)
{
    switch (type) {
    case 0: {   /* sauts, bras leves */
        float hop = fabsf(sinf(t * 7.0f));
        j->pelvis_y += 0.32f * hop;
        for (int s = 0; s < 2; s++) {
            j->arm_abd[s] = 2.8f;
            j->elbow[s] = 0.25f + 0.2f * sinf(t * 7.0f + s);
            j->knee[s] = 0.5f * (1.0f - hop);
            j->thigh[s] = 0.3f * (1.0f - hop);
        }
        j->head_pitch = -0.35f;
        break;
    }
    case 1:     /* l'avion */
        for (int s = 0; s < 2; s++) { j->arm_abd[s] = 1.55f; j->elbow[s] = 0.05f; j->arm_swing[s] = -0.1f; }
        j->torso_roll = 0.4f * sinf(t * 2.5f);
        j->torso_lean = 0.2f;
        break;
    case 2:     /* glissade a genoux */
        memset(j, 0, sizeof *j);
        j->pelvis_y = 0.46f;
        j->pelvis_pitch = -0.3f;
        for (int s = 0; s < 2; s++) {
            j->thigh[s] = 0.3f;
            j->knee[s] = 1.85f;
            j->ankle[s] = 0.6f;
            j->spread[s] = 0.12f;
            j->arm_abd[s] = 2.4f;
            j->elbow[s] = 0.3f;
        }
        j->torso_lean = -0.1f;
        j->head_pitch = -0.5f;
        break;
    default:    /* coequipier : bras leves, saluts */
        j->arm_abd[0] = 2.3f + 0.3f * sinf(t * 6.0f);
        j->arm_abd[1] = 1.2f + 0.5f * sinf(t * 6.0f + 1.0f);
        j->elbow[0] = j->elbow[1] = 0.4f;
        break;
    }
}

/* ---------- squelette ---------- */

void anim_skeleton(const AnimInput *in, Skeleton *out)
{
    Joints j, tmp;
    pose_idle(&j, in->time);
    float w_run = clampf(in->speed / 1.6f, 0.0f, 1.0f);
    if (w_run > 0.0f) { pose_run(&tmp, in->speed, in->phase); blend(&j, &tmp, w_run); }

    if (in->keeper && !in->holding && in->dive < 0.0f) {
        tmp = j;
        pose_keeper(&tmp);
        blend(&j, &tmp, 1.0f - 0.5f * w_run);
    }
    if (in->holding) { tmp = j; pose_holding(&tmp); j = tmp; }
    if (in->shielding) { tmp = j; pose_shield(&tmp); blend(&j, &tmp, 0.85f); }
    if (in->skill >= 0.0f) { tmp = j; pose_skill(&tmp, in->skill); j = tmp; }
    if (in->kick >= 0.0f) { tmp = j; pose_kick(&tmp, in->kick, in->kick_left ? 0 : 1); j = tmp; }
    if (in->tackle >= 0.0f) pose_tackle(&j, in->tackle);
    if (in->dive >= 0.0f) pose_dive(&j, in->dive, in->dive_side);
    if (in->celebrate >= 0) pose_celebrate(&j, in->celebrate, in->celebrate_t);

    Mat4 root;
    mat_identity(&root);
    Bone thighs[2] = { B_THIGH_L, B_THIGH_R }, shins[2] = { B_SHIN_L, B_SHIN_R }, feet[2] = { B_FOOT_L, B_FOOT_R };
    Bone uarms[2] = { B_UARM_L, B_UARM_R }, farms[2] = { B_FARM_L, B_FARM_R };

    joint(&out->bone[B_PELVIS], &root, j.pelvis_x, j.pelvis_y, 0.0f, j.pelvis_yaw, j.pelvis_pitch, j.pelvis_roll);
    joint(&out->bone[B_TORSO], &out->bone[B_PELVIS], 0.0f, 0.06f, 0.0f, j.torso_twist, j.torso_lean, j.torso_roll);
    joint(&out->bone[B_HEAD], &out->bone[B_TORSO], 0.0f, SK_TORSO, 0.0f, 0.0f, j.head_pitch, 0.0f);
    for (int s = 0; s < 2; s++) {
        float sx = s == 0 ? 1.0f : -1.0f;
        /* bras : abduction autour de l'axe avant (z), balancement autour de x */
        joint(&out->bone[uarms[s]], &out->bone[B_TORSO], sx * SK_SHOULDER_X, SK_SHOULDER_Y, 0.0f,
              0.0f, 0.0f, sx * j.arm_abd[s]);
        Mat4 r;
        mat_rot_x(&r, -j.arm_swing[s]);
        mat_mul(&out->bone[uarms[s]], &out->bone[uarms[s]], &r);
        joint(&out->bone[farms[s]], &out->bone[uarms[s]], 0.0f, -SK_UARM, 0.0f, 0.0f, -j.elbow[s], 0.0f);
        /* jambes */
        joint(&out->bone[thighs[s]], &out->bone[B_PELVIS], sx * SK_HIP_X, -0.02f, 0.0f, 0.0f, 0.0f, sx * j.spread[s]);
        mat_rot_x(&r, -j.thigh[s]);
        mat_mul(&out->bone[thighs[s]], &out->bone[thighs[s]], &r);
        joint(&out->bone[shins[s]], &out->bone[thighs[s]], 0.0f, -SK_THIGH, 0.0f, 0.0f, j.knee[s], 0.0f);
        joint(&out->bone[feet[s]], &out->bone[shins[s]], 0.0f, -SK_SHIN, 0.0f, 0.0f, -j.ankle[s], 0.0f);
    }
}
