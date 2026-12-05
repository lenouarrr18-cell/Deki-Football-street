#ifndef DEKI_INPUT_H
#define DEKI_INPUT_H

/* Etat des commandes, independant du materiel : les boutons physiques sont traduits
 * en actions selon le prereglage choisi dans les options (§6.4). */
typedef struct {
    float move_x, move_z;   /* direction souhaitee, longueur 0..1, relative a la camera */
    int sprint;             /* maintenu */
    int pass;               /* appui (front montant) */
    int shoot;              /* appui */
    int shoot_held;         /* bouton de tir maintenu (jauge de puissance) */
    int pass_held;          /* bouton de passe maintenu (sans ballon : defense placee) */
    int lob_held;           /* bouton de passe en profondeur maintenu (sans ballon : pressing d'un coequipier) */
    int switch_held;        /* L maintenu (avec le ballon : modificateur, tir pique / une-deux) */
    int lob;                /* appui : passe en profondeur (R + : lobee) */
    int skill;              /* appui : geste technique */
    int switch_player;      /* appui */
    int start;              /* appui */
    int select;             /* appui */
    /* navigation dans les menus (front montant, croix ou stick) */
    int up, down, left, right;
    int confirm;            /* X */
    int back;               /* Rond */
    int square, triangle;   /* boutons bruts pour les menus (clavier virtuel) */
    /* etat brut de la manette (4.0) : partage de la console a deux joueurs (coop.c) */
    unsigned int pad;       /* PAD_* maintenus */
    float stick_x, stick_z; /* stick analogique, zone morte appliquee */
} InputState;

enum {
    PAD_UP = 1, PAD_DOWN = 2, PAD_LEFT = 4, PAD_RIGHT = 8,
    PAD_CROSS = 16, PAD_CIRCLE = 32, PAD_SQUARE = 64, PAD_TRIANGLE = 128,
    PAD_L = 256, PAD_R = 512, PAD_START = 1024, PAD_SELECT = 2048
};

void input_init(void);
/* 0 = prereglage A, 1 = prereglage B (voir ui : ecran Commandes). */
void input_set_preset(int preset);
void input_poll(InputState *out);

#endif
