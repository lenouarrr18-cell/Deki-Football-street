#ifndef DEKI_INPUT_H
#define DEKI_INPUT_H

/* Etat des commandes, independant du materiel (pour permettre le remappage plus tard, §6.4). */
typedef struct {
    float move_x, move_z;   /* direction souhaitee, longueur 0..1, relative a la camera */
    int sprint;             /* maintenu */
    int pass;               /* appui (front montant) */
    int shoot;              /* appui */
    int lob;                /* appui */
    int skill;              /* appui : geste technique */
    int switch_player;      /* appui */
    int start;              /* appui */
    int select;             /* appui */
    /* navigation dans les menus (front montant, croix ou stick) */
    int up, down, left, right;
    int confirm;            /* X */
    int back;               /* Rond */
} InputState;

void input_init(void);
void input_poll(InputState *out);

#endif
