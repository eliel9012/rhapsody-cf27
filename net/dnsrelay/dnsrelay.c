/*
 * dnsrelay - a name server on 127.0.0.1 that passes questions on.
 *
 * Rhapsody DR2's lookupd reads /etc/resolv.conf once, cannot be restarted and
 * waits for minutes on a server that does not answer, at boot too.  So
 * resolv.conf always says 127.0.0.1, and this program knows the real servers:
 * /etc/resolv.upstream, one address per line, read again whenever it changes.
 * PPP and DHCP write that file.  With no server, or none answering, the caller
 * is told so at once instead of being left waiting.
 *
 * C89, for cc-771.4 on DR2.  Copyright (c) 2026 the rhapsody-cf27 authors.
 */
#include <sys/types.h>
#include <sys/param.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define UPSTREAM	"/etc/resolv.upstream"
#define SLOTS		64	/* questions under way */
#define WAIT		3	/* seconds for each try */
#define TRIES		3
#define NSERV		3
#define PACKET		4096

static struct slot {
	int busy, tries, len;
	time_t sent;
	unsigned short id, theirs;	/* ours upstream, the caller's */
	struct sockaddr_in from, asked;
	unsigned char q[512];
} slots[SLOTS];

static struct in_addr serv[NSERV];
static int nserv, in, out;

static void
servers()
{
	static struct stat old;
	struct stat st;
	char line[128];
	FILE *f;

	if (stat(UPSTREAM, &st) < 0) {
		nserv = 0;
		memset(&old, 0, sizeof old);
		return;
	}
	if (st.st_mtime == old.st_mtime && st.st_ino == old.st_ino &&
	    st.st_size == old.st_size && time((time_t *)0) - st.st_mtime > 2)
		return;
	old = st;
	nserv = 0;
	if ((f = fopen(UPSTREAM, "r")) == NULL)
		return;
	while (nserv < NSERV && fgets(line, sizeof line, f) != NULL) {
		line[strcspn(line, " \t\r\n#")] = 0;
		if (line[0] && inet_aton(line, &serv[nserv]) &&
		    serv[nserv].s_addr != htonl(INADDR_LOOPBACK))
			nserv++;
	}
	fclose(f);
}

/* Tell the caller that there is no answer to be had. */
static void
fail(s)
	struct slot *s;
{
	s->q[0] = s->theirs >> 8;
	s->q[1] = s->theirs;
	s->q[2] = (s->q[2] & 0x79) | 0x80;	/* a reply, same opcode */
	s->q[3] = 0x82;				/* SERVFAIL */
	sendto(in, (char *)s->q, s->len, 0, (struct sockaddr *)&s->from,
	    sizeof s->from);
	s->busy = 0;
}

static void
ask(s)
	struct slot *s;
{
	while (s->tries < TRIES && nserv > 0) {
		s->asked.sin_family = AF_INET;
		s->asked.sin_port = htons(53);
		s->asked.sin_addr = serv[s->tries++ % nserv];
		s->sent = time((time_t *)0);
		if (sendto(out, (char *)s->q, s->len, 0,
		    (struct sockaddr *)&s->asked, sizeof s->asked) == s->len)
			return;
	}
	fail(s);
}

static void
question()
{
	unsigned char b[PACKET];
	struct sockaddr_in from;
	struct slot *s, *use = NULL;
	int n, i, len = sizeof from;

	n = recvfrom(in, (char *)b, sizeof b, 0, (struct sockaddr *)&from, &len);
	if (n < 12 || n > sizeof slots[0].q || (b[2] & 0x80))
		return;
	for (i = 0; i < SLOTS; i++)
		if (!slots[i].busy) {
			use = &slots[i];
			break;
		}
	if (use == NULL)		/* full: the oldest one loses */
		for (use = s = slots; s < slots + SLOTS; s++)
			if (s->sent < use->sent)
				use = s;
	s = use;
	s->busy = 1;
	s->tries = 0;
	s->len = n;
	s->from = from;
	memcpy(s->q, b, n);
	s->theirs = b[0] << 8 | b[1];
again:
	s->id = random() >> 8;
	for (i = 0; i < SLOTS; i++)
		if (&slots[i] != s && slots[i].busy && slots[i].id == s->id)
			goto again;
	s->q[0] = s->id >> 8;
	s->q[1] = s->id;
	servers();
	ask(s);
}

static void
answer()
{
	unsigned char b[PACKET];
	struct sockaddr_in from;
	struct slot *s;
	int n, len = sizeof from;

	n = recvfrom(out, (char *)b, sizeof b, 0, (struct sockaddr *)&from, &len);
	if (n < 12 || !(b[2] & 0x80))
		return;
	for (s = slots; s < slots + SLOTS; s++)
		if (s->busy && s->id == (b[0] << 8 | b[1]) &&
		    s->asked.sin_addr.s_addr == from.sin_addr.s_addr &&
		    s->asked.sin_port == from.sin_port) {
			b[0] = s->theirs >> 8;
			b[1] = s->theirs;
			sendto(in, (char *)b, n, 0,
			    (struct sockaddr *)&s->from, sizeof s->from);
			s->busy = 0;
			return;
		}
}

int
main(argc, argv)
	int argc;
	char **argv;
{
	struct sockaddr_in a;
	struct timeval tv;
	struct slot *s;
	fd_set r;
	time_t now;
	int fd;

	in = socket(AF_INET, SOCK_DGRAM, 0);
	out = socket(AF_INET, SOCK_DGRAM, 0);
	memset(&a, 0, sizeof a);
	a.sin_family = AF_INET;
	a.sin_port = htons(53);
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	if (in < 0 || out < 0 || bind(in, (struct sockaddr *)&a, sizeof a) < 0) {
		perror("dnsrelay: 127.0.0.1 port 53");
		return 1;
	}
	gettimeofday(&tv, (struct timezone *)0);
	srandom(tv.tv_sec ^ tv.tv_usec << 12 ^ getpid());
	if (argc < 2 || strcmp(argv[1], "-f")) {	/* -f: stay in front */
		if (fork())
			return 0;
		setsid();
		chdir("/");
		for (fd = 0; fd < 3; fd++)
			close(fd);
	}
	for (;;) {
		FD_ZERO(&r);
		FD_SET(in, &r);
		FD_SET(out, &r);
		tv.tv_sec = 1;
		tv.tv_usec = 0;
		if (select(MAX(in, out) + 1, &r, (fd_set *)0, (fd_set *)0, &tv) > 0) {
			if (FD_ISSET(out, &r))
				answer();
			if (FD_ISSET(in, &r))
				question();
		}
		now = time((time_t *)0);
		for (s = slots; s < slots + SLOTS; s++)
			if (s->busy && (now - s->sent >= WAIT || now < s->sent)) {
				servers();
				ask(s);
			}
	}
}
