/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Klaus Matthias Marx
 */
/*
 * Adapted for Rhapsody DR2 from SLSX openstep-drivers (see LICENSE.SLSX): interrupt-IN pipes added.
 */
/*
 * uhci.h - minimal polled UHCI host controller core for OPENSTEP 4.2 DriverKit (Intel PIIX4, 8086:7112).
 * Hardware reference: Intel UHCI spec 1.1, FreeBSD/NetBSD uhci.c + uhcireg.h (BSD licence).
 *
 * Design: one queue head hangs off all 1024 frame-list entries. A transfer is a chain of TDs (depth-first,
 * so a whole chain can run inside one frame) that is put into the QH element pointer; the caller polls until
 * the chain is finished. No interrupts are used (USBINTR = 0), so the shared IRQ 11 (CS4614) is untouched.
 * Not re-entrant: the caller serialises (probe context or the driver's single I/O thread).
 */
#ifndef _UHCI_H_
#define _UHCI_H_

#include <mach/mach_types.h>

/* I/O registers (offsets from USBBA) */
#define UHCI_CMD	0x00
#define UHCI_STS	0x02
#define UHCI_INTR	0x04
#define UHCI_FRNUM	0x06
#define UHCI_FLBASE	0x08
#define UHCI_SOF	0x0c
#define UHCI_PORTSC(n)	(0x10 + 2 * (n))

#define CMD_RS		0x0001
#define CMD_HCRESET	0x0002
#define CMD_GRESET	0x0004
#define CMD_EGSM	0x0008
#define CMD_CF		0x0040
#define CMD_MAXP	0x0080

#define STS_USBINT	0x0001
#define STS_ERRINT	0x0002
#define STS_RD		0x0004
#define STS_HSE		0x0008
#define STS_HCPE	0x0010
#define STS_HCH		0x0020

#define PS_CCS		0x0001
#define PS_CSC		0x0002
#define PS_PE		0x0004
#define PS_PEC		0x0008
#define PS_LSDA		0x0100
#define PS_PR		0x0200
#define PS_SUSP		0x1000
#define PS_RWC		(PS_CSC | PS_PEC)

/* link pointers */
#define LP_T		0x1
#define LP_Q		0x2
#define LP_VF		0x4

/* TD control/status */
#define TD_SPD		(1 << 29)
#define TD_CERR3	(3 << 27)
#define TD_LS		(1 << 26)
#define TD_IOC		(1 << 24)
#define TD_ACTIVE	(1 << 23)
#define TD_STALLED	(1 << 22)
#define TD_DBUFERR	(1 << 21)
#define TD_BABBLE	(1 << 20)
#define TD_NAK		(1 << 19)
#define TD_CRCTO	(1 << 18)
#define TD_BITSTUFF	(1 << 17)
#define TD_ERRMASK	(TD_STALLED | TD_DBUFERR | TD_BABBLE | TD_CRCTO | TD_BITSTUFF)
#define TD_ACTLEN(s)	((((s) & 0x7ff) + 1) & 0x7ff)

/* TD token */
#define PID_SETUP	0x2d
#define PID_IN		0x69
#define PID_OUT		0xe1
#define TOK(pid, addr, ep, tog, len) \
	((((unsigned)((len) - 1) & 0x7ff) << 21) | ((tog) ? (1 << 19) : 0) | \
	 (((ep) & 0xf) << 15) | (((addr) & 0x7f) << 8) | (pid))

typedef struct {
    volatile unsigned link;
    volatile unsigned status;
    volatile unsigned token;
    volatile unsigned buffer;
    unsigned pad[4];		/* 32-byte slots */
} uhci_td_t;

typedef struct {
    volatile unsigned head;
    volatile unsigned element;
    unsigned pad[6];
} uhci_qh_t;

#define UHCI_NTD	256		/* TD pool (8 KB): max 256 packets = 16 KB of bulk data per chain */
#define UHCI_BOUNCE	4096

#define UHCI_NPIPE	8		/* interrupt-IN pipes (keyboards, mice) */
#define HID_BUF	8

struct usbdev;
typedef struct {
    struct usbdev *d;			/* 0: free */
    int		ep, len, tog;
} uhci_pipe_t;

/* transfer results */
#define UR_OK		0
#define UR_SHORT	1		/* IN transfer ended with a short packet (not an error) */
#define UR_STALL	-1
#define UR_TIMEOUT	-2
#define UR_ERROR	-3		/* CRC/timeout, babble, bit stuff, buffer error */
#define UR_NOMEM	-4
#define UR_BADARG	-5

/*
 * A circular bulk queue for the network: each TD owns one 64-byte buffer and
 * the controller goes round by itself, waiting at the first TD that is not
 * active.  The number of TDs is even, so each one always has the same toggle.
 */
#define RING_PKT	64		/* full speed bulk packet */
#define RING_N		256		/* 16 KB: more than the bus carries in 10 ms */
typedef struct {
    uhci_qh_t	*qh;
    unsigned	qhPhys;
    uhci_td_t	*td[RING_N];
    unsigned	tdPhys[RING_N];
    unsigned char *buf[RING_N];
    unsigned	bufPhys[RING_N];
    int		on, addr, ep;
    int		head;			/* next TD to look at (in) or to fill (out) */
    int		tail, used;		/* out: oldest TD not yet reaped */
} uhci_ring_t;

typedef struct uhci {
    unsigned	iobase;
    char	*flRaw, *poolRaw, *bounceRaw;	/* IOMallocLow allocations (freed in uhci_free) */
    int		flRawSize, poolRawSize, bounceRawSize;
    unsigned	*fl;			/* frame list, 1024 entries, 4 KB aligned */
    unsigned	flPhys;
    uhci_qh_t	*qh;
    unsigned	qhPhys;
    uhci_td_t	*td;			/* UHCI_NTD TDs */
    unsigned	tdPhys[UHCI_NTD];
    unsigned char *bounce;		/* page for setup packets / small data */
    unsigned	bouncePhys;
    int		verbose;
    unsigned	lastStatus;		/* status word of the TD that ended the last transfer */
    /* interrupt pipes: one QH and one TD each, chained in front of the control/bulk QH */
    char	*intrRaw;
    int		intrRawSize;
    uhci_qh_t	*iqh;
    uhci_td_t	*itd;
    unsigned char *ibuf;
    unsigned	iqhPhys[UHCI_NPIPE], itdPhys[UHCI_NPIPE], ibufPhys[UHCI_NPIPE];
    uhci_pipe_t	pipe[UHCI_NPIPE];
    /* network rings, chained behind the control/bulk QH: [0] out, [1] in */
    char	*netRaw[2];
    int		netRawSize;
    uhci_ring_t	ring[2];
} uhci_t;

/* one USB device (address + speed + ep0 size + bulk toggles) */
typedef struct usbdev {
    int		addr;
    int		lowspeed;
    int		mps0;
    int		toggle[2][16];		/* [in?1:0][ep] data toggle */
    int		mps[2][16];		/* [in?1:0][ep] max packet size */
} usbdev_t;

int  uhci_alloc(uhci_t *u, unsigned iobase);
void uhci_free(uhci_t *u);
int  uhci_start(uhci_t *u);
void uhci_stop(uhci_t *u);
int  uhci_port_reset(uhci_t *u, int port);	/* returns PORTSC after reset+enable, or -1 */
int  uhci_control(uhci_t *u, usbdev_t *d, const unsigned char setup[8], void *data, int len, int *actual,
		  int timeoutMs);
int  uhci_bulk(uhci_t *u, usbdev_t *d, int ep, int in, vm_task_t task, void *data, int len, int *actual,
	       int timeoutMs);
const char *uhci_errstr(int r);
/* periodic IN transfers: the controller retries every frame until the device has data */
int  uhci_pipe_open(uhci_t *u, usbdev_t *d, int ep, int mps);	/* returns pipe number or -1 */
void uhci_pipe_close(uhci_t *u, int p);
int  uhci_pipe_poll(uhci_t *u, int p, unsigned char *out);	/* bytes received, 0 none, <0 UR_* */
/* network rings; the caller keeps other threads out (splimp) */
int  uhci_net_start(uhci_t *u, usbdev_t *d, int epOut, int epIn);
void uhci_net_stop(uhci_t *u);
int  uhci_net_send(uhci_t *u, const unsigned char *a, int alen, const unsigned char *b, int blen);
			/* one transfer made of two pieces: 1 queued, 0 no room, <0 UR_* */
int  uhci_net_recv(uhci_t *u, unsigned char *out);	/* next packet: 0..64 bytes, -10 none, else UR_* */
#define NET_NONE	-10

#endif
