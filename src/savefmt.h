/*
 * Format de sauvegarde des options (§11) : en-tete, version, somme de controle CRC32.
 * Module sans dependance PSP (teste sur PC). L'ecriture sur carte memoire est dans save.c.
 */
#ifndef DEKI_SAVEFMT_H
#define DEKI_SAVEFMT_H

#include "match.h"

#define OPTIONS_VERSION 1
#define OPTIONS_MAX_BYTES 64

typedef struct {
    MatchSettings exhibition;   /* derniers reglages de match exhibition */
    int vol_master, vol_music, vol_sfx;   /* 0..10 (§9.3) */
    int show_fps;
} Options;

void options_default(Options *o);
/* Ecrit les options dans buf ; renvoie le nombre d'octets, 0 si buf est trop petit. */
int options_serialize(const Options *o, unsigned char *buf, int cap);
/* Lit et valide ; renvoie 1 si le fichier est valide (valeurs hors limites corrigees), 0 sinon. */
int options_deserialize(Options *o, const unsigned char *buf, int len);

unsigned int crc32_bytes(const unsigned char *data, int len);

#endif
