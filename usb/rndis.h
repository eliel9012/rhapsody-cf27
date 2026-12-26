/*
 * RNDIS: the network adapter that a Linux board (Raspberry Pi Zero, "gadget
 * mode") shows on its USB port.  Host side, written from the Remote NDIS
 * specification 1.1.
 */
#ifndef _RNDIS_H_
#define _RNDIS_H_

#include "usb.h"

#define RNDIS_HDR	44		/* REMOTE_NDIS_PACKET_MSG */
#define ETH_MAX		1514

/* takes the messages apart as the 64-byte packets come in */
typedef struct {
    unsigned char buf[RNDIS_HDR + ETH_MAX + 64 + 512];
    int		len;
    int		skip;			/* a message that does not fit: wait for the next transfer */
    unsigned	bad;
} rndis_rx_t;

int  rndis_init(uhci_t *u, usbdev_t *d, const mscinfo_t *info, unsigned char mac[6]);
void rndis_header(unsigned char h[RNDIS_HDR], int frameLen, int *pad);
/* give it one packet; calls "up" once for each Ethernet frame completed */
void rndis_input(rndis_rx_t *x, const unsigned char *pkt, int n, void (*up)(void *, unsigned char *, int),
		 void *arg);

#endif
