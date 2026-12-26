/*
 * dhcpc - a small DHCP client (RFC 2131) for Rhapsody DR2.
 *
 *	dhcpc [-f [-l SECONDS]] INTERFACE
 *
 * Gets an address, a router and name servers, then stays behind to renew the
 * lease (-f: in front; -l: as if leases were this short, for tests).  It gives up waiting after a while so as not to hold
 * the system's start, but goes on trying in the background.
 * Name servers go to /etc/resolv.upstream, see ../dnsrelay.
 *
 * It needs no packet filter: with address 0.0.0.0 and a default route through
 * the interface itself, the kernel broadcasts from an ordinary socket.
 *
 * C89, for cc-771.4 on DR2.  Copyright (c) 2026 the rhapsody-cf27 authors.
 */
#include <sys/types.h>
#include <sys/param.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <sys/time.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define UPSTREAM	"/etc/resolv.upstream"
#define DURING_PPP	"/etc/resolv.upstream.semppp"	/* see ppp/dial */

#define PPP_UP		"/var/run/ppp-status"

#define DISCOVER	1
#define OFFER		2
#define REQUEST		3
#define ACK		5
#define NAK		6

#define PKTLEN		548	/* what every client and server must take */
#define OPTS		240	/* fixed part and cookie */

struct lease {
	struct in_addr addr, mask, router, server, dns[3];
	int ndns;
	u_long secs, t1, t2;
};

static char *ifname;
static unsigned char mac[6];
static int sock, front;
static int away;		/* in the background, with others using the net */
static u_long shorter;
static u_long xid;
static const unsigned char cookie[4] = { 99, 130, 83, 99 };

static struct in_addr first;		/* our address when the system started */

static void
say(s)
	char *s;
{
	if (front)
		fprintf(stderr, "dhcpc: %s: %s\n", ifname, s);
}

static int
run(cmd)
	char *cmd;
{
	int r = system(cmd);

	if (r)
		say(cmd);
	return r;
}

/* The Ethernet address of the interface. */
static int
hardware()
{
	char buf[4096], *p;
	struct ifconf ifc;
	struct ifreq *ifr;
	struct sockaddr_dl *dl;
	int n;

	ifc.ifc_len = sizeof buf;
	ifc.ifc_buf = buf;
	if (ioctl(sock, SIOCGIFCONF, (char *)&ifc) < 0)
		return -1;
	for (p = buf; p + sizeof *ifr <= buf + ifc.ifc_len; p += n) {
		ifr = (struct ifreq *)p;
		n = IFNAMSIZ + MAX(ifr->ifr_addr.sa_len, sizeof ifr->ifr_addr);
		dl = (struct sockaddr_dl *)&ifr->ifr_addr;
		if (!strncmp(ifr->ifr_name, ifname, IFNAMSIZ) &&
		    dl->sdl_family == AF_LINK && dl->sdl_alen == 6) {
			memcpy(mac, LLADDR(dl), 6);
			return 0;
		}
	}
	return -1;
}

static int
openport()
{
	struct sockaddr_in a;
	int on = 1;

	memset(&a, 0, sizeof a);
	a.sin_family = AF_INET;
	a.sin_port = htons(68);
	if (setsockopt(sock, SOL_SOCKET, SO_BROADCAST, (char *)&on, sizeof on) < 0 ||
	    bind(sock, (struct sockaddr *)&a, sizeof a) < 0) {
		perror("dhcpc: port 68");
		return -1;
	}
	return 0;
}

static unsigned char *
put4(p, code, a)
	unsigned char *p;
	int code;
	struct in_addr a;
{
	*p++ = code;
	*p++ = 4;
	memcpy(p, (char *)&a, 4);
	return p + 4;
}

/*
 * Send a message.  With "bound" the lease is being renewed: the address goes
 * in ciaddr, and the server is not named.
 */
static void
sendmsg_(type, l, bound, to)
	int type, bound;
	struct lease *l;
	struct in_addr to;
{
	unsigned char b[PKTLEN], *p;
	struct sockaddr_in a;
	char host[64];
	u_long x = htonl(xid);

	memset(b, 0, sizeof b);
	b[0] = 1;		/* request */
	b[1] = 1;		/* Ethernet */
	b[2] = 6;
	memcpy(b + 4, (char *)&x, 4);
	if (bound)
		memcpy(b + 12, (char *)&l->addr, 4);
	else
		b[10] = 0x80;	/* no address yet: answer by broadcast */
	memcpy(b + 28, mac, 6);
	memcpy(b + 236, cookie, 4);
	p = b + OPTS;
	*p++ = 53; *p++ = 1; *p++ = type;
	*p++ = 61; *p++ = 7; *p++ = 1;
	memcpy(p, mac, 6);
	p += 6;
	if (type == REQUEST && !bound) {
		p = put4(p, 50, l->addr);
		p = put4(p, 54, l->server);
	}
	if (gethostname(host, sizeof host) == 0) {
		host[sizeof host - 1] = 0;
		host[strcspn(host, ".")] = 0;
		if (host[0] && host[0] != '-') {
			*p++ = 12;
			*p++ = strlen(host);
			memcpy(p, host, strlen(host));
			p += strlen(host);
		}
	}
	*p++ = 55; *p++ = 5;
	*p++ = 1; *p++ = 3; *p++ = 6; *p++ = 51; *p++ = 54;
	*p++ = 255;

	memset(&a, 0, sizeof a);
	a.sin_family = AF_INET;
	a.sin_port = htons(67);
	a.sin_addr = to;
	if (sendto(sock, (char *)b, sizeof b, 0, (struct sockaddr *)&a,
	    sizeof a) < 0)
		say(strerror(errno));
}

static u_long
get4(p)
	unsigned char *p;
{
	return (u_long)p[0] << 24 | (u_long)p[1] << 16 | p[2] << 8 | p[3];
}

/* Read a reply into l; its type, or 0 when it is not for us. */
static int
parse(b, n, l)
	unsigned char *b;
	int n;
	struct lease *l;
{
	unsigned char *p, *end = b + n;
	int type = 0, len, code;

	if (n < OPTS || b[0] != 2 || get4(b + 4) != xid ||
	    memcmp(b + 28, mac, 6) || memcmp(b + 236, cookie, 4))
		return 0;
	memset(l, 0, sizeof *l);
	memcpy((char *)&l->addr, b + 16, 4);
	for (p = b + OPTS; p < end && *p != 255; p += len) {
		if ((code = *p++) == 0) {
			len = 0;
			continue;
		}
		if (p >= end || (len = *p++) > end - p)
			break;
		if (code == 53 && len == 1)
			type = *p;
		else if (len >= 4)
			switch (code) {
			case 1:  memcpy((char *)&l->mask, p, 4); break;
			case 3:  memcpy((char *)&l->router, p, 4); break;
			case 6:
				while (l->ndns < 3 && l->ndns * 4 + 4 <= len) {
					memcpy((char *)&l->dns[l->ndns],
					    p + l->ndns * 4, 4);
					l->ndns++;
				}
				break;
			case 51: l->secs = get4(p); break;
			case 54: memcpy((char *)&l->server, p, 4); break;
			case 58: l->t1 = get4(p); break;
			case 59: l->t2 = get4(p); break;
			}
	}
	if (l->secs == 0)
		l->secs = 3600;
	if (l->secs < 60)
		l->secs = 60;
	if (l->secs > 0x3fffffff)	/* for ever, or as good as */
		l->secs = 0x3fffffff;
	if (shorter)
		l->secs = shorter, l->t1 = l->t2 = 0;
	if (l->t2 == 0 || l->t2 >= l->secs)
		l->t2 = l->secs - l->secs / 8;
	if (l->t1 == 0 || l->t1 >= l->t2)
		l->t1 = l->secs / 2;
	if (l->mask.s_addr == 0)
		l->mask.s_addr = htonl(0xffffff00);
	return type;
}

/* Wait for one of two kinds of reply. */
static int
await(want, other, secs, l)
	int want, other, secs;
	struct lease *l;
{
	unsigned char b[2048];
	struct timeval tv;
	struct lease got;
	time_t end = time((time_t *)0) + secs, left;
	fd_set r;
	int n, type;

	while ((left = end - time((time_t *)0)) > 0 && left <= secs) {
		FD_ZERO(&r);
		FD_SET(sock, &r);
		tv.tv_sec = left;
		tv.tv_usec = 0;
		if (select(sock + 1, &r, (fd_set *)0, (fd_set *)0, &tv) <= 0)
			continue;
		n = recv(sock, (char *)b, sizeof b, 0);
		type = parse(b, n, &got);
		if (type && (type == want || type == other)) {
			if (type != NAK)
				*l = got;
			return type;
		}
	}
	return 0;
}

/*
 * NetInfo and lookupd talk to each other through the address the machine had
 * when they started.  If it goes away they wait for ever, and with them every
 * program that looks up a name or a user: so once it has to leave the
 * Ethernet, it lives on in lo0.  Straight to the kernel, because ifconfig
 * itself asks lookupd.
 */
static void
keepfirst()
{
	struct ifaliasreq a;
	struct sockaddr_in *in;

	if (first.s_addr == 0)
		return;
	memset(&a, 0, sizeof a);
	strcpy(a.ifra_name, "lo0");
	in = (struct sockaddr_in *)&a.ifra_addr;
	in->sin_len = sizeof *in;
	in->sin_family = AF_INET;
	in->sin_addr = first;
	in = (struct sockaddr_in *)&a.ifra_mask;
	in->sin_len = sizeof *in;
	in->sin_family = AF_INET;
	in->sin_addr.s_addr = 0xffffffff;
	if (ioctl(sock, SIOCAIFADDR, (char *)&a) < 0)
		say("cannot keep the first address");
}

static void
unconfigure()
{
	char cmd[256];

	keepfirst();
	sprintf(cmd, "/sbin/ifconfig %s inet 0.0.0.0 up", ifname);
	run(cmd);
	/* A way out for 255.255.255.255: straight on to the wire. */
	system("/sbin/route -n delete default >/dev/null 2>&1");
	run("/sbin/route -n add default -interface 0.0.0.0 >/dev/null");
}

static void
configure(l)
	struct lease *l;
{
	char cmd[256], a[16], m[16], b[16];
	struct in_addr bc;
	FILE *f;
	int i;

	bc.s_addr = l->addr.s_addr | ~l->mask.s_addr;
	strcpy(a, inet_ntoa(l->addr));
	strcpy(m, inet_ntoa(l->mask));
	strcpy(b, inet_ntoa(bc));
	sprintf(cmd, "/sbin/ifconfig %s inet %s netmask %s broadcast %s up",
	    ifname, a, m, b);
	if (first.s_addr != l->addr.s_addr)
		keepfirst();
	run(cmd);
	if (!away)
		first = l->addr;
	system("/sbin/route -n delete default >/dev/null 2>&1");
	if (l->router.s_addr) {
		sprintf(cmd, "/sbin/route -n add default %s >/dev/null",
		    inet_ntoa(l->router));
		run(cmd);
	}
	if (l->ndns &&
	    (f = fopen(access(DURING_PPP, F_OK) ? UPSTREAM : DURING_PPP, "w"))) {
		for (i = 0; i < l->ndns; i++)
			fprintf(f, "%s\n", inet_ntoa(l->dns[i]));
		fclose(f);
	}
	printf("%s: %s", ifname, a);
	if (l->router.s_addr)
		printf(" router %s", inet_ntoa(l->router));
	printf(" for %lu s\n", l->secs);
	fflush(stdout);
}

/*
 * No server: take an address of our own (169.254/16, from the Ethernet one).
 * With 0.0.0.0 on an interface NetInfo never starts, and lookupd and the
 * whole boot wait for it.
 */
static void
fallback()
{
	char cmd[256];

	system("/sbin/route -n delete default >/dev/null 2>&1");
	sprintf(cmd, "/sbin/ifconfig %s inet 169.254.%d.%d netmask 255.255.0.0 "
	    "up", ifname, 1 + mac[4] % 254, mac[5]);
	run(cmd);
	if (!away) {
		sprintf(cmd, "169.254.%d.%d", 1 + mac[4] % 254, mac[5]);
		first.s_addr = inet_addr(cmd);
	}
}

/* Broadcast a message without an address of ours. */
static void
shout(type, l)
	int type;
	struct lease *l;
{
	struct in_addr all;

	all.s_addr = INADDR_BROADCAST;
	if (away)
		unconfigure();
	sendmsg_(type, l, 0, all);
	if (away)
		fallback();
}

/* One attempt at a new lease. */
static int
acquire(l, wait)
	struct lease *l;
	int wait;
{
	xid = random() ^ time((time_t *)0) << 8;
	shout(DISCOVER, l);
	if (!await(OFFER, OFFER, wait, l) || l->server.s_addr == 0)
		return 0;
	shout(REQUEST, l);
	return await(ACK, NAK, wait, l) == ACK;
}

static void
background()
{
	int fd;

	if (front)
		return;
	if (fork())
		_exit(0);
	setsid();
	chdir("/");
	for (fd = 0; fd < 3; fd++)
		if (fd != sock)
			close(fd);
	open("/dev/null", 2);
	dup(0);
	dup(0);
}

/* Keep the lease until it cannot be kept. */
static void
hold(l)
	struct lease *l;
{
	struct lease new;
	struct in_addr to, old;
	time_t start = time((time_t *)0), now;
	int r;

	for (;;) {
		now = time((time_t *)0) - start;
		if (now < 0)			/* somebody set the clock */
			start = time((time_t *)0), now = 0;
		if (now >= l->secs)
			return;
		if (now < l->t1) {
			sleep(MIN(60, l->t1 - now));
			continue;
		}
		to = l->server;
		if (now >= l->t2 || to.s_addr == 0)
			to.s_addr = INADDR_BROADCAST;
		xid = random() ^ now << 8;
		old = l->addr;
		sendmsg_(REQUEST, l, 1, to);
		r = await(ACK, NAK, 5, &new);
		if (r == NAK)
			return;
		if (r == ACK && new.addr.s_addr == old.s_addr) {
			if (new.server.s_addr == 0)
				new.server = l->server;
			*l = new;
			start = time((time_t *)0);
			say("renewed");
		} else if (r == ACK)
			return;
		else
			sleep(MIN(60, MAX(5, (l->secs - now) / 8)));
	}
}

int
main(argc, argv)
	int argc;
	char **argv;
{
	struct lease l;
	struct timeval tv;
	int i;

	if (argc > 1 && !strcmp(argv[1], "-f"))
		front = 1, argc--, argv++;
	if (front && argc > 2 && !strcmp(argv[1], "-l"))
		shorter = atoi(argv[2]), argc -= 2, argv += 2;
	if (argc != 2 || strlen(argv[1]) >= IFNAMSIZ ||
	    strspn(argv[1], "abcdefghijklmnopqrstuvwxyz0123456789") !=
	    strlen(argv[1])) {
		fprintf(stderr, "usage: dhcpc [-f [-l seconds]] interface\n");
		return 1;
	}
	ifname = argv[1];
	if ((sock = socket(AF_INET, SOCK_DGRAM, 0)) < 0 || hardware() < 0) {
		fprintf(stderr, "dhcpc: %s: no such Ethernet interface\n", ifname);
		return 1;
	}
	gettimeofday(&tv, (struct timezone *)0);
	srandom(tv.tv_sec ^ tv.tv_usec << 12 ^ get4(mac + 2));
	memset(&l, 0, sizeof l);
	/* At boot this runs before lo0 is up. DR2's routing table goes wrong
	   when all it holds is 0/8 and the default route below, so give it
	   127.0.0.1 first. */
	run("/sbin/ifconfig lo0 inet 127.0.0.1 netmask 255.0.0.0 up");
	/* No port can be bound before some interface has an address, and at
	   boot none has. */
	unconfigure();
	if (openport() < 0)
		return 1;
	for (;;) {
		for (i = 0; !acquire(&l, i < 3 ? 2 << i : 8); i++) {
			say("no answer");
			if (i == 2 && !away) {
				printf("%s: no DHCP server yet, still trying\n",
				    ifname);
				fflush(stdout);
				fallback();
				background();
				away = 1;
			}
			if (i > 3)
				sleep(30);
			/* Dialled up: the default route is not ours. */
			while (away && access(PPP_UP, F_OK) == 0)
				sleep(10);
		}
		configure(&l);
		if (!away)
			background();
		away = 1;
		hold(&l);
		fallback();
		say("lease lost");
	}
}
