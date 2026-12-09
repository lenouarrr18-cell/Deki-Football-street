/*
 * Logique de match : joueurs, ballon, IA, regles, score, chronometre, statistiques.
 * Ce module ne depend d'aucune API PSP : il est compile et teste sur PC (voir tests/).
 * Regles detaillees : docs/regles.md
 */
#ifndef DEKI_MATCH_H
#define DEKI_MATCH_H

#include "config.h"
#include "input.h"
#include "data.h"

typedef enum { GOAL_HANDBALL = 0, GOAL_SMALL = 1 } GoalType;
typedef enum { SURFACE_CONCRETE, SURFACE_DIRT, SURFACE_SYNTHETIC, SURFACE_URBAN, SURFACE_COUNT } Surface;
typedef enum { DIFF_EASY = 0, DIFF_NORMAL = 1, DIFF_HARD = 2, DIFF_LEGEND = 3, DIFF_COUNT = 4 } Difficulty;
typedef enum { BOUNDS_WALLS = 0, BOUNDS_OUTS = 1 } Bounds;

/* Parametres d'un match (§3.1, §4.2). */
typedef struct {
    int team_size;          /* 2..6 */
    GoalType goal_type;
    int duration_min;
    Difficulty difficulty;
    Surface surface;
    Bounds bounds;          /* murets (jeu continu) ou sorties avec remises en jeu */
    int fouls;              /* 1 = fautes sifflees (coup franc, penalty) */
    int knockout;           /* 1 = elimination directe : but en or puis tirs au but */
    int modifiers;          /* MOD_* : matchs a theme (4.0) */
    int weather;            /* Weather (4.0) */
    int offside;            /* hors-jeu (7.0, facultatif) : seulement avec les sorties et en 4v4 ou plus */
} MatchSettings;

/* Matchs a theme (combinables). */
enum {
    MOD_NO_KEEPER   = 1,    /* pas de gardien, meme avec des buts de handball */
    MOD_LONG_DOUBLE = 2,    /* un but marque de loin compte double */
    MOD_SUDDEN      = 4,    /* mort subite : le premier but gagne */
    MOD_CRAZY_BALL  = 8,    /* ballon fou : plus leger, rebondit davantage */
    MOD_COUNT_BITS  = 4
};
typedef enum { WEATHER_CLEAR, WEATHER_RAIN, WEATHER_DUST, WEATHER_EVENING, WEATHER_COUNT } Weather;

void settings_default(MatchSettings *s);

/* Composition d'une equipe pour un match. */
typedef struct {
    const ClubData *club;           /* NULL = equipe generique */
    int lineup[MAX_TEAM_SIZE];      /* indices dans club->squad, poste 0 = gardien si buts de handball */
    int bench[SQUAD_SIZE];
    int bench_count;
    int away_kit;
    int ai_subs;                    /* l'IA fait les remplacements de cette equipe */
    /* carriere : tireurs designes (index dans club->squad + 1, 0 = automatique), mentalite
     * (-1 defensive, 0 equilibree, +1 offensive) et traits speciaux par joueur (TRAIT_* de career.h) */
    int takers[3];
    int mentality;
    int formation;                  /* 5 contre 5 avec gardien : 0 carre, 1 losange, 2 sapin, 3 attaque */
    uint8_t traits[SQUAD_SIZE];
} TeamSetup;

/* Compose une equipe a partir des titulaires du club (gardien en premier si besoin). */
void team_setup_from_club(TeamSetup *t, const ClubData *club, int team_size, int has_keeper);

typedef enum { ROLE_GOALKEEPER = 0, ROLE_FIELD = 1 } PlayerRole;

#define MATCH_GOAL_LOG 16       /* buts memorises pour le resume d'apres-match */

typedef struct {
    uint8_t goals, assists, shots, passes, passes_ok, tackles, saves, fouls;
    uint8_t interceptions, shots_on, cards, reds;
} PlayerStats;

/* Gestes techniques (§6.3), choisis avec le stick au moment de l'appui. */
typedef enum {
    SKILL_STEPOVER = 0,     /* passement de jambes : crochet sur le cote */
    SKILL_ROULETTE = 1,     /* roulette : demi-tour en protegeant le ballon */
    SKILL_KNOCK = 2,        /* grand pont / acceleration : pousse le ballon loin devant */
    SKILL_FAKE = 3,         /* feinte de frappe : arret net */
    SKILL_FLICK = 4,        /* sombrero : ballon leve par-dessus le defenseur */
    SKILL_NUTMEG = 5,       /* petit pont entre les jambes */
    SKILL_COUNT
} SkillType;

/* Animation de frappe en cours. */
typedef enum { KICK_FOOT = 0, KICK_HEADER = 1, KICK_VOLLEY = 2, KICK_CHIP = 3, KICK_POKE = 4 } KickType;
#define ACRO_ANIM 0.85f     /* retourne, ciseau : duree du geste (s) */
#define CHEST_ANIM 0.35f    /* amorti de la poitrine */

/* Action speciale du gardien. */
typedef enum { GK_NONE = 0, GK_PUNCH = 1, GK_SMOTHER = 2, GK_THROW = 3 } KeeperAction;

typedef struct {
    float x, z;
    float vx, vz;
    float face;
    float home_x, home_z;
    float kick_cooldown;
    float tackle_timer;
    float skill_timer, skill_cooldown;
    float skill_dx, skill_dz;
    float stamina;
    int shielding;          /* protection du ballon (§6.2) */
    float kick_anim;        /* temps restant de l'animation de frappe (rendu) */
    float dive_timer;       /* plongeon du gardien en cours */
    float dive_dir;         /* sens du plongeon sur l'axe z (+1 / -1) */
    float dive_speed;       /* vitesse laterale pendant l'envol */
    float dive_height;      /* 0 ras du sol .. 1 lucarne */
    float turn_rate;        /* vitesse de rotation actuelle (rad/s), pour l'inclinaison du corps */
    float stumble_timer;    /* desequilibre / chute apres un duel ou un tacle */
    float stumble_dir;      /* 1 = chute en avant (tacle subi), -1 = desequilibre arriere */
    int tackle_kind;        /* 0 tacle glisse, 1 tacle debout */
    int skill_type;         /* SkillType du geste en cours */
    int kick_type;          /* KickType de la frappe en cours */
    int jockey;             /* defense placee face au porteur */
    int keeper_action;      /* KeeperAction en cours */
    float action_timer;     /* duree restante de keeper_action / tete */
    float run_timer;        /* une-deux ou appel : course vers l'espace */
    float run_x, run_z;
    float sup_timer;        /* demarquage (10.0) : prochaine recherche d'espace libre */
    float sup_x, sup_z;     /* espace libre choisi */
    float sinbin_timer;     /* exclusion temporaire (carton rouge), joueur hors du terrain */
    int yellow;             /* cartons jaunes recus */
    float throw_anim;       /* touche : temps restant du geste de lancer a deux mains (rendu) */
    float acro_timer;       /* geste acrobatique ou amorti de la poitrine en cours (rendu, 7.0) */
    int acro_kind;          /* 1 retourne, 2 ciseau, 3 amorti de la poitrine */
    int traits;             /* traits speciaux (carriere joueur) : finisseur, enroule, dribbleur... */
    int team;
    PlayerRole role;
    int squad_index;        /* index dans le club, -1 si equipe generique */
    PlayerData data;        /* attributs et apparence */
} Player;

typedef struct {
    float x, y, z;
    float vx, vy, vz;
    float roll;
    float curl;             /* effet : acceleration laterale (enroule) */
    int held_by;
    float hold_timer;
    int last_team;
    int controller;
    int last_kicker, prev_kicker;   /* pour les buteurs et passeurs decisifs */
    int last_was_pass;
    int receiver;                   /* destinataire d'une passe en cours, -1 sinon */
    float target_x, target_z;
    float receiver_timer;
    float kick_x;                   /* abscisse de la derniere frappe (buts de loin) */
    unsigned int inter_mask;        /* defenseurs qui ont deja tente d'intercepter cette passe (un essai chacun) */
} Ball;

typedef enum { STATE_PLAYING, STATE_GOAL, STATE_RESTART, STATE_ENDED } MatchState;

#define SO_MAX 16          /* tirs au but : tirs maximum par equipe */
#define GOAL_PAUSE 2.8f     /* duree de la celebration apres un but (hors ralenti) */

/* Changement du joueur controle (comme dans les jeux de football du commerce). */
typedef enum {
    SWITCH_MANUAL = 0,      /* L seulement (et le receveur d'une passe) */
    SWITCH_SEMI = 1,        /* + le coequipier qui recupere le ballon */
    SWITCH_ASSISTED = 2     /* + en defense, le defenseur le mieux place automatiquement */
} SwitchMode;

typedef enum {
    RESTART_KICKOFF, RESTART_THROWIN, RESTART_CORNER, RESTART_GOALKICK, RESTART_FREEKICK, RESTART_PENALTY
} RestartType;

enum {
    EV_KICK    = 1 << 0,
    EV_TOUCH   = 1 << 1,
    EV_BOUNCE  = 1 << 2,
    EV_GOAL    = 1 << 3,
    EV_CATCH   = 1 << 4,
    EV_TACKLE  = 1 << 5,
    EV_SKILL   = 1 << 6,
    EV_KICKOFF = 1 << 7,
    EV_END     = 1 << 8,
    EV_WHISTLE = 1 << 9,    /* sortie, faute */
    EV_FOUL    = 1 << 10,
    EV_EXTRA   = 1 << 11,   /* debut de la prolongation */
    EV_SUB     = 1 << 12,
    EV_SAVE    = 1 << 13,   /* arret spectaculaire en plongeon (ralenti) */
    EV_SWITCH  = 1 << 14,   /* changement du joueur controle */
    EV_CHANCE  = 1 << 15,   /* occasion : tir cadre, poteau, arret (le public reagit) */
    EV_POST    = 1 << 16,   /* poteau ou barre */
    EV_CARD    = 1 << 17,   /* carton */
    EV_HALFTIME = 1 << 18,  /* mi-temps : engagement au centre pour l'autre equipe (8.0) */
    EV_ADDED   = 1 << 19    /* temps additionnel annonce (8.1) */
};

typedef struct {
    char name[CLUB_NAME_LEN];
    char abbr[4];
    uint32_t shirt, shorts;         /* couleurs RGB */
    uint32_t second;                /* couleur secondaire du maillot (motif, numeros) */
    int kit_pattern;                /* motif du maillot (KIT_PATTERNS) */
    int style;
    int bench[SQUAD_SIZE];
    int bench_count;
    int subs_left;
    int ai_subs;
    const ClubData *club;
    PlayerStats stats[SQUAD_SIZE];  /* par joueur de l'effectif (squad_index) */
    uint8_t played[SQUAD_SIZE];
    int takers[3];                  /* penalty, coup franc, corner : squad_index + 1, 0 = automatique */
    int mentality;                  /* -1 defensive, 0 equilibree, +1 offensive */
    /* IA tactique (4.0) : phase de jeu de l'equipe, recalculee a chaque pas */
    int phase;                      /* TeamPhase */
    float counter_timer;            /* fenetre de contre-attaque apres une recuperation */
    float urgency;                  /* 0..1 : besoin de marquer (mene en fin de match) */
    int had_ball;
} MatchTeam;

typedef enum { TP_BUILD, TP_COUNTER, TP_DEFEND, TP_PRESS, TP_LOW_BLOCK } TeamPhase;

typedef struct {
    MatchSettings settings;
    int team_size, num_players, has_keeper;
    float hl, hw, goal_hw, goal_h;

    MatchTeam teams[2];
    Player players[MAX_PLAYERS];
    Ball ball;
    int score[2];
    float time_left;
    float state_timer;
    MatchState state;
    int human;              /* joueur controle, -1 = IA contre IA */
    int human2;             /* second joueur humain (multijoueur), -1 aucun ; equipe 0 (duo) ou 1 (face a face) */
    float shot_charge2, switch_flash2, switch_cooldown2;   /* etat du second joueur (echange avec le premier) */
    int lock_human;         /* carriere joueur : le controle reste sur l'avatar */
    int passive_team;       /* tutoriel : equipe immobile (-1 = aucune) */
    int training;           /* entrainement libre (6.0) : chrono arrete, gardien adverse actif */
    int assist_pass;        /* joueur humain : 0 passes assistees, 1 semi-assistees, 2 manuelles (6.0) */
    int assist_shot;        /* joueur humain : 0 visee assistee, 1 manuelle (6.0) */
    int oriented_player;    /* controle oriente en cours (7.0) : pas de second controle oriente aussitot */
    float oriented_timer;
    int ft_player;          /* jeu en une touche demande avant la reception (8.0) : joueur, 1 tir 2 passe 3 lob */
    int ft_kind;
    float ft_timer, ft_x, ft_z;
    int offside_player;     /* receveur hors-jeu au depart de la passe (-1 : aucun) */
    int offsides[2];        /* hors-jeu sifles par equipe (statistique) */
    int kickoff_team;
    int last_scorer_team, scorer, celebration;
    int golden_goal;
    int shootout, pens[2];
    int long_goal;          /* le dernier but comptait double (but de loin) */
    int acro_goals[2];      /* buts sur retourne ou ciseau (7.0, succes) */
    int max_deficit[2];     /* plus gros retard au score de chaque equipe (7.0, remontada) */
    int second_half;        /* 1 apres la mi-temps (engagement rejoue au centre) */
    int sides_swapped;      /* equipes passees de l'autre cote du terrain (mi-temps) */
    float added_total, added_left;   /* temps additionnel annonce et restant (s) */
    int added_done[2];      /* temps additionnel deja joue : premiere, seconde periode */
    int throw_live, throw_taker;   /* touche en l'air sans autre contact (but direct interdit) */
    int stop_events;
    int q_inter[2], q_heavy[2], q_deflect[2];  /* mesures : passes interceptees, controles rates (par equipe du passeur) */        /* arrets de jeu de la periode (buts, cartons, fautes, changements) */
    /* temps forts (10.0) : pression de chaque equipe par tranche du temps reglementaire (possession dans le
     * camp adverse, tirs) ; la prolongation s'ajoute a la derniere tranche */
#define MOM_BINS 24
    float momentum[2][MOM_BINS];
    int goal_count;         /* buts du match dans l'ordre (7.0, ecran d'apres-match) */
    struct { uint8_t team; int8_t squad; uint8_t golden; uint8_t pad; uint16_t sec; } goal_log[MATCH_GOAL_LOG];

    RestartType restart_type;
    int restart_team, restart_taker;
    float restart_x, restart_z;
    float protect_timer;    /* les adversaires restent a distance apres une remise en jeu */

    float sub_check_timer;
    unsigned int rng;
    unsigned int events;
    float ev_power, ev_x;
    int last_controller;

    int switch_mode;        /* SwitchMode */
    float switch_flash;     /* temps depuis le dernier changement de joueur (affichage) */
    float switch_cooldown;  /* mode assiste : delai entre deux changements automatiques */
    float shot_charge;      /* jauge du tir en cours de chargement, < 0 si aucun */
    float frame_dt;
    int last_save_keeper;   /* gardien de la derniere parade (ralenti) */
    float possession[2];    /* temps de possession (s) */
    int last_card_player;   /* dernier carton (affichage), -1 aucun */
    int last_card_red;
    int give_go_from;       /* une-deux : passeur qui attend le retour, -1 aucun */
    float give_go_timer;
    /* avantage en cours (9.1) : si l'equipe qui a subi la faute perd le ballon avant la fin du delai,
     * l'arbitre revient a la faute */
    float adv_timer;
    int adv_team, adv_victim;
    float adv_x, adv_z;
    int highlight;          /* HighlightId du dernier fait de jeu, pour le commentaire */
    int highlight_player;
    int post_hit;           /* le ballon vient de toucher un poteau */
    int shot_live;          /* un tir est en cours (pour poteau, a cote, arret) */
    int shot_taker;         /* auteur du tir en cours (tirs cadres comptes sur but ou arret) */
    int press_mate[2];      /* coequipier envoye au pressing par l'humain (Rond maintenu), par equipe */
    int press_next[2];      /* demande de l'image en cours, appliquee a l'image suivante */
    float keeper_rush[2];   /* sortie du gardien demandee par l'humain (Triangle maintenu), par equipe (s) */
    float call_flash;       /* carriere joueur : demande de passe affichee au-dessus de l'avatar */

    /* balle arretee : apres une remise en jeu, le ballon reste immobile jusqu'a la premiere touche ;
     * le tireur ne peut que viser (stick) et jouer (passe, centre, tir selon le type), pas conduire */
    int setpiece;
    float setpiece_timer, setpiece_delay;
    int wall_n, wall[3];    /* mur sur coup franc proche du but */
    float wall_x[3], wall_z[3];

    /* seance de tirs au but jouee : alternance des equipes, 5 tirs puis mort subite */
    int so_live, so_team, so_kicked, so_taken[2];
    float so_timer;
    uint8_t so_marks[2][SO_MAX];    /* 0 a tirer, 1 marque, 2 manque */
} Match;

/* Faits de jeu commentes a l'ecran. */
typedef enum {
    HL_NONE, HL_SHOT, HL_SAVE, HL_PARRY, HL_POST, HL_OVER, HL_WIDE, HL_TACKLE, HL_INTERCEPT, HL_SKILL_STEPOVER,
    HL_SKILL_ROULETTE, HL_SKILL_KNOCK, HL_SKILL_FAKE, HL_SKILL_FLICK, HL_SKILL_NUTMEG, HL_HEADER, HL_VOLLEY,
    HL_YELLOW, HL_RED, HL_PUNCH, HL_SMOTHER, HL_CHIP, HL_GIVE_GO, HL_ADVANTAGE, HL_COUNTER,
    HL_FOULS, HL_RUN_CALL, HL_ORIENTED, HL_OFFSIDE, HL_FAKE_SHOT, HL_BICYCLE, HL_SCISSORS,
    HL_ADV_BACK, HL_DOGSO, HL_COUNT
} HighlightId;

void match_init(Match *m, const MatchSettings *s, const TeamSetup *home, const TeamSetup *away, unsigned int seed);
void match_update(Match *m, const InputState *in, float dt);
/* Seconde periode : changement de cote, engagement de l'autre equipe (aussi pour un match repris a la mi-temps). */
void match_begin_second_half(Match *m);
/* Deux joueurs humains : in commande m->human, in2 commande m->human2 (NULL = IA). */
void match_update2(Match *m, const InputState *in, const InputState *in2, float dt);
/* Donne un second joueur humain a l'equipe team (0 : duo avec le premier, 1 : face a face). */
void match_set_second_human(Match *m, int team);
/* Entrainement libre (6.0) : l'equipe 1 ne joue pas sauf son gardien, le chrono ne tourne pas. */
void match_set_training(Match *m);
/* Seance de tirs au but seule (6.0) : a appeler juste apres match_init. */
void match_begin_shootout(Match *m);

/* 0 ou 1 = vainqueur (tirs au but compris), -1 = match nul. */
int match_winner(const Match *m);
/* Remplacement : le joueur du poste slot sort, le remplacant bench_pos entre. Renvoie 1 si fait. */
int match_substitute(Match *m, int team, int slot, int bench_pos);
/* Joueur que L selectionnerait maintenant (indicateur au-dessus de lui), -1 si aucun. */
void match_keeper_colors(const Match *m, uint32_t out[2]);
int match_switch_candidate(const Match *m);
/* Note sur 10 d'un joueur de l'effectif (§3.3) ; 0 s'il n'a pas joue. */
float match_rating(const Match *m, int team, int squad_index);
/* Change la mentalite d'une equipe en cours de match (pause, carriere equipe). */
void match_set_mentality(Match *m, int team, int mentality);

#endif
