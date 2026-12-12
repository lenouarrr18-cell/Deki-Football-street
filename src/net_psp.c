/*
 * Liaison ad hoc PSP : les deux consoles rejoignent le meme groupe ad hoc, puis echangent des
 * datagrammes PDP avec la premiere console trouvee dans le groupe. Voir netlink.h.
 */
#include <string.h>
#include <pspnet.h>
#include <pspnet_adhoc.h>
#include <pspnet_adhocctl.h>
#include <psputility.h>
#include "netlink.h"

#define NL_GROUP "DEKIFOOT"
#define NL_PORT  0x309

static int status = NL_OFF;
static int modules_loaded, net_inited, adhoc_inited, ctl_inited;
static int pdp = -1;
static unsigned char my_mac[6], peer_mac[6];
static NetTransport transport;

static int psp_send(void *ctx, const void *data, int len)
{
    (void)ctx;
    if (pdp < 0) return -1;
    return sceNetAdhocPdpSend(pdp, peer_mac, NL_PORT, (void *)data, (unsigned int)len, 0, 1) < 0 ? -1 : 0;
}

static int psp_recv(void *ctx, void *data, int max)
{
    (void)ctx;
    if (pdp < 0) return 0;
    unsigned char src[6];
    unsigned short port = 0;
    int len = max;
    for (;;) {
        len = max;
        if (sceNetAdhocPdpRecv(pdp, src, &port, data, &len, 0, 1) < 0 || len <= 0) return 0;
        if (memcmp(src, peer_mac, 6) == 0) return len;   /* ignore les autres consoles */
    }
}

int netlink_start(void)
{
    netlink_stop();
    if (!modules_loaded) {
        if (sceUtilityLoadNetModule(PSP_NET_MODULE_COMMON) < 0) { status = NL_ERROR; return -1; }
        if (sceUtilityLoadNetModule(PSP_NET_MODULE_ADHOC) < 0) { status = NL_ERROR; return -1; }
        modules_loaded = 1;
    }
    if (sceNetInit(128 * 1024, 42, 4 * 1024, 42, 4 * 1024) < 0) { status = NL_ERROR; return -1; }
    net_inited = 1;
    if (sceNetAdhocInit() < 0) { netlink_stop(); status = NL_ERROR; return -1; }
    adhoc_inited = 1;
    struct productStruct product;
    memset(&product, 0, sizeof product);
    memcpy(product.product, "DEKI00040", 9);
    if (sceNetAdhocctlInit(0x2000, 0x20, &product) < 0) { netlink_stop(); status = NL_ERROR; return -1; }
    ctl_inited = 1;
    if (sceNetAdhocctlConnect(NL_GROUP) < 0) { netlink_stop(); status = NL_ERROR; return -1; }
    status = NL_CONNECTING;
    return 0;
}

int netlink_poll(void)
{
    if (status == NL_CONNECTING) {
        int st = 0;
        if (sceNetAdhocctlGetState(&st) < 0) { status = NL_ERROR; return status; }
        if (st == 1) {       /* groupe rejoint */
            sceNetGetLocalEtherAddr(my_mac);
            pdp = sceNetAdhocPdpCreate(my_mac, NL_PORT, 0x2000, 0);
            status = pdp < 0 ? NL_ERROR : NL_SEARCHING;
        }
    }
    if (status == NL_SEARCHING) {
        SceNetAdhocctlPeerInfo peers[8];
        int len = (int)sizeof peers;
        memset(peers, 0, sizeof peers);
        if (sceNetAdhocctlGetPeerList(&len, peers) >= 0 && len >= (int)sizeof peers[0]) {
            memcpy(peer_mac, peers[0].mac, 6);
            transport.send = psp_send;
            transport.recv = psp_recv;
            transport.ctx = NULL;
            status = NL_CONNECTED;
        }
    }
    return status;
}

const NetTransport *netlink_transport(void) { return status == NL_CONNECTED ? &transport : NULL; }

void netlink_stop(void)
{
    if (pdp >= 0) { sceNetAdhocPdpDelete(pdp, 0); pdp = -1; }
    if (ctl_inited) { sceNetAdhocctlDisconnect(); sceNetAdhocctlTerm(); ctl_inited = 0; }
    if (adhoc_inited) { sceNetAdhocTerm(); adhoc_inited = 0; }
    if (net_inited) { sceNetTerm(); net_inited = 0; }
    status = NL_OFF;
}

/* La boucle locale n'existe que sur PC. */
NetLoop *net_loop_create(float loss, int latency, unsigned int seed) { (void)loss; (void)latency; (void)seed; return NULL; }
void net_loop_destroy(NetLoop *l) { (void)l; }
void net_loop_ends(NetLoop *l, NetTransport *a, NetTransport *b) { (void)l; (void)a; (void)b; }
void net_loop_tick(NetLoop *l) { (void)l; }
