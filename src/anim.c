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
    float torso_lean, torso_twist, torso_roll, head_pitch, head_yaw;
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
    /* attitude vivante : transfert du poids d'un pied sur l'autre, buste qui respire, regard qui balaie */
    j->pelvis_x = 0.012f * sinf(t * 0.9f);
    j->pelvis_roll = 0.03f * sinf(t * 0.9f);
    j->torso_twist = 0.08f * sinf(t * 0.45f + 1.0f);
    j->head_pitch = 0.04f * sinf(t * 0.7f);
    j->knee[0] += 0.06f * fmaxf(0.0f, sinf(t * 0.9f));
    j->knee[1] += 0.06f * fmaxf(0.0f, -sinf(t * 0.9f));
}

/* Marche (9.0) : appui toujours au sol, jambe presque tendue a l'attaque du talon, bras bas et relaches. */
static void pose_walk(Joints *j, float v, float phase)
{
    memset(j, 0, sizeof *j);
    float amp = clampf(0.18f + 0.09f * v, 0.18f, 0.42f);
    for (int s = 0; s < 2; s++) {
        float ph = phase + s * PI;
        float sn = sinf(ph), cs = cosf(ph);
        j->thigh[s] = amp * sn;
        /* genou : flechi au passage de la jambe (phase de balancier), presque tendu a l'appui */
        j->knee[s] = 0.08f + 0.75f * amp * fmaxf(0.0f, cosf(ph - 0.5f)) + 0.05f;
        j->ankle[s] = -0.25f * amp * cs + 0.1f * fmaxf(0.0f, sn) * amp;
        j->arm_swing[s] = -0.75f * amp * sn;
        j->elbow[s] = 0.22f + 0.15f * amp + 0.08f * fmaxf(0.0f, -sn);
        j->arm_abd[s] = 0.1f;
        j->spread[s] = 0.03f;
    }
    j->pelvis_y = SK_PELVIS_Y - 0.02f - 0.018f * fabsf(sinf(phase));   /* le bassin passe au plus haut a l'appui */
    j->pelvis_x = 0.018f * sinf(phase);                                 /* transfert du poids d'un pied a l'autre */
    j->pelvis_roll = 0.04f * sinf(phase);
    j->pelvis_yaw = 0.09f * amp * sinf(phase);
    j->torso_twist = -0.6f * j->pelvis_yaw;
    j->torso_roll = -0.5f * j->pelvis_roll;
    j->torso_lean = 0.03f;
    j->head_pitch = 0.02f;
}

static void pose_run(Joints *j, float v, float phase)
{
    memset(j, 0, sizeof *j);
    float amp = clampf(0.30f + 0.065f * v, 0.30f, 0.85f);
    float sp = clampf((v - 3.2f) / 4.0f, 0.0f, 1.0f);   /* 0 footing, 1 sprint */
    for (int s = 0; s < 2; s++) {
        float ph = phase + s * PI;
        float sn = sinf(ph), cs = cosf(ph);
        /* foulee athletique (8.0) : le genou monte devant, le talon remonte sous la fesse au retour,
         * poussee de la pointe ; les bras pompent coudes a angle droit */
        j->thigh[s] = amp * sn * (sn > 0.0f ? 1.0f + 0.35f * sp : 0.85f) + 0.22f * amp * fmaxf(0.0f, -cs);
        j->knee[s] = 0.15f + amp * 1.5f * fmaxf(0.0f, cs) + 0.25f * amp + 0.6f * sp * fmaxf(0.0f, cosf(ph + 0.6f)) +
                     0.45f * amp * fmaxf(0.0f, -cs);   /* 9.0 : la jambe d'appui amortit (genou flechi), plus de piquet */
        j->ankle[s] = -0.2f * amp * cs - 0.18f * sp * fmaxf(0.0f, -sn);
        j->arm_swing[s] = -(0.9f + 0.35f * sp) * amp * sn;
        j->elbow[s] = 0.55f + 0.7f * amp + 0.2f * sp + 0.12f * sp * sn;
        j->arm_abd[s] = 0.12f + 0.05f * sp;
        j->spread[s] = 0.02f;
    }
    /* bassin au plus bas a mi-appui (amorti), au plus haut pendant la phase de vol, jambes ecartees */
    j->pelvis_y = SK_PELVIS_Y - 0.08f * amp + (0.04f + 0.02f * sp) * amp * fabsf(sinf(phase));
    j->pelvis_yaw = 0.12f * amp * sinf(phase);
    j->pelvis_roll = 0.05f * amp * sinf(phase);          /* bascule des hanches */
    j->torso_twist = -0.25f * amp * sinf(phase);
    j->torso_lean = 0.05f + 0.035f * v + 0.07f * sp;     /* buste penche au sprint */
    j->torso_roll = -0.6f * j->pelvis_roll;              /* le buste compense la bascule du bassin */
    j->pelvis_x = 0.012f * amp * sinf(phase);
    j->head_pitch = -0.55f * j->torso_lean;              /* regard droit devant */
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

/* Touche : ballon tenu a deux mains derriere la tete (t = 0), puis lancer vers l'avant (t -> 1). */
static void pose_throwin(Joints *j, float t)
{
    float e = smooth(clampf(t, 0.0f, 1.0f));
    for (int s = 0; s < 2; s++) {
        j->arm_swing[s] = 3.25f - 1.75f * e;
        j->arm_abd[s] = 0.22f;
        j->elbow[s] = 1.7f * (1.0f - e) + 0.15f * e;
        j->thigh[s] = 0.05f;
        j->knee[s] = 0.12f;
    }
    j->thigh[0] = 0.35f * (1.0f - e);   /* pied d'appui en avant, sur la ligne */
    j->knee[0] = 0.25f;
    j->torso_lean = -0.28f + 0.6f * e;
    j->head_pitch = 0.15f - 0.25f * e;
    j->pelvis_y = SK_PELVIS_Y - 0.03f;
}

/* Plongeon en 4 temps (s = secondes depuis le debut) :
 * appel (flexion, poids sur la jambe d'appel), envol (corps qui bascule a l'horizontale, bras
 * tendus vers le ballon, jambe libre repliee), reception (corps allonge, ballon serre si capte),
 * relevement (retour progressif a la posture du gardien, fait par anim_skeleton).
 * height : 0 ras du sol, 1 lucarne. side : +1 vers la gauche du gardien. */
static void pose_dive(Joints *j, float s, float side, float height, int holding)
{
    memset(j, 0, sizeof *j);
    int near = side > 0 ? 0 : 1, far = 1 - near;   /* jambe/bras du cote du plongeon, et l'autre */
    float roll_max = lerpf(1.52f, 1.18f, height);  /* plongeon haut : corps un peu moins couche */
    float stance_y = SK_PELVIS_Y - 0.15f;
    if (s < DIVE_PUSH) {
        float e = smooth(s / DIVE_PUSH);
        j->pelvis_y = stance_y - 0.12f * e;
        j->pelvis_roll = side * 0.18f * e;          /* le poids passe sur la jambe d'appel */
        for (int k = 0; k < 2; k++) {
            j->thigh[k] = 0.5f + 0.25f * e;
            j->knee[k] = 0.85f + 0.4f * e;
            j->ankle[k] = -0.3f;
            j->arm_abd[k] = 0.45f + 0.35f * e;      /* les bras armes devant pour l'elan */
            j->arm_swing[k] = 0.75f + 0.45f * e;
            j->elbow[k] = 0.7f;
        }
        j->spread[near] = 0.25f * e;
        j->torso_lean = 0.4f;
        j->head_pitch = -0.25f;
        return;
    }
    if (s < DIVE_LAND) {
        float f = (s - DIVE_PUSH) / (DIVE_LAND - DIVE_PUSH);
        float r = smooth(f * 1.7f);
        float peak = 0.25f + 0.65f * height;
        j->pelvis_y = lerpf(stance_y - 0.12f, 0.34f, f) + sinf(f * PI) * peak;
        j->pelvis_roll = -side * roll_max * r;
        j->pelvis_pitch = -0.15f * r;               /* poitrine tournee vers le jeu */
        j->torso_twist = side * 0.15f * r;
        j->torso_roll = -side * 0.12f * r;          /* le buste s'etire vers le ballon */
        j->head_pitch = -0.2f;
        /* bras tendus au-dessus de la tete, le bras haut passe par-dessus */
        j->arm_abd[near] = lerpf(0.8f, 2.75f, r);
        j->arm_abd[far] = lerpf(0.8f, 3.05f, r);
        j->arm_swing[near] = lerpf(1.2f, 0.35f + 0.25f * height, r);
        j->arm_swing[far] = lerpf(1.2f, 0.2f + 0.25f * height, r);
        j->elbow[near] = j->elbow[far] = lerpf(0.7f, 0.1f, r);
        /* jambe d'appel tendue, jambe libre repliee (style ciseau) */
        j->thigh[near] = lerpf(0.75f, 0.05f, r);
        j->knee[near] = lerpf(1.25f, 0.15f, r);
        j->spread[near] = lerpf(0.25f, -0.18f, r);
        j->thigh[far] = lerpf(0.75f, 0.55f, r);
        j->knee[far] = lerpf(1.25f, 1.15f, r);
        j->spread[far] = 0.3f * r;
        j->ankle[near] = j->ankle[far] = 0.3f * r;  /* pointes tendues */
        return;
    }
    /* reception au sol, puis attente du relevement */
    float g = smooth((s - DIVE_LAND) / 0.12f);
    j->pelvis_y = lerpf(0.34f, 0.27f, g);
    j->pelvis_roll = -side * lerpf(roll_max, 1.5f, g);
    j->pelvis_pitch = -0.15f;
    j->torso_twist = side * 0.15f;
    j->head_pitch = -0.1f;
    if (holding) {   /* ballon serre contre la poitrine */
        for (int k = 0; k < 2; k++) { j->arm_abd[k] = 0.5f; j->arm_swing[k] = 1.0f; j->elbow[k] = 1.7f; }
    } else {
        j->arm_abd[near] = 2.6f; j->arm_abd[far] = 2.4f - 0.6f * g;
        j->arm_swing[near] = 0.35f; j->arm_swing[far] = 0.6f * g;
        j->elbow[near] = 0.2f; j->elbow[far] = 0.2f + 0.8f * g;
    }
    j->thigh[near] = 0.1f; j->knee[near] = 0.25f; j->spread[near] = -0.15f;
    j->thigh[far] = 0.5f; j->knee[far] = 1.0f; j->spread[far] = 0.2f;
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

/* Tete : impulsion, corps arque en arriere puis fouette vers l'avant. */
static void pose_header(Joints *j, float t)
{
    float jump = sinf(clampf(t, 0.0f, 1.0f) * PI);
    float whip = t < 0.45f ? -0.35f * smooth(t / 0.45f) : lerpf(-0.35f, 0.45f, smooth((t - 0.45f) / 0.3f));
    for (int s = 0; s < 2; s++) {
        j->thigh[s] = 0.25f + 0.3f * jump;
        j->knee[s] = 0.4f + 0.7f * jump;
        j->ankle[s] = 0.3f * jump;
        j->arm_abd[s] = 0.7f + 0.5f * jump;
        j->arm_swing[s] = 0.6f * jump;
        j->elbow[s] = 0.9f;
    }
    j->pelvis_y = SK_PELVIS_Y - 0.08f + 0.38f * jump;
    j->torso_lean = whip;
    j->head_pitch = whip * 0.8f;
}

/* Volee : jambe haute, corps penche sur le cote oppose. */
static void pose_volley(Joints *j, float t, int k)
{
    pose_kick(j, t, k);
    float u = sinf(clampf(t, 0.0f, 1.0f) * PI);
    float sk = k == 1 ? 1.0f : -1.0f;
    j->thigh[k] += 0.45f * u;
    j->spread[k] = 0.55f * u;
    j->torso_roll = sk * 0.45f * u;
    j->pelvis_roll = sk * 0.25f * u;
    j->arm_abd[k] = 1.3f;
}

/* Retourne acrobatique (7.0) : le joueur bascule en arriere, la jambe de frappe passe au-dessus de la tete. */
static void pose_bicycle(Joints *j, float t, int k)
{
    int o = 1 - k;
    float rise = smooth(t / 0.35f), fall = smooth((t - 0.55f) / 0.45f);
    float whip = t < 0.3f ? 0.0f : smooth((t - 0.3f) / 0.25f);
    memset(j, 0, sizeof *j);
    j->pelvis_pitch = -1.25f * rise * (1.0f - 0.35f * fall);
    j->pelvis_y = SK_PELVIS_Y - 0.1f + 0.25f * rise - 0.62f * fall;
    j->thigh[o] = 1.3f * rise;
    j->knee[o] = 1.1f * rise;
    j->thigh[k] = 0.4f + 2.1f * whip;
    j->knee[k] = 0.9f * (1.0f - whip) + 0.1f;
    j->ankle[k] = 0.3f;
    for (int s = 0; s < 2; s++) { j->arm_abd[s] = 0.9f + 0.4f * rise; j->elbow[s] = 0.4f; j->arm_swing[s] = -0.5f * rise; }
    j->head_pitch = 0.45f * rise;
}

/* Ciseau (7.0) : volee sur le cote, le corps presque a l'horizontale. */
static void pose_scissors(Joints *j, float t, int k)
{
    float sk = k == 1 ? 1.0f : -1.0f;
    float up = sinf(clampf(t, 0.0f, 1.0f) * PI), fall = smooth((t - 0.6f) / 0.4f);
    float whip = smooth((t - 0.25f) / 0.3f);
    memset(j, 0, sizeof *j);
    j->pelvis_roll = sk * 1.05f * up;
    j->torso_roll = sk * 0.35f * up;
    j->pelvis_y = SK_PELVIS_Y - 0.05f + 0.2f * up - 0.3f * fall;
    j->thigh[k] = 0.3f + 1.4f * whip;
    j->spread[k] = 0.6f * up;
    j->knee[k] = 0.6f * (1.0f - whip);
    j->thigh[1 - k] = 0.9f * up;
    j->knee[1 - k] = 1.2f * up;
    j->arm_abd[k] = 1.4f * up; j->arm_abd[1 - k] = 0.6f;
    j->elbow[0] = j->elbow[1] = 0.5f;
}

/* Amorti de la poitrine (7.0) : buste en arriere, bras ouverts, regard sur le ballon. */
static void pose_chest(Joints *j, float t)
{
    float w = sinf(clampf(t, 0.0f, 1.0f) * PI);
    j->torso_lean -= 0.5f * w;
    j->head_pitch += 0.35f * w;
    j->pelvis_y -= 0.04f * w;
    for (int s = 0; s < 2; s++) {
        j->arm_abd[s] = lerpf(j->arm_abd[s], 0.95f, w);
        j->elbow[s] = lerpf(j->elbow[s], 0.6f, w);
        j->knee[s] += 0.2f * w;
        j->thigh[s] += 0.08f * w;
    }
}

/* Poids d'une action courte : entree et sortie adoucies (7.0, transitions sans a-coup). */
static float action_weight(float t, float in, float out)
{
    return smooth(t / in) * smooth((1.0f - t) / out);
}

/* Pique : frappe courte sous le ballon, corps en arriere. */
static void pose_chip(Joints *j, float t, int k)
{
    pose_kick(j, t, k);
    if (t > 0.5f) j->thigh[k] = lerpf(1.15f, 0.55f, smooth((t - 0.5f) / 0.3f));
    j->ankle[k] = -0.4f;
    j->torso_lean = -0.25f;
}

/* Tacle debout : jambe tendue en avant et sur le cote, appui flechi. */
static void pose_poke(Joints *j, float t, int k)
{
    float e = sinf(clampf(t, 0.0f, 1.0f) * PI);
    int o = 1 - k;
    j->thigh[k] = 0.95f * e;
    j->knee[k] = 0.15f;
    j->spread[k] = 0.35f * e;
    j->ankle[k] = 0.4f;
    j->thigh[o] = 0.35f;
    j->knee[o] = 0.9f * e + 0.3f;
    j->pelvis_y = SK_PELVIS_Y - 0.18f * e;
    j->torso_lean = 0.25f * e;
    j->arm_abd[0] = j->arm_abd[1] = 0.8f;
    j->elbow[0] = j->elbow[1] = 0.5f;
}

/* Desequilibre : buste en avant, bras qui battent, jambes qui cherchent l'appui. */
static void pose_stumble(Joints *j, float t, float time)
{
    float e = sinf(clampf(t, 0.0f, 1.0f) * PI);
    j->torso_lean += 0.6f * e;
    j->torso_roll += 0.25f * e * sinf(time * 11.0f);
    j->pelvis_y -= 0.12f * e;
    for (int s = 0; s < 2; s++) {
        j->arm_abd[s] = 0.6f + 0.7f * e * (0.5f + 0.5f * sinf(time * 14.0f + s * 2.0f));
        j->arm_swing[s] = 0.8f * e * sinf(time * 9.0f + s * PI);
        j->knee[s] += 0.4f * e;
    }
    j->head_pitch = 0.3f * e;
}

/* Jockey : accroupi, de profil, bras ecartes pour l'equilibre. */
static void pose_jockey(Joints *j, float v, float phase)
{
    float st = clampf(v / 3.0f, 0.0f, 1.0f);   /* pas chasses quand le defenseur se deplace */
    for (int s = 0; s < 2; s++) {
        j->spread[s] = 0.22f;
        j->thigh[s] = 0.45f;
        j->knee[s] = 0.85f;
        j->ankle[s] = -0.3f;
        j->arm_abd[s] = 0.55f;
        j->arm_swing[s] = 0.25f;
        j->elbow[s] = 0.7f;
    }
    j->pelvis_y = SK_PELVIS_Y - 0.17f;
    j->torso_lean = 0.35f;
    j->pelvis_yaw = 0.35f;
    j->torso_twist = -0.3f;
    for (int s = 0; s < 2; s++) {
        float sn = sinf(phase + s * PI);
        j->spread[s] += 0.1f * st * sn;
        j->knee[s] += 0.25f * st * fmaxf(0.0f, sn);
        j->thigh[s] += 0.12f * st * fmaxf(0.0f, sn);
    }
    j->pelvis_y += 0.02f * st * fabsf(cosf(phase));
}

/* Variantes des gestes techniques. */
static void pose_skill_type(Joints *j, float t, int type, float *spin)
{
    *spin = 0.0f;
    switch (type) {
    case 1:     /* roulette : semelle sur le ballon et pivot complet */
        pose_skill(j, t);
        j->thigh[1] = 0.5f * sinf(t * PI);
        j->knee[1] = 0.7f;
        j->ankle[1] = -0.5f;
        *spin = -6.2832f * smooth(t);
        break;
    case 2:     /* acceleration : poussee du ballon et depart en sprint */
        pose_run(j, 8.0f, t * 2.0f * PI);
        j->torso_lean = 0.45f;
        break;
    case 4:     /* sombrero : talon qui leve le ballon par-dessus */
        pose_idle(j, 0.0f);
        j->thigh[1] = -0.5f * sinf(t * PI);
        j->knee[1] = 1.9f * sinf(t * PI);
        j->ankle[1] = 0.6f;
        j->knee[0] = 0.5f;
        j->torso_lean = 0.25f;
        j->arm_abd[0] = j->arm_abd[1] = 0.7f;
        break;
    case 5:     /* petit pont : interieur du pied, glisse entre les jambes */
        pose_poke(j, t, 1);
        j->spread[1] = -0.15f;
        j->thigh[1] *= 0.6f;
        break;
    default:    /* passement de jambes (et feinte) */
        pose_skill(j, t);
        break;
    }
}

/* Gardien : poing (sortie aerienne), sortie dans les pieds, relance a la main. */
static void pose_keeper_action(Joints *j, int action, float t)
{
    float e = sinf(clampf(t, 0.0f, 1.0f) * PI);
    switch (action) {
    case 1:
        for (int s = 0; s < 2; s++) {
            j->arm_swing[s] = 2.9f * e;
            j->arm_abd[s] = 0.15f;
            j->elbow[s] = 0.2f;
            j->thigh[s] = 0.2f + 0.4f * e;
            j->knee[s] = 0.3f + 0.8f * e;
        }
        j->thigh[1] = 0.9f * e;
        j->knee[1] = 1.4f * e;
        j->pelvis_y = SK_PELVIS_Y + 0.45f * e;
        j->torso_lean = -0.15f * e;
        j->head_pitch = -0.5f * e;
        break;
    case 2: {
        float d = smooth(t * 2.5f);
        memset(j, 0, sizeof *j);
        j->pelvis_y = lerpf(SK_PELVIS_Y - 0.15f, 0.28f, d);
        j->pelvis_pitch = -1.35f * d;
        j->torso_lean = 0.2f * d;
        for (int s = 0; s < 2; s++) {
            j->arm_swing[s] = 1.5f + 0.9f * d;
            j->arm_abd[s] = 0.25f;
            j->elbow[s] = 0.3f;
            j->thigh[s] = 0.8f * (1.0f - d);    /* s'accroupit avant de plonger */
            j->knee[s] = 1.5f * (1.0f - d) + 0.3f;
        }
        j->head_pitch = -0.9f * d;
        break;
    }
    case 3:
        j->arm_swing[1] = lerpf(-1.2f, 2.6f, smooth(t));
        j->elbow[1] = 0.2f;
        j->arm_abd[1] = 0.25f;
        j->arm_swing[0] = 0.8f;
        j->thigh[0] = 0.6f * e;
        j->knee[0] = 0.3f;
        j->torso_lean = lerpf(-0.25f, 0.3f, smooth(t));
        j->torso_twist = lerpf(-0.5f, 0.35f, smooth(t));
        break;
    default:
        break;
    }
}

/* ---------- squelette ---------- */

static void anim_joints(const AnimInput *in, Joints *jo);
static void anim_build(const Joints *jp, Skeleton *out);

void anim_skeleton(const AnimInput *in, Skeleton *out)
{
    Joints j;
    anim_joints(in, &j);
    anim_build(&j, out);
}

/* signature des actions en cours : un changement declenche le melange inertiel */
static unsigned anim_sig(const AnimInput *in)
{
    unsigned s = 0;
    if (in->kick >= 0.0f) s |= 1u | ((unsigned)in->kick_type << 12);
    if (in->tackle >= 0.0f) s |= 2u;
    if (in->skill >= 0.0f) s |= 4u;
    if (in->stumble >= 0.0f) s |= 8u;
    if (in->dive >= 0.0f) s |= 16u;
    if (in->celebrate >= 0) s |= 32u | ((unsigned)in->celebrate << 16);
    if (in->acro >= 0.0f) s |= 64u;
    if (in->keeper_action > 0) s |= 128u | ((unsigned)in->keeper_action << 20);
    if (in->throwin >= 1.0f) s |= 256u;
    if (in->holding) s |= 512u;
    if (!in->fade && in->shielding) s |= 1024u;
    if (!in->fade && in->jockey) s |= 2048u;
    return s;
}

void anim_skeleton_ex(const AnimInput *in, AnimState *st, float dt, Skeleton *out)
{
    Joints j;
    anim_joints(in, &j);
    if (st) {
        enum { N = sizeof(Joints) / sizeof(float) };
        typedef char joints_fit[N <= ANIM_JOINT_MAX ? 1 : -1];
        (void)sizeof(joints_fit);
        float *pj = (float *)&j;
        unsigned sig = anim_sig(in);
        if (!st->init) {
            memset(st->off, 0, sizeof st->off);
            st->init = 1;
        } else if (sig != st->sig) {
            /* nouvelle action : on part de la pose affichee, l'ecart s'efface en ~0,2 s */
            for (int i = 0; i < N; i++) st->off[i] = st->out[i] - pj[i];
        }
        st->sig = sig;
        /* entree d'une frappe ou d'un plongeon : le geste doit partir vite ; sinon fondu plus doux */
        float k = (sig & (1u | 16u | 64u)) ? 22.0f : 11.0f;
        float decay = dt > 0.0f ? expf(-k * fminf(dt, 0.1f)) : 1.0f;
        for (int i = 0; i < N; i++) {
            st->off[i] *= decay;
            if (fabsf(st->off[i]) < 1e-4f) st->off[i] = 0.0f;
            pj[i] += st->off[i];
            st->out[i] = pj[i];
        }
    }
    anim_build(&j, out);
}

static void anim_joints(const AnimInput *in, Joints *jo)
{
    Joints j, tmp;
    pose_idle(&j, in->time);
    float w_run = clampf(in->speed / 1.6f, 0.0f, 1.0f);
    if (w_run > 0.0f) {
        /* marche, puis course : la foulee change de nature entre 2 et 3,6 m/s */
        float wr = smooth((in->speed - 2.0f) / 1.6f);
        if (wr >= 1.0f) {
            pose_run(&tmp, in->speed, in->phase);
        } else {
            pose_walk(&tmp, in->speed, in->phase);
            if (wr > 0.0f) {
                Joints r;
                pose_run(&r, in->speed, in->phase);
                blend(&tmp, &r, wr);
            }
        }
        blend(&j, &tmp, w_run);
        /* elan : le buste se penche a l'acceleration, se redresse (voire part en arriere) au freinage */
        j.torso_lean += clampf(in->accel * 0.022f, -0.22f, 0.28f) * w_run;
        j.head_pitch -= clampf(in->accel * 0.012f, -0.12f, 0.15f) * w_run;
        /* course arriere : buste redresse, petits pas, bras ecartes */
        if (in->back > 0.0f) {
            float bk = clampf(in->back, 0.0f, 1.0f) * w_run;
            j.torso_lean -= 0.18f * bk;
            for (int s = 0; s < 2; s++) { j.arm_abd[s] += 0.2f * bk; j.thigh[s] *= 1.0f - 0.45f * bk; }
        }
    }

    if (in->keeper && (!in->holding || in->dive >= 0.0f)) {
        tmp = j;
        pose_keeper(&tmp);
        blend(&j, &tmp, 1.0f - 0.5f * w_run);
    }
    if (in->holding && in->dive < 0.0f) { tmp = j; pose_holding(&tmp); j = tmp; }
    float wsh = in->fade ? in->w_shield : (in->shielding ? 1.0f : 0.0f);
    float wjo = in->fade ? in->w_jockey : (in->jockey ? 1.0f : 0.0f);
    if (wsh > 0.001f) { tmp = j; pose_shield(&tmp); blend(&j, &tmp, 0.85f * wsh); }
    if (wjo > 0.001f) { tmp = j; pose_jockey(&tmp, in->speed, in->phase); blend(&j, &tmp, 0.8f * wjo); }
    /* inclinaison dans les virages, plus marquee en course */
    if (in->lean != 0.0f) {
        float l = clampf(in->lean, -0.35f, 0.35f) * w_run;
        j.pelvis_roll += l * 0.6f;
        j.torso_roll += l * 0.5f;
    }
    float spin = 0.0f;
    if (in->skill >= 0.0f) {
        tmp = j;
        pose_skill_type(&tmp, in->skill, in->skill_type, &spin);
        blend(&j, &tmp, action_weight(in->skill, 0.08f, 0.12f));
        j.pelvis_yaw += spin;
    }
    if (in->kick >= 0.0f && in->acro < 0.0f) {
        int k = in->kick_left ? 0 : 1;
        tmp = j;
        switch (in->kick_type) {
        case 1: pose_header(&tmp, in->kick); break;
        case 2: pose_volley(&tmp, in->kick, k); break;
        case 3: pose_chip(&tmp, in->kick, k); break;
        case 4: pose_poke(&tmp, in->kick, k); break;
        default: pose_kick(&tmp, in->kick, k); break;
        }
        /* entree tres courte (la frappe doit partir vite), sortie adoucie vers la course */
        blend(&j, &tmp, action_weight(in->kick, 0.06f, 0.2f));
    }
    if (in->acro >= 0.0f) {
        int k = in->kick_left ? 0 : 1;
        tmp = j;
        if (in->acro_kind == 1) pose_bicycle(&tmp, in->acro, k);
        else if (in->acro_kind == 2) pose_scissors(&tmp, in->acro, k);
        else pose_chest(&tmp, in->acro);
        blend(&j, &tmp, in->acro_kind == 3 ? 1.0f : action_weight(in->acro, 0.05f, 0.15f));
    }
    if (in->tackle >= 0.0f) {
        if (in->tackle_kind) pose_tackle(&j, in->tackle);
        else { tmp = j; pose_poke(&tmp, in->tackle, in->kick_left ? 0 : 1); j = tmp; }
    }
    if (in->stumble >= 0.0f) pose_stumble(&j, in->stumble, in->time);
    if (in->keeper_action > 0 && in->dive < 0.0f) pose_keeper_action(&j, in->keeper_action, in->action);
    if (in->throwin >= 1.0f) {
        float t = in->throwin - 1.0f;
        tmp = j;
        pose_throwin(&tmp, t);
        blend(&j, &tmp, t > 0.85f ? (1.0f - t) / 0.15f : 1.0f);
    }
    if (in->dive >= 0.0f) {
        float sec = in->dive * DIVE_TIME;
        pose_dive(&tmp, sec, in->dive_side, in->dive_height, in->holding);
        /* relevement : retour progressif a la posture de depart */
        float w = 1.0f - smooth((sec - DIVE_UP) / (DIVE_TIME - DIVE_UP));
        float py = lerpf(j.pelvis_y, tmp.pelvis_y, w * w);   /* le bassin remonte avant que le corps se redresse */
        blend(&j, &tmp, w);
        j.pelvis_y = py;
    }
    if (in->celebrate >= 0) pose_celebrate(&j, in->celebrate, in->celebrate_t);
    /* 9.1 : posture de reception, puis regard. Les gestes (frappe, tacle, plongeon, chute, celebration)
     * imposent leur propre regard : le suivi du ballon s'efface pendant ces actions. */
    float busy = (in->kick >= 0.0f || in->tackle >= 0.0f || in->dive >= 0.0f || in->stumble >= 0.0f ||
                  in->celebrate >= 0 || in->acro >= 0.0f || in->throwin >= 1.0f || in->keeper_action > 0) ? 1.0f : 0.0f;
    if (in->receive > 0.0f && busy == 0.0f) {
        float r = clampf(in->receive, 0.0f, 1.0f);
        for (int s = 0; s < 2; s++) {
            j.arm_abd[s] += 0.22f * r;     /* bras ecartes pour l'equilibre */
            j.elbow[s] += 0.15f * r;
            j.knee[s] += 0.12f * r;        /* appuis flechis, pret a amortir */
        }
        j.pelvis_y -= 0.025f * r;
        j.torso_lean += 0.06f * r;
    }
    if (in->look_w > 0.0f && busy == 0.0f) {
        float w = clampf(in->look_w, 0.0f, 1.0f);
        float yaw = clampf(in->look_yaw, -1.9f, 1.9f) * w;
        /* le cou tourne jusqu'a ~65 degres, le buste prend le reste (jusqu'a ~45 degres) */
        float neck = clampf(yaw * 0.7f, -1.15f, 1.15f);
        j.head_yaw += neck;
        j.torso_twist += clampf(yaw - neck, -0.8f, 0.8f) * 0.8f;
        j.head_pitch += clampf(in->look_pitch, -0.45f, 0.55f) * w;
    }
    *jo = j;
}

static void anim_build(const Joints *jp, Skeleton *out)
{
    Joints j = *jp;
    Mat4 root;
    mat_identity(&root);
    Bone thighs[2] = { B_THIGH_L, B_THIGH_R }, shins[2] = { B_SHIN_L, B_SHIN_R }, feet[2] = { B_FOOT_L, B_FOOT_R };
    Bone uarms[2] = { B_UARM_L, B_UARM_R }, farms[2] = { B_FARM_L, B_FARM_R };

    joint(&out->bone[B_PELVIS], &root, j.pelvis_x, j.pelvis_y, 0.0f, j.pelvis_yaw, j.pelvis_pitch, j.pelvis_roll);
    joint(&out->bone[B_TORSO], &out->bone[B_PELVIS], 0.0f, 0.06f, 0.0f, j.torso_twist, j.torso_lean, j.torso_roll);
    joint(&out->bone[B_HEAD], &out->bone[B_TORSO], 0.0f, SK_TORSO, 0.0f, j.head_yaw, j.head_pitch, 0.0f);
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
