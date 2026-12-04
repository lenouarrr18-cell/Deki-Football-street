/*
 * Carrieres (§3.2 carriere equipe, §3.3 carriere joueur).
 * Progression : tournoi de quartier -> coupe communale -> championnat regional
 *               -> championnat national -> coupe africaine fictive.
 * Module sans dependance PSP : la structure Career est sauvegardee telle quelle
 * (types de taille fixe, taille verifiee a la compilation).
 */
#ifndef DEKI_CAREER_H
#define DEKI_CAREER_H

#include <stdint.h>
#include "data.h"

#define CAREER_TEAMS 8          /* participants d'une competition, club 0 = club du joueur */
#define MARKET_SIZE 6
#define CAREER_VERSION 1

typedef enum { CAREER_TEAM = 0, CAREER_PLAYER = 1 } CareerMode;
typedef enum { FORMAT_KNOCKOUT = 0, FORMAT_LEAGUE = 1 } CompFormat;
typedef enum { TRAIN_BALANCED, TRAIN_ATTACK, TRAIN_DEFENSE, TRAIN_PHYSICAL, TRAIN_TECHNIQUE, TRAIN_COUNT } Training;
typedef enum { STAGE_RUNNING = 0, STAGE_CHAMPION, STAGE_QUALIFIED, STAGE_ELIMINATED, STAGE_FINISHED } StageResult;

typedef struct {
    uint8_t played, won, drawn, lost, gf, ga, pts, alive;
} Standing;

typedef struct {
    uint8_t opp;            /* adversaire */
    uint8_t gf, ga;         /* score du club du joueur */
    uint8_t pens;           /* 0 = pas de tirs au but, 1 = gagnes, 2 = perdus */
} MatchRecord;

typedef struct {
    uint8_t mode;           /* CareerMode */
    uint8_t tier;           /* niveau de la competition en cours */
    uint8_t format;         /* CompFormat */
    uint8_t num_teams;
    uint8_t round, num_rounds;
    uint8_t result;         /* StageResult de la competition en cours */
    uint8_t season;
    uint8_t training;       /* Training */
    uint8_t difficulty;     /* 0..2 */
    uint8_t avatar;         /* carriere joueur : index de l'avatar dans clubs[0].squad */
    uint8_t trophies;
    uint8_t best_tier;
    uint8_t history_count;
    uint8_t pad[2];
    int32_t money;          /* francs fictifs */
    uint32_t seed;
    /* carriere joueur */
    uint16_t xp, attr_points;
    uint16_t matches, goals, assists, rating_sum;   /* rating_sum en dixiemes */
    uint16_t season_goals, objective_goals;
    ClubData clubs[CAREER_TEAMS];
    Standing table[CAREER_TEAMS];
    PlayerData market[MARKET_SIZE];
    uint8_t market_taken[MARKET_SIZE];
    uint8_t pad2[2];
    MatchRecord history[8];
} Career;

extern const char *const training_names[TRAIN_COUNT];

/* Carriere equipe a partir d'un club existant (base ou editeur). */
void career_new_team(Career *c, const ClubData *club, int difficulty, uint32_t seed);
/* Carriere joueur : l'avatar rejoint un petit club de quartier comme titulaire. */
void career_new_player(Career *c, const PlayerData *avatar, int difficulty, uint32_t seed);

/* Adversaire du prochain match du club du joueur, -1 si la competition est terminee pour lui. */
int career_next_opponent(const Career *c);
/* Le prochain match est-il a elimination directe (but en or puis tirs au but) ? */
int career_next_is_knockout(const Career *c);

/* Enregistre le resultat du club du joueur, simule les autres matchs de la journee.
 * winner : 0 = club du joueur, 1 = adversaire, -1 = nul. pens = tirs au but joues. */
void career_record_result(Career *c, int gf, int ga, int winner, int pens);

/* Carriere joueur : ajoute l'experience d'un match. Renvoie les points d'attribut gagnes. */
int career_player_match(Career *c, int goals, int assists, float rating, int played);
/* Plafond d'un attribut de l'avatar (le joueur n'est jamais invincible, §3.3). */
int career_attr_cap(const Career *c, int attr);
/* Depense un point d'attribut ; renvoie 1 si fait. */
int career_spend_point(Career *c, int attr);

/* Passe a la competition suivante (ou rejoue le meme niveau la saison suivante). */
void career_next_stage(Career *c);

/* Prix d'un joueur du marche ; recrutement en remplacement d'un joueur de l'effectif. */
int career_player_price(const PlayerData *p);
int career_recruit(Career *c, int market_index, int squad_index);

/* Classement : ordre des equipes (points, difference, buts marques). */
void career_sorted_table(const Career *c, int order[CAREER_TEAMS]);

/* Simulation rapide d'un match entre deux clubs (utilisee pour les matchs de l'IA). */
void career_simulate(uint32_t *seed, const ClubData *a, const ClubData *b, int *ga, int *gb);

/* Objectif de la competition en cours, en texte. */
const char *career_objective(const Career *c);

#endif
