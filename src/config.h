/*
 * DEKI FOOTBALL STREET - constantes globales du prototype.
 * Unites : 1.0 = 1 metre, temps en secondes.
 */
#ifndef DEKI_CONFIG_H
#define DEKI_CONFIG_H

#define SCR_WIDTH   480
#define SCR_HEIGHT  272
#define BUF_WIDTH   512

/* Terrain de quartier (format petit terrain, provisoire en attendant le document de regles). */
#define FIELD_HALF_LENGTH 20.0f   /* x : de -20 a +20 */
#define FIELD_HALF_WIDTH  12.0f   /* z : de -12 a +12 */

/* But de handball (variante A, avec gardien) : 3 m x 2 m. */
#define GOAL_HALF_WIDTH   1.5f
#define GOAL_HEIGHT       2.0f

/* Format par defaut du prototype : 5 contre 5 (1 gardien + 4 joueurs de champ). */
#define TEAM_SIZE   5
#define NUM_PLAYERS (TEAM_SIZE * 2)

#define MATCH_DURATION 180.0f     /* 3 minutes, temps reel */

#define BALL_RADIUS 0.17f

#endif
