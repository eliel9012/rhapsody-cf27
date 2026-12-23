/*
 * SPDX-License-Identifier: BSD-2-Clause
 * See USBDriver.m.
 */
#import <driverkit/IOSCSIController.h>
#import <objc/Object.h>
#import "usb.h"

/* the kernel's lock class; DR2 ships no header for it */
@interface NXLock : Object
- lock;
- unlock;
@end

@interface UHCIUSB : IOSCSIController
{
    uhci_t	*u;
    usbbus_t	*bus;
    msc_t	*msc;
    id		lock;
    id		diskOwner;
    unsigned	iobase;
    int		verbose, present, unitAttention, wentAway, mscSlot;
    unsigned	cmdCount, errCount;
}
- (void)syncDisk;
- (void)checkPorts;
- (void)usbThread;
@end
