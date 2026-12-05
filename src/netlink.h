/*
 * Liaison ad hoc entre deux PSP (Wi-Fi local, aussi emule par PPSSPP).
 * net_psp.c : implementation PSP (sceNetAdhocctl + PDP) ;
 * net_loop.c : implementation PC (aucune liaison) et boucle locale en memoire pour les tests.
 */
#ifndef DEKI_NETLINK_H
#define DEKI_NETLINK_H

#include "net.h"

enum { NL_OFF, NL_CONNECTING, NL_SEARCHING, NL_CONNECTED, NL_ERROR };

int netlink_start(void);            /* 0 si la connexion au groupe a commence */
int netlink_poll(void);             /* NL_* */
const NetTransport *netlink_transport(void);
void netlink_stop(void);

/* Boucle locale (tests) : deux bouts relies, avec perte de paquets (0..1) et retard (paquets). */
typedef struct NetLoop NetLoop;
NetLoop *net_loop_create(float loss, int latency, unsigned int seed);
void net_loop_destroy(NetLoop *l);
void net_loop_ends(NetLoop *l, NetTransport *a, NetTransport *b);
void net_loop_tick(NetLoop *l);     /* fait avancer le retard d'un cran */

#endif
