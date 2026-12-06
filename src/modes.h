/*
 * Modes inedits (4.0) : tournoi de quartier, roi du terrain, defis du jour.
 * Logique pure (sans API PSP ni interface), testee sur PC ; les ecrans sont dans ui_modes.c.
 */
#ifndef DEKI_MODES_H
#define DEKI_MODES_H

#include <stdint.h>
#include "match.h"

/* ---------- tournoi de quartier : 8 equipes, 2 poules de 4, demi-finales, finale ---------- */

#define TOURNEY_TEAMS 8
enum { TP_GROUP1, TP_GROUP2, TP_GROUP3, TP_SEMI, TP_FINAL, TP_DONE };

/* Resultat d'un match simule entre deux places du tournoi (knockout : jamais nul). */
typedef void (*TourneySim)(void *ctx, int a, int b, int knockout, int *ga, int *gb);

typedef struct {
    int clubs[TOURNEY_TEAMS];   /* identifiants de clubs fournis par l'appelant ; place 0 = le joueur */
    int phase;                  /* TP_* : prochaine journee a jouer */
    uint8_t pts[TOURNEY_TEAMS], gf[TOURNEY_TEAMS], ga[TOURNEY_TEAMS], played[TOURNEY_TEAMS];
    int semi[2][2], semi_goals[2][2];
    int final_team[2], final_goals[2];
    int champion;               /* place du vainqueur, -1 tant que le tournoi continue */
    int out;                    /* 1 : le joueur est elimine (le tournoi continue sans lui) */
    /* dernier tour : resultats a afficher */
    int last_a[4], last_b[4], last_ga[4], last_gb[4], last_count;
} Tourney;

void tourney_new(Tourney *t, const int clubs[TOURNEY_TEAMS]);
/* Adversaire du joueur au prochain tour (place), -1 si le joueur ne joue plus. */
int tourney_opponent(const Tourney *t);
int tourney_is_knockout(const Tourney *t);
/* Enregistre le match du joueur (gf/ga ; en elimination, won dit qui passe) et simule le reste du tour. */
void tourney_record(Tourney *t, int gf, int ga, int won, TourneySim sim, void *ctx);
/* Joueur elimine ou tournoi fini : simule tout ce qui reste. */
void tourney_finish(Tourney *t, TourneySim sim, void *ctx);
/* Classement d'une poule (0 = A : places 0..3, 1 = B : places 4..7). */
void tourney_group_order(const Tourney *t, int group, int order[4]);

/* ---------- roi du terrain : le gagnant reste ---------- */

typedef struct {
    int tier;           /* niveau du challenger (0..4) */
    int difficulty;     /* Difficulty */
    int pick;           /* indice du club dans le niveau (0..7) */
} KothChallenger;

void koth_challenger(int streak, uint32_t seed, KothChallenger *c);

/* ---------- defis du jour ---------- */

#define CHALLENGES_PER_DAY 3
enum { CH_WIN_BY, CH_CLEAN_SHEET, CH_SCORE, CH_COMEBACK, CH_THEME_WIN, CH_UNDERDOG, CH_TYPES };

typedef struct {
    int type, param;
    MatchSettings settings;
    int home_tier, home_pick;   /* club du joueur : niveau et indice dans le niveau */
    int away_tier, away_pick;
    int start_deficit;          /* le joueur commence mene de ce nombre de buts */
    char title[32];
    char desc[64];
} Challenge;

/* Jour : numero de jour depuis le 1er janvier 2000. */
int modes_day_number(int year, int month, int day);
void challenge_generate(int day, int index, Challenge *c);
/* Reussi ? (gf, ga : buts du joueur et de l'adversaire en fin de match, deficit compris) */
int challenge_check(const Challenge *c, int gf, int ga);

/* ---------- divisions (6.0) : echelle competitive de 10 divisions ---------- */

#define DIV_COUNT 10            /* division 10 (depart) ... division 1 (elite) */
#define DIV_SEASON_MATCHES 10
enum { DIV_RUNNING, DIV_PROMOTED, DIV_STAYED, DIV_RELEGATED, DIV_CHAMPION };

typedef struct {
    int level;                  /* 1..DIV_COUNT */
    int played, pts, w, d, l, gf, ga;
} DivSeason;

typedef struct {
    int tier, pick;             /* club adverse : niveau et indice dans le niveau */
    int difficulty;             /* Difficulty */
    int rival;                  /* 1 : dernier match, l'adversaire est le leader de la division */
} DivOpponent;

void div_new_season(DivSeason *s, int level);
int div_promote_pts(int level);     /* points pour monter (division 1 : pour le titre) */
int div_survive_pts(int level);     /* sous ce total en fin de saison : descente (0 en division 10) */
/* Enregistre un match ; renvoie l'issue de la saison (DIV_RUNNING tant qu'elle continue). */
int div_record(DivSeason *s, int gf, int ga);
int div_outcome(const DivSeason *s);
/* Division suivante selon l'issue. */
int div_next_level(int level, int outcome);
/* Encore possible de monter (ou d'etre titre) avec les matchs restants ? */
int div_can_promote(const DivSeason *s);
void div_opponent(const DivSeason *s, uint32_t season_seed, DivOpponent *o);

#endif
