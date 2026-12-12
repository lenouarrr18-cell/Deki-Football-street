/*
 * Squelette et animations des joueurs (sans dependance PSP, verifiable sur PC avec tools/preview.c).
 * Repere du joueur : origine au sol, +y vers le haut, +z vers l'avant, +x a gauche du joueur.
 * Chaque os est une matrice 4x4 (colonnes) relative a l'origine du joueur.
 */
#ifndef DEKI_ANIM_H
#define DEKI_ANIM_H

typedef struct { float m[16]; } Mat4;   /* colonnes : m[0..3] = axe X, m[4..7] = Y, m[8..11] = Z, m[12..15] = position */

void mat_identity(Mat4 *o);
void mat_mul(Mat4 *o, const Mat4 *a, const Mat4 *b);      /* o = a * b */
void mat_translate(Mat4 *o, float x, float y, float z);
void mat_rot_x(Mat4 *o, float a);
void mat_rot_y(Mat4 *o, float a);
void mat_rot_z(Mat4 *o, float a);
void mat_apply(const Mat4 *m, const float in[3], float out[3], int is_dir);

typedef enum {
    B_PELVIS, B_TORSO, B_HEAD,
    B_UARM_L, B_FARM_L, B_UARM_R, B_FARM_R,
    B_THIGH_L, B_SHIN_L, B_FOOT_L, B_THIGH_R, B_SHIN_R, B_FOOT_R,
    B_COUNT
} Bone;

/* Etat d'animation d'un joueur, rempli par le rendu a partir du match. */
typedef struct {
    float speed;        /* m/s */
    float phase;        /* phase de la foulee (radians), avancee par le rendu */
    float time;         /* temps global (s) */
    float kick;         /* progression d'une frappe 0..1, < 0 si aucune */
    int kick_left;      /* frappe du pied gauche */
    float tackle;       /* progression d'un tacle glisse 0..1, < 0 si aucun */
    float skill;        /* progression d'un geste technique 0..1, < 0 si aucun */
    int shielding;      /* protection du ballon */
    int keeper;         /* posture de gardien */
    int holding;        /* le gardien tient le ballon */
    float dive;         /* progression d'un plongeon 0..1, < 0 si aucun */
    float dive_side;    /* +1 vers la gauche du joueur, -1 vers sa droite */
    float dive_height;  /* 0 plongeon ras du sol, 1 plongeon haut (lucarne) */
    int celebrate;      /* -1 aucune, 0 sauts, 1 avion, 2 genoux, 3 joie d'un coequipier */
    float celebrate_t;  /* temps depuis le debut de la celebration */
    int kick_type;      /* 0 pied, 1 tete, 2 volee, 3 pique, 4 tacle debout (pied en avant) */
    int tackle_kind;    /* 0 tacle debout, 1 tacle glisse */
    float stumble;      /* progression d'un desequilibre 0..1, < 0 si aucun */
    int jockey;         /* defense placee, en pas chasses */
    float lean;         /* inclinaison dans les virages (rad, + vers la gauche du joueur) */
    int skill_type;     /* geste : 0 passement, 1 roulette, 2 acceleration, 3 feinte, 4 sombrero, 5 petit pont */
    int keeper_action;  /* 0 aucune, 1 poing, 2 sortie dans les pieds, 3 relance a la main */
    float action;       /* progression de l'action du gardien 0..1 */
    float throwin;      /* touche : 0 aucune, 1 ballon tenu au-dessus de la tete, 1..2 lancer */
    float acro;         /* geste acrobatique 0..1 (7.0), < 0 si aucun */
    int acro_kind;      /* 1 retourne, 2 ciseau, 3 amorti de la poitrine */
    /* 9.0 : mouvement humain */
    float accel;        /* acceleration vers l'avant (m/s2, lissee) : buste penche a l'elan, redresse au freinage */
    float back;         /* 0..1 : course arriere (le joueur recule face au jeu) */
    int fade;           /* les poids ci-dessous remplacent shielding / jockey (fondu progressif) */
    float w_shield, w_jockey;
    /* 9.1 : regard et reception */
    float look_yaw, look_pitch;   /* direction du ballon dans le repere du joueur (rad) : yaw + vers sa gauche,
                                   * pitch + vers le bas ; la tete suit, le buste accompagne un peu */
    float look_w;       /* 0..1 : poids du regard (0 = tete dans l'axe) */
    float receive;      /* 0..1 : ballon qui arrive vers le joueur (bras ecartes, appuis flechis) */
    const struct Skeleton *pre;   /* squelette deja calcule pour l'image (lissage inertiel), sinon NULL */
} AnimInput;

typedef struct Skeleton { Mat4 bone[B_COUNT]; } Skeleton;

/* Etat persistant d'un joueur pour le mélange inertiel des poses (9.0) : a chaque changement d'action
 * (course -> frappe, tacle -> course, chute...), l'ecart entre l'ancienne pose et la nouvelle est absorbe en
 * douceur au lieu de sauter d'une image a l'autre, sans amortir le cycle de course lui-meme. */
#define ANIM_JOINT_MAX 32
typedef struct {
    float out[ANIM_JOINT_MAX], off[ANIM_JOINT_MAX];
    unsigned sig;
    int init;
} AnimState;

/* Phases du plongeon du gardien (s), partagees avec le moteur du match. */
#define DIVE_TIME 1.1f      /* duree totale : appel, envol, reception, relevement */
#define DIVE_PUSH 0.12f     /* fin de l'appel */
#define DIVE_LAND 0.50f     /* reception au sol */
#define DIVE_UP 0.72f       /* debut du relevement */

/* Longueurs des segments (m), partagees avec les maillages. */
#define SK_THIGH 0.44f
#define SK_SHIN 0.44f
#define SK_UARM 0.29f
#define SK_FARM 0.27f
#define SK_TORSO 0.50f
#define SK_HIP_X 0.10f
#define SK_SHOULDER_X 0.19f
#define SK_SHOULDER_Y 0.44f
#define SK_PELVIS_Y 0.94f

void anim_skeleton(const AnimInput *in, Skeleton *out);
/* Meme pose avec melange inertiel : st conserve l'etat d'une image a l'autre, dt en secondes. */
void anim_skeleton_ex(const AnimInput *in, AnimState *st, float dt, Skeleton *out);
/* Longueur d'une foulee complete (m) a une vitesse donnee : sert a avancer la phase. */
float anim_stride(float speed);

#endif
