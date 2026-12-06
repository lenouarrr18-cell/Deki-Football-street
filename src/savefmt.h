/*
 * Formats de sauvegarde (§11) : en-tete "DKFS", version, taille, somme de controle CRC32.
 * Fichiers : options, clubs crees dans l'editeur, carrieres (une par mode).
 * Module sans dependance PSP (teste sur PC). L'ecriture sur carte memoire est dans save.c.
 */
#ifndef DEKI_SAVEFMT_H
#define DEKI_SAVEFMT_H

#include "match.h"
#include "career.h"

#define SAVE_HEADER_BYTES 12

/* ---------- options ---------- */

#define OPTIONS_VERSION 8
#define OPTIONS_MAX_BYTES 160

typedef struct {
    MatchSettings exhibition;   /* derniers reglages de match exhibition */
    int vol_master, vol_music, vol_sfx;   /* 0..10 (§9.3) */
    int show_fps;
    int cam_distance, cam_height, cam_speed;   /* 0..4 (§6.5) */
    int control_preset;         /* 0 = A, 1 = B (§6.4) */
    int tutorial_done;
    int home_club, away_club;   /* equipes de l'exhibition : -1 generique, 0..39 base, 40+ clubs crees */
    int switch_mode;            /* changement de joueur : 0 manuel, 1 semi-assiste, 2 assiste (v3) */
    int show_radar;             /* radar du terrain en bas de l'ecran (v4) */
    int replays;                /* ralenti automatique apres un but (v4) */
    int tv;                     /* presentation tele : avant-match, mi-temps, fin de match (v5) */
    /* v6 (4.0) : records des modes, defis du jour, stade et ambiance */
    int koth_best;              /* meilleure serie au roi du terrain */
    int tourney_wins;           /* tournois de quartier gagnes */
    int challenge_day;          /* jour des defis valides (modes_day_number) */
    int challenge_done;         /* bits : defis du jour reussis */
    int challenge_total;        /* etoiles gagnees depuis le debut */
    int stadium;                /* decor du stade de quartier (0..STADIUM_THEMES-1) */
    int crowd;                  /* public : 0 clairseme, 1 normal, 2 plein a craquer */
    int banner;                 /* couleur des banderoles (indice de kit_colors) */
    int match_music;            /* musique pendant le match */
    /* v7 (6.0) : mode Divisions et assistances */
    int div_level;              /* division en cours : 10 (depart) .. 1 (elite) */
    int div_played, div_pts, div_w, div_d, div_l, div_gf, div_ga;   /* saison en cours */
    int div_best;               /* meilleure division atteinte */
    int div_titles;             /* titres de division 1 */
    int div_seasons;            /* saisons terminees */
    int div_club;               /* club du joueur en Divisions (-1 : pas encore choisi) */
    int div_results;            /* 2 bits par match de la saison : 1 victoire, 2 nul, 3 defaite */
    int pass_assist;            /* 0 assistee, 1 semi-assistee, 2 manuelle */
    int shot_assist;            /* 0 assiste, 1 manuel */
    /* v8 (7.0) : hors-jeu, statistiques, succes et recompenses, coupe */
    int stat_matches, stat_w, stat_d, stat_l, stat_gf, stat_ga;   /* matchs contre l'IA, tous modes */
    int stat_best_win;          /* plus large victoire (ecart) */
    unsigned int achievements;  /* bits ACH_* (modes.h) */
    int ball_style;             /* BALL_STYLES */
    int cup_wins;               /* coupes des clubs gagnees */
    int div_goals[SQUAD_SIZE], div_assists[SQUAD_SIZE];   /* buteurs et passeurs du club en Divisions */
} Options;

#define STADIUM_THEMES 5        /* quartier, marche, front de mer, cite, stade des champions (recompense) */

void options_default(Options *o);
/* Ecrit les options dans buf ; renvoie le nombre d'octets, 0 si buf est trop petit. */
int options_serialize(const Options *o, unsigned char *buf, int cap);
/* Lit et valide ; renvoie 1 si le fichier est valide (valeurs hors limites corrigees), 0 sinon.
 * Les fichiers des versions 1 et 2 sont acceptes. */
int options_deserialize(Options *o, const unsigned char *buf, int len);

/* ---------- clubs crees dans l'editeur ---------- */

#define CUSTOM_CLUBS 8
#define CLUBS_VERSION 1

typedef struct {
    uint8_t count;
    uint8_t pad[3];
    ClubData clubs[CUSTOM_CLUBS];
} CustomClubs;

#define CLUBS_MAX_BYTES (SAVE_HEADER_BYTES + (int)sizeof(CustomClubs))
int clubs_serialize(const CustomClubs *c, unsigned char *buf, int cap);
int clubs_deserialize(CustomClubs *c, const unsigned char *buf, int len);

/* ---------- carrieres ---------- */

#define CAREER_MAX_BYTES (SAVE_HEADER_BYTES + (int)sizeof(Career))
int career_serialize(const Career *c, unsigned char *buf, int cap);
int career_deserialize(Career *c, const unsigned char *buf, int len);
/* Ancienne carriere (version 1) : convertie dans le format actuel ; 0 si ce n'en est pas une. */
int career_deserialize_legacy(Career *c, const unsigned char *buf, int len);
/* Emplacements : 3 par mode (0..2 carriere equipe, 3..5 carriere joueur). */
#define CAREER_SLOTS 3

/* Nettoie les champs d'un club relu (chaines terminees, valeurs dans les bornes). */
void club_sanitize(ClubData *c);

/* ---------- commun ---------- */

unsigned int crc32_bytes(const unsigned char *data, int len);
/* Emballe payload avec l'en-tete ; renvoie la taille totale ou 0. */
int blob_pack(unsigned char *buf, int cap, unsigned int version, const void *payload, int size);
/* Verifie l'en-tete et le CRC ; renvoie la taille du contenu (et sa version), -1 si invalide. */
int blob_unpack(const unsigned char *buf, int len, unsigned int max_version, unsigned int *version,
                const unsigned char **payload);

#endif
