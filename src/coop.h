/*
 * Deux joueurs sur une seule PSP (4.0).
 * Joueur 1 (main gauche) : stick ou croix pour courir, L = action.
 * Joueur 2 (main droite) : Triangle/Croix/Carre/Rond = haut/bas/gauche/droite, R = action.
 * Action contextuelle : avec le ballon, appui bref = passe, appui long = tir charge (relacher pour frapper) ;
 * sans le ballon, appui = tacle, maintien = defense placee. Sprint : stick pousse a fond, ou meme
 * direction maintenue. Le changement de joueur est automatique.
 * Module sans API PSP, teste sur PC.
 */
#ifndef DEKI_COOP_H
#define DEKI_COOP_H

#include "input.h"

#define COOP_TAP      0.22f   /* au-dela : la passe devient un tir charge */
#define COOP_RUN_TIME 0.55f   /* meme direction maintenue : sprint */

typedef struct {
    unsigned int prev;
    float hold[2];
    int charging[2];
    float run[2];
    int last_dir[2];
} CoopPad;

void coop_reset(CoopPad *c);
/* raw : etat lu par input_poll (champs pad, stick_x/z et navigation) ;
 * ball1/ball2 : l'equipe du joueur 1 / 2 a le ballon. */
void coop_split(CoopPad *c, const InputState *raw, int ball1, int ball2, float dt, InputState *p1, InputState *p2);

#endif
