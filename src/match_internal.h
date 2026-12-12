/*
 * Definitions internes du moteur de match, partagees entre match.c (jeu courant, ballon, joueurs, IA),
 * match_keeper.c (gardiens) et match_setpiece.c (remises en jeu, balles arretees, tirs au but).
 * Ne pas inclure hors du moteur : l'interface publique est match.h.
 */
#ifndef DEKI_MATCH_INTERNAL_H
#define DEKI_MATCH_INTERNAL_H

#include <math.h>
#include <string.h>
#include "match.h"
#include "anim.h"

#define KICK_ANIM 0.3f      /* duree de l'animation de frappe (s) */
#define GRAVITY          20.0f
#define PLAYER_SPEED     6.0f
#define PLAYER_SPRINT    8.5f
#define AI_SPEED         5.4f
#define PLAYER_ACCEL     8.0f
#define CONTROL_RADIUS   0.70f
#define TACKLE_RADIUS    1.10f
#define PLAYER_RADIUS    0.30f
#define KEEPER_REACH     1.10f
#define SKILL_SPEED      9.0f
#define RESTART_TIME     1.4f
#define TURN_RATE        11.0f      /* rotation max a l'arret (rad/s) */
#define STAND_TACKLE_R   1.00f      /* portee du tacle debout */
#define SLIDE_TACKLE_R   1.45f      /* portee du tacle glisse */
#define SINBIN_RED       45.0f      /* exclusion temporaire (football de rue) */
#define SINBIN_2YELLOW   30.0f
#define SINBIN_FOREVER   1.0e7f     /* expulsion definitive (format officiel, avec les sorties) */
#define SETPIECE_AUTO    10.0f      /* le joueur humain qui ne joue pas : l'IA tire a sa place */

extern const InputState *cur_in;

/* ---------- petits utilitaires ---------- */

/* joueur sur le terrain (pas exclu temporairement) */
static inline int active(const Player *p) { return p->sinbin_timer <= 0.0f; }

static inline void highlight(Match *m, int id, int player)
{
    m->highlight = id;
    m->highlight_player = player;
}

static inline float rnd(Match *m)
{
    m->rng = m->rng * 1664525u + 1013904223u;
    return (float)(m->rng >> 8) / 16777216.0f;
}

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
/* Sens d'attaque : l'equipe 0 attaque vers +x en premiere periode ; les equipes changent de cote a la
 * mi-temps (8.1 : regle du football). */
static inline float attack_dir(const Match *m, int team) { return (team == 0) != (m->sides_swapped != 0) ? 1.0f : -1.0f; }
static inline float signf(float v) { return v < 0.0f ? -1.0f : 1.0f; }

static inline float dist2d(float ax, float az, float bx, float bz)
{
    float dx = ax - bx, dz = az - bz;
    return sqrtf(dx * dx + dz * dz);
}

static inline float field_scale(const Match *m) { return m->hl / 20.0f; }

/* attribut normalise 0..1 */
static inline float A(const Player *p, int attr) { return p->data.attr[attr] / 100.0f; }

/* La difficulte s'applique a l'equipe adverse (equipe 1), sauf en face a face entre deux humains (local ou
 * ad hoc) : les deux camps sont alors a egalite, quel que soit le reglage. */
static inline float skill(const Match *m, int team)
{
    static const float f[DIFF_COUNT] = { 0.82f, 1.0f, 1.1f, 1.24f };
    if (m->human2 >= 0 && m->players[m->human2].team == 1) return 1.0f;
    int d = m->settings.difficulty;
    return team == 1 ? f[d < 0 ? 0 : d >= DIFF_COUNT ? DIFF_COUNT - 1 : d] : 1.0f;
}

/* L'equipe joue avec l'IA tactique complete (contres, pressing) : toujours l'equipe 0 geree par l'IA,
 * l'adversaire a partir du niveau Normal. */
static inline int tactical(const Match *m, int team) { return team == 0 || m->settings.difficulty >= DIFF_NORMAL; }

static inline int style_of(const Match *m, int team) { return m->teams[team].style; }
static inline int pers_of(const Player *p) { return p->data.personality; }

/* ---------- match.c ---------- */

int keeper_of(const Match *m, int team);
void kick(Match *m, int pi, float dx, float dz, float power, float loft);
void pass_to_point(Match *m, int pi, int receiver, float tx, float tz, float loft);
void shoot_aimed(Match *m, int pi, float aim_z, float charge, int mode);
void ai_shoot(Match *m, int pi);
int try_cross(Match *m, int pi);
int choose_receiver(Match *m, int pi, float dirx, float dirz, int use_cone);
void keeper_distribute(Match *m, int i, int hand);
void buildup_target(const Match *m, int i, float *tx, float *tz);
void human_actions(Match *m, int i, const InputState *in, float *dirx, float *dirz, float *speed, int *skip);
void clamp_player(Match *m, Player *p);
float wrap_angle(float a);
float penalty_distance(const Match *m);
int nearest_of_team(Match *m, int team, float x, float z, int allow_keeper);
int best_shooter(Match *m, int team);
void set_human(Match *m, int i);
void sinbin_spot(const Match *m, Player *p);
int in_penalty_zone(const Match *m, int defending_team, float x, float z);
float run_speed(const Match *m, const Player *p, float base);
PlayerStats *stats_of(Match *m, int slot);

/* ---------- match_keeper.c ---------- */

void keeper_update(Match *m, int pi, float *tx, float *tz, float *speed);
void keeper_dive(Match *m, int pi, float dt);
void keeper_start_dive(Match *m, int pi, float zc, float yc, float t);

/* ---------- match_setpiece.c ---------- */

void start_restart(Match *m, RestartType type, int team, float x, float z, int taker);
/* Faute de tackler sur victim (0 legere, 1 imprudente, 2 dangereuse) : carton, avantage, coup franc ou penalty. */
void commit_foul_sev(Match *m, int tackler, int victim, int severity);
void restart_target(Match *m, int i, float *tx, float *tz);
void end_restart(Match *m);
void begin_setpiece(Match *m);
void setpiece_hold(Match *m, int i);
void setpiece_taker(Match *m, int i, const InputState *in, int is_human, float dt);
int setpiece_spot(Match *m, int i, float *tx, float *tz);
void setpiece_distances(Match *m);
void start_shootout(Match *m);
void so_result(Match *m, int scored);
void so_watch(Match *m, float dt);

#endif
