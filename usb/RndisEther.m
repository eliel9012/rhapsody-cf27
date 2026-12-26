/*
 * RndisEther.m - the en interface of a USB network gadget (see rndis.h).
 *
 * The interface exists from boot, whether or not the gadget is there: a
 * Raspberry Pi takes longer to start than Rhapsody.  While it is away, frames
 * are dropped, and dhcpc goes on trying in the background.  The address is
 * always the same one, so that the interface does not depend on the gadget.
 *
 * The rings in uhci.c are touched from three places (transmit:, the thread
 * below and the USB thread), always at splimp.  This kernel runs on one CPU.
 */
#define MACH_USER_API	1

#import <driverkit/generalFuncs.h>
#import <driverkit/kernelDriver.h>
#import <kernserv/prototypes.h>
#import <kernserv/i386/spl.h>
#import <net/netbuf.h>
#import "RndisEther.h"
extern void bzero(), bcopy();

#define NWAIT	32

static void
net_thread(void *arg)
{
    [(RndisEther *)arg netThread];
    IOExitThread();
}

static void
frame_up(void *arg, unsigned char *p, int n)
{
    [(RndisEther *)arg frame:p length:n];
}

@implementation RndisEther

- initFor:(uhci_t *)uhci description:(IODeviceDescription *)devDesc
{
    static unsigned char addr[6] = { 0x02, 0x43, 0x46, 0x32, 0x37, 0x01 };

    u = uhci;
    link = fault = waitHead = waitCount = 0;
    bzero(&rx, sizeof(rx));
    bcopy(addr, &myAddress, 6);
    if ([super initFromDeviceDescription:devDesc] == nil)
	return nil;
    [self resetAndEnable:NO];
    network = [super attachToNetworkWithAddress:myAddress];
    if (!network) {
	IOLog("rndis: no network interface\n");
	return [self free];
    }
    IOForkThread(net_thread, self);
    return self;
}

- (BOOL)resetAndEnable:(BOOL)enable
{
    [self setRunning:enable];
    return YES;
}

- (BOOL)enablePromiscuousMode	{ return YES; }
- (void)disablePromiscuousMode	{ }
- (BOOL)enableMulticastMode	{ return YES; }
- (void)disableMulticastMode	{ }

/* 1 sent or given up, 0 no room */
- (int)push:(netbuf_t)nb
{
    static unsigned char tail[RNDIS_HDR + ETH_MAX + 2];
    unsigned char h[RNDIS_HDR];
    int n = nb_size(nb), pad, r;

    if (n > ETH_MAX)
	n = ETH_MAX;
    rndis_header(h, n, &pad);
    if (pad) {
	bcopy(nb_map(nb), tail, n);
	tail[n] = 0;
	r = uhci_net_send(u, h, RNDIS_HDR, tail, n + 1);
    } else
	r = uhci_net_send(u, h, RNDIS_HDR, (unsigned char *)nb_map(nb), n);
    if (r == 0)
	return 0;
    if (r < 0) {
	fault = r;
	[network incrementOutputErrors];
    } else
	[network incrementOutputPackets];
    return 1;
}

- (void)transmit:(netbuf_t)pkt
{
    int s, drop = 0;

    if (!pkt)
	return;
    [self performLoopback:pkt];
    s = splimp();
    if (!link || fault || ![self isRunning])
	drop = 1;
    else if (waitCount || ![self push:pkt]) {
	if (waitCount < NWAIT) {
	    wait[(waitHead + waitCount) % NWAIT] = pkt;
	    waitCount++;
	    pkt = 0;
	} else
	    drop = 1;
    }
    splx(s);
    if (pkt)
	nb_free(pkt);
    if (drop)
	[network incrementOutputErrors];
}

- (void)frame:(unsigned char *)p length:(int)n
{
    netbuf_t nb;

    if (![self isRunning])
	return;
    nb = nb_alloc(n);
    if (!nb) {
	[network incrementInputErrors];
	return;
    }
    bcopy(p, nb_map(nb), n);
    if ([self isUnwantedMulticastPacket:(ether_header_t *)nb_map(nb)]) {
	nb_free(nb);
	return;
    }
    [network handleInputPacket:nb extra:0];
}

- (void)netThread
{
    unsigned char pkt[RING_PKT];
    netbuf_t nb;
    int s, n;

    for (;;) {
	IOSleep(link ? 1 : 100);
	while (link && !fault) {
	    s = splimp();
	    n = link ? uhci_net_recv(u, pkt) : NET_NONE;
	    if (n < 0 && n != NET_NONE)
		fault = n;
	    splx(s);
	    if (n < 0)
		break;
	    rndis_input(&rx, pkt, n, frame_up, self);
	}
	while (waitCount) {
	    nb = 0;
	    s = splimp();
	    if (waitCount && (!link || fault || [self push:wait[waitHead]])) {
		nb = wait[waitHead];
		waitHead = (waitHead + 1) % NWAIT;
		waitCount--;
	    }
	    splx(s);
	    if (!nb)
		break;
	    nb_free(nb);
	}
    }
}

/* the two below come from the USB thread */
- (void)linkUp:(usbdev_t *)d info:(mscinfo_t *)info
{
    int s = splimp();

    rx.len = rx.skip = 0;
    fault = 0;
    uhci_net_start(u, d, info->epOut, info->epIn);
    link = 1;
    splx(s);
}

- (void)linkDown
{
    int s = splimp();

    link = 0;
    uhci_net_stop(u);
    splx(s);
}

- (int)fault
{
    return fault;
}
@end
