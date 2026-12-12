/*
 * Maillages 3D des joueurs et du ballon, generes au demarrage (formes arrondies avec normales,
 * eclairees par le GPU). Sans dependance PSP : verifiable sur PC avec tools/preview.c.
 * Chaque maillage est une bande de triangles (GU_TRIANGLE_STRIP) dans le repere de son os.
 */
#ifndef DEKI_MESH_H
#define DEKI_MESH_H

#include "anim.h"

/* Formats de sommets compatibles avec la libgu : normale puis position (et couleur avant). */
typedef struct { float nx, ny, nz, x, y, z; } NVtx;
typedef struct { unsigned int color; float nx, ny, nz, x, y, z; } CNVtx;

/* Sommet texture (maillot : motif et numero). */
typedef struct { float u, v, nx, ny, nz, x, y, z; } TNVtx;

typedef struct { const NVtx *v; int count; } Mesh;

typedef enum {
    M_PELVIS, M_TORSO, M_COLLAR, M_NECK, M_HEAD, M_NOSE, M_EYE_L, M_EYE_R, M_EAR_L, M_EAR_R,
    M_SLEEVE, M_UARM, M_FARM, M_HAND, M_SHORTS_LEG, M_THIGH, M_SHIN, M_SOCK, M_FOOT,
    M_HAIR_SHORT, M_HAIR_AFRO, M_HAIR_TRESSES, M_HAIR_CREST, M_HEADBAND, M_ARMBAND, M_GLOVE,
    M_CUFF, M_SOLE, M_BROW_L, M_BROW_R, M_SOCK_BAND, M_MOUTH, M_BOOT_STRIPE_L, M_BOOT_STRIPE_R,
    M_CALF, M_JAW, M_KNEE,
    M_BEARD, M_MOUSTACHE, M_DREAD_L, M_DREAD_R, M_DREAD_B, M_HIGHTOP, M_BUN,
    M_HAIR_SPIKES, M_HAIR_MOHAWK, M_CORNROWS, M_PONYTAIL, M_CURLS, M_HAIR_TOP,
    M_COUNT
} MeshId;

/* Couleur a utiliser pour une piece du corps. */
typedef enum { C_SHIRT, C_SHORTS, C_SKIN, C_HAIR, C_SOCK, C_BOOT, C_EYE, C_WHITE, C_GLOVE, C_TRIM, C_BAND, C_BOOT2, C_HAIR2, C_COUNT } ColorSlot;

typedef struct { Bone bone; MeshId mesh; ColorSlot color; } BodyPart;

void mesh_build_all(void);
const Mesh *mesh_get(MeshId id);
/* Pieces du corps d'un joueur selon sa coiffure et son accessoire ; renvoie leur nombre. */
int mesh_body_parts(int hair, int accessory, int keeper, BodyPart *out, int cap);
/* Ballon : sphere avec pentagones (couleurs par sommet), rayon BALL_RADIUS. */
const CNVtx *mesh_ball(int *count);
/* Couleurs du ballon (7.0) : 0 classique, 1 retro, 2 fluo, 3 or. */
void mesh_ball_style(int style);
/* Torse avec coordonnees de texture : u fait le tour (dos centre en u = 0.25, poitrine en 0.75,
 * vu de face ou de dos le texte se lit a l'endroit), v va du col (0) a la taille (1). */
const TNVtx *mesh_torso_tex(int *count);
/* Nombre total de sommets d'un joueur (pour le budget de rendu). */
int mesh_vertex_total(void);

#endif
