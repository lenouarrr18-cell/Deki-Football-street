#ifndef DEKI_SAVE_H
#define DEKI_SAVE_H

#include "savefmt.h"

typedef enum { SAVE_OK = 0, SAVE_NONE, SAVE_INVALID, SAVE_WRITE_ERROR } SaveResult;

/* Chaque fichier est ecrit sans jamais detruire la derniere sauvegarde valide (§11.2) :
 * ecriture de NOM.TMP, relecture de verification, ancienne version gardee dans NOM.BAK. */

/* Charge les options ; en cas d'absence ou de fichier invalide, o recoit les valeurs par defaut. */
SaveResult save_load_options(Options *o);
SaveResult save_write_options(const Options *o);

SaveResult save_load_clubs(CustomClubs *c);
SaveResult save_write_clubs(const CustomClubs *c);

/* slot 0..2 = carriere equipe, 3..5 = carriere joueur (CAREER_SLOTS par mode).
 * Le premier emplacement de chaque mode reprend une carriere de l'ancienne version s'il est vide. */
SaveResult save_load_career(int slot, Career *c);
SaveResult save_write_career(int slot, const Career *c);
void save_delete_career(int slot);

#endif
