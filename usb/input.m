/*
 * Feed USB keyboard and mouse into DR2's event system, through the same two
 * objects the PS/2 drivers report to.  They forward to the window server, so
 * this works in the graphical session, not at a text console.
 */
#define MACH_USER_API	1

#import <driverkit/generalFuncs.h>
#import <driverkit/IODevice.h>
#import <objc/objc-runtime.h>
#include "usb.h"

/* NeXT's PCKeyboardEvent and PCPointerEvent, as in kernel-105.6 */
typedef struct {
    ns_time_t	timeStamp;
    unsigned	keyCode;
    BOOL	goingDown;
} keyev_t;

typedef struct {
    ns_time_t	timeStamp;
    unsigned char data[4];	/* buttons (bit 0 left, 1 right), dx, dy */
} ptrev_t;

@interface Object(USBInput)
- (BOOL)respondsTo:(SEL)sel;
- (void)dispatchKeyboardEvent:(keyev_t *)ev;
- (void)dispatchPointerEvent:(ptrev_t *)ev;
- relativePointerEvent:(int)buttons deltaX:(int)dx deltaY:(int)dy atTime:(ns_time_t)ts;
@end

/* NXEvent button bits */
#define EV_RIGHT	0x01
#define EV_LEFT		0x04

extern int IOGetObjectForDeviceName();

static id
device(const char *name)
{
    id obj = nil;

    if (IOGetObjectForDeviceName((char *)name, &obj) != IO_R_SUCCESS)
	return nil;
    return obj;
}

/* the object a driver instance sends its events to, read from its ivar */
static id
listener(const char *dev, const char *cls, const char *ivar, SEL sel)
{
    id obj = device(dev), who;
    Ivar v;

    if (!obj)
	return nil;
    v = class_getInstanceVariable(objc_getClass(cls), (char *)ivar);
    if (!v)
	return nil;
    who = *(id *)((char *)obj + v->ivar_offset);
    return who && [who respondsTo:sel] ? who : nil;
}

/*
 * The built-in keyboard's driver (PCKeyboard0) is owned by the event system
 * in the graphical session and by the console before it; send where it sends.
 */
void
input_key(unsigned code, int down)
{
    id to = listener("PCKeyboard0", "PS2Keyboard", "_owner", @selector(dispatchKeyboardEvent:));
    keyev_t ev;

    if (!to)
	return;
    IOGetTimestamp(&ev.timeStamp);
    ev.keyCode = code;
    ev.goingDown = down ? YES : NO;
    [to dispatchKeyboardEvent:&ev];
}

/*
 * With a PS/2 pointer present (the CF-27's touchpad) go through its event
 * source, which applies the pointer speed; without one the event system
 * made none, so report straight to the event driver (y grows downwards
 * there).
 */
void
input_mouse(int buttons, int dx, int dy)
{
    id to = listener("PCPointer0", "PCPointer", "target", @selector(dispatchPointerEvent:));
    ptrev_t ev;
    ns_time_t now;

    IOGetTimestamp(&now);
    if (to) {
	ev.timeStamp = now;
	ev.data[0] = 8 | buttons;
	ev.data[1] = dx;
	ev.data[2] = dy;
	ev.data[3] = 0;
	[to dispatchPointerEvent:&ev];
    } else if ((to = device("event0")) != nil)
	[to relativePointerEvent:((buttons & 1) ? EV_LEFT : 0) | ((buttons & 2) ? EV_RIGHT : 0)
	    deltaX:dx deltaY:-dy atTime:now];
}
