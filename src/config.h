/*
 * DEKI FOOTBALL STREET - constantes globales.
 * Unites : 1.0 = 1 metre, temps en secondes.
 */
#ifndef DEKI_CONFIG_H
#define DEKI_CONFIG_H

#define SCR_WIDTH   480
#define SCR_HEIGHT  272
#define BUF_WIDTH   512

/* Formats d'exhibition : de 2 contre 2 a 6 contre 6 (§4.3). */
#define MIN_TEAM_SIZE 2
#define MAX_TEAM_SIZE 6
#define MAX_PLAYERS   (MAX_TEAM_SIZE * 2)

#define BALL_RADIUS 0.17f

/*
 * Dimensions provisoires, en attendant le document de regles (§4.2, §17).
 * Variante A : but de handball 3 m x 2 m, avec gardien.
 * Variante B : petit poteau 1,2 m x 0,6 m, sans gardien.
 */
#define HANDBALL_GOAL_HALF_WIDTH 1.5f
#define HANDBALL_GOAL_HEIGHT     2.0f
#define SMALL_GOAL_HALF_WIDTH    0.6f
#define SMALL_GOAL_HEIGHT        0.6f

#endif
