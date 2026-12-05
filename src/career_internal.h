/*
 * Outils partages entre career.c, career_market.c et career_story.c (non exportes).
 */
#ifndef DEKI_CAREER_INTERNAL_H
#define DEKI_CAREER_INTERNAL_H

#include "career.h"

float c_frand(uint32_t *s);
int c_irand(uint32_t *s, int lo, int hi);
static inline int c_clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* Clubs d'une division, par index croissant ; renvoie le nombre (toujours DIV_CLUBS). */
int c_div_clubs(const Career *c, int division, int out[DIV_CLUBS]);
/* Initialise la fiche carriere d'un joueur du monde. */
void c_init_player(Career *c, PlayerData *p, PlayerCareer *pc, int division, uint32_t *seed);
/* Jeune joueur genere (centre de formation, remplacement d'un retraite). */
void c_make_youth(PlayerData *p, uint32_t *seed, int division, int pos, int number, int quality);
/* Place du joueur code dans son club (0..7), club (index du monde) ; -1 si hors monde. */
int c_code_club(int code);
int c_code_slot(int code);
int c_user_division(const Career *c);
int c_is_avatar(const Career *c, int code);
/* Nombre de semaines de championnat jouees avant la semaine w. */
int c_league_round(int week);
int c_cup_round(int week);
int c_week_comp(int week);
void c_season_reset_stats(Career *c);
void c_president_objective(Career *c);
void c_national_selection(Career *c);
void c_player_offers(Career *c);
void c_job_offers(Career *c);
void c_add_streak(Career *c, int result);   /* 0 victoire, 1 nul, 2 defaite */
int c_wins_streak(const Career *c);
int c_loss_streak(const Career *c);

#endif
