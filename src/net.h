/*
 * Match en reseau ad hoc entre deux PSP (4.0) : lockstep deterministe.
 * Les deux consoles simulent le meme match (meme graine, memes reglages, memes clubs) et n'echangent
 * que les commandes, avec quelques images d'avance (NET_DELAY) et une redondance qui absorbe les
 * paquets perdus. Une somme de controle de l'etat est comparee regulierement (desynchronisation).
 * Ce module ne depend d'aucune API PSP : le transport est fourni (net_psp.c sur PSP, boucle locale
 * dans les tests).
 */
#ifndef DEKI_NET_H
#define DEKI_NET_H

#include <stdint.h>
#include "input.h"
#include "match.h"

#define NET_DELAY   4       /* images d'avance des commandes locales */
#define NET_WINDOW  64      /* tampon circulaire (images) */
#define NET_REDUND  8       /* commandes repetees dans chaque paquet */
#define NET_MAX_PACKET 512

typedef struct {
    /* envoie un datagramme ; 0 si envoye */
    int (*send)(void *ctx, const void *data, int len);
    /* recoit un datagramme sans bloquer ; longueur, 0 si rien */
    int (*recv)(void *ctx, void *data, int max);
    void *ctx;
} NetTransport;

/* Commande compacte d'une image (4 octets). */
typedef struct {
    int8_t mx, mz;
    uint16_t bits;
} NetInput;

void net_pack(const InputState *in, NetInput *out);
void net_unpack(const NetInput *n, InputState *out);

/* Poignee de main : l'hote envoie reglages, graine et son club, l'invite repond avec le sien. */
typedef struct {
    MatchSettings settings;
    uint32_t seed;
    int32_t has_club;
    ClubData club;
} NetHello;

enum { NETS_IDLE, NETS_HELLO, NETS_PLAYING, NETS_DESYNC, NETS_LOST };

typedef struct {
    NetTransport t;
    int host;                   /* 1 : hote (equipe 0), 0 : invite (equipe 1) */
    int state;
    /* poignee de main */
    NetHello mine, theirs;
    int got_hello, got_ack;
    float resend;
    /* lockstep */
    uint32_t frame;             /* prochaine image a simuler */
    uint32_t local_next;        /* prochaine image dont la commande locale est a fournir */
    NetInput local[NET_WINDOW], remote[NET_WINDOW];
    uint32_t remote_tag[NET_WINDOW];
    uint32_t sum_frame, sum_local, sum_remote_frame, sum_remote;
    float silence;              /* secondes sans paquet */
    float stall;                /* secondes passees a attendre l'autre console */
} NetSession;

void net_begin(NetSession *s, const NetTransport *t, int host, const NetHello *mine);
/* A appeler a chaque image : poignee de main, reception. dt en secondes. */
void net_service(NetSession *s, float dt);
/* Poignee de main terminee : les deux consoles ont l'autre NetHello. */
int net_ready(const NetSession *s);
/* Donne la commande locale (une par image simulee au plus) puis, si les commandes des deux joueurs
 * pour la prochaine image sont connues, remplit home/away (equipe 0 / 1) et renvoie 1. */
int net_step(NetSession *s, const InputState *local, InputState *home, InputState *away);
/* Somme de controle de l'etat du match (a donner apres chaque image simulee). */
uint32_t net_match_checksum(const Match *m);
void net_report_checksum(NetSession *s, uint32_t frame, uint32_t sum);
void net_quit(NetSession *s);

#endif
