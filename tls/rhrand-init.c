/*
 * rhrand-init: make the seed file that rhrand needs.
 *
 * usage: rhrand-init              type at the keyboard (recommended)
 *        rhrand-init -f FILE      take 32+ random bytes made on another machine
 *        rhrand-init -j           unattended: timing jitter only (weaker)
 *        rhrand-init -o N         print N random bytes in hex (self-test)
 *
 * An existing seed is always mixed into the new one.
 */
#include <sys/types.h>
#include <sys/time.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

#include "bearssl.h"
#include "rhrand.h"

#define KEYS_WANTED	160
#define JITTER_SAMPLES	4096

static br_sha256_context pool;
static struct termios saved;

static unsigned long
stamp(void)
{
	unsigned long t[2];
	struct timeval tv;

	__asm__ __volatile__(".byte 0x0f,0x31" : "=a" (t[0]), "=d" (t[1]));
	gettimeofday(&tv, NULL);
	br_sha256_update(&pool, t, sizeof t);
	br_sha256_update(&pool, &tv, sizeof tv);
	return t[0];
}

/* What the machine can say about itself.  Mostly guessable; no credit. */
static void
statistics(void)
{
	static const char *const cmds[] = {
		"/bin/ps auxww", "/usr/sbin/netstat -in", "/usr/sbin/netstat -s",
		"/usr/bin/vm_stat", "/usr/sbin/iostat", "/bin/df",
		"/bin/ls -lT / /tmp /var/log /var/run /dev",
		"/usr/bin/uptime", NULL
	};
	char cmd[128], buf[1024];
	FILE *f;
	size_t n;
	int i;

	for (i = 0; cmds[i] != NULL; i++) {
		sprintf(cmd, "%s 2>/dev/null", cmds[i]);
		f = popen(cmd, "r");
		if (f == NULL)
			continue;
		while ((n = fread(buf, 1, sizeof buf, f)) > 0)
			br_sha256_update(&pool, buf, n);
		pclose(f);
		stamp();
	}
}

static void
restore(int sig)
{
	tcsetattr(0, TCSANOW, &saved);
	_exit(128 + sig);
}

static int
keyboard(void)
{
	struct termios raw;
	unsigned char c, prev = 0, prev2 = 0;
	unsigned long t, last = 0;
	int got = 0;

	if (!isatty(0) || tcgetattr(0, &saved) != 0) {
		fprintf(stderr, "rhrand-init: standard input is not a terminal;"
		    " use -f or -j\n");
		return -1;
	}
	signal(SIGINT, restore);
	signal(SIGTERM, restore);
	signal(SIGHUP, restore);
	raw = saved;
	raw.c_lflag &= ~(ICANON | ECHO);
	raw.c_cc[VMIN] = 1;
	raw.c_cc[VTIME] = 0;
	tcsetattr(0, TCSAFLUSH, &raw);
	printf("Type anything, unevenly, until the count reaches zero.\n");
	while (got < KEYS_WANTED) {
		printf("\r%4d ", KEYS_WANTED - got);
		fflush(stdout);
		if (read(0, &c, 1) != 1)
			break;
		br_sha256_update(&pool, &c, 1);
		t = stamp();
		/* No credit for a held key or for pasted text. */
		if (c != prev && c != prev2 && t - last > 1000000UL)
			got++;
		prev2 = prev;
		prev = c;
		last = t;
	}
	tcsetattr(0, TCSAFLUSH, &saved);
	printf("\r   0\n");
	return got >= KEYS_WANTED ? 0 : -1;
}

static int
jitter(void)
{
	static unsigned char seen[65536 / 8];
	unsigned long a, b, d;
	int i, distinct = 0, run = 0, worst = 0, fd;
	unsigned long prev = 0;
	char path[1100];

	sprintf(path, "%.1000s.jitter", rhrand_path());
	printf("Collecting timing jitter (about a minute)...\n");
	fflush(stdout);
	for (i = 0; i < JITTER_SAMPLES; i++) {
		struct timeval nap;

		a = stamp();
		nap.tv_sec = 0;
		nap.tv_usec = 1;
		select(0, NULL, NULL, NULL, &nap);
		if (i % 64 == 0) {	/* and some disk timing */
			fd = open(path, O_WRONLY | O_CREAT, 0600);
			if (fd >= 0) {
				write(fd, seen, 4096);
				fsync(fd);
				close(fd);
			}
		}
		b = stamp();
		d = (b - a) & 0xffff;
		if (!(seen[d >> 3] & (1 << (d & 7)))) {
			seen[d >> 3] |= 1 << (d & 7);
			distinct++;
		}
		run = d == prev ? run + 1 : 0;
		if (run > worst)
			worst = run;
		prev = d;
	}
	unlink(path);
	printf("%d different timings in %d samples, longest repeat %d\n",
	    distinct, JITTER_SAMPLES, worst);
	if (distinct < 1024 || worst > 8) {
		fprintf(stderr, "rhrand-init: the clock here is too regular;"
		    " use the keyboard or -f\n");
		return -1;
	}
	return 0;
}

static int
import(const char *file)
{
	unsigned char buf[4096];
	int fd, n, i, total = 0, diff = 0;
	static char seen[256];

	fd = open(file, O_RDONLY, 0);
	if (fd < 0) {
		perror(file);
		return -1;
	}
	while (total < 65536 && (n = read(fd, buf, sizeof buf)) > 0) {
		br_sha256_update(&pool, buf, n);
		for (i = 0; i < n; i++)
			if (!seen[buf[i]]) {
				seen[buf[i]] = 1;
				diff++;
			}
		total += n;
	}
	close(fd);
	memset(buf, 0, sizeof buf);
	if (total < 32 || diff < 16) {
		fprintf(stderr, "rhrand-init: %s does not look like 32 or more"
		    " random bytes\n", file);
		return -1;
	}
	return 0;
}

int
main(int argc, char **argv)
{
	unsigned char key[RHRAND_SEEDLEN], old[RHRAND_SEEDLEN];
	int rc, i, n;

	umask(077);
	br_sha256_init(&pool);
	stamp();

	if (argc == 3 && strcmp(argv[1], "-o") == 0) {
		for (n = atoi(argv[2]); n > 0; n -= i) {
			i = n > (int)sizeof key ? (int)sizeof key : n;
			if (rhrand_bytes(key, i) != 0) {
				fprintf(stderr, "rhrand-init: %s\n",
				    rhrand_error());
				return 1;
			}
			for (rc = 0; rc < i; rc++)
				printf("%02x", key[rc]);
		}
		printf("\n");
		return 0;
	}
	if (argc == 1)
		rc = keyboard();
	else if (argc == 3 && strcmp(argv[1], "-f") == 0)
		rc = import(argv[2]);
	else if (argc == 2 && strcmp(argv[1], "-j") == 0)
		rc = jitter();
	else {
		fprintf(stderr,
		    "usage: rhrand-init [-f FILE | -j | -o NBYTES]\n");
		return 2;
	}
	if (rc != 0) {
		fprintf(stderr, "rhrand-init: no seed written\n");
		return 1;
	}
	statistics();
	if (rhrand_load(old) == 0)
		br_sha256_update(&pool, old, sizeof old);
	stamp();
	br_sha256_out(&pool, key);
	if (rhrand_store(key) != 0) {
		fprintf(stderr, "rhrand-init: %s\n", rhrand_error());
		return 1;
	}
	memset(key, 0, sizeof key);
	memset(old, 0, sizeof old);
	printf("seed written to %s\n", rhrand_path());
	return 0;
}
