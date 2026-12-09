/*
 * Etat partage entre les modules d'interface :
 *   ui.c        menus, exhibition, options, match, pause, remplacements, resultat, tutoriel
 *   ui_career*.c carrieres equipe et joueur (voir ui_career_internal.h)
 *   ui_editor.c editeurs de clubs et de joueurs, clavier virtuel
 */
#ifndef DEKI_UI_INTERNAL_H
#define DEKI_UI_INTERNAL_H

#include "ui.h"
#include "match.h"
#include "career.h"
#include "render.h"
#include "save.h"
#include "synth.h"
#include "lang.h"

typedef enum {
    SCREEN_MAIN, SCREEN_EXHIBITION, SCREEN_OPTIONS, SCREEN_CONTROLS, SCREEN_CREDITS,
    SCREEN_MATCH, SCREEN_PAUSE, SCREEN_SUBS, SCREEN_RESULT,
    /* ecrans de carriere : contigus, de SCREEN_CAREER_MENU a SCREEN_CAREER_LEGEND */
    SCREEN_CAREER_MENU, SCREEN_CAREER_PICK, SCREEN_CAREER_HUB, SCREEN_CAREER_PREMATCH, SCREEN_CAREER_POSTMATCH,
    SCREEN_CAREER_TABLE, SCREEN_CAREER_SQUAD, SCREEN_CAREER_TACTICS, SCREEN_CAREER_MARKET, SCREEN_CAREER_OFFERS,
    SCREEN_CAREER_CLUB, SCREEN_CAREER_SCOUT, SCREEN_CAREER_TRAINING, SCREEN_CAREER_PROGRESS, SCREEN_CAREER_SHOP,
    SCREEN_CAREER_INBOX, SCREEN_CAREER_EVENT, SCREEN_CAREER_SEASON_END, SCREEN_CAREER_HISTORY, SCREEN_CAREER_TROPHY,
    SCREEN_CAREER_AMBITION, SCREEN_CAREER_PRESS, SCREEN_CAREER_LEGEND,
    SCREEN_EDITOR_MENU, SCREEN_EDIT_CLUB, SCREEN_EDIT_SQUAD, SCREEN_EDIT_PLAYER, SCREEN_KEYBOARD,
    /* modes de jeu 4.0 : contigus, de SCREEN_MODES a SCREEN_MODES_TROPHY */
    SCREEN_MODES, SCREEN_MODE_SETUP, SCREEN_NET_LOBBY, SCREEN_TOURNEY, SCREEN_KOTH, SCREEN_CHALLENGES,
    SCREEN_DIVISIONS, SCREEN_CUP, SCREEN_RECORDS, SCREEN_MODES_TROPHY
} Screen;

typedef enum { CTX_EXHIBITION, CTX_CAREER, CTX_TUTORIAL, CTX_MODE } MatchContext;

/* Entrees du menu principal (tuiles de ui_home.c). */
enum { MAIN_EXHIBITION, MAIN_MODES, MAIN_TEAM_CAREER, MAIN_PLAYER_CAREER, MAIN_TUTORIAL, MAIN_EDITOR, MAIN_OPTIONS,
       MAIN_CONTROLS, MAIN_CREDITS, MAIN_COUNT };

#define WHITE   RGBA(255, 255, 255, 255)
#define GREY    RGBA(190, 190, 190, 255)
#define DIM     RGBA(130, 130, 130, 255)
#define ACCENT  RGBA(255, 200, 40, 255)
#define GOOD    RGBA(90, 230, 110, 255)
#define BAD     RGBA(240, 80, 60, 255)
#define PANEL   RGBA(0, 0, 0, 160)
#define HILITE  RGBA(255, 200, 40, 70)
#define NAVY_T  RGBA(22, 36, 70, 232)    /* haut des fenetres */
#define NAVY_B  RGBA(6, 10, 24, 242)     /* bas des fenetres */
#define TEAL    RGBA(0, 214, 182, 255)   /* couleur secondaire */

extern Screen screen;
extern int cursor;
extern Options options;
extern Match game;
extern MatchContext match_ctx;
extern ClubData db[DB_CLUBS];
extern CustomClubs custom;
extern unsigned int seed_counter;

/* outils communs (ui.c) */
void go(Screen s);
void sfx(SfxId id);
void toast(const char *text);
int menu_move(const InputState *in, int count);
int wrap(int v, int n);
int clampi(int v, int lo, int hi);
void persist_options(void);
void draw_backdrop(float dt);
void draw_panel(int x, int y, int w, int h);
/* style : degrades, bandeaux inclines */
unsigned int ui_alpha(unsigned int c, int a);
unsigned int ui_shade(unsigned int c, int add);
void ui_grad(int x, int y, int w, int h, unsigned int top, unsigned int bottom);
/* Courbe des temps forts du match (10.0) : barres au-dessus pour l'equipe 0, en dessous pour l'equipe 1,
 * buts marques ; upto = part du temps reglementaire a dessiner (0,5 a la mi-temps). */
void ui_momentum(const Match *m, int x, int y, int w, int h, float upto);
void ui_hgrad(int x, int y, int w, int h, unsigned int left, unsigned int right);
void ui_slant(int x, int y, int w, int h, int skew, unsigned int top, unsigned int bottom);
void draw_window(int x, int y, int w, int h, const char *title);
void draw_screen_title(const char *title, const char *sub);
void draw_select(int x, int y, int w, int h);
void draw_heading(int y, const char *text);
void draw_menu_list(const char *const *items, int count, int y, int width, int spacing);
void draw_bar(int x, int y, int w, int h, float frac, unsigned int color);
void draw_row(int y, int sel, const char *label, const char *value, int x0, int x1);
void draw_help(const char *text);
/* -1 = equipe generique, 0..39 = base, 40.. = clubs crees */
const ClubData *club_by_index(int idx);
int club_index_count(void);
void start_game(const MatchSettings *s, const TeamSetup *home, const TeamSetup *away, MatchContext ctx);
/* seed 0 : graine tiree comme start_game ; sinon graine imposee (match ad hoc : la meme sur les deux PSP) */
void start_game_seeded(const MatchSettings *s, const TeamSetup *home, const TeamSetup *away, MatchContext ctx, uint32_t seed);

/* menu principal (ui_home.c) */
void home_navigate(const InputState *in);
void home_draw(float dt, const char *const *titles);
void home_reset_anim(void);
/* Boutons des actions selon le prereglage (ecran Commandes, rappels, tutoriel). */
enum { BTN_SHOOT, BTN_PASS, BTN_THROUGH, BTN_CROSS, BTN_SKILL, BTN_FLICK, BTN_TACKLE, BTN_SLIDE, BTN_PRESS,
       BTN_TEAM_PRESS, BTN_RUSH, BTN_CANCEL, BTN_LOFTED, BTN_COUNT };
const char *btn_name(int action);                     /* rejoue l'entree animee des tuiles */

/* carrieres (ui_career.c) */
void career_open(int mode);
void career_update(const InputState *in, float dt);
void career_draw(float dt);
void career_match_finished(void);
void career_forfeit(void);
/* Ecran de resultat valide : apres-match, ou retour a l'entrainement apres un atelier. */
void career_after_result(void);
int career_is_player_mode(void);
/* Match de carriere joue : atelier d'entrainement (pas de note ni de tactique) */
int career_in_drill(void);
/* Mi-temps d'un match de carriere (10.0) : 0 rien, 1 causerie (manager), 2 mot du coach (joueur). */
int career_ht_mode(void);
void career_ht_reset(void);
int career_ht_update(const InputState *in);   /* 1 : termine, la seconde periode peut reprendre */
void career_ht_draw(int x, int y, int w, int h);
/* Carriere equipe : mentalite / style du club applique en match (pause > Tactique). */
void career_tactics_changed(int mentality, int style);

/* Statistiques comparees : possession (%), tirs, cadres, passes, tacles, interceptions, arrets, cartons. */
void ui_team_stats(const Match *m, unsigned v[2][8]);

/* modes de jeu 4.0 (ui_modes.c) */
int modes_net_active(void);                     /* 1 pendant un match ad hoc : ni tele, ni ralenti, ni pause */
void modes_open(void);
void modes_update(const InputState *in, float dt);
void modes_draw(float dt);
int modes_match_input(const InputState *in);    /* Start pendant un match ad hoc ; 1 si le match a ete quitte */
void modes_match_update(const InputState *in, float dt);
void modes_draw_hud(void);
void modes_match_finished(void);
/* Statistiques globales et succes apres un match contre l'IA (exhibition et modes, 7.0). */
void records_match_end(int count_stats);
/* Chant de tribune selon le score et le chrono (7.0). */
SfxId crowd_chant_choice(const Match *m, int after_goal, unsigned int salt);
void modes_after_result(void);
void modes_quit_match(void);
const char *modes_result_title(int winner);     /* NULL : titre habituel */
const char *modes_result_note(void);
int modes_can_replay(void);
void modes_replay(void);

/* presentation tele (ui_tv.c) */
void tv_match_start(MatchContext ctx);          /* appele par start_game : avant-match au premier tour */
void tv_cancel_intro(void);                      /* entrainement, tirs au but : pas d'avant-match */
void tv_set_title(const char *title);           /* titre de l'avant-match (competition, journee) */
const char *tv_title(void);
float ui_screen_age(void);                     /* temps depuis l'ouverture de l'ecran (animations) */
int tv_update(const InputState *in, float dt);  /* 1 tant qu'une sequence occupe l'ecran du match */
int tv_active(void);
void tv_draw(float dt);
void tv_draw_hud(void);                         /* bandeau de but (dans le HUD du match) */
void tv_halftime_check(const Match *m);         /* apres chaque mise a jour du match */
int tv_fulltime_pending(void);                  /* 1 : sequence de fin lancee, finish_match plus tard */
void tv_goal_scored(const Match *m);
/* Ceremonie du trophee (kind : 1 coupe, 2 bouclier) ; done est appele quand le joueur continue. */
void tv_trophy_open(const ClubData *club, int kind, const char *head, const char *sub, void (*done)(void));
void tv_trophy_update(const InputState *in, float dt);
void tv_trophy_draw(float dt);

/* editeurs (ui_editor.c) */
void editor_open(void);
/* Creation de l'avatar de la carriere joueur ; done est appele a la validation. */
void editor_open_avatar(void (*done)(const PlayerData *p), void (*cancel)(void));
void editor_update(const InputState *in, float dt);
void editor_draw(float dt);

#endif
