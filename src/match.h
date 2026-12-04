/*
 * Logique de match : joueurs, ballon, IA, score, chronometre.
 * Ce module ne depend d'aucune API PSP : il est compile et teste sur PC (voir tests/).
 */
#ifndef DEKI_MATCH_H
#define DEKI_MATCH_H

#include "config.h"
#include "input.h"

typedef enum { GOAL_HANDBALL = 0, GOAL_SMALL = 1 } GoalType;
typedef enum { SURFACE_CONCRETE = 0, SURFACE_DIRT = 1, SURFACE_SYNTHETIC = 2, SURFACE_COUNT } Surface;
typedef enum { DIFF_EASY = 0, DIFF_NORMAL = 1, DIFF_HARD = 2 } Difficulty;

/* Parametres choisis dans le menu Match exhibition (§3.1). */
typedef struct {
    int team_size;          /* 2..6 */
    GoalType goal_type;
    int duration_min;       /* duree en minutes */
    Difficulty difficulty;
    Surface surface;
} MatchSettings;

void settings_default(MatchSettings *s);

typedef enum { ROLE_GOALKEEPER = 0, ROLE_FIELD = 1 } PlayerRole;

typedef struct {
    float x, z;
    float vx, vz;
    float face;             /* orientation (radians, 0 = +z) */
    float home_x, home_z;   /* position de base dans la formation */
    float kick_cooldown;    /* empeche de retoucher le ballon juste apres une frappe */
    float tackle_timer;     /* > 0 pendant un tacle */
    int team;               /* 0 = domicile (attaque vers +x), 1 = exterieur (attaque vers -x) */
    PlayerRole role;
} Player;

typedef struct {
    float x, y, z;
    float vx, vy, vz;
    float roll;
    int held_by;            /* gardien qui tient le ballon, -1 sinon */
    float hold_timer;
    int last_team;          /* equipe du dernier joueur ayant touche le ballon, -1 au coup d'envoi */
    int controller;         /* joueur qui controle le ballon cette frame, -1 sinon */
} Ball;

typedef enum { STATE_PLAYING, STATE_GOAL, STATE_ENDED } MatchState;

typedef struct {
    MatchSettings settings;
    /* derives des reglages */
    int team_size, num_players, has_keeper;
    float hl, hw;           /* demi-longueur (x) et demi-largeur (z) du terrain */
    float goal_hw, goal_h;  /* demi-largeur et hauteur des buts */

    Player players[MAX_PLAYERS];
    Ball ball;
    int score[2];
    float time_left;
    float state_timer;
    MatchState state;
    int human;              /* index du joueur controle, -1 = IA contre IA (demo, tests) */
    int kickoff_team;
    int last_scorer_team;
    unsigned int rng;
} Match;

void match_init(Match *m, const MatchSettings *s, unsigned int seed);
void match_update(Match *m, const InputState *in, float dt);

#endif
