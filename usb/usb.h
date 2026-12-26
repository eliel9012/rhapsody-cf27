/*
 * USB device tree: root ports, hubs, HID boot keyboards and mice, and
 * detection of mass storage.  Polled from one thread; the caller serialises.
 */
#ifndef _USB_H_
#define _USB_H_

#include "msc.h"

#define NDEV	12
#define NHUBPORT 8

enum { K_FREE, K_OTHER, K_HUB, K_KBD, K_MOUSE, K_MSC, K_NET };

typedef struct {
    int		kind;
    usbdev_t	ud;
    int		parent;		/* slot of the hub, -1 for a root port */
    int		port;		/* 0 based */
    int		pipe;		/* HID: interrupt pipe, -1 none */
    int		ifnum;
    int		nports;		/* hub */
    unsigned char prev[8];	/* keyboard: last report */
    mscinfo_t	msc;		/* also used for a network gadget */
    int		ready;		/* mass storage, network: initialised */
    int		failed;		/* network: attempts that failed */
} usbnode_t;

typedef struct {
    uhci_t	*u;
    usbnode_t	node[NDEV];
    int		rootFailed[2];
    unsigned	hubFailed[NDEV];	/* bit per port: enumeration failed, wait for a change */
} usbbus_t;

void usb_init(usbbus_t *b, uhci_t *u);
void usb_check_ports(usbbus_t *b);	/* a few times a second */
void usb_poll_hid(usbbus_t *b);		/* every few milliseconds */

/* provided by input.m */
void input_key(unsigned code, int down);
void input_mouse(int buttons, int dx, int dy);

#endif
