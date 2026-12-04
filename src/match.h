/*
 * Logique de match : joueurs, ballon, IA simple, score, chronometre.
 * Ce module ne depend d'aucune API PSP : il peut etre compile et teste sur PC (voir tests/).
 */
#ifndef DEKI_MATCH_H
#define DEKI_MATCH_H

#include "config.h"
#include "input.h"

typedef enum {
    ROLE_GOALKEEPER = 0,
    ROLE_FIELD = 1
} PlayerRole;

typedef struct {
    float x, z;          /* position au sol */
    float vx, vz;        /* vitesse */
    float face;          /* orientation (radians, 0 = +z) */
    float home_x, home_z;/* position de base dans la formation */
    float kick_cooldown; /* empeche de retoucher le ballon juste apres une frappe */
    float tackle_timer;  /* > 0 pendant un tacle */
    int team;            /* 0 = domicile (attaque vers +x), 1 = exterieur (attaque vers -x) */
    PlayerRole role;
} Player;

typedef struct {
    float x, y, z;
    float vx, vy, vz;
    float roll;          /* angle de rotation visuelle */
    int held_by;         /* index du gardien qui tient le ballon, -1 sinon */
    float hold_timer;
    int last_team;       /* equipe du dernier joueur ayant touche le ballon, -1 au coup d'envoi */
    int controller;      /* joueur qui controle le ballon cette frame, -1 sinon */
} Ball;

typedef enum {
    STATE_PLAYING,
    STATE_GOAL,
    STATE_PAUSED,
    STATE_ENDED
} MatchState;

typedef struct {
    Player players[NUM_PLAYERS];
    Ball ball;
    int score[2];
    float time_left;
    float state_timer;
    MatchState state;
    int human;           /* index du joueur controle, -1 = IA contre IA (tests) */
    int last_scorer_team;
    unsigned int rng;
} Match;

void match_init(Match *m, unsigned int seed);
void match_update(Match *m, const InputState *in, float dt);

#endif
