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

/* ---------- divisions 7.0 : classement face a 9 clubs IA ---------- */

#define DIV_RIVALS 9            /* 10 clubs par division : le joueur (place 0) et 9 rivaux (places 1..9) */

typedef struct {
    int played, pts, w, d, l, gf, ga;
} DivRow;

/* Rival (1..9) affronte par le joueur a la journee round (0..9) : calendrier aller (journees 0 a 8),
 * puis match decisif contre le leader du classement. codes : resultats du joueur (2 bits par match :
 * 1 victoire, 2 nul, 3 defaite). */
int div_round_rival(uint32_t seed, int round, int codes);
/* Classement apres `played` journees : rows[0] = le joueur (rempli depuis s), rows[1..9] = les rivaux. */
void div_table(const DivSeason *s, uint32_t seed, int codes, DivRow rows[DIV_RIVALS + 1]);
/* Ordre du classement (indices de rows, du premier au dernier). */
void div_table_order(const DivRow rows[DIV_RIVALS + 1], int order[DIV_RIVALS + 1]);
/* Force (0..100) d'un rival : sert a l'affichage et a la simulation. */
int div_rival_strength(uint32_t seed, int rival);

/* ---------- coupe (7.0) : 16 clubs, elimination directe ---------- */

#define CLUBCUP_TEAMS 16
#define CLUBCUP_ROUNDS 4
enum { CLUBCUP_R16, CLUBCUP_QF, CLUBCUP_SF, CLUBCUP_FINAL, CLUBCUP_DONE };

typedef struct {
    int clubs[CLUBCUP_TEAMS];               /* identifiants fournis par l'appelant ; place 0 = le joueur */
    int round;                          /* CUP_* : prochain tour a jouer */
    int slot[CLUBCUP_ROUNDS + 1][CLUBCUP_TEAMS];  /* places engagees a chaque tour (16, 8, 4, 2, puis le vainqueur) */
    int goals[CLUBCUP_ROUNDS][CLUBCUP_TEAMS];   /* buts de l'equipe du creneau i au tour r (match i contre i ^ 1) */
    int champion;                       /* place du vainqueur, -1 tant que la coupe continue */
    int out;                            /* 1 : le joueur est elimine */
} Cup;

void cup_new(Cup *c, const int clubs[CLUBCUP_TEAMS]);
int cup_opponent(const Cup *c);         /* place de l'adversaire du joueur, -1 s'il ne joue plus */
/* Match du joueur (won : qualifie, tirs au but compris), puis simulation du reste du tour. */
void cup_record(Cup *c, int gf, int ga, int won, TourneySim sim, void *ctx);
void cup_finish(Cup *c, TourneySim sim, void *ctx);
/* Difficulte de l'IA a chaque tour, a partir du niveau choisi (de plus en plus dur). */
int cup_difficulty(int round, int base);

/* ---------- succes et recompenses (7.0) ---------- */

enum {
    ACH_FIRST_WIN, ACH_CLEAN_SHEET, ACH_HAT_TRICK, ACH_FIVE_GOALS, ACH_COMEBACK, ACH_LEGEND, ACH_ACRO,
    ACH_SHOOTOUT, ACH_PROMOTION, ACH_ELITE, ACH_CHAMPION, ACH_CUP, ACH_TOURNEY, ACH_KOTH, ACH_STARS,
    ACH_MATCHES, ACH_GOALS, ACH_COUNT
};

typedef struct {        /* un match termine (contre l'IA) */
    int gf, ga, won;
    int legend;         /* IA Legende */
    int hat_trick;      /* un joueur a marque 3 buts */
    int acro;           /* but sur retourne ou ciseau */
    int comeback;       /* victoire apres avoir ete mene de 2 buts */
    int shootout_won;   /* qualification aux tirs au but */
} MatchFacts;

typedef struct {        /* palmares cumule */
    int matches, goals;
    int div_best, div_titles;
    int cup_wins, tourney_wins, koth_best, stars;
} Records;

/* Succes acquis (bits ACH_*) apres ce match (facts peut etre NULL) et ce palmares. */
uint32_t ach_update(uint32_t have, const MatchFacts *facts, const Records *r);
const char *ach_name(int a);
const char *ach_desc(int a);

/* Recompenses : ballons, motifs de maillot, stade. */
#define BALL_STYLES 4           /* classique, retro, fluo, or */
enum { RW_BALL_RETRO, RW_BALL_NEON, RW_BALL_GOLD, RW_KIT_CHEVRON, RW_KIT_CHECKER, RW_KIT_SHOULDERS,
       RW_STADIUM_CHAMPIONS, RW_COUNT };
int reward_achievement(int reward);     /* succes qui debloque la recompense */
const char *reward_name(int reward);
int ball_unlocked(uint32_t ach, int style);
int kit_pattern_unlocked(uint32_t ach, int pattern);
int stadium_unlocked(uint32_t ach, int stadium);
extern const char *const ball_style_names[BALL_STYLES];

#endif
