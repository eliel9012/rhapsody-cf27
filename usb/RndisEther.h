#import <driverkit/IOEthernet.h>
#import <driverkit/IONetbufQueue.h>
#import "rndis.h"

@interface RndisEther : IOEthernet
{
    uhci_t	*u;
    IONetwork	*network;
    enet_addr_t	myAddress;
    volatile int link;			/* the rings are running */
    volatile int fault;
    netbuf_t	wait[32];		/* frames the ring had no room for */
    int		waitHead, waitCount;
    rndis_rx_t	rx;
}
- initFor:(uhci_t *)uhci description:(IODeviceDescription *)devDesc;
- (void)linkUp:(usbdev_t *)d info:(mscinfo_t *)info;
- (void)linkDown;
- (int)fault;
- (void)netThread;
- (void)frame:(unsigned char *)p length:(int)n;
@end
