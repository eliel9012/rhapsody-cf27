/*
 *  ether_rhapsody.cpp - Ethernet for the Mac on Rhapsody DR2
 *
 *  slirp is a small router inside the program: the Mac gets 10.0.2.15 by
 *  DHCP and its connections leave as ordinary sockets of Rhapsody, so they
 *  work over the network card or over PPP and need no root.
 *  Everything runs on the main thread, at the 60 Hz interrupt.
 *
 *  GNU General Public License, version 2 or later.
 */
#include "sysdeps.h"
#include <map>
#include "cpu_emulation.h"
#include "main.h"
#include "macos_util.h"
#include "prefs.h"
#include "ether.h"
#include "ether_defs.h"

extern "C" {
int slirp_init(void);
int slirp_select_fill(int *nfds, fd_set *r, fd_set *w, fd_set *x);
void slirp_select_poll(fd_set *r, fd_set *w, fd_set *x);
void slirp_input(const uint8 *packet, int len);
int slirp_can_output(void);
void slirp_output(const uint8 *packet, int len);
}

static bool on, busy;
static map<uint16, uint32> protocols;

/* Packets on their way to the Mac */
enum { QUEUE = 64 };
static struct { int len; uint8 data[1516]; } queue[QUEUE];
static int first, count;

bool ether_init(void)
{
	const char *s = PrefsFindString("ether");

	if (s && strcmp(s, "none") == 0)
		return false;
	if (slirp_init() < 0) {
		fprintf(stderr, "network: no name server found (/etc/resolv.conf)\n");
		return false;
	}
	static const uint8 a[6] = {0x52, 0x54, 0x00, 0x12, 0x34, 0x56};
	memcpy(ether_addr, a, 6);
	on = true;
	return true;
}

void ether_exit(void) { on = false; }

void ether_reset(void)
{
	protocols.clear();
	count = 0;
}

int16 ether_add_multicast(uint32) { return noErr; }
int16 ether_del_multicast(uint32) { return noErr; }

int16 ether_attach_ph(uint16 type, uint32 handler)
{
	if (protocols.find(type) != protocols.end())
		return lapProtErr;
	protocols[type] = handler;
	return noErr;
}

int16 ether_detach_ph(uint16 type)
{
	if (protocols.erase(type) == 0)
		return lapProtErr;
	return noErr;
}

int16 ether_write(uint32 wds)
{
	uint8 packet[1516];
	uint32 len = 0;

	for (;;) {
		uint32 n = ReadMacInt16(wds);
		if (n == 0)
			break;
		if (len + n > sizeof(packet))
			return eLenErr;
		Mac2Host_memcpy(packet + len, ReadMacInt32(wds + 2), n);
		len += n;
		wds += 6;
	}
	if (len < 14)
		return eLenErr;
	memcpy(packet + 6, ether_addr, 6);
	if (on)
		slirp_input(packet, len);
	return noErr;
}

bool ether_start_udp_thread(int) { return false; }
void ether_stop_udp_thread(void) {}

int slirp_can_output(void) { return count < QUEUE; }

void slirp_output(const uint8 *packet, int len)
{
	if (count == QUEUE || len > (int)sizeof(queue[0].data))
		return;
	int i = (first + count++) % QUEUE;
	queue[i].len = len;
	memcpy(queue[i].data, packet, len);
}

/* DR2 has no inet_ntop() */
extern "C" const char *rh_ntop(int, const void *address, char *text, int)
{
	const uint8 *a = (const uint8 *)address;
	sprintf(text, "%d.%d.%d.%d", a[0], a[1], a[2], a[3]);
	return text;
}

static void deliver(uint8 *p, int len)
{
	if (len < 14)
		return;
	uint16 type = p[12] << 8 | p[13], look = type <= 1500 ? 0 : type;
	if (protocols.find(look) == protocols.end())
		return;
	uint32 handler = protocols[look];
	if (handler == 0)
		return;
	Host2Mac_memcpy(ether_data + ed_RHA, p, 14);

	M68kRegisters r;
	memset(&r, 0, sizeof(r));
	r.d[0] = type;
	r.d[1] = len - 14;
	r.a[0] = (uint32)p + 14;		/* host address, for ReadPacket */
	r.a[3] = ether_data + ed_RHA + 14;
	r.a[4] = ether_data + ed_ReadPacket;
	Execute68k(handler, &r);
}

void EtherInterrupt(void)
{
	/* The handlers run Mac code, which may bring us back here */
	if (!on || busy)
		return;
	busy = true;

	fd_set r, w, x;
	int n = -1;
	struct timeval now = {0, 0};
	FD_ZERO(&r);
	FD_ZERO(&w);
	FD_ZERO(&x);
	slirp_select_fill(&n, &r, &w, &x);
	if (select(n + 1, &r, &w, &x, &now) >= 0)
		slirp_select_poll(&r, &w, &x);

	while (count > 0) {
		static uint8 packet[1516];
		int len = queue[first].len;
		memcpy(packet, queue[first].data, len);
		first = (first + 1) % QUEUE;
		count--;
		deliver(packet, len);
	}
	busy = false;
}
