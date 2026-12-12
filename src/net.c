/* Lockstep ad hoc : voir net.h. */
#include <string.h>
#include "net.h"

#define NET_MAGIC   0x44    /* 'D' */
#define NET_VERSION 2     /* 2 : actions separees des commandes 6.0 */
enum { PK_HELLO = 'H', PK_ACK = 'A', PK_INPUT = 'I', PK_QUIT = 'Q' };

typedef struct {
    uint8_t magic, type, version, count;
    uint32_t base;          /* image de la premiere commande */
    uint32_t sum_frame, sum;
} PacketHead;

enum {
    NB_SPRINT = 1, NB_PASS = 2, NB_SHOOT = 4, NB_SHOOT_HELD = 8, NB_PASS_HELD = 16, NB_LOB_HELD = 32,
    NB_SWITCH_HELD = 64, NB_LOB = 128, NB_SKILL = 256, NB_SWITCH = 512,
    NB_CROSS = 1024, NB_SLIDE = 2048, NB_RUSH = 4096, NB_TPRESS = 8192, NB_CANCEL = 16384
};

static int8_t q8(float v)
{
    float r = v * 127.0f;
    if (r > 127.0f) r = 127.0f;
    if (r < -127.0f) r = -127.0f;
    return (int8_t)(r < 0.0f ? r - 0.5f : r + 0.5f);
}

void net_pack(const InputState *in, NetInput *o)
{
    o->mx = q8(in->move_x);
    o->mz = q8(in->move_z);
    o->bits = (uint16_t)((in->sprint ? NB_SPRINT : 0) | (in->pass ? NB_PASS : 0) | (in->shoot ? NB_SHOOT : 0) |
                         (in->shoot_held ? NB_SHOOT_HELD : 0) | (in->pass_held ? NB_PASS_HELD : 0) |
                         (in->lob_held ? NB_LOB_HELD : 0) | (in->switch_held ? NB_SWITCH_HELD : 0) |
                         (in->lob ? NB_LOB : 0) | (in->skill ? NB_SKILL : 0) | (in->switch_player ? NB_SWITCH : 0) |
                         (in->cross ? NB_CROSS : 0) | (in->slide ? NB_SLIDE : 0) | (in->keeper_rush ? NB_RUSH : 0) |
                         (in->team_press ? NB_TPRESS : 0) | (in->cancel ? NB_CANCEL : 0));
}

void net_unpack(const NetInput *n, InputState *o)
{
    memset(o, 0, sizeof *o);
    o->move_x = n->mx / 127.0f;
    o->move_z = n->mz / 127.0f;
    o->sprint = (n->bits & NB_SPRINT) != 0;
    o->pass = (n->bits & NB_PASS) != 0;
    o->shoot = (n->bits & NB_SHOOT) != 0;
    o->shoot_held = (n->bits & NB_SHOOT_HELD) != 0;
    o->pass_held = (n->bits & NB_PASS_HELD) != 0;
    o->lob_held = (n->bits & NB_LOB_HELD) != 0;
    o->switch_held = (n->bits & NB_SWITCH_HELD) != 0;
    o->lob = (n->bits & NB_LOB) != 0;
    o->skill = (n->bits & NB_SKILL) != 0;
    o->switch_player = (n->bits & NB_SWITCH) != 0;
    o->cross = (n->bits & NB_CROSS) != 0;
    o->slide = (n->bits & NB_SLIDE) != 0;
    o->keeper_rush = (n->bits & NB_RUSH) != 0;
    o->team_press = (n->bits & NB_TPRESS) != 0;
    o->cancel = (n->bits & NB_CANCEL) != 0;
}

static void send_packet(NetSession *s, int type, uint32_t base, int count, const void *body, int body_len)
{
    uint8_t buf[NET_MAX_PACKET];
    PacketHead h;
    memset(&h, 0, sizeof h);
    h.magic = NET_MAGIC;
    h.type = (uint8_t)type;
    h.version = NET_VERSION;
    h.count = (uint8_t)count;
    h.base = base;
    h.sum_frame = s->sum_frame;
    h.sum = s->sum_local;
    if ((int)sizeof h + body_len > NET_MAX_PACKET) return;
    memcpy(buf, &h, sizeof h);
    if (body_len) memcpy(buf + sizeof h, body, (size_t)body_len);
    s->t.send(s->t.ctx, buf, (int)sizeof h + body_len);
}

void net_begin(NetSession *s, const NetTransport *t, int host, const NetHello *mine)
{
    memset(s, 0, sizeof *s);
    s->t = *t;
    s->host = host;
    s->mine = *mine;
    s->state = NETS_HELLO;
    /* les NET_DELAY premieres images sont neutres des deux cotes */
    for (uint32_t f = 0; f < NET_DELAY; f++) s->remote_tag[f] = f;
    for (uint32_t f = NET_DELAY; f < NET_WINDOW; f++) s->remote_tag[f] = 0xFFFFFFFFu;
    s->local_next = NET_DELAY;
    s->sum_frame = s->sum_remote_frame = 0xFFFFFFFFu;
}

int net_ready(const NetSession *s) { return s->state == NETS_PLAYING; }

static void check_sums(NetSession *s)
{
    if (s->sum_frame != 0xFFFFFFFFu && s->sum_frame == s->sum_remote_frame && s->sum_local != s->sum_remote)
        s->state = NETS_DESYNC;
}

static void receive(NetSession *s)
{
    uint8_t buf[NET_MAX_PACKET];
    int n;
    while ((n = s->t.recv(s->t.ctx, buf, (int)sizeof buf)) > 0) {
        PacketHead h;
        if (n < (int)sizeof h) continue;
        memcpy(&h, buf, sizeof h);
        if (h.magic != NET_MAGIC || h.version != NET_VERSION) continue;
        const uint8_t *body = buf + sizeof h;
        int blen = n - (int)sizeof h;
        s->silence = 0.0f;
        switch (h.type) {
        case PK_HELLO:      /* l'invite recoit les reglages de l'hote et repond avec son club */
            if (s->host || blen != (int)sizeof(NetHello)) break;
            memcpy(&s->theirs, body, sizeof(NetHello));
            s->got_hello = 1;
            send_packet(s, PK_ACK, 0, 0, &s->mine, (int)sizeof(NetHello));
            if (s->state == NETS_HELLO) s->state = NETS_PLAYING;
            break;
        case PK_ACK:
            if (!s->host || blen != (int)sizeof(NetHello)) break;
            memcpy(&s->theirs, body, sizeof(NetHello));
            s->got_ack = 1;
            if (s->state == NETS_HELLO) s->state = NETS_PLAYING;
            break;
        case PK_INPUT: {
            if (s->state != NETS_PLAYING) break;
            int count = h.count;
            if (blen < count * (int)sizeof(NetInput)) break;
            for (int k = 0; k < count; k++) {
                uint32_t f = h.base + (uint32_t)k;
                if (f < s->frame || f >= s->frame + NET_WINDOW) continue;   /* deja joue ou trop loin */
                memcpy(&s->remote[f % NET_WINDOW], body + k * (int)sizeof(NetInput), sizeof(NetInput));
                s->remote_tag[f % NET_WINDOW] = f;
            }
            if (h.sum_frame != 0xFFFFFFFFu) { s->sum_remote_frame = h.sum_frame; s->sum_remote = h.sum; }
            check_sums(s);
            break;
        }
        case PK_QUIT:
            s->state = NETS_LOST;
            break;
        default:
            break;
        }
    }
}

void net_service(NetSession *s, float dt)
{
    if (s->state == NETS_IDLE || s->state == NETS_LOST || s->state == NETS_DESYNC) return;
    s->silence += dt;
    receive(s);
    if (s->state == NETS_HELLO && s->host) {
        s->resend -= dt;
        if (s->resend <= 0.0f) {
            s->resend = 0.25f;
            send_packet(s, PK_HELLO, 0, 0, &s->mine, (int)sizeof(NetHello));
        }
    }
    /* en jeu : plus de 5 s sans nouvelles de l'autre console */
    if (s->state == NETS_PLAYING && s->silence > 5.0f) s->state = NETS_LOST;
}

static void send_inputs(NetSession *s)
{
    uint32_t last = s->local_next - 1;
    int count = (int)(last + 1 < NET_REDUND ? last + 1 : NET_REDUND);
    uint32_t base = last + 1 - (uint32_t)count;
    NetInput body[NET_REDUND];
    for (int k = 0; k < count; k++) body[k] = s->local[(base + (uint32_t)k) % NET_WINDOW];
    send_packet(s, PK_INPUT, base, count, body, count * (int)sizeof(NetInput));
}

int net_step(NetSession *s, const InputState *local, InputState *home, InputState *away)
{
    if (s->state != NETS_PLAYING) return 0;
    if (local && s->local_next < s->frame + NET_DELAY) {
        net_pack(local, &s->local[s->local_next % NET_WINDOW]);
        s->local_next++;
    }
    send_inputs(s);     /* meme a l'arret : la redondance couvre les pertes */
    uint32_t f = s->frame;
    if (f >= s->local_next || s->remote_tag[f % NET_WINDOW] != f) return 0;
    NetInput mine = f < NET_DELAY ? (NetInput){ 0, 0, 0 } : s->local[f % NET_WINDOW];
    NetInput theirs = f < NET_DELAY ? (NetInput){ 0, 0, 0 } : s->remote[f % NET_WINDOW];
    net_unpack(s->host ? &mine : &theirs, home);
    net_unpack(s->host ? &theirs : &mine, away);
    s->frame++;
    return 1;
}

static uint32_t fnv(uint32_t h, const void *p, size_t n)
{
    const uint8_t *b = p;
    for (size_t i = 0; i < n; i++) h = (h ^ b[i]) * 16777619u;
    return h;
}

uint32_t net_match_checksum(const Match *m)
{
    uint32_t h = 2166136261u;
    h = fnv(h, &m->rng, sizeof m->rng);
    h = fnv(h, m->score, sizeof m->score);
    h = fnv(h, &m->ball.x, sizeof m->ball.x);
    h = fnv(h, &m->ball.y, sizeof m->ball.y);
    h = fnv(h, &m->ball.z, sizeof m->ball.z);
    h = fnv(h, &m->time_left, sizeof m->time_left);
    for (int i = 0; i < m->num_players; i++) {
        h = fnv(h, &m->players[i].x, sizeof m->players[i].x);
        h = fnv(h, &m->players[i].z, sizeof m->players[i].z);
    }
    return h;
}

void net_report_checksum(NetSession *s, uint32_t frame, uint32_t sum)
{
    s->sum_frame = frame;
    s->sum_local = sum;
    check_sums(s);
}

void net_quit(NetSession *s)
{
    if (s->state == NETS_PLAYING || s->state == NETS_HELLO)
        for (int k = 0; k < 3; k++) send_packet(s, PK_QUIT, 0, 0, NULL, 0);
    s->state = NETS_IDLE;
}
