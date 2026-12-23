/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Klaus Matthias Marx
 */
/*
 * usbmsc.c - see usbmsc.h. References: USB 1.1 ch. 9, USB Mass Storage Class Bulk-Only Transport 1.0,
 * FreeBSD umass.c (BSD licence).
 */
/*
 * Adapted for Rhapsody DR2 from SLSX openstep-drivers usbmsc.c (see LICENSE.SLSX): enumeration moved to usb.c.
 */
#define MACH_USER_API	1

#include <driverkit/generalFuncs.h>
#include <driverkit/i386/ioPorts.h>
#include <kernserv/prototypes.h>
extern void bzero(), bcopy();
#include "msc.h"

#define CTL_TIMEOUT	1000

static void
mksetup(unsigned char *s, int type, int req, int value, int index, int len)
{
    s[0] = type; s[1] = req;
    s[2] = value & 0xff; s[3] = (value >> 8) & 0xff;
    s[4] = index & 0xff; s[5] = (index >> 8) & 0xff;
    s[6] = len & 0xff; s[7] = (len >> 8) & 0xff;
}

int
usb_set_config(uhci_t *u, usbdev_t *d, int value)
{
    unsigned char s[8];

    mksetup(s, 0x00, 9, value, 0, 0);
    return uhci_control(u, d, s, 0, 0, 0, CTL_TIMEOUT);
}

int
usb_clear_halt(uhci_t *u, usbdev_t *d, int ep, int in)
{
    unsigned char s[8];
    int r;

    mksetup(s, 0x02, 1, 0, ep | (in ? 0x80 : 0), 0);
    r = uhci_control(u, d, s, 0, 0, 0, CTL_TIMEOUT);
    d->toggle[in][ep] = 0;
    return r;
}

int
msc_init(msc_t *m, uhci_t *u, usbdev_t *d, const mscinfo_t *info)
{
    unsigned char s[8], lun = 0;
    int r, got = 0;

    bzero(m, sizeof(*m));
    m->u = u; m->d = d;
    m->ifnum = info->ifnum;
    m->epIn = info->epIn;
    m->epOut = info->epOut;
    m->tag = 0x4e655854;	/* "NeXT" */
    if (m->ifnum < 0 || !m->epIn || !m->epOut || info->protocol != 0x50)
	return UR_BADARG;
    d->mps[1][m->epIn] = info->mpsIn;
    d->mps[0][m->epOut] = info->mpsOut;
    d->toggle[1][m->epIn] = d->toggle[0][m->epOut] = 0;
    r = usb_set_config(u, d, info->config);
    if (r != UR_OK)
	return r;
    mksetup(s, 0xa1, 0xfe, 0, m->ifnum, 1);			/* Get Max LUN */
    r = uhci_control(u, d, s, &lun, 1, &got, CTL_TIMEOUT);
    m->maxLun = (r == UR_OK && got == 1 && lun < 16) ? lun : 0;
    return UR_OK;
}

void
msc_reset_recovery(msc_t *m)
{
    unsigned char s[8];

    mksetup(s, 0x21, 0xff, 0, m->ifnum, 0);			/* Bulk-Only Mass Storage Reset */
    uhci_control(m->u, m->d, s, 0, 0, 0, CTL_TIMEOUT);
    IOSleep(10);
    usb_clear_halt(m->u, m->d, m->epIn, 1);
    usb_clear_halt(m->u, m->d, m->epOut, 0);
}

static int
read_csw(msc_t *m, unsigned char *csw, int timeoutMs)
{
    int r, got = 0;

    r = uhci_bulk(m->u, m->d, m->epIn, 1, 0, csw, 13, &got, timeoutMs);
    if (r == UR_STALL) {
	usb_clear_halt(m->u, m->d, m->epIn, 1);
	r = uhci_bulk(m->u, m->d, m->epIn, 1, 0, csw, 13, &got, timeoutMs);
    }
    if (r == UR_SHORT)
	r = UR_OK;
    if (r == UR_OK && got != 13)
	r = UR_ERROR;
    return r;
}

int
msc_command(msc_t *m, int lun, const unsigned char *cdb, int cdbLen, int in, vm_task_t task, void *data,
	    int len, int *actual, int timeoutMs)
{
    unsigned char cbw[31], csw[13];
    unsigned tag = ++m->tag, t;
    int r, got = 0, dr = UR_OK;

    if (actual) *actual = 0;
    if (cdbLen < 1 || cdbLen > 16)
	return UR_BADARG;
    bzero(cbw, sizeof(cbw));
    cbw[0] = 'U'; cbw[1] = 'S'; cbw[2] = 'B'; cbw[3] = 'C';
    cbw[4] = tag; cbw[5] = tag >> 8; cbw[6] = tag >> 16; cbw[7] = tag >> 24;
    cbw[8] = len; cbw[9] = len >> 8; cbw[10] = len >> 16; cbw[11] = len >> 24;
    cbw[12] = (len && in) ? 0x80 : 0x00;
    cbw[13] = lun;
    cbw[14] = cdbLen;
    bcopy((void *)cdb, &cbw[15], cdbLen);

    r = uhci_bulk(m->u, m->d, m->epOut, 0, 0, cbw, 31, 0, CTL_TIMEOUT);
    if (r != UR_OK) {
	if (m->verbose)
	    IOLog("msc: CBW %02x failed: %s (TD %08x)\n", cdb[0], uhci_errstr(r), m->u->lastStatus);
	msc_reset_recovery(m);
	return r;
    }
    if (len) {
	dr = uhci_bulk(m->u, m->d, in ? m->epIn : m->epOut, in, task, data, len, &got, timeoutMs);
	if (actual) *actual = got;
	if (dr == UR_STALL)
	    usb_clear_halt(m->u, m->d, in ? m->epIn : m->epOut, in);
	else if (dr != UR_OK && dr != UR_SHORT) {
	    if (m->verbose)
		IOLog("msc: data phase of %02x failed: %s after %d bytes (TD %08x)\n", cdb[0], uhci_errstr(dr),
		      got, m->u->lastStatus);
	    msc_reset_recovery(m);
	    return dr;
	}
    }
    r = read_csw(m, csw, timeoutMs);
    if (r != UR_OK) {
	if (m->verbose)
	    IOLog("msc: CSW of %02x failed: %s\n", cdb[0], uhci_errstr(r));
	msc_reset_recovery(m);
	return r;
    }
    t = csw[4] | (csw[5] << 8) | (csw[6] << 16) | (csw[7] << 24);
    if (csw[0] != 'U' || csw[1] != 'S' || csw[2] != 'B' || csw[3] != 'S' || t != tag || csw[12] > 2) {
	if (m->verbose)
	    IOLog("msc: bad CSW for %02x (%02x%02x%02x%02x tag %08x/%08x status %d)\n", cdb[0], csw[0], csw[1],
		  csw[2], csw[3], t, tag, csw[12]);
	msc_reset_recovery(m);
	return UR_ERROR;
    }
    if (csw[12] == CSW_PHASE)
	msc_reset_recovery(m);
    return csw[12];
}
