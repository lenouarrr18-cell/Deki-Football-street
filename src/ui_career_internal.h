/*
 * Etat partage des ecrans de carriere :
 *   ui_career.c        emplacements, creation, tableau de bord, avant / apres match, classements,
 *                      messages, evenements, fin de saison, palmares, retraite, lancement des matchs
 *   ui_career_team.c   effectif, tactique, transferts, offres, club, recrutement, entrainement
 *   ui_career_player.c progression, traits, boutique, ateliers d'entrainement
 */
#ifndef DEKI_UI_CAREER_INTERNAL_H
#define DEKI_UI_CAREER_INTERNAL_H

#include "ui_internal.h"

extern Career career;
extern int sub_cursor;          /* curseur secondaire (listes a deux niveaux) */
extern int list_scroll;         /* premier element visible des listes longues */

void csave(void);
/* Message court affiche en bas de l'ecran (copie dans un tampon statique). */
void ctoast(const char *fmt, ...);
int cplayer_mode(void);
const ClubData *uclub(void);
int udiv(void);
const char *money_str(int32_t v, char *buf, int n);
void back_to_hub(void);
int career_hub_count(void);   /* entrees du tableau de bord (tests) */

/* Liste verticale a gauche ; renvoie la hauteur utilisee. */
/* Texte formate a gauche (textf) ou aligne a droite sur xr (textr) : colonnes avec la police proportionnelle. */
void textf(int x, int y, unsigned col, const char *fmt, ...);
void textr(int xr, int y, unsigned col, const char *fmt, ...);
void draw_side_list(const char *const *items, int count, int x, int y, int w, int spacing, int sel);
/* Liste defilante : ajuste list_scroll pour garder sel visible. */
void scroll_fit(int sel, int count, int visible);
void draw_player_card(const PlayerData *p, const PlayerCareer *pc, int x, int y, int show_caps);
void draw_form5(int x, int y, uint16_t form5);
void draw_club_badge(const ClubData *c, int x, int y, int size);

/* ecrans de la carriere equipe (ui_career_team.c) */
void squad_update(const InputState *in);     void squad_draw(void);
void tactics_update(const InputState *in);   void tactics_draw(void);
void market_open(void);
void market_update(const InputState *in);    void market_draw(void);
void offers_update(const InputState *in);    void offers_draw(void);
void club_update(const InputState *in);      void club_draw(void);
void scout_update(const InputState *in);     void scout_draw(void);
void training_update(const InputState *in);  void training_draw(void);

/* ecrans de la carriere joueur (ui_career_player.c) */
void progress_update(const InputState *in);  void progress_draw(void);
void shop_update(const InputState *in);      void shop_draw(void);
void drills_update(const InputState *in);    void drills_draw(void);
void ambition_update(const InputState *in);  void ambition_draw(void);   /* 9.0 */
/* Atelier joue : lance le petit match ; drill_finished() est appele a la fin. */
void drill_start(int drill);
extern int drill_active;
void drill_finished(void);

#endif
