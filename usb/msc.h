/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Klaus Matthias Marx
 *
 * Adapted for Rhapsody DR2 from SLSX openstep-drivers usbmsc.h (see LICENSE.SLSX).
 * Mass Storage Class, Bulk-Only Transport.
 */
#ifndef _MSC_H_
#define _MSC_H_

#include "uhci.h"

#define CSW_GOOD	0
#define CSW_FAILED	1
#define CSW_PHASE	2

typedef struct {
    int		config, ifnum, protocol, subclass;
    int		epIn, epOut, mpsIn, mpsOut;
} mscinfo_t;

typedef struct {
    uhci_t	*u;
    usbdev_t	*d;
    int		ifnum, epIn, epOut, maxLun, verbose;
    unsigned	tag;
} msc_t;

int  usb_set_config(uhci_t *u, usbdev_t *d, int value);
int  usb_clear_halt(uhci_t *u, usbdev_t *d, int ep, int in);
int  msc_init(msc_t *m, uhci_t *u, usbdev_t *d, const mscinfo_t *info);
void msc_reset_recovery(msc_t *m);
int  msc_command(msc_t *m, int lun, const unsigned char *cdb, int cdbLen, int in, vm_task_t task, void *data,
		 int len, int *actual, int timeoutMs);

#endif
