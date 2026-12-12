/*
 * Carrieres (§3.2 carriere equipe, §3.3 carriere joueur), version 3.
 *
 * Monde persistant : les 40 clubs de la base vivent toute la carriere, repartis en 5 divisions
 * de 8 (quartier -> commune -> region -> national -> elite africaine). Chaque saison :
 * championnat de 7 journees (2 montees, 2 descentes) et coupe a elimination directe de la division,
 * soit 10 semaines. Joueurs : age, potentiel, contrats, salaires, forme, fraicheur, moral,
 * blessures, suspensions, statistiques. Les clubs de l'IA vieillissent, recrutent et se vendent
 * des joueurs entre eux.
 *
 * Module sans dependance PSP : la structure Career est sauvegardee telle quelle
 * (types de taille fixe ; taille verifiee a la compilation dans career.c).
 * Code reparti en career.c (monde, saison, joueurs), career_market.c (transferts, finances,
 * club), career_story.c (messages, evenements, recompenses, defis, carriere joueur).
 */
#ifndef DEKI_CAREER_H
#define DEKI_CAREER_H

#include <stdint.h>
#include "data.h"

#define CAREER_VERSION 3          /* 3 : bloc ext (9.0), les sauvegardes 2 sont converties */
#define WORLD_CLUBS DB_CLUBS        /* 40 */
#define DIV_CLUBS 8
#define DIVISIONS TIER_COUNT        /* 5 */
#define RESERVE_SIZE 4              /* carriere equipe : reservistes (effectif total 12) */
#define FREE_AGENTS 8
#define PROSPECTS 3
#define YOUTH_INTAKE 2
#define INBOX_SIZE 20
#define MSG_LEN 72
#define HISTORY_MAX 24
#define SEASON_WEEKS 10
#define MAX_OFFERS 4
#define LEAGUE_ROUNDS (DIV_CLUBS - 1)
#define CUP_ROUNDS 3

typedef enum { CAREER_TEAM = 0, CAREER_PLAYER = 1 } CareerMode;
typedef enum { PHASE_SEASON = 0, PHASE_SEASON_END, PHASE_INTL, PHASE_SACKED, PHASE_RETIRED } CareerPhase;
typedef enum { COMP_LEAGUE = 0, COMP_CUP = 1, COMP_INTL = 2 } Competition;
typedef enum { TRAIN_BALANCED, TRAIN_ATTACK, TRAIN_DEFENSE, TRAIN_PHYSICAL, TRAIN_TECHNIQUE, TRAIN_COUNT } Training;
typedef enum { FAC_PITCH, FAC_TRAINING, FAC_ACADEMY, FAC_STANDS, FAC_COUNT } Facility;
typedef enum { STAFF_FITNESS, STAFF_SCOUT, STAFF_DOCTOR, STAFF_COUNT } Staff;
typedef enum { STATUS_SUB, STATUS_ROTATION, STATUS_STARTER, STATUS_KEY, STATUS_CAPTAIN, STATUS_COUNT } SquadStatus;
typedef enum { FORM_22, FORM_121, FORM_211, FORM_112, FORMATION_COUNT } Formation;
typedef enum { TAKER_PENALTY, TAKER_FREEKICK, TAKER_CORNER, TAKER_COUNT } TakerKind;
typedef enum {
    MSG_INFO, MSG_RESULT, MSG_TRANSFER, MSG_INJURY, MSG_OFFER, MSG_AWARD, MSG_PRESS, MSG_AGENT,
    MSG_BOARD, MSG_KIND_COUNT
} MessageKind;
typedef enum { OFFER_TRANSFER, OFFER_EXTENSION, OFFER_LOAN, OFFER_BID, OFFER_JOB } OfferKind;
typedef enum {
    OBJ_NONE, OBJ_GOALS, OBJ_ASSISTS, OBJ_RATING, OBJ_TACKLES, OBJ_PASSES, OBJ_SHOTS_ON, OBJ_SAVES, OBJ_WIN,
    OBJ_COUNT
} ObjectiveKind;
/* Traits speciaux de l'avatar : TRAIT_* (data.h), effets reels dans le moteur de match. */
#define TRAIT_COUNT 8
#define TRAIT_COST 8
/* Achats de la carriere joueur. */
enum { SHOP_BOOTS = 1 << 0, SHOP_COACH = 1 << 1, SHOP_PHYSIO = 1 << 2, SHOP_HOUSE = 1 << 3, SHOP_CAR = 1 << 4 };
#define SHOP_COUNT 5
#define ACHIEVEMENT_COUNT 24
#define DRILL_COUNT 3

/* Joueur dans la carriere (en parallele de PlayerData ; le potentiel est stocke dans PlayerData.pad). */
typedef struct {
    uint8_t contract;       /* saisons de contrat restantes (0 = fin de contrat cette saison) */
    uint8_t form;           /* 1..5 */
    uint8_t fitness;        /* fraicheur 0..100 */
    uint8_t morale;         /* 0..100 */
    uint8_t injury;         /* semaines d'absence */
    uint8_t suspension;     /* matchs de suspension */
    uint8_t yellows;        /* cartons accumules */
    uint8_t focus;          /* entrainement individuel : 0 aucun, 1 + attribut */
    uint16_t wage;          /* francs par semaine */
    uint8_t s_matches, s_goals, s_assists, s_motm;
    uint16_t s_rating;      /* somme des notes de la saison, en dixiemes */
    uint8_t s_cards, pad[3];
} PlayerCareer;             /* 20 octets */

typedef struct {
    uint8_t division;       /* 0..4 */
    uint8_t rival;          /* club rival (derby) */
    uint8_t reputation;     /* 0..100 */
    uint8_t played, won, drawn, lost, pts;
    uint8_t gf, ga;
    uint8_t cup_alive;
    uint8_t last_pos;       /* classement final de la saison precedente (1..8, 0 = aucun) */
    uint16_t form5;         /* 5 derniers resultats, 2 bits chacun (1 = V, 2 = N, 3 = D) */
    uint16_t pad;
    int32_t budget;         /* tresorerie des clubs de l'IA */
} ClubState;                /* 20 octets */

typedef struct {
    uint8_t week, season, kind, read;
    char text[MSG_LEN];
} Message;                  /* 76 octets */

typedef struct {
    uint8_t season, division, league_pos, cup;   /* cup : 0 quart, 1 demi, 2 finale perdue, 3 vainqueur */
    uint8_t club, goals, assists, matches;
    uint16_t rating_sum;
    uint8_t award;          /* bits : 1 meilleur joueur, 2 buteur, 4 revelation */
    uint8_t intl;           /* 1 = selectionne, 2 = vainqueur de la coupe des nations */
} SeasonRecord;             /* 12 octets */

typedef struct {
    uint8_t kind;           /* OfferKind */
    uint8_t club;           /* club concerne */
    uint8_t years;          /* duree proposee */
    uint8_t arg;            /* statut promis (joueur) ou index du joueur vise (offre recue) */
    int32_t wage;
    int32_t fee;
} Offer;                    /* 12 octets */

typedef struct {
    uint8_t opp, comp, gf, ga, pens, home, pad[2];   /* pens : 0, 1 gagnes, 2 perdus */
} MatchRecord;

/* 9.0 : carriere joueur approfondie (ajoute en fin de structure, sauvegarde version 3). */
typedef struct {
    uint8_t ambition, amb_target, amb_result, request_cd;   /* amb_result : 0 en cours, 1 reussie, 2 manquee */
    uint8_t bdo_rank, bdo_best, bdo_wins, transfer_wish;    /* classement du Ballon d'Or africain (0 = aucun) */
    uint8_t requests, pad[3];
} CareerExt;                /* 12 octets */

typedef struct {
    /* --- etat general --- */
    uint8_t mode, difficulty, phase, week;
    uint8_t season, club, avatar, captain;          /* club = index du club du joueur dans le monde */
    uint8_t takers[TAKER_COUNT];                    /* index dans l'effectif + 1 (0 = automatique) */
    uint8_t formation;
    uint8_t mentality;                              /* 0 defensif, 1 equilibre, 2 offensif */
    uint8_t training, intensity, scout_region;      /* intensite 0 legere, 1 normale, 2 intense */
    uint8_t facilities[FAC_COUNT];
    uint8_t staff[STAFF_COUNT];
    uint8_t president, objective, fans, cohesion;   /* objectif : place visee 1..8 */
    uint8_t coach, status, popularity, national;    /* carriere joueur */
    uint8_t intl_round, intl_alive, scout_weeks, prospect_count;
    uint8_t inbox_count, event_id, event_arg, offer_count;
    uint8_t history_count, drill_done, retired, shop;
    uint8_t traits, result_count, youth_count, cup_round;
    uint8_t obj_kind[2], obj_value[2];
    uint8_t sub_entry;                              /* l'avatar entre en jeu a la mi-temps ce match-ci */
    uint8_t legacy;                                 /* carriere convertie depuis la version 1 */
    uint8_t loan_from;                              /* carriere joueur : club preteur + 1 (0 = aucun) */
    uint8_t seasons_at_club;
    uint16_t xp, attr_points;
    uint16_t caps, intl_goals;
    uint16_t c_matches, c_goals, c_assists, c_motm;
    uint32_t c_rating_sum;
    uint16_t won_league, won_cup, won_intl, awards;
    uint16_t streak;                                /* serie : >0 victoires, codee 100 + defaites */
    uint16_t sacked;
    uint32_t achievements;
    uint32_t seed;
    int32_t money;                                  /* club (equipe) ou avatar (joueur) */
    int32_t wage;                                   /* carriere joueur : salaire de l'avatar */
    int32_t ledger_in[4];                           /* billetterie, sponsors, primes, ventes */
    int32_t ledger_out[3];                          /* salaires, achats, club (installations, staff) */
    int32_t counter_fee;                            /* contre-proposition en attente */
    uint16_t counter_code;
    uint8_t cup_teams[DIV_CLUBS];                   /* tableau de la coupe (index du monde) */
    uint8_t pad0[2];
    /* --- monde --- */
    ClubData clubs[WORLD_CLUBS];
    ClubState cs[WORLD_CLUBS];
    PlayerCareer pc[WORLD_CLUBS][SQUAD_SIZE];
    PlayerData reserve[RESERVE_SIZE];               /* name[0] == 0 : place libre */
    PlayerCareer reserve_pc[RESERVE_SIZE];
    PlayerData free_agents[FREE_AGENTS];
    PlayerCareer free_pc[FREE_AGENTS];
    PlayerData prospects[PROSPECTS];
    PlayerData youth[YOUTH_INTAKE];
    Offer offers[MAX_OFFERS];
    Message inbox[INBOX_SIZE];
    SeasonRecord history[HISTORY_MAX];
    MatchRecord results[SEASON_WEEKS];
    CareerExt ext;                                  /* 9.0 */
} Career;

/* Prochain match du club du joueur. */
typedef struct {
    int opp;                /* index du monde, ou -1 - n pour un adversaire de la coupe des nations */
    int comp;               /* Competition */
    int round;              /* journee (championnat) ou tour (coupe, coupe des nations) */
    int knockout, derby, home;
    int avatar_sub;         /* carriere joueur : l'avatar entre a la mi-temps */
    int avatar_out;         /* carriere joueur : avatar blesse ou suspendu (match simule) */
} Fixture;

/* Rapport d'un match du club du joueur (joue ou simule), indexe par place dans l'effectif. */
typedef struct {
    int gf, ga, winner, pens;          /* winner : 0 club du joueur, 1 adversaire, -1 nul */
    uint8_t played[SQUAD_SIZE];
    uint8_t goals[SQUAD_SIZE], assists[SQUAD_SIZE], cards[SQUAD_SIZE], red[SQUAD_SIZE];
    uint8_t tackles[SQUAD_SIZE], passes_ok[SQUAD_SIZE], shots_on[SQUAD_SIZE], saves[SQUAD_SIZE];
    float rating[SQUAD_SIZE];
    int motm;                          /* homme du match du club du joueur (place), -1 si aucun */
} MatchReport;

/* Faits d'un match simule (resume minute par minute). */
typedef struct { uint8_t minute, team, kind, slot; } SimEvent;   /* kind : 0 but, 1 carton, 2 blessure */
#define SIM_EVENTS 16

/* Ce qui s'est passe pendant la semaine (ecran d'apres-match). */
typedef struct {
    int xp_gain, points_gain;
    int obj_done[2];
    int coach_delta, president_delta;
    int injured[3], injured_weeks[3], n_injured;
    int new_messages;
    int promoted;          /* fin de saison declenchee */
} WeekSummary;

extern const char *const training_names[TRAIN_COUNT];
extern const char *const facility_names[FAC_COUNT];
extern const char *const staff_names[STAFF_COUNT];
extern const char *const status_names[STATUS_COUNT];
extern const char *const formation_names[FORMATION_COUNT];
extern const char *const mentality_names[3];
extern const char *const taker_names[TAKER_COUNT];
extern const char *const cup_names[DIVISIONS];
extern const char *const region_names[5];
extern const char *const trait_names[TRAIT_COUNT];
extern const char *const trait_desc[TRAIT_COUNT];
extern const char *const shop_names[SHOP_COUNT];
extern const char *const shop_desc[SHOP_COUNT];
extern const int shop_prices[SHOP_COUNT];
extern const char *const achievement_names[ACHIEVEMENT_COUNT];
extern const char *const drill_names[DRILL_COUNT];
extern const char *const drill_desc[DRILL_COUNT];
extern const char *const nation_names[8];

/* ---------- creation (career.c) ---------- */
void career_new_team(Career *c, const ClubData *club, int difficulty, uint32_t seed);
void career_new_player(Career *c, const PlayerData *avatar, int difficulty, uint32_t seed);
/* Carriere de la version 1 (sauvegardes 1.x / 2.x) convertie dans le monde persistant. */
typedef struct {
    int mode, tier, season, money, trophies, difficulty, avatar;
    uint32_t seed;
    int xp, attr_points, matches, goals, assists, rating_sum;
    ClubData club;
} CareerLegacy;
void career_from_legacy(Career *c, const CareerLegacy *l);
/* Fin de carriere joueur : l'ancien joueur devient entraineur de son dernier club. */
void career_become_manager(Career *c);

/* ---------- saison (career.c) ---------- */
int career_next_fixture(const Career *c, Fixture *f);
/* Club du joueur pret pour un match : blesses et suspendus ecartes, forme et moral appliques.
 * map[k] = place d'origine du joueur k de out ; avail[k] = 0 si le joueur ne peut pas jouer. */
void career_match_club(const Career *c, int world, ClubData *out, uint8_t map[SQUAD_SIZE], uint8_t avail[SQUAD_SIZE]);
/* Club adverse de la coupe des nations (n = 0..2) ou selection du joueur (n = -1). */
void career_national_club(const Career *c, int n, ClubData *out);
/* Enregistre le match de la semaine (joue ou simule), simule le reste du monde, avance d'une semaine. */
void career_play_week(Career *c, const MatchReport *r, WeekSummary *ws);
/* Simule le match du club du joueur. */
void career_simulate_match(Career *c, MatchReport *r, SimEvent *ev, int *nev);
/* Simulation rapide entre deux clubs du monde (avec avantage du terrain pour a). */
void career_simulate(uint32_t *seed, const ClubData *a, const ClubData *b, int *ga, int *gb);
/* Passe a la saison suivante (apres l'ecran de fin de saison et la coupe des nations). */
void career_new_season(Career *c);
/* Classement d'une division : index du monde, du premier au dernier. */
void career_division_table(const Career *c, int division, int order[DIV_CLUBS]);
int career_league_position(const Career *c, int world);
/* Meilleurs buteurs d'une division : codes club * 8 + place, renvoie le nombre. */
int career_top_scorers(const Career *c, int division, uint16_t out[], int max);
int career_club_overall(const Career *c, int world);

/* ---------- joueurs (career.c) ---------- */
PlayerData *career_player(Career *c, int code);              /* code : club*8 + place, 320+ reserve, 330+ libres */
PlayerCareer *career_pcareer(Career *c, int code);
const PlayerData *career_player_c(const Career *c, int code);
const PlayerCareer *career_pcareer_c(const Career *c, int code);
int career_potential(const PlayerData *p);
int career_player_value(const Career *c, int code);
int career_wage_for(const PlayerData *p, int division);
float career_avg_rating(const PlayerCareer *pc);
int career_squad_code(const Career *c, int slot);           /* place 0..11 du club du joueur -> code */
int career_slot_available(const Career *c, int slot);
#define CODE_RESERVE (WORLD_CLUBS * SQUAD_SIZE)
#define CODE_FREE (CODE_RESERVE + RESERVE_SIZE)
/* Echange deux places de l'effectif (0..7 effectif, 8..11 reserve). */
int career_swap_slots(Career *c, int a, int b);

/* ---------- carriere joueur (career_story.c) ---------- */
int career_attr_cap(const Career *c, int attr);
int career_spend_point(Career *c, int attr);
int career_buy_trait(Career *c, int trait_index);
int career_buy_shop(Career *c, int item);
/* Atelier d'entrainement joue : score = buts, pourcentage de possession ou buts encaisses. */
int career_drill_result(Career *c, int drill, int score, char *out, int n);
int career_drill_success(int drill, int score);
const char *career_objective_text(int kind, int value, char *buf, int n);
int career_can_retire(const Career *c);
void career_retire(Career *c);
int career_legend_score(const Career *c);
const char *career_legend_title(const Career *c);
SquadStatus career_status_of(int coach);

/* ---------- transferts, club, finances (career_market.c) ---------- */
int career_window_open(const Career *c);
/* Recherche : pos = -1 tous les postes ; renvoie le nombre de codes ecrits (tries par note). */
int career_market_search(const Career *c, int pos, uint16_t out[], int max);
typedef enum { DEAL_ACCEPTED, DEAL_COUNTER, DEAL_REFUSED_CLUB, DEAL_REFUSED_PLAYER, DEAL_NO_MONEY, DEAL_CLOSED,
               DEAL_INVALID } DealResult;
/* Offre pour le joueur code ; out_slot = joueur cede en echange (0..11). */
DealResult career_make_offer(Career *c, int code, int32_t fee, int out_slot);
int career_asking_price(const Career *c, int code);
/* Offres recues / contrats : accepter ou refuser l'offre i. */
int career_accept_offer(Career *c, int i);
void career_decline_offer(Career *c, int i);
int career_extend_contract(Career *c, int slot);        /* prolongation d'un joueur (equipe) */
int career_extension_cost(const Career *c, int slot);
int career_release(Career *c, int slot);                 /* reserviste libere */
int career_upgrade_facility(Career *c, int f);
int career_facility_cost(const Career *c, int f);
int career_upgrade_staff(Career *c, int s);
int career_staff_cost(const Career *c, int s);           /* cout d'embauche du niveau suivant */
int career_weekly_wages(const Career *c);
void career_send_scout(Career *c, int region);
int career_sign_prospect(Career *c, int i, int slot);    /* place de reserve 8..11 */
int career_sign_youth(Career *c, int i, int slot);
int career_prospect_price(const PlayerData *p);
/* Potentiel estime d'un prospect selon le niveau du recruteur. */
void career_potential_range(const Career *c, const PlayerData *p, int *lo, int *hi);
void career_market_new_season(Career *c);                 /* transferts de l'IA, agents libres, jeunes */
void career_market_week(Career *c);                       /* offres recues, recruteur */
void career_finance_week(Career *c, int home_match);
void career_finance_season(Career *c, int league_pos, int cup_result);
const char *career_objective(const Career *c);

/* ---------- messages, evenements, recompenses (career_story.c) ---------- */
void career_message(Career *c, int kind, const char *fmt, ...);
int career_unread(const Career *c);
const Message *career_inbox_at(const Career *c, int i);  /* 0 = le plus recent */
void career_inbox_read(Career *c, int i);
#define EVENT_CHOICES 3
typedef struct { const char *title, *text; const char *choices[EVENT_CHOICES]; int n_choices; } EventView;
int career_event_view(const Career *c, EventView *v);
void career_event_choose(Career *c, int choice);
void career_story_week(Career *c, const MatchReport *r, const Fixture *f);
void career_story_season(Career *c);
void career_check_achievements(Career *c);
int career_achievement_done(const Career *c, int i);
void career_player_objectives(Career *c);
/* Recompenses de la division du joueur en fin de saison : codes joueurs (-1 si aucun). */
void career_awards(const Career *c, int division, int *best, int *scorer, int *young);

/* ---------- carriere manager approfondie (career_manager.c, 9.0) ---------- */
typedef enum { TALK_NONE, TALK_CALM, TALK_DEMAND, TALK_NOPRESSURE, TALK_FIRE, TALK_COUNT } TeamTalk;
extern const char *const talk_names[TALK_COUNT];
extern const char *const talk_desc[TALK_COUNT];
extern const char *const mood_names[4];
/* Causerie d'avant-match : son effet (-1..+2 points sur les attributs du match) depend du contexte (favori,
 * outsider, derby, moral, serie) et s'use si on la repete. */
void career_set_talk(Career *c, const Fixture *f, int talk);
int career_talk(const Career *c);
int career_talk_effect(const Career *c, const char **reaction);
/* Lecture tactique : +1 si le style a contre le style b, -1 s'il est contre. */
int career_style_matchup(int a, int b);
int career_counter_style(int theirs);
typedef struct {
    int valid, my_ov, opp_ov, my_style, opp_style, matchup, counter;
    int form_pts, form_n, opp_missing;
    char key_name[NAME_LEN];
    int key_ov, key_pos;
    int strength, weakness;            /* 0 attaque, 1 milieu, 2 defense */
    char advice[96];
} ScoutReport;
void career_scout_report(const Career *c, const Fixture *f, ScoutReport *r);
/* Vestiaire : humeur 0 epanoui .. 3 veut partir ; demande de transfert ; promesse de temps de jeu. */
int career_player_mood(const Career *c, int slot);
int career_transfer_requested(const Career *c, int slot);
void career_promise_time(Career *c, int slot);
void career_staff_report(Career *c, const int grew[SQUAD_SIZE + RESERVE_SIZE], const int grew_attr[SQUAD_SIZE + RESERVE_SIZE]);
void career_manager_week(Career *c, const MatchReport *r, const Fixture *f);

/* ---------- carriere joueur approfondie (career_manager.c, 9.0) ---------- */
typedef enum { AMB_NONE, AMB_STARTER, AMB_GOALS, AMB_RATING, AMB_TROPHY, AMB_NATIONAL, AMB_BDO, AMB_COUNT } Ambition;
extern const char *const ambition_names[AMB_COUNT];
/* Ambition de la saison : a choisir avant la 3e semaine ; recompense ou deception en fin de saison. */
int career_ambition_open(const Career *c);
int career_ambition_allowed(const Career *c, int amb);
int career_set_ambition(Career *c, int amb);
int career_ambition_target(const Career *c, int amb);
const char *career_ambition_text(const Career *c, int amb, char *buf, int n);   /* objectif et progression */
/* Demandes au coach : 0 plus de temps de jeu, 1 augmentation, 2 transfert. Renvoie 1 accepte, 0 refuse,
 * -1 trop tot (une demande toutes les 3 semaines). Le texte de la reponse est ecrit dans out. */
#define REQUEST_COUNT 3
extern const char *const request_names[REQUEST_COUNT];
int career_request(Career *c, int kind, char *out, int n);
/* Ballon d'Or africain : rang de l'avatar parmi tous les joueurs du monde (1 = premier), meneur (code). */
int career_bdo_rank(const Career *c, int *leader_code, int *total);
void career_player_week(Career *c, const MatchReport *r);
int career_rival(const Career *c);                         /* carriere joueur : concurrent au poste (place) ou -1 */
int career_rival_duel(const Career *c);                    /* -9..9 : avantage de l'avatar dans le duel */
void career_rival_reset(Career *c);
void career_player_season(Career *c);

/* ---------- conference de presse d'apres-match (career_manager.c, 9.1) ---------- */
/* Trois tons : 0 humble (collectif), 1 ambitieux (confiant), 2 exigeant (critique). Effets en mode
 * manager sur le moral du groupe, la confiance du president et les supporters ; en carriere joueur sur la
 * confiance de l'entraineur, la popularite et le moral. Repeter le meme ton use son effet ; une promesse de
 * victoire (apres un nul) est jugee au match suivant. */
#define PRESS_TONES 3
extern const char *const press_tone_names[PRESS_TONES];
typedef struct {
    int topic;
    char question[96];
    char note[96];              /* promesse jugee, ou vide */
    const char *answers[PRESS_TONES];
} PressConf;
/* ---------- causerie de mi-temps (career_manager.c, 10.0) ---------- */
#define HT_TALK_COUNT 4
extern const char *const ht_talk_names[HT_TALK_COUNT];
extern const char *const ht_talk_desc[HT_TALK_COUNT];
/* Effet (-1..+2 points, multiplie par 2 sur les attributs de la seconde periode) selon l'ecart au score
 * (diff = buts pour - buts contre), le moral du groupe et la causerie d'avant-match ; reaction du groupe. */
int career_halftime_effect(const Career *c, int diff, int talk, const char **reaction);
/* Carriere joueur : mot du coach a la mi-temps selon la note en direct de l'avatar. */
const char *career_halftime_coach(float rating, int played);

int career_press_begin(Career *c, const MatchReport *r, const Fixture *f, const char *opp_name, PressConf *pc);
void career_press_answer(Career *c, const PressConf *pc, int tone, char *out, int n);

#endif
