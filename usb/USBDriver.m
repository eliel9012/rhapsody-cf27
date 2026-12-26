/*
 * SPDX-License-Identifier: BSD-2-Clause
 * Copyright (c) 2026 Klaus Matthias Marx
 */
/*
 * USBDriver.m - DriverKit driver "UHCIUSB": finds the PIIX4 (or any UHCI)
 * controller, runs the USB thread, and presents the first mass storage device
 * as a removable SCSI disk.  No interrupts are used: the controller is polled,
 * which keeps clear of the IRQ the CF-27 shares among video, sound and CardBus.
 *
 * The SCSI side is adapted for Rhapsody DR2 from UHCIUSB.m in SLSX
 * openstep-drivers (see LICENSE.SLSX).
 */
#define MACH_USER_API	1

#import <driverkit/generalFuncs.h>
#import <driverkit/kernelDriver.h>
#import <driverkit/IOConfigTable.h>
#import <driverkit/i386/ioPorts.h>
#import <kernserv/prototypes.h>
extern void bzero(), bcopy();
#import <bsd/dev/scsireg.h>
#import <driverkit/IODisk.h>
#import "USBDriver.h"
#import "RndisEther.h"

#define DRV		"UHCIUSB"
#define VERSION		"0.2"
#define HOST_ID		7
#define MAX_XFER	(64 * 1024)
#define LOGCMDS		40		/* verbose: log the first N commands */
#define POLL_MS		8		/* keyboard and mouse */
#define PORTS_EVERY	32		/* polls between looks at the ports */

static void
make_sense(esense_reply_t *s, int key, int asc, int ascq)
{
    unsigned char *b = (unsigned char *)s;

    bzero(s, sizeof(*s));
    b[0] = 0x70;
    b[2] = key;
    b[7] = 10;
    b[12] = asc;
    b[13] = ascq;
}

static int
cdb_len(unsigned char *cdb, int given)
{
    if (given)
	return given;
    switch (cdb[0] >> 5) {
    case 0:	return 6;
    case 1:
    case 2:	return 10;
    case 5:	return 12;
    }
    return 10;
}

static unsigned long
pci_read(int bus, int dev, int fn, int reg)
{
    outl(0xcf8, 0x80000000UL | (bus << 16) | (dev << 11) | (fn << 8) | (reg & 0xfc));
    return inl(0xcfc);
}

static void
pci_write(int bus, int dev, int fn, int reg, unsigned long val)
{
    outl(0xcf8, 0x80000000UL | (bus << 16) | (dev << 11) | (fn << 8) | (reg & 0xfc));
    outl(0xcfc, val);
}

static void
usb_thread(void *arg)
{
    [(UHCIUSB *)arg usbThread];
    IOExitThread();
}

@implementation UHCIUSB

+ (BOOL)probe:(IODeviceDescription *)devDesc
{
    static int loaded;
    UHCIUSB *inst;

    if (loaded)
	return NO;
    /* polled: keep DriverKit away from the shared IRQ */
    [devDesc setInterruptList:0 num:0];
    inst = [self alloc];
    if ([inst initFromDeviceDescription:devDesc] == nil)
	return NO;
    loaded = 1;
    return YES;
}

/* called with the lock held: follow the USB tree's mass storage device */
- (void)syncDisk
{
    usbnode_t *x;
    int i, r;

    if (present) {
	x = &bus->node[mscSlot];
	if (x->kind == K_MSC && x->ready)
	    return;
	present = 0;
	unitAttention = 0;
	wentAway = 1;
    }
    for (i = 0; i < NDEV; i++) {
	x = &bus->node[i];
	if (x->kind != K_MSC || x->ready)
	    continue;
	r = msc_init(msc, u, &x->ud, &x->msc);
	if (r != UR_OK) {
	    IOLog("%s: mass storage init failed: %s (subclass %02x protocol %02x)\n", DRV, uhci_errstr(r),
		x->msc.subclass, x->msc.protocol);
	    x->kind = K_OTHER;
	    continue;
	}
	msc->verbose = verbose;
	x->ready = 1;
	mscSlot = i;
	present = 1;
	unitAttention = 1;
	IOLog("%s: mass storage ready, max LUN %d\n", DRV, msc->maxLun);
	return;
    }
}

- (void)checkPorts
{
    usb_check_ports(bus);
    [self syncDisk];
    if (ether)
	[self syncNet];
}

/* called with the lock held: follow the network gadget */
- (void)syncNet
{
    unsigned char mac[6];
    usbnode_t *x;
    int i, r;

    if (netSlot >= 0) {
	x = &bus->node[netSlot];
	if (x->kind == K_NET && x->ready && ![ether fault])
	    return;
	[ether linkDown];
	if (x->kind == K_NET && x->ready) {
	    IOLog("%s: network: %s, starting it again\n", DRV, uhci_errstr([ether fault]));
	    x->ready = 0;
	}
	netSlot = -1;
    }
    for (i = 0; i < NDEV && netSlot < 0; i++) {
	x = &bus->node[i];
	if (x->kind != K_NET || x->ready)
	    continue;
	r = rndis_init(u, &x->ud, &x->msc, mac);
	if (r != UR_OK) {
	    IOLog("%s: RNDIS start failed: %s\n", DRV, uhci_errstr(r));
	    if (++x->failed >= 10)
		x->kind = K_OTHER;
	    continue;
	}
	x->failed = 0;
	x->ready = 1;
	netSlot = i;
	[ether linkUp:&x->ud info:&x->msc];
	IOLog("%s: RNDIS ready on %s, endpoints out %d in %d, gadget says %02x:%02x:%02x:%02x:%02x:%02x\n", DRV,
	    [ether name], x->msc.epOut, x->msc.epIn, mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    }
}

/*
 * One thread does all the polling.  Surprise removal: volCheck only polls a
 * removable drive while it is NOT ready, so tell the disk object when the
 * stick is gone.
 */
- (void)usbThread
{
    int n = 0, gone;
    id owner;

    for (;;) {
	IOSleep(POLL_MS);
	[lock lock];
	usb_poll_hid(bus);
	if (++n >= PORTS_EVERY) {
	    n = 0;
	    [self checkPorts];
	}
	gone = wentAway;
	wentAway = 0;
	owner = diskOwner;
	[lock unlock];
	if (gone && owner && [owner respondsTo:@selector(diskNotReady)]) {
	    IOLog("%s: telling %s the disk went away\n", DRV, [owner name]);
	    [owner diskNotReady];
	}
    }
}

- initFromDeviceDescription:(IODeviceDescription *)devDesc
{
    unsigned long saved, cmd = 0, bar = 0, vid = 0, leg;
    const char *v;
    int lun, r, d, f, found = 0;

    IOLog("%s: v%s USB for UHCI controllers (polled, no IRQ)\n", DRV, VERSION);
    /* DR2's PCI scan does not list the PIIX4's functions 2 and 3, so find the
     * controller through configuration mechanism #1 (class 0c, 03, 00) */
    saved = inl(0xcf8);
    for (d = 0; d < 32 && !found; d++)
	for (f = 0; f < 8 && !found; f++)
	    if (pci_read(0, d, f, 0) != 0xffffffffUL && (pci_read(0, d, f, 0x08) >> 8) == 0x0c0300) {
		vid = pci_read(0, d, f, 0);
		bar = pci_read(0, d, f, 0x20);
		if (!(bar & 1) || !(bar & 0xffe0))
		    continue;
		iobase = bar & 0xffe0;
		cmd = pci_read(0, d, f, 0x04);
		pci_write(0, d, f, 0x04, (cmd & 0xffff) | 0x5);	/* I/O + bus master */
		/* take the controller from the BIOS: no SMI traps on the keyboard
		 * ports, no IRQ routing, clear the status bits */
		leg = pci_read(0, d, f, 0xc0);
		pci_write(0, d, f, 0xc0, (leg & 0xffff0000UL) | 0x8f00);
		IOLog("%s: %04x:%04x at 0:%d.%d, I/O 0x%x, PCI command %04lx, LEGSUP %04lx -> %04lx\n", DRV,
		    (unsigned)(vid & 0xffff), (unsigned)(vid >> 16), d, f, iobase, cmd & 0xffff, leg & 0xffff,
		    pci_read(0, d, f, 0xc0) & 0xffff);
		found = 1;
	    }
    outl(0xcf8, saved);
    if (!found) {
	IOLog("%s: no usable UHCI controller on PCI bus 0\n", DRV);
	return [super free];
    }

    netSlot = -1;
    ether = nil;
    v = [[devDesc configTable] valueForStringKey:"Verbose"];
    verbose = v && (v[0] == 'Y' || v[0] == 'y');
    if (v) [IOConfigTable freeString:v];

    if ([super initFromDeviceDescription:devDesc] == nil)
	return nil;

    u = IOMalloc(sizeof(*u));
    bus = IOMalloc(sizeof(*bus));
    msc = IOMalloc(sizeof(*msc));
    if (!u || !bus || !msc)
	return [self free];
    bzero(u, sizeof(*u));
    bzero(msc, sizeof(*msc));
    r = uhci_alloc(u, iobase);
    if (r != UR_OK) {
	IOLog("%s: uhci_alloc: %s\n", DRV, uhci_errstr(r));
	return [self free];
    }
    u->verbose = verbose;
    if (uhci_start(u) != UR_OK) {
	IOLog("%s: controller start failed\n", DRV);
	return [self free];
    }
    IOLog("%s: controller reset, ports %04x %04x\n", DRV, inw(iobase + UHCI_PORTSC(0)),
	inw(iobase + UHCI_PORTSC(1)));
    usb_init(bus, u);
    lock = [[NXLock alloc] init];
    IOSleep(200);				/* devices reconnect after the global reset */
    [lock lock];
    [self checkPorts];
    [lock unlock];

    for (lun = 0; lun < 8; lun++)
	[self reserveTarget:HOST_ID lun:lun forOwner:self];
    [self registerDevice];
    v = [[devDesc configTable] valueForStringKey:"Network"];
    if (!v || v[0] != 'N')
	ether = [[RndisEther alloc] initFor:u description:devDesc];
    if (v) [IOConfigTable freeString:v];
    IOLog("%s: registered as %s\n", DRV, [self name]);
    IOForkThread(usb_thread, self);
    return self;
}

- free
{
    if (u) {
	if (u->flRaw) {
	    uhci_stop(u);
	    uhci_free(u);
	}
	IOFree(u, sizeof(*u));
	u = 0;
    }
    if (bus) { IOFree(bus, sizeof(*bus)); bus = 0; }
    if (msc) { IOFree(msc, sizeof(*msc)); msc = 0; }
    if (lock) { [lock free]; lock = nil; }
    return [super free];
}

- (sc_status_t)finish:(IOSCSIRequest *)req status:(sc_status_t)st
{
    req->driverStatus = st;
    if (st == SR_IOST_CHKSV || st == SR_IOST_CHKSNV)
	req->scsiStatus = 2;			/* CHECK CONDITION */
    return st;
}

- (sc_status_t)senseKey:(int)key asc:(int)asc ascq:(int)ascq req:(IOSCSIRequest *)req
{
    make_sense(&req->senseData, key, asc, ascq);
    return [self finish:req status:SR_IOST_CHKSV];
}

/* answers while no device is attached: an empty removable drive */
- (sc_status_t)emptyDrive:(IOSCSIRequest *)req op:(int)op buffer:(void *)buffer client:(vm_task_t)client
{
    static const unsigned char inq[36] = {
	0x00, 0x80, 0x02, 0x02, 31, 0, 0, 0,
	'U', 'S', 'B', ' ', ' ', ' ', ' ', ' ',
	'M', 'a', 's', 's', ' ', 'S', 't', 'o', 'r', 'a', 'g', 'e', ' ', ' ', ' ', ' ',
	'0', '.', '1', ' '
    };
    esense_reply_t s;
    int n;

    if (op == 0x12 || op == 0x03) {
	if (client != IOVmTaskSelf())
	    return [self finish:req status:SR_IOST_CMDREJ];
	make_sense(&s, SENSE_NOTREADY, 0x3a, 0);
	n = (op == 0x12) ? 36 : 18;
	if (n > req->maxTransfer)
	    n = req->maxTransfer;
	bcopy(op == 0x12 ? (void *)inq : (void *)&s, buffer, n);
	req->bytesTransferred = n;
	return [self finish:req status:SR_IOST_GOOD];
    }
    return [self senseKey:SENSE_NOTREADY asc:0x3a ascq:0 req:req];
}

- (sc_status_t)executeRequest:(IOSCSIRequest *)req buffer:(void *)buffer client:(vm_task_t)client
{
    unsigned char cdb[16], sense[18];
    int len, op, r, got = 0, timeout;
    sc_status_t st;
    unsigned n;

    bzero(cdb, sizeof(cdb));
    bcopy(&req->cdb, cdb, sizeof(req->cdb) < 16 ? sizeof(req->cdb) : 16);
    len = cdb_len(cdb, req->cdbLength);
    op = cdb[0];
    req->driverStatus = SR_IOST_INVALID;
    req->scsiStatus = 0;
    req->bytesTransferred = 0;
    if (req->target != 0) {
	cmdCount++;
	return [self finish:req status:SR_IOST_SELTO];
    }
    timeout = req->timeoutLength > 2 ? req->timeoutLength * 1000 : 2000;

    [lock lock];
    n = ++cmdCount;
    [self syncDisk];
    if (req->lun > (present ? msc->maxLun : 0)) {
	st = [self finish:req status:SR_IOST_SELTO];
	goto out;
    }
    if (!present) {
	st = [self emptyDrive:req op:op buffer:buffer client:client];
	goto out;
    }
    if (unitAttention && op != 0x12 && op != 0x03) {
	unitAttention = 0;
	st = [self senseKey:SENSE_UNITATTENTION asc:0x28 ascq:0 req:req];	/* medium may have changed */
	goto out;
    }
    if (op == 0x1e) {				/* PREVENT/ALLOW MEDIUM REMOVAL: sticks often reject it */
	st = [self finish:req status:SR_IOST_GOOD];
	goto out;
    }
    if (op == 0x08 || op == 0x0a) {		/* READ(6)/WRITE(6) -> READ(10)/WRITE(10) */
	unsigned lba = ((cdb[1] & 0x1f) << 16) | (cdb[2] << 8) | cdb[3];
	unsigned cnt = cdb[4] ? cdb[4] : 256;
	bzero(cdb, sizeof(cdb));
	cdb[0] = (op == 0x08) ? 0x28 : 0x2a;
	cdb[2] = lba >> 24; cdb[3] = lba >> 16; cdb[4] = lba >> 8; cdb[5] = lba;
	cdb[7] = cnt >> 8; cdb[8] = cnt;
	len = 10;
	op = cdb[0];
    }

    r = msc_command(msc, req->lun, cdb, len, req->read, client, buffer, req->maxTransfer, &got, timeout);
    req->bytesTransferred = got;
    if (r == CSW_GOOD) {
	if (op == 0x12 && got >= 2 && client == IOVmTaskSelf())
	    ((unsigned char *)buffer)[1] |= 0x80;	/* removable, so media changes work */
	st = [self finish:req status:SR_IOST_GOOD];
    } else if (r == CSW_FAILED) {
	unsigned char rs[6] = { 0x03, 0, 0, 0, 18, 0 };
	int sg = 0;
	bzero(sense, sizeof(sense));
	rs[1] = req->lun << 5;
	if (msc_command(msc, req->lun, rs, 6, 1, 0, sense, 18, &sg, 2000) == CSW_GOOD && sg >= 8) {
	    bzero(&req->senseData, sizeof(req->senseData));
	    bcopy(sense, &req->senseData, sg < (int)sizeof(req->senseData) ? sg : sizeof(req->senseData));
	    st = [self finish:req status:SR_IOST_CHKSV];
	} else
	    st = [self finish:req status:SR_IOST_CHKSNV];
    } else if (r == UR_BADARG) {
	IOLog("%s: unaligned buffer %08x for task %08x\n", DRV, (unsigned)buffer, (unsigned)client);
	st = [self finish:req status:SR_IOST_ALIGN];
    } else {
	errCount++;
	if (r == CSW_PHASE)
	    IOLog("%s: phase error on %02x\n", DRV, op);
	else
	    IOLog("%s: %02x failed: %s (TD %08x)\n", DRV, op, uhci_errstr(r), u->lastStatus);
	[self checkPorts];
	if (!present)
	    st = [self senseKey:SENSE_NOTREADY asc:0x3a ascq:0 req:req];
	else
	    st = [self finish:req status:SR_IOST_IOTO];
    }
out:
    if (verbose && (n <= LOGCMDS || st != SR_IOST_GOOD)) {
	unsigned char *k = (unsigned char *)&req->senseData;
	if (op == 0x28 || op == 0x2a)
	    IOLog("%s: #%u %02x lba %u n %u -> st %d bytes %d\n", DRV, n, op,
		  (cdb[2] << 24) | (cdb[3] << 16) | (cdb[4] << 8) | cdb[5], (cdb[7] << 8) | cdb[8], st,
		  req->bytesTransferred);
	else
	    IOLog("%s: #%u lun %d %02x len %d max %d %s client %s -> st %d bytes %d sense %x/%02x/%02x\n", DRV,
		  n, req->lun, op, len, req->maxTransfer, req->read ? "in" : "out",
		  client == IOVmTaskSelf() ? "self" : "other", st, req->bytesTransferred,
		  st == SR_IOST_CHKSV ? (k[2] & 0xf) : 0, st == SR_IOST_CHKSV ? k[12] : 0,
		  st == SR_IOST_CHKSV ? k[13] : 0);
    }
    [lock unlock];
    return st;
}

- (sc_status_t)resetSCSIBus
{
    [lock lock];
    if (present)
	msc_reset_recovery(msc);
    [lock unlock];
    return SR_IOST_GOOD;
}

- (int)reserveTarget:(unsigned char)target lun:(unsigned char)lun forOwner:owner
{
    int r = [super reserveTarget:target lun:lun forOwner:owner];

    if (r == 0 && target == 0 && lun == 0 && owner != self && [owner isKindOf:[IODisk class]]) {
	diskOwner = owner;
	IOLog("%s: target 0 owned by %s\n", DRV, [owner name]);
    }
    return r;
}

- (void)releaseTarget:(unsigned char)target lun:(unsigned char)lun forOwner:owner
{
    if (target == 0 && lun == 0 && owner == diskOwner)
	diskOwner = nil;
    [super releaseTarget:target lun:lun forOwner:owner];
}

- (unsigned)maxTransfer
{
    return MAX_XFER;
}

- (void)getDMAAlignment:(IODMAAlignment *)alignment
{
    alignment->readStart = 64;
    alignment->writeStart = 64;
    alignment->readLength = 0;
    alignment->writeLength = 0;
}

- (int)numberOfTargets
{
    return 8;
}

@end
