/*
 * USB device tree for Rhapsody DR2: enumeration, hubs and HID boot protocol.
 * See usb.h.  References: USB 1.1 chapters 9 and 11, HID 1.11.
 */
#define MACH_USER_API	1

#include <driverkit/generalFuncs.h>
#include <driverkit/i386/ioPorts.h>
#include <kernserv/prototypes.h>
extern void bzero(), bcopy();
extern int sprintf();
#include "usb.h"

#define TMO	1000

static const char *kindName[] = { "free", "other", "hub", "keyboard", "mouse", "mass storage", "network gadget" };

/* HID usage 0x04-0x65 to the key codes DR2's PS2Keyboard reports: PC set 1,
   with the extended (E0) keys renumbered from 0x60. */
static const unsigned char hidKey[0x66] = {
    0, 0, 0, 0,
    0x1e, 0x30, 0x2e, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26,	/* a-l */
    0x32, 0x31, 0x18, 0x19, 0x10, 0x13, 0x1f, 0x14, 0x16, 0x2f, 0x11, 0x2d,	/* m-x */
    0x15, 0x2c,									/* y z */
    0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b,			/* 1-0 */
    0x1c, 0x01, 0x0e, 0x0f, 0x39, 0x0c, 0x0d, 0x1a, 0x1b, 0x2b, 0x2b,		/* ret .. \ */
    0x27, 0x28, 0x29, 0x33, 0x34, 0x35, 0x3a,					/* ; .. caps */
    0x3b, 0x3c, 0x3d, 0x3e, 0x3f, 0x40, 0x41, 0x42, 0x43, 0x44, 0x57, 0x58,	/* F1-F12 */
    0x6e, 0x46, 0,								/* prtsc scrlk pause */
    0x68, 0x6c, 0x6a, 0x69, 0x6d, 0x6b,						/* ins home pgup del end pgdn */
    0x67, 0x66, 0x65, 0x64,							/* right left down up */
    0x45, 0x63, 0x37, 0x4a, 0x4e, 0x62,						/* numlk / * - + enter */
    0x4f, 0x50, 0x51, 0x4b, 0x4c, 0x4d, 0x47, 0x48, 0x49, 0x52, 0x53,		/* keypad 1-9 0 . */
    0x56, 0x72									/* <> menu */
};
/* modifier bits: LCtrl LShift LAlt LGUI RCtrl RShift RAlt RGUI */
static const unsigned char modKey[8] = { 0x1d, 0x2a, 0x38, 0x70, 0x60, 0x36, 0x61, 0x71 };

static void
mksetup(unsigned char *s, int type, int req, int value, int index, int len)
{
    s[0] = type; s[1] = req;
    s[2] = value & 0xff; s[3] = (value >> 8) & 0xff;
    s[4] = index & 0xff; s[5] = (index >> 8) & 0xff;
    s[6] = len & 0xff; s[7] = (len >> 8) & 0xff;
}

static int
request(usbbus_t *b, usbdev_t *d, int type, int req, int value, int index, void *data, int len, int *got)
{
    unsigned char s[8];

    mksetup(s, type, req, value, index, len);
    return uhci_control(b->u, d, s, data, len, got, TMO);
}

static int
get_desc(usbbus_t *b, usbdev_t *d, int type, int idx, int lang, void *buf, int len, int *got)
{
    int r = request(b, d, 0x80, 6, (type << 8) | idx, lang, buf, len, got);

    return r == UR_SHORT ? UR_OK : r;
}

static void
get_string(usbbus_t *b, usbdev_t *d, int idx, char *out, int outLen)
{
    unsigned char s[64];
    int got = 0, i, n = 0;

    out[0] = 0;
    if (!idx || get_desc(b, d, 3, idx, 0x0409, s, sizeof(s), &got) != UR_OK || got < 2)
	return;
    if (s[0] < got)
	got = s[0];
    for (i = 2; i + 1 < got && n < outLen - 1; i += 2)
	out[n++] = (s[i + 1] || s[i] < 0x20 || s[i] > 0x7e) ? '?' : s[i];
    out[n] = 0;
}

static void
where(usbbus_t *b, int parent, int port, char *out)
{
    if (parent < 0)
	sprintf(out, "%d", port + 1);
    else
	sprintf(out, "%d.%d", b->node[parent].port + 1, port + 1);
}

static void
node_remove(usbbus_t *b, int n)
{
    usbnode_t *x = &b->node[n];
    int i;

    if (x->kind == K_FREE)
	return;
    for (i = 0; i < NDEV; i++)
	if (b->node[i].kind != K_FREE && b->node[i].parent == n)
	    node_remove(b, i);
    IOLog("usb: %s at address %d removed\n", kindName[x->kind], x->ud.addr);
    if (x->pipe >= 0)
	uhci_pipe_close(b->u, x->pipe);
    if (x->kind == K_KBD) {		/* release what was held down */
	for (i = 0; i < 8; i++)
	    if (x->prev[0] & (1 << i))
		input_key(modKey[i], 0);
	for (i = 2; i < 8; i++)
	    if (x->prev[i] >= 4 && x->prev[i] < sizeof(hidKey))
		input_key(hidKey[x->prev[i]], 0);
    }
    x->kind = K_FREE;
}

/* configure what enumeration found */
static void
setup_hid(usbbus_t *b, usbnode_t *x, int config, int ep, int mps)
{
    if (usb_set_config(b->u, &x->ud, config) != UR_OK) {
	x->kind = K_OTHER;
	return;
    }
    request(b, &x->ud, 0x21, 0x0b, 0, x->ifnum, 0, 0, 0);	/* SET_PROTOCOL boot */
    request(b, &x->ud, 0x21, 0x0a, 0, x->ifnum, 0, 0, 0);	/* SET_IDLE: only on change */
    x->pipe = uhci_pipe_open(b->u, &x->ud, ep, mps);
    if (x->pipe < 0)
	x->kind = K_OTHER;
}

static void
setup_hub(usbbus_t *b, usbnode_t *x, int config)
{
    unsigned char h[16];
    int i, got = 0;

    if (usb_set_config(b->u, &x->ud, config) != UR_OK ||
	request(b, &x->ud, 0xa0, 6, 0x2900, 0, h, 8, &got) < 0 || got < 7) {
	x->kind = K_OTHER;
	return;
    }
    x->nports = h[2] > NHUBPORT ? NHUBPORT : h[2];
    for (i = 1; i <= x->nports; i++)
	request(b, &x->ud, 0x23, 3, 8, i, 0, 0, 0);		/* PORT_POWER */
    IOSleep(h[5] * 2 + 100);
    IOLog("usb: hub with %d ports\n", x->nports);
}

static int
is_rndis(int c, int s, int p)
{
    return (c == 0xe0 && s == 1 && p == 3) || (c == 2 && s == 2 && p == 0xff) ||
	(c == 0xef && s == 4 && p == 1);
}

/* A gadget may offer the same function in several ways: prefer RNDIS. */
static int
choose_config(usbbus_t *b, usbdev_t *d, int count, unsigned char *cfg, int size)
{
    int c, i, len, got;

    if (count > 4)
	count = 4;
    for (c = 0; count > 1 && c < count; c++) {
	if (get_desc(b, d, 2, c, 0, cfg, 9, &got) != UR_OK || got < 9)
	    continue;
	len = cfg[2] | (cfg[3] << 8);
	if (get_desc(b, d, 2, c, 0, cfg, len > size ? size : len, &got) != UR_OK)
	    continue;
	for (i = 0; i + 8 < got && cfg[i] >= 2; i += cfg[i])
	    if (cfg[i + 1] == 4 && is_rndis(cfg[i + 5], cfg[i + 6], cfg[i + 7]))
		return c;
    }
    return 0;
}

/* The device on this port has just been reset and answers at address 0. */
static int
enumerate(usbbus_t *b, int parent, int port, int lowspeed)
{
    static unsigned char dev[18], cfg[256];
    static char man[32], prod[32];
    usbnode_t *x;
    char at[8];
    int n, i, r, got, len, config;
    int ifClass = 0, ifSub = 0, ifProto = 0, ifNum = 0, alt = 0;
    int kind = K_OTHER, hidEp = 0, hidMps = 0, which;

    for (n = 0; n < NDEV && b->node[n].kind != K_FREE; n++)
	;
    if (n == NDEV)
	return -1;
    x = &b->node[n];
    bzero(x, sizeof(*x));
    x->parent = parent;
    x->port = port;
    x->pipe = -1;
    x->ud.lowspeed = lowspeed;
    x->ud.mps0 = 8;
    where(b, parent, port, at);

    r = get_desc(b, &x->ud, 1, 0, 0, dev, 8, &got);
    if (r != UR_OK) {
	IOLog("usb: port %s: GET_DESCRIPTOR(8) failed: %s (TD %08x)\n", at, uhci_errstr(r), b->u->lastStatus);
	return -1;
    }
    x->ud.mps0 = dev[7] ? dev[7] : 8;
    r = request(b, &x->ud, 0x00, 5, n + 1, 0, 0, 0, 0);		/* SET_ADDRESS */
    if (r != UR_OK) {
	IOLog("usb: port %s: SET_ADDRESS failed: %s\n", at, uhci_errstr(r));
	return -1;
    }
    IOSleep(10);
    x->ud.addr = n + 1;
    if (get_desc(b, &x->ud, 1, 0, 0, dev, 18, &got) != UR_OK || got < 18)
	return -1;
    which = choose_config(b, &x->ud, dev[17], cfg, sizeof(cfg));
    if (get_desc(b, &x->ud, 2, which, 0, cfg, 9, &got) != UR_OK || got < 9)
	return -1;
    len = cfg[2] | (cfg[3] << 8);
    if (len > sizeof(cfg))
	len = sizeof(cfg);
    if (get_desc(b, &x->ud, 2, which, 0, cfg, len, &got) != UR_OK)
	return -1;
    len = got;
    config = cfg[5];
    get_string(b, &x->ud, dev[14], man, sizeof(man));
    get_string(b, &x->ud, dev[15], prod, sizeof(prod));
    IOLog("usb: port %s: address %d %s speed, USB %x.%02x VID %04x PID %04x class %02x ep0 %d '%s' '%s'\n",
	at, x->ud.addr, lowspeed ? "low" : "full", dev[3], dev[2], dev[8] | (dev[9] << 8),
	dev[10] | (dev[11] << 8), dev[4], dev[7], man, prod);

    for (i = 0; i + 1 < len && cfg[i] >= 2; i += cfg[i]) {
	unsigned char *d = &cfg[i];

	if (d[1] == 4 && d[0] >= 9) {
	    ifNum = d[2]; alt = d[3];
	    ifClass = d[5]; ifSub = d[6]; ifProto = d[7];
	    IOLog("usb:   interface %d alt %d class %02x subclass %02x protocol %02x\n", ifNum, alt,
		ifClass, ifSub, ifProto);
	    if (alt || kind != K_OTHER)
		continue;
	    if (ifClass == 9)
		kind = K_HUB;
	    else if (ifClass == 3 && ifSub == 1 && (ifProto == 1 || ifProto == 2)) {
		kind = ifProto == 1 ? K_KBD : K_MOUSE;
		x->ifnum = ifNum;
	    } else if (ifClass == 8 && ifProto == 0x50) {
		kind = K_MSC;
		x->msc.config = config;
		x->msc.ifnum = ifNum;
		x->msc.subclass = ifSub;
		x->msc.protocol = ifProto;
	    } else if (is_rndis(ifClass, ifSub, ifProto)) {
		kind = K_NET;
		x->msc.config = config;
		x->msc.ifnum = ifNum;
	    }
	} else if (d[1] == 5 && d[0] >= 7) {
	    int mps = d[4] | (d[5] << 8), ep = d[2] & 0xf, in = d[2] & 0x80;

	    IOLog("usb:   endpoint %02x attributes %02x max packet %d interval %d\n", d[2], d[3], mps, d[6]);
	    if (kind == K_NET && !alt && ifClass == 0x0a && (d[3] & 3) == 2) {
		if (in && !x->msc.epIn) { x->msc.epIn = ep; x->msc.mpsIn = mps; }
		if (!in && !x->msc.epOut) { x->msc.epOut = ep; x->msc.mpsOut = mps; }
		continue;
	    }
	    if (alt || ifNum != (kind == K_MSC ? x->msc.ifnum : x->ifnum))
		continue;
	    if ((kind == K_KBD || kind == K_MOUSE) && (d[3] & 3) == 3 && in && !hidEp) {
		hidEp = ep;
		hidMps = mps;
	    }
	    if (kind == K_MSC && (d[3] & 3) == 2) {
		if (in && !x->msc.epIn) { x->msc.epIn = ep; x->msc.mpsIn = mps; }
		if (!in && !x->msc.epOut) { x->msc.epOut = ep; x->msc.mpsOut = mps; }
	    }
	}
    }

    x->kind = kind;
    if (kind == K_KBD || kind == K_MOUSE) {
	if (hidEp)
	    setup_hid(b, x, config, hidEp, hidMps);
	else
	    x->kind = K_OTHER;
    } else if (kind == K_HUB) {
	b->hubFailed[n] = 0;
	setup_hub(b, x, config);
    }
    IOLog("usb: port %s: %s ready\n", at, kindName[x->kind]);
    return n;
}

static int
child(usbbus_t *b, int parent, int port)
{
    int i;

    for (i = 0; i < NDEV; i++)
	if (b->node[i].kind != K_FREE && b->node[i].parent == parent && b->node[i].port == port)
	    return i;
    return -1;
}

static void
check_root(usbbus_t *b, int p)
{
    unsigned reg = b->u->iobase + UHCI_PORTSC(p), x = inw(reg);
    int n = child(b, -1, p), ps;

    if (n >= 0) {
	if ((x & PS_CCS) && (x & PS_PE) && !(x & PS_CSC))
	    return;
	node_remove(b, n);
    }
    if (x & PS_RWC) {
	outw(reg, x & (PS_RWC | PS_PE | PS_SUSP));	/* acknowledge the change */
	b->rootFailed[p] = 0;
    }
    if (!(x & PS_CCS) || b->rootFailed[p])
	return;
    IOSleep(100);					/* connect debounce */
    ps = uhci_port_reset(b->u, p);
    if (ps < 0 || !(ps & PS_PE) || enumerate(b, -1, p, (ps & PS_LSDA) != 0) < 0) {
	IOLog("usb: port %d: not usable (PORTSC %04x)\n", p + 1, inw(reg));
	b->rootFailed[p] = 1;
    }
}

static int
hub_status(usbbus_t *b, usbdev_t *d, int port, unsigned *st, unsigned *ch)
{
    unsigned char s[4];
    int got = 0;

    if (request(b, d, 0xa3, 0, 0, port + 1, s, 4, &got) != UR_OK || got != 4)
	return -1;
    *st = s[0] | (s[1] << 8);
    *ch = s[2] | (s[3] << 8);
    return 0;
}

static void
check_hub(usbbus_t *b, int h)
{
    usbdev_t *d = &b->node[h].ud;
    unsigned st, ch;
    int p, n, i;

    for (p = 0; p < b->node[h].nports; p++) {
	if (hub_status(b, d, p, &st, &ch) < 0)
	    return;				/* the hub itself is checked by its parent */
	if (ch & 1) {
	    request(b, d, 0x23, 1, 16, p + 1, 0, 0, 0);	/* C_PORT_CONNECTION */
	    b->hubFailed[h] &= ~(1 << p);
	}
	n = child(b, h, p);
	if (n >= 0) {
	    if ((st & 1) && !(ch & 1))
		continue;
	    node_remove(b, n);
	}
	if (!(st & 1) || (b->hubFailed[h] & (1 << p)))
	    continue;
	IOSleep(100);
	request(b, d, 0x23, 3, 4, p + 1, 0, 0, 0);	/* PORT_RESET */
	for (i = 0; i < 20; i++) {
	    IOSleep(10);
	    if (hub_status(b, d, p, &st, &ch) < 0)
		return;
	    if (ch & 0x10)
		break;
	}
	request(b, d, 0x23, 1, 20, p + 1, 0, 0, 0);	/* C_PORT_RESET */
	IOSleep(10);
	if (!(st & 2) || enumerate(b, h, p, (st & 0x200) != 0) < 0) {
	    IOLog("usb: hub port %d: not usable (status %04x)\n", p + 1, st);
	    b->hubFailed[h] |= 1 << p;
	}
    }
}

void
usb_init(usbbus_t *b, uhci_t *u)
{
    bzero(b, sizeof(*b));
    b->u = u;
}

void
usb_check_ports(usbbus_t *b)
{
    int i;

    check_root(b, 0);
    check_root(b, 1);
    for (i = 0; i < NDEV; i++)
	if (b->node[i].kind == K_HUB)
	    check_hub(b, i);
}

static int
in_report(const unsigned char *r, int key)
{
    int i;

    for (i = 2; i < 8; i++)
	if (r[i] == key)
	    return 1;
    return 0;
}

static void
kbd_report(usbnode_t *x, const unsigned char *r)
{
    int i, k;

    for (i = 2; i < 8; i++)
	if (r[i] == 1)				/* rollover: too many keys */
	    return;
    for (i = 0; i < 8; i++)
	if ((r[0] ^ x->prev[0]) & (1 << i))
	    input_key(modKey[i], (r[0] >> i) & 1);
    for (i = 2; i < 8; i++) {
	k = x->prev[i];
	if (k >= 4 && k < sizeof(hidKey) && hidKey[k] && !in_report(r, k))
	    input_key(hidKey[k], 0);
    }
    for (i = 2; i < 8; i++) {
	k = r[i];
	if (k >= 4 && k < sizeof(hidKey) && hidKey[k] && !in_report(x->prev, k))
	    input_key(hidKey[k], 1);
    }
    bcopy(r, x->prev, 8);
}

void
usb_poll_hid(usbbus_t *b)
{
    unsigned char r[HID_BUF];
    usbnode_t *x;
    int i, n;

    for (i = 0; i < NDEV; i++) {
	x = &b->node[i];
	if (x->pipe < 0 || (x->kind != K_KBD && x->kind != K_MOUSE))
	    continue;
	bzero(r, sizeof(r));
	n = uhci_pipe_poll(b->u, x->pipe, r);
	if (n >= 3 && x->kind == K_MOUSE)
	    /* HID y grows downwards, DR2's (PS/2) upwards */
	    input_mouse(r[0] & 3, (signed char)r[1], -(signed char)r[2]);
	else if (n == 8 && x->kind == K_KBD)
	    kbd_report(x, r);
    }
}
