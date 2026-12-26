/*
 * rndis.c - see rndis.h.
 */
#define MACH_USER_API	1

#include <driverkit/generalFuncs.h>
#include <kernserv/prototypes.h>
extern void bzero(), bcopy();
#include "rndis.h"

#define MSG_PACKET	1
#define MSG_INIT	2
#define MSG_QUERY	4
#define MSG_SET		5
#define MSG_DONE	0x80000000
#define OID_FILTER	0x0001010e
#define OID_ADDRESS	0x01010101
#define FILTER		0x2d		/* directed, all multicast, broadcast, promiscuous */

static unsigned
get4(const unsigned char *p)
{
    return p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned)p[3] << 24);
}

static void
put4(unsigned char *p, unsigned v)
{
    p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24;
}

/* send a control message and wait for its answer, left in m; its length, or <0 */
static int
ask(uhci_t *u, usbdev_t *d, int ifnum, unsigned char *m, int len, int max)
{
    static unsigned id;
    unsigned char s[8];
    unsigned type = get4(m), mine = ++id;
    int r, i, got = 0;

    put4(m + 4, len);
    put4(m + 8, mine);
    bzero(s, 8);
    s[0] = 0x21;			/* SEND_ENCAPSULATED_COMMAND */
    s[4] = ifnum;
    s[6] = len; s[7] = len >> 8;
    r = uhci_control(u, d, s, m, len, 0, 1000);
    if (r != UR_OK)
	return r;
    s[0] = 0xa1; s[1] = 1;		/* GET_ENCAPSULATED_RESPONSE */
    s[6] = max; s[7] = max >> 8;
    for (i = 0; i < 50; i++) {		/* stalls, or comes empty, until there is one */
	r = uhci_control(u, d, s, m, max, &got, 1000);
	if (r == UR_TIMEOUT || r == UR_ERROR)
	    return r;
	if (r >= 0 && got >= 16 && get4(m) == (type | MSG_DONE) && get4(m + 8) == mine)
	    return get4(m + 12) ? UR_BADARG : got;
	IOSleep(10);
    }
    return UR_TIMEOUT;
}

int
rndis_init(uhci_t *u, usbdev_t *d, const mscinfo_t *info, unsigned char mac[6])
{
    static unsigned char m[256];
    int r;
    unsigned at;

    bzero(mac, 6);
    if (!info->epIn || !info->epOut)
	return UR_BADARG;
    if ((r = usb_set_config(u, d, info->config)) != UR_OK)
	return r;
    bzero(m, sizeof(m));
    put4(m, MSG_INIT);
    put4(m + 12, 1);			/* version 1.0 */
    put4(m + 20, RNDIS_HDR + ETH_MAX + 64);
    if ((r = ask(u, d, info->ifnum, m, 24, sizeof(m))) < 0)
	return r;
    bzero(m, sizeof(m));
    put4(m, MSG_QUERY);
    put4(m + 12, OID_ADDRESS);
    put4(m + 20, 20);
    r = ask(u, d, info->ifnum, m, 28, sizeof(m));
    if (r >= 30 && get4(m + 16) == 6 && (at = 8 + get4(m + 20)) + 6 <= (unsigned)r)
	bcopy(m + at, mac, 6);
    bzero(m, sizeof(m));
    put4(m, MSG_SET);
    put4(m + 12, OID_FILTER);
    put4(m + 16, 4);
    put4(m + 20, 20);
    put4(m + 28, FILTER);
    r = ask(u, d, info->ifnum, m, 32, sizeof(m));
    return r < 0 ? r : UR_OK;
}

/*
 * A transfer has to end with a packet shorter than 64 bytes.  When the length
 * would be a multiple of 64, the message says it is one byte longer.
 */
void
rndis_header(unsigned char h[RNDIS_HDR], int frameLen, int *pad)
{
    int len = RNDIS_HDR + frameLen;

    *pad = (len % 64) == 0;
    bzero(h, RNDIS_HDR);
    put4(h, MSG_PACKET);
    put4(h + 4, len + *pad);
    put4(h + 8, RNDIS_HDR - 8);
    put4(h + 12, frameLen);
}

void
rndis_input(rndis_rx_t *x, const unsigned char *pkt, int n, void (*up)(void *, unsigned char *, int), void *arg)
{
    unsigned len, off, dl;
    int at = 0;

    if (!x->skip && x->len + n > (int)sizeof(x->buf)) {
	x->skip = 1;
	x->bad++;
    }
    if (!x->skip) {
	bcopy((void *)pkt, x->buf + x->len, n);
	x->len += n;
	while (x->len - at >= 16) {
	    len = get4(x->buf + at + 4);
	    if (len < 16 || len > sizeof(x->buf)) {
		x->skip = 1;
		x->bad++;
		break;
	    }
	    if (len > (unsigned)(x->len - at))
		break;
	    if (get4(x->buf + at) == MSG_PACKET) {
		off = get4(x->buf + at + 8);
		dl = get4(x->buf + at + 12);
		if (off <= len && dl <= len && 8 + off + dl <= len && dl >= 14 && dl <= ETH_MAX)
		    (*up)(arg, x->buf + at + 8 + off, dl);
		else
		    x->bad++;
	    }
	    at += len;
	}
	if (at) {
	    x->len -= at;
	    if (x->len)
		bcopy(x->buf + at, x->buf, x->len);
	}
    }
    if (n < 64) {			/* end of the transfer: what is left is padding */
	x->len = 0;
	x->skip = 0;
    }
}
