/*
 * Donnees de jeu : joueurs, clubs, attributs, personnalites, styles collectifs (§7.2 a §7.4, §8).
 * Toutes les equipes et tous les joueurs sont fictifs (§8.3). Module sans dependance PSP.
 *
 * Les structures sont sauvegardees telles quelles : uniquement des types de taille fixe,
 * tailles verifiees a la compilation (voir data.c).
 */
#ifndef DEKI_DATA_H
#define DEKI_DATA_H

#include <stdint.h>

enum {
    ATTR_SPEED, ATTR_ACCEL, ATTR_STAMINA, ATTR_CONTROL, ATTR_PASS, ATTR_SHOT,
    ATTR_ACCURACY, ATTR_POWER, ATTR_DEFENSE, ATTR_BALANCE, ATTR_TECHNIQUE,
    ATTR_COUNT
};

typedef enum { POS_GK, POS_DEF, POS_MID, POS_ATT, POS_COUNT } Position;

typedef enum {
    PERS_ALLROUND, PERS_DRIBBLER, PERS_PASSER, PERS_FINISHER,
    PERS_AGGRESSIVE, PERS_FAST, PERS_PLAYMAKER, PERS_COUNT
} Personality;

typedef enum {
    STYLE_BALANCED, STYLE_POSSESSION, STYLE_PRESSING, STYLE_COUNTER,
    STYLE_DIRECT, STYLE_COMPACT, STYLE_COUNT
} TeamStyle;

/* Niveaux de competition de la carriere (§3.2, §8.4). */
typedef enum {
    TIER_NEIGHBOURHOOD, TIER_COMMUNAL, TIER_REGIONAL, TIER_NATIONAL, TIER_AFRICAN, TIER_COUNT
} Tier;

/* Traits speciaux (carriere joueur), appliques par le moteur de match. */
enum {
    TRAIT_FINISHER = 1 << 0, TRAIT_CURLER = 1 << 1, TRAIT_DRIBBLER = 1 << 2, TRAIT_ENGINE = 1 << 3,
    TRAIT_PENALTY = 1 << 4, TRAIT_VISION = 1 << 5, TRAIT_ROCKET = 1 << 6, TRAIT_WALL = 1 << 7
};

#define NAME_LEN 16
#define CLUB_NAME_LEN 24
#define SQUAD_SIZE 8        /* 5 titulaires (dont le gardien en position 0) + 3 remplacants */
#define STARTERS 5
#define KIT_COLORS 16
#define SKIN_TONES 5
#define HAIR_STYLES 16
#define LOGO_SHAPES 4
#define KIT_PATTERNS 9     /* uni, rayures, cerceaux, echarpe, moities, fines rayures, chevron, damier, epaules */

typedef struct {
    char name[NAME_LEN];
    uint8_t number;
    uint8_t position;       /* Position */
    uint8_t foot;           /* 0 droit, 1 gauche */
    uint8_t personality;    /* Personality */
    uint8_t skin, hair, accessory, age;
    uint8_t attr[ATTR_COUNT];
    uint8_t pad;
} PlayerData;               /* 36 octets */

typedef struct {
    char name[CLUB_NAME_LEN];
    char abbr[4];
    uint8_t shirt_home, shorts_home, shirt_away, shorts_away;   /* indices de kit_colors */
    uint8_t logo_shape, logo_c1, logo_c2;
    uint8_t style;          /* TeamStyle */
    uint8_t tier;           /* Tier */
    uint8_t custom;         /* 1 = cree dans l'editeur */
    uint8_t kit_pattern;    /* motif du maillot (KIT_PATTERNS), 0 = uni */
    uint8_t pad;
    PlayerData squad[SQUAD_SIZE];
} ClubData;                 /* 328 octets */

#define DB_CLUBS 40         /* 8 clubs par niveau */

extern const char *const attr_names[ATTR_COUNT];
extern const char *const attr_short[ATTR_COUNT];
extern const char *const position_names[POS_COUNT];
extern const char *const personality_names[PERS_COUNT];
extern const char *const style_names[STYLE_COUNT];
extern const char *const tier_names[TIER_COUNT];
extern const char *const kit_color_names[KIT_COLORS];
extern const char *const logo_shape_names[LOGO_SHAPES];
extern const char *const kit_pattern_names[KIT_PATTERNS];

/* Couleur RGB d'un kit (0xRRGGBB). */
uint32_t kit_rgb(int index);
uint32_t skin_rgb(int index);
uint32_t hair_rgb(int index);
uint32_t hair2_rgb(int index);   /* seconde couleur de coiffure (meches, teinture) */

/* Generateur pseudo-aleatoire deterministe partage par les modules de donnees. */
typedef struct { uint32_t s; } Rng;
uint32_t rng_next(Rng *r);
int rng_range(Rng *r, int lo, int hi);   /* lo..hi inclus */

/* Genere un joueur fictif d'un niveau donne (0..4) et d'un poste. */
void player_generate(PlayerData *p, Rng *r, int tier, Position pos, int number);
/* Note globale 0..99 selon le poste. */
int player_overall(const PlayerData *p);
/* Genere un club fictif complet. */
void club_generate(ClubData *c, Rng *r, int tier, int index);
int club_overall(const ClubData *c);
/* Base de clubs fictifs : DB_CLUBS clubs, 8 par niveau, toujours identique (graine fixe). */
void database_generate(ClubData clubs[DB_CLUBS]);
/* Abreviation automatique a partir du nom. */
void club_make_abbr(ClubData *c);

#endif
