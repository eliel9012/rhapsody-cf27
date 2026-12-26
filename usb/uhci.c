/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Klaus Matthias Marx
 */
/*
 * Adapted for Rhapsody DR2 from SLSX openstep-drivers (see LICENSE.SLSX): interrupt-IN pipes added.
 */
/*
 * uhci.c - see uhci.h. Polled UHCI core.
 */
#define MACH_USER_API	1

#include <driverkit/generalFuncs.h>
#include <driverkit/kernelDriver.h>
#include <driverkit/i386/kernelDriver.h>
#include <driverkit/i386/ioPorts.h>
#include <kernserv/prototypes.h>
extern void bzero(), bcopy();
extern int sprintf();
/* ns_time_t and IOGetTimestamp come with the DriverKit headers */
#include "uhci.h"

#define LOG	if (u->verbose) IOLog

static unsigned
phys_of(void *va)
{
    unsigned pa = 0;

    if (IOPhysicalFromVirtual(IOVmTaskSelf(), (vm_address_t)va, &pa) != IO_R_SUCCESS)
	return 0;
    return pa;
}

static char *
align_up(char *p, unsigned a)
{
    return (char *)(((unsigned)p + a - 1) & ~(a - 1));
}

static unsigned long long
now_us(void)
{
    ns_time_t t;

    IOGetTimestamp(&t);
    return (unsigned long long)t / 1000;
}

const char *
uhci_errstr(int r)
{
    switch (r) {
    case UR_OK:		return "ok";
    case UR_SHORT:	return "short";
    case UR_STALL:	return "STALL";
    case UR_TIMEOUT:	return "timeout";
    case UR_ERROR:	return "bus error";
    case UR_NOMEM:	return "no memory";
    case UR_BADARG:	return "bad argument";
    }
    return "?";
}

/* the QH, then the TDs (32 bytes each), then their buffers */
static int
ring_alloc(uhci_t *u, int which)
{
    uhci_ring_t *g = &u->ring[which];
    char *p;
    int i;

    u->netRawSize = 4096 + 32 + RING_N * (32 + RING_PKT) + 4096;
    u->netRaw[which] = IOMallocLow(u->netRawSize);
    if (!u->netRaw[which])
	return UR_NOMEM;
    p = align_up(u->netRaw[which], 4096);
    bzero(u->netRaw[which], u->netRawSize);
    g->qh = (uhci_qh_t *)p;
    g->qhPhys = phys_of(p);
    /* TDs from +32; buffers from the next 64-byte boundary: none crosses a page */
    for (i = 0; i < RING_N; i++) {
	g->td[i] = (uhci_td_t *)(p + 32 + 32 * i);
	g->tdPhys[i] = phys_of(g->td[i]);
	g->buf[i] = (unsigned char *)(p + 32 + 32 * RING_N + 32 + RING_PKT * i);
	g->bufPhys[i] = phys_of(g->buf[i]);
	if (!g->tdPhys[i] || !g->bufPhys[i])
	    return UR_NOMEM;
    }
    return g->qhPhys ? UR_OK : UR_NOMEM;
}

int
uhci_alloc(uhci_t *u, unsigned iobase)
{
    int i;
    char *p;

    bzero(u, sizeof(*u));
    u->iobase = iobase;

    u->flRawSize = 8192;
    u->flRaw = IOMallocLow(u->flRawSize);
    u->poolRawSize = 32 + 32 * UHCI_NTD + 32;
    u->poolRaw = IOMallocLow(u->poolRawSize);
    u->bounceRawSize = 2 * UHCI_BOUNCE;
    u->bounceRaw = IOMallocLow(u->bounceRawSize);
    if (!u->flRaw || !u->poolRaw || !u->bounceRaw) {
	uhci_free(u);
	return UR_NOMEM;
    }
    u->fl = (unsigned *)align_up(u->flRaw, 4096);
    u->flPhys = phys_of(u->fl);
    p = align_up(u->poolRaw, 32);
    bzero(p, 32 + 32 * UHCI_NTD);
    u->qh = (uhci_qh_t *)p;
    u->qhPhys = phys_of(u->qh);
    u->td = (uhci_td_t *)(p + 32);
    for (i = 0; i < UHCI_NTD; i++)
	u->tdPhys[i] = phys_of(&u->td[i]);
    u->bounce = (unsigned char *)align_up(u->bounceRaw, 4096);
    u->bouncePhys = phys_of(u->bounce);
    if (!u->flPhys || !u->qhPhys || !u->tdPhys[0] || !u->bouncePhys) {
	uhci_free(u);
	return UR_NOMEM;
    }
    u->intrRawSize = 4096 * 2;
    u->intrRaw = IOMallocLow(u->intrRawSize);
    if (!u->intrRaw) {
	uhci_free(u);
	return UR_NOMEM;
    }
    p = align_up(u->intrRaw, 4096);	/* one page: QHs, TDs, buffers */
    bzero(p, 4096);
    u->iqh = (uhci_qh_t *)p;
    u->itd = (uhci_td_t *)(p + 32 * UHCI_NPIPE);
    u->ibuf = (unsigned char *)(p + 64 * UHCI_NPIPE);
    for (i = 0; i < UHCI_NPIPE; i++) {
	u->iqhPhys[i] = phys_of(&u->iqh[i]);
	u->itdPhys[i] = phys_of(&u->itd[i]);
	u->ibufPhys[i] = phys_of(u->ibuf + i * HID_BUF);
    }
    if (ring_alloc(u, 0) != UR_OK || ring_alloc(u, 1) != UR_OK) {
	uhci_free(u);
	return UR_NOMEM;
    }
    return UR_OK;
}

void
uhci_free(uhci_t *u)
{
    if (u->flRaw) IOFreeLow(u->flRaw, u->flRawSize);
    if (u->poolRaw) IOFreeLow(u->poolRaw, u->poolRawSize);
    if (u->bounceRaw) IOFreeLow(u->bounceRaw, u->bounceRawSize);
    if (u->intrRaw) IOFreeLow(u->intrRaw, u->intrRawSize);
    u->intrRaw = 0;
    if (u->netRaw[0]) IOFreeLow(u->netRaw[0], u->netRawSize);
    if (u->netRaw[1]) IOFreeLow(u->netRaw[1], u->netRawSize);
    u->netRaw[0] = u->netRaw[1] = 0;
    u->flRaw = u->poolRaw = u->bounceRaw = 0;
}

static int
wait_halted(uhci_t *u, int ms)
{
    while (ms-- > 0) {
	if (inw(u->iobase + UHCI_STS) & STS_HCH)
	    return 1;
	IODelay(1000);
    }
    return (inw(u->iobase + UHCI_STS) & STS_HCH) != 0;
}

void
uhci_stop(uhci_t *u)
{
    outw(u->iobase + UHCI_INTR, 0);
    outw(u->iobase + UHCI_CMD, 0);
    if (!wait_halted(u, 20))
	IOLog("uhci: controller did not halt (USBSTS %04x)\n", inw(u->iobase + UHCI_STS));
    outw(u->iobase + UHCI_STS, 0x3f);
}

int
uhci_start(uhci_t *u)
{
    unsigned b = u->iobase;
    int i;
    unsigned f0;

    outw(b + UHCI_INTR, 0);
    outw(b + UHCI_CMD, 0);
    wait_halted(u, 20);

    outw(b + UHCI_CMD, CMD_GRESET);		/* global reset: USB bus reset on all ports */
    IOSleep(50);
    outw(b + UHCI_CMD, 0);
    IOSleep(10);
    outw(b + UHCI_CMD, CMD_HCRESET);
    for (i = 0; i < 100 && (inw(b + UHCI_CMD) & CMD_HCRESET); i++)
	IODelay(1000);
    if (inw(b + UHCI_CMD) & CMD_HCRESET) {
	IOLog("uhci: HCRESET did not complete\n");
	return UR_ERROR;
    }
    outw(b + UHCI_INTR, 0);
    outw(b + UHCI_STS, 0x3f);

    u->qh->head = LP_T;
    u->qh->element = LP_T;
    for (i = 0; i < 1024; i++)
	u->fl[i] = u->qhPhys | LP_Q;

    outl(b + UHCI_FLBASE, u->flPhys);
    outw(b + UHCI_FRNUM, 0);
    outb(b + UHCI_SOF, 0x40);
    outw(b + UHCI_CMD, CMD_RS | CMD_CF | CMD_MAXP);
    for (i = 0; i < 20 && (inw(b + UHCI_STS) & STS_HCH); i++)
	IODelay(1000);
    f0 = inw(b + UHCI_FRNUM);
    IODelay(3000);
    LOG("uhci: started, USBCMD %04x USBSTS %04x FRNUM %04x -> %04x, FL phys %08x QH %08x TD0 %08x\n",
	inw(b + UHCI_CMD), inw(b + UHCI_STS), f0, inw(b + UHCI_FRNUM), u->flPhys, u->qhPhys, u->tdPhys[0]);
    if (inw(b + UHCI_STS) & STS_HCH)
	return UR_ERROR;
    return UR_OK;
}

#define PS_WMASK(x)	((x) & (PS_SUSP | PS_PR | 0x0040 | PS_PE))

int
uhci_port_reset(uhci_t *u, int port)
{
    unsigned r = u->iobase + UHCI_PORTSC(port);
    unsigned x;
    int i;

    x = inw(r);
    if (!(x & PS_CCS))
	return -1;
    outw(r, PS_WMASK(x) | PS_PR);
    IOSleep(50);
    x = inw(r);
    outw(r, PS_WMASK(x) & ~PS_PR);
    IODelay(100);
    x = inw(r);
    outw(r, PS_WMASK(x) | PS_PE);
    for (i = 0; i < 10; i++) {
	IOSleep(10);
	x = inw(r);
	if (!(x & PS_CCS))
	    return -1;
	if (x & (PS_CSC | PS_PEC)) {
	    outw(r, PS_WMASK(x) | (x & (PS_CSC | PS_PEC)));
	    continue;
	}
	if (x & PS_PE)
	    break;
	outw(r, PS_WMASK(x) | PS_PE);
    }
    IOSleep(10);			/* reset recovery */
    return inw(r);
}

/*
 * Run TDs [0, n) as one chain on the QH and poll until it finishes.
 * maxlen[i]: requested bytes of TD i; actual bytes summed into *actual for TDs with countData set.
 * Returns UR_* and *done = number of TDs that completed without error.
 */
static int
run_chain(uhci_t *u, int n, int firstData, int lastData, int *actual, int *done, int timeoutMs)
{
    unsigned long long start, t;
    int i, r = UR_TIMEOUT, spins = 0;
    unsigned s, want;

    *done = 0;
    if (actual) *actual = 0;
    u->td[n - 1].link = LP_T;
    u->qh->element = u->tdPhys[0];		/* hand the chain to the controller */
    start = now_us();
    for (;;) {
	for (i = 0; i < n; i++) {
	    s = u->td[i].status;
	    if (s & TD_ACTIVE)
		break;
	    if (s & TD_ERRMASK) {
		r = (s & TD_STALLED) && !(s & (TD_CRCTO | TD_BABBLE | TD_BITSTUFF | TD_DBUFERR)) ?
		    UR_STALL : UR_ERROR;
		goto finished;
	    }
	    want = ((u->td[i].token >> 21) + 1) & 0x7ff;
	    if ((u->td[i].token & 0xff) == PID_IN && TD_ACTLEN(s) < want) {
		i++;
		r = UR_SHORT;
		goto finished;
	    }
	}
	if (i == n) {
	    r = UR_OK;
	    goto finished;
	}
	t = now_us();
	if (t - start > (unsigned long long)timeoutMs * 1000)
	    goto finished;
	if (++spins < 100)
	    IODelay(50);			/* first 5 ms: busy poll */
	else
	    IOSleep(1);
    }
finished:
    u->qh->element = LP_T;
    if (r == UR_TIMEOUT || r == UR_ERROR || r == UR_STALL)
	IODelay(2000);				/* let the controller leave the chain */
    /* count completed TDs + data bytes */
    for (i = 0; i < n; i++) {
	s = u->td[i].status;
	if (s & TD_ACTIVE)
	    break;
	if (s & TD_ERRMASK) {
	    u->lastStatus = s;
	    break;
	}
	(*done)++;
	if (actual && i >= firstData && i <= lastData)
	    *actual += TD_ACTLEN(s);
	u->lastStatus = s;
    }
    if (r == UR_TIMEOUT && i < n)
	u->lastStatus = u->td[i].status;
    for (i = 0; i < n; i++)
	u->td[i].status &= ~TD_ACTIVE;
    return r;
}

static void
set_td(uhci_t *u, int i, int last, unsigned flags, unsigned token, unsigned buf)
{
    u->td[i].link = last ? LP_T : (u->tdPhys[i + 1] | LP_VF);
    u->td[i].token = token;
    u->td[i].buffer = buf;
    u->td[i].status = TD_ACTIVE | TD_CERR3 | flags;
}

int
uhci_control(uhci_t *u, usbdev_t *d, const unsigned char setup[8], void *data, int len, int *actual,
	     int timeoutMs)
{
    int in = (setup[0] & 0x80) != 0;
    int n = 0, i, r, done, got = 0, tog = 1, mps = d->mps0 ? d->mps0 : 8;
    unsigned ls = d->lowspeed ? TD_LS : 0;
    unsigned char *buf = u->bounce + 64;

    if (actual) *actual = 0;
    if (len < 0 || len > UHCI_BOUNCE - 64 || (len + mps - 1) / mps + 2 > UHCI_NTD)
	return UR_BADARG;
    bcopy((void *)setup, u->bounce, 8);
    if (!in && len)
	bcopy(data, buf, len);

    set_td(u, n, 0, ls, TOK(PID_SETUP, d->addr, 0, 0, 8), u->bouncePhys);
    n++;
    for (i = 0; i < len; i += mps) {
	int pl = (len - i < mps) ? len - i : mps;
	set_td(u, n, 0, ls | (in ? TD_SPD : 0), TOK(in ? PID_IN : PID_OUT, d->addr, 0, tog, pl),
	       u->bouncePhys + 64 + i);
	tog ^= 1;
	n++;
    }
    /* status stage: opposite direction (IN if no data), DATA1, zero length */
    set_td(u, n, 1, ls, TOK((in && len) ? PID_OUT : PID_IN, d->addr, 0, 1, 0), 0);
    n++;

    r = run_chain(u, n, 1, n - 2, &got, &done, timeoutMs);
    if (r == UR_SHORT) {
	/* short IN data: the queue stopped at the short TD; run the status stage on its own */
	int got2;
	set_td(u, 0, 1, ls, TOK(PID_OUT, d->addr, 0, 1, 0), 0);
	r = run_chain(u, 1, 1, 0, &got2, &done, timeoutMs);
    }
    if (r == UR_OK && in && got)
	bcopy(buf, data, got);
    if (actual) *actual = got;
    return r;
}

int
uhci_bulk(uhci_t *u, usbdev_t *d, int ep, int in, vm_task_t task, void *data, int len, int *actual,
	  int timeoutMs)
{
    int mps = d->mps[in][ep] ? d->mps[in][ep] : 64;
    unsigned ls = d->lowspeed ? TD_LS : 0;
    unsigned pid = in ? PID_IN : PID_OUT;
    int total = 0, r = UR_OK, viaBounce;
    char *va = (char *)data;
    int kernelBuf = (task == 0 || task == IOVmTaskSelf());

    if (actual) *actual = 0;
    /* DMA straight into the caller's buffer when no packet can cross a page; else bounce (kernel only).
     * task == 0: kernel buffer that must always be bounced (stack variables, CBW/CSW). */
    viaBounce = task == 0 || ((unsigned)va & (mps - 1)) != 0;
    if (viaBounce && !kernelBuf)
	return UR_BADARG;

    while (total < len) {
	int chunk = len - total, n = 0, i, got = 0, done;
	int maxChunk = viaBounce ? UHCI_BOUNCE : UHCI_NTD * mps;
	if (chunk > maxChunk)
	    chunk = maxChunk;
	if (viaBounce && !in)
	    bcopy(va + total, u->bounce, chunk);
	for (i = 0; i < chunk; i += mps) {
	    int pl = (chunk - i < mps) ? chunk - i : mps;
	    unsigned pa;
	    if (viaBounce)
		pa = u->bouncePhys + i;
	    else if (IOPhysicalFromVirtual(task, (vm_address_t)(va + total + i), &pa) != IO_R_SUCCESS)
		return UR_BADARG;
	    set_td(u, n, (i + pl >= chunk), ls | (in ? TD_SPD : 0),
		   TOK(pid, d->addr, ep, d->toggle[in][ep], pl), pa);
	    d->toggle[in][ep] ^= 1;
	    n++;
	}
	r = run_chain(u, n, 0, n - 1, &got, &done, timeoutMs);
	/* toggle follows the packets that really went through */
	d->toggle[in][ep] ^= (n - done) & 1;
	if (viaBounce && in && got)
	    bcopy(u->bounce, va + total, got);
	total += got;
	if (r != UR_OK)
	    break;
    }
    if (actual) *actual = total;
    return r;
}

/* frame list -> open pipe QHs -> control/bulk QH.  Links are rewritten from the back. */
static void
relink(uhci_t *u)
{
    unsigned next = u->qhPhys | LP_Q;
    int i;

    for (i = 0; i < UHCI_NPIPE; i++)
	if (u->pipe[i].d) {
	    u->iqh[i].head = next;
	    next = u->iqhPhys[i] | LP_Q;
	}
    for (i = 0; i < 1024; i++)
	u->fl[i] = next;
}

static void
pipe_arm(uhci_t *u, int p)
{
    uhci_pipe_t *x = &u->pipe[p];

    u->itd[p].link = LP_T;
    u->itd[p].token = TOK(PID_IN, x->d->addr, x->ep, x->tog, x->len);
    u->itd[p].buffer = u->ibufPhys[p];
    u->itd[p].status = TD_ACTIVE | TD_CERR3 | (x->d->lowspeed ? TD_LS : 0);
    u->iqh[p].element = u->itdPhys[p];
}

int
uhci_pipe_open(uhci_t *u, usbdev_t *d, int ep, int mps)
{
    int p;

    for (p = 0; p < UHCI_NPIPE && u->pipe[p].d; p++)
	;
    if (p == UHCI_NPIPE)
	return -1;
    u->pipe[p].d = d;
    u->pipe[p].ep = ep;
    u->pipe[p].len = mps > HID_BUF ? HID_BUF : mps;
    u->pipe[p].tog = 0;
    pipe_arm(u, p);
    relink(u);
    return p;
}

void
uhci_pipe_close(uhci_t *u, int p)
{
    u->pipe[p].d = 0;
    relink(u);
    IODelay(2000);			/* let the controller leave the QH */
    u->iqh[p].element = LP_T;
    u->itd[p].status = 0;
}

int
uhci_pipe_poll(uhci_t *u, int p, unsigned char *out)
{
    unsigned s = u->itd[p].status;
    int n;

    if (s & TD_ACTIVE)
	return 0;
    if (s & TD_ERRMASK) {
	n = (s & TD_STALLED) && !(s & (TD_CRCTO | TD_BABBLE)) ? UR_STALL : UR_ERROR;
	if (n == UR_ERROR)
	    pipe_arm(u, p);		/* same toggle: try again */
	return n;
    }
    n = TD_ACTLEN(s);
    if (n > HID_BUF)
	n = HID_BUF;
    bcopy(u->ibuf + p * HID_BUF, out, n);
    u->pipe[p].tog ^= 1;
    pipe_arm(u, p);
    return n;
}

/*
 * Order on the bus: interrupt pipes, control/bulk, network out, network in.
 * The network comes last so that a busy link cannot hold up the others.
 */
int
uhci_net_start(uhci_t *u, usbdev_t *d, int epOut, int epIn)
{
    int w, i;
    uhci_ring_t *g;

    uhci_net_stop(u);
    for (w = 0; w < 2; w++) {
	g = &u->ring[w];
	g->addr = d->addr;
	g->ep = w ? epIn : epOut;
	g->head = g->tail = g->used = 0;
	for (i = 0; i < RING_N; i++) {
	    g->td[i]->link = g->tdPhys[(i + 1) % RING_N] | LP_VF;
	    g->td[i]->buffer = g->bufPhys[i];
	    g->td[i]->token = TOK(w ? PID_IN : PID_OUT, g->addr, g->ep, i & 1, RING_PKT);
	    g->td[i]->status = w ? (TD_ACTIVE | TD_CERR3) : 0;
	}
	g->qh->element = g->tdPhys[0];
	g->on = 1;
    }
    u->ring[1].qh->head = LP_T;
    u->ring[0].qh->head = u->ring[1].qhPhys | LP_Q;
    u->qh->head = u->ring[0].qhPhys | LP_Q;
    return UR_OK;
}

void
uhci_net_stop(uhci_t *u)
{
    int w, i;

    if (!u->ring[0].on)
	return;
    u->qh->head = LP_T;
    IODelay(2000);			/* let the controller leave the rings */
    for (w = 0; w < 2; w++) {
	u->ring[w].on = 0;
	u->ring[w].qh->element = LP_T;
	for (i = 0; i < RING_N; i++)
	    u->ring[w].td[i]->status = 0;
    }
}

/* the TDs already sent; <0 if one of them failed */
static int
net_reap(uhci_ring_t *g)
{
    unsigned s;

    while (g->used) {
	s = g->td[g->tail]->status;
	if (s & TD_ACTIVE)
	    break;
	if (s & TD_ERRMASK)
	    return (s & TD_STALLED) && !(s & (TD_CRCTO | TD_BABBLE)) ? UR_STALL : UR_ERROR;
	g->tail = (g->tail + 1) % RING_N;
	g->used--;
    }
    return 0;
}

int
uhci_net_send(uhci_t *u, const unsigned char *a, int alen, const unsigned char *b, int blen)
{
    uhci_ring_t *g = &u->ring[0];
    int len = alen + blen, n = (len + RING_PKT - 1) / RING_PKT, i, k, at, pl, r;

    if (!g->on)
	return UR_BADARG;
    if ((r = net_reap(g)) < 0)
	return r;
    if (n > RING_N - 1 - g->used)
	return 0;
    for (i = 0; i < n; i++) {
	k = (g->head + i) % RING_N;
	at = i * RING_PKT;
	pl = len - at < RING_PKT ? len - at : RING_PKT;
	if (at + pl <= alen)
	    bcopy((void *)(a + at), g->buf[k], pl);
	else if (at >= alen)
	    bcopy((void *)(b + at - alen), g->buf[k], pl);
	else {
	    bcopy((void *)(a + at), g->buf[k], alen - at);
	    bcopy((void *)b, g->buf[k] + alen - at, pl - (alen - at));
	}
	g->td[k]->token = TOK(PID_OUT, g->addr, g->ep, k & 1, pl);
    }
    for (i = n - 1; i >= 0; i--)	/* the first one last: all or nothing */
	g->td[(g->head + i) % RING_N]->status = TD_ACTIVE | TD_CERR3;
    g->head = (g->head + n) % RING_N;
    g->used += n;
    return 1;
}

int
uhci_net_recv(uhci_t *u, unsigned char *out)
{
    uhci_ring_t *g = &u->ring[1];
    unsigned s;
    int n, k = g->head;

    if (!g->on)
	return NET_NONE;
    s = g->td[k]->status;
    if (s & TD_ACTIVE)
	return NET_NONE;
    if (s & TD_ERRMASK)
	return (s & TD_STALLED) && !(s & (TD_CRCTO | TD_BABBLE)) ? UR_STALL : UR_ERROR;
    n = TD_ACTLEN(s);
    if (n > RING_PKT)
	n = RING_PKT;
    bcopy(g->buf[k], out, n);
    g->td[k]->status = TD_ACTIVE | TD_CERR3;
    g->head = (k + 1) % RING_N;
    return n;
}
