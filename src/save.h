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

/* slot 0 = carriere equipe, 1 = carriere joueur */
SaveResult save_load_career(int slot, Career *c);
SaveResult save_write_career(int slot, const Career *c);
void save_delete_career(int slot);

#endif
