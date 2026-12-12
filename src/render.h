#ifndef DEKI_RENDER_H
#define DEKI_RENDER_H

#include "match.h"

/* Couleurs au format GU 8888 : 0xAABBGGRR */
#define RGBA(r, g, b, a) (((unsigned int)(a) << 24) | ((unsigned int)(b) << 16) | ((unsigned int)(g) << 8) | (unsigned int)(r))

void render_init(void);
void render_shutdown(void);

/* Une frame : render_begin, render_scene (3D), puis primitives 2D, puis render_end. */
void render_begin(void);
void render_scene(const Match *m, float dt);
void render_rect(int x, int y, int w, int h, unsigned int color);
/* quadrilatere 2D, couleur par sommet : haut-gauche, haut-droit, bas-droit, bas-gauche */
void render_quad(const float xy[8], const unsigned int col[4]);
/* point du terrain -> ecran (camera du match), 0 si invisible */
int render_project(float x, float y, float z, float *sx, float *sy);
/* Texte UTF-8 (accents francais pris en charge), police 8x8 agrandie par scale, avec ombre. */
void render_text(int x, int y, int scale, unsigned int color, const char *s);
int render_text_width(const char *s, int scale);
void render_text_centered(int y, int scale, unsigned int color, const char *s);
void render_end(void);

/* Conversion d'une couleur 0xRRGGBB (kits, peau) au format GU. */
unsigned int render_rgb(uint32_t rgb);
/* Reglages de camera (§6.5), valeurs 0..4. */
void render_set_camera(int distance, int height, int speed);
/* Ambiance du stade (4.0) : decor (0 quartier, 1 marche, 2 front de mer, 3 cite), public (0..2),
 * couleur des banderoles (0xRRGGBB). */
void render_set_ambience(int stadium, int crowd, uint32_t banner);
/* Couleurs du ballon (7.0, recompenses) : 0 classique, 1 retro, 2 fluo, 3 or. */
void render_set_ball_style(int style);
/* Camera de ralenti : 0 = camera du match, sinon un angle REPLAY_CAM_*. */
enum { REPLAY_CAM_OFF, REPLAY_CAM_SIDE, REPLAY_CAM_GOAL, REPLAY_CAM_HIGH, REPLAY_CAM_CLOSE,
       REPLAY_CAM_SPIDER, REPLAY_CAM_KEEPER, REPLAY_CAM_ORBIT, REPLAY_CAM_COUNT };   /* 7.0 : aerienne, gardien, tournante */
void render_set_replay_camera(int mode);
/* Camera de survol (5.0) : fond des menus, elle tourne lentement autour du stade. */
void render_set_flyover(int on);

/* Mise en scene « tele » (avant-match, ceremonie du trophee) : camera libre, poses imposees,
 * ballon et reperes caches, trophee et confettis. render_set_cine(NULL) rend la main au match. */
#define CINE_POSE_ENGINE (-1)       /* pose calculee par le moteur (marche, immobile...) */
typedef struct {
    float eye[3], at[3];            /* camera */
    int hide_ball;
    int pose_on;
    signed char pose[MAX_PLAYERS];  /* CINE_POSE_ENGINE ou celebration 0..3 (sauts, avion, genoux, joie) */
    float pose_t;                   /* temps ecoule dans la celebration */
    int trophy;                     /* 0 aucun, 1 coupe, 2 bouclier de championnat */
    float trophy_pos[3], trophy_scale;
    uint32_t trophy_color;          /* 0xRRGGBB */
    int confetti;                   /* nombre de confettis (0..96) */
    uint32_t confetti_col[2];
} RenderCine;
void render_set_cine(const RenderCine *c);
/* Apercu 3D d'un joueur (editeur), a droite de l'ecran ; a appeler apres render_begin. */
/* Motif et couleur secondaire du maillot du prochain apercu (remis a uni apres chaque apercu). */
void render_set_preview_kit(int pattern, uint32_t second);
void render_player_preview(const PlayerData *d, uint32_t shirt, uint32_t shorts, float angle);
/* Apercu anime : pose en boucle ; shift deplace le joueur vers la droite de l'ecran (m). */
typedef enum { PREVIEW_IDLE, PREVIEW_RUN, PREVIEW_KICK, PREVIEW_CELEBRATE, PREVIEW_AIRPLANE, PREVIEW_SKILL,
               PREVIEW_KEEPER } PreviewPose;
void render_player_preview_pose(const PlayerData *d, uint32_t shirt, uint32_t shorts, float angle, int pose,
                                float shift);
/* Gros plan d'un joueur (outils d'apercu) : camera a dist metres, visant la hauteur at_y. */
void render_player_closeup(const PlayerData *d, uint32_t shirt, uint32_t shorts, float angle, float dist, float at_y,
                           int pose);
/* Logo de club en 2D. */
void render_logo(int x, int y, int size, int shape, uint32_t c1, uint32_t c2);
/* Fond uni (ecrans sans match en arriere-plan). */
void render_clear(unsigned int color);

#endif
