#ifndef DEKI_SAVE_H
#define DEKI_SAVE_H

#include "savefmt.h"

typedef enum { SAVE_OK = 0, SAVE_NONE, SAVE_INVALID, SAVE_WRITE_ERROR } SaveResult;

/* Charge les options ; en cas d'absence ou de fichier invalide, o recoit les valeurs par defaut. */
SaveResult save_load_options(Options *o);
/* Ecrit sans jamais detruire la derniere sauvegarde valide (§11.2). */
SaveResult save_write_options(const Options *o);

#endif
