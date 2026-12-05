/* Liaison sur PC : pas d'ad hoc ; boucle locale en memoire pour les tests du lockstep. */
#include <stdlib.h>
#include <string.h>
#include "netlink.h"

int netlink_start(void) { return -1; }
int netlink_poll(void) { return NL_ERROR; }
const NetTransport *netlink_transport(void) { return NULL; }
void netlink_stop(void) {}

#define LOOP_QUEUE 256
typedef struct { int len, due; unsigned char data[NET_MAX_PACKET]; } LoopPacket;
typedef struct { LoopPacket q[LOOP_QUEUE]; int head, count; } LoopQueue;
typedef struct { NetLoop *loop; int side; } LoopEnd;

struct NetLoop {
    LoopQueue q[2];         /* q[i] : paquets a destination du bout i */
    LoopEnd ends[2];
    float loss;
    int latency, now;
    unsigned int rng;
};

static float loop_rand(NetLoop *l)
{
    l->rng = l->rng * 1103515245u + 12345u;
    return (float)((l->rng >> 8) & 0xFFFF) / 65536.0f;
}

static int loop_send(void *ctx, const void *data, int len)
{
    LoopEnd *e = ctx;
    NetLoop *l = e->loop;
    if (len > NET_MAX_PACKET) return -1;
    if (loop_rand(l) < l->loss) return 0;          /* perdu en route */
    LoopQueue *q = &l->q[1 - e->side];
    if (q->count >= LOOP_QUEUE) return 0;
    LoopPacket *p = &q->q[(q->head + q->count) % LOOP_QUEUE];
    p->len = len;
    p->due = l->now + l->latency;
    memcpy(p->data, data, (size_t)len);
    q->count++;
    return 0;
}

static int loop_recv(void *ctx, void *data, int max)
{
    LoopEnd *e = ctx;
    NetLoop *l = e->loop;
    LoopQueue *q = &l->q[e->side];
    if (!q->count) return 0;
    LoopPacket *p = &q->q[q->head];
    if (p->due > l->now) return 0;
    int n = p->len < max ? p->len : max;
    memcpy(data, p->data, (size_t)n);
    q->head = (q->head + 1) % LOOP_QUEUE;
    q->count--;
    return n;
}

NetLoop *net_loop_create(float loss, int latency, unsigned int seed)
{
    NetLoop *l = calloc(1, sizeof *l);
    if (!l) return NULL;
    l->loss = loss;
    l->latency = latency;
    l->rng = seed;
    for (int i = 0; i < 2; i++) { l->ends[i].loop = l; l->ends[i].side = i; }
    return l;
}

void net_loop_destroy(NetLoop *l) { free(l); }

void net_loop_ends(NetLoop *l, NetTransport *a, NetTransport *b)
{
    a->send = b->send = loop_send;
    a->recv = b->recv = loop_recv;
    a->ctx = &l->ends[0];
    b->ctx = &l->ends[1];
}

void net_loop_tick(NetLoop *l) { l->now++; }
