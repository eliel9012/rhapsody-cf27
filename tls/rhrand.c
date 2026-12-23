/*
 * rhrand.c -- see rhrand.h.  C89, Rhapsody DR2 (4.4BSD on Mach).
 */
#include <sys/types.h>
#include <sys/time.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/file.h>
#include <errno.h>
#include <fcntl.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <mach/mach.h>

#include "bearssl.h"
#include "rhrand.h"

static const char magic[8] = { 'R', 'H', 'S', 'E', 'E', 'D', '1', '\n' };
#define FILELEN (8 + RHRAND_SEEDLEN + br_sha256_SIZE)

static br_hmac_drbg_context drbg;
static pid_t seeded_pid;
static char errbuf[1200];

static int
fail(const char *what, const char *detail)
{
	sprintf(errbuf, "%.200s%s%.900s", what, detail ? ": " : "",
	    detail ? detail : "");
	return -1;
}

const char *
rhrand_error(void)
{
	return errbuf;
}

const char *
rhrand_path(void)
{
	static char path[1024];
	const char *p;
	struct passwd *pw;

	p = getenv("RHRAND_SEED");
	if (p != NULL && *p != '\0')
		return p;
	/* The password database, not $HOME: sudo and su keep $HOME. */
	pw = getpwuid(geteuid());
	p = pw != NULL ? pw->pw_dir : getenv("HOME");
	if (p == NULL || strlen(p) > sizeof path - 20)
		return "/nonexistent/.rhrand.seed";
	sprintf(path, "%s/.rhrand.seed", strcmp(p, "/") ? p : "");
	return path;
}

static void
wipe(void *p, size_t n)
{
	volatile unsigned char *v = p;

	while (n-- > 0)
		*v++ = 0;
}

static void
tsc(br_sha256_context *h)
{
	unsigned long t[2];

	__asm__ __volatile__(".byte 0x0f,0x31" : "=a" (t[0]), "=d" (t[1]));
	br_sha256_update(h, t, sizeof t);
}

/* Cheap data that differs from one run to the next.  Not counted on as
 * secret: the secrecy comes from the seed file. */
static void
fresh(unsigned char out[32])
{
	br_sha256_context h;
	struct timeval tv;
	struct rusage ru;
	vm_statistics_data_t vm;
	pid_t ids[2];
	int i;

	br_sha256_init(&h);
	ids[0] = getpid();
	ids[1] = getppid();
	br_sha256_update(&h, ids, sizeof ids);
	for (i = 0; i < 4; i++) {
		struct timeval nap;

		tsc(&h);
		gettimeofday(&tv, NULL);
		br_sha256_update(&h, &tv, sizeof tv);
		nap.tv_sec = 0;
		nap.tv_usec = 1;
		select(0, NULL, NULL, NULL, &nap);	/* wait for a tick */
		tsc(&h);
	}
	if (getrusage(RUSAGE_SELF, &ru) == 0)
		br_sha256_update(&h, &ru, sizeof ru);
	if (vm_statistics(task_self(), &vm) == KERN_SUCCESS)
		br_sha256_update(&h, &vm, sizeof vm);
	tsc(&h);
	br_sha256_out(&h, out);
}

static void
checksum(const unsigned char *buf, unsigned char *sum)
{
	br_sha256_context h;

	br_sha256_init(&h);
	br_sha256_update(&h, buf, 8 + RHRAND_SEEDLEN);
	br_sha256_out(&h, sum);
}

int
rhrand_load(unsigned char key[RHRAND_SEEDLEN])
{
	const char *path = rhrand_path();
	unsigned char buf[FILELEN + 1], sum[br_sha256_SIZE];
	struct stat st;
	int fd, n;

	fd = open(path, O_RDONLY, 0);
	if (fd < 0)
		return fail("no seed file (run rhrand-init)", path);
	if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)
	    || st.st_uid != geteuid() || (st.st_mode & 077) != 0) {
		close(fd);
		return fail("seed file must be a plain file, yours, mode 0600",
		    path);
	}
	n = read(fd, buf, sizeof buf);
	close(fd);
	if (n != FILELEN || memcmp(buf, magic, 8) != 0) {
		wipe(buf, sizeof buf);
		return fail("seed file is damaged (run rhrand-init)", path);
	}
	checksum(buf, sum);
	if (memcmp(sum, buf + 8 + RHRAND_SEEDLEN, sizeof sum) != 0) {
		wipe(buf, sizeof buf);
		return fail("seed file is damaged (run rhrand-init)", path);
	}
	memcpy(key, buf + 8, RHRAND_SEEDLEN);
	wipe(buf, sizeof buf);
	return 0;
}

/* Write to a temporary file, sync, rename: never a half-written seed. */
int
rhrand_store(const unsigned char key[RHRAND_SEEDLEN])
{
	const char *path = rhrand_path();
	unsigned char buf[FILELEN];
	char tmp[1100];
	int fd, ok;

	if (strlen(path) > sizeof tmp - 32)
		return fail("seed path too long", NULL);
	sprintf(tmp, "%s.%ld", path, (long)getpid());
	memcpy(buf, magic, 8);
	memcpy(buf + 8, key, RHRAND_SEEDLEN);
	checksum(buf, buf + 8 + RHRAND_SEEDLEN);
	unlink(tmp);
	fd = open(tmp, O_WRONLY | O_CREAT | O_EXCL, 0600);
	if (fd < 0) {
		wipe(buf, sizeof buf);
		return fail("cannot write the seed file", strerror(errno));
	}
	ok = write(fd, buf, FILELEN) == FILELEN && fsync(fd) == 0;
	ok = close(fd) == 0 && ok;
	wipe(buf, sizeof buf);
	if (!ok || rename(tmp, path) != 0) {
		unlink(tmp);
		return fail("cannot write the seed file", strerror(errno));
	}
	return 0;
}

static void
derive(const unsigned char *key, const char *label, const unsigned char *extra,
    unsigned char *out)
{
	br_hmac_key_context kc;
	br_hmac_context hc;

	br_hmac_key_init(&kc, &br_sha256_vtable, key, RHRAND_SEEDLEN);
	br_hmac_init(&hc, &kc, 0);
	br_hmac_update(&hc, label, strlen(label));
	br_hmac_update(&hc, extra, 32);
	br_hmac_out(&hc, out);
	wipe(&kc, sizeof kc);
	wipe(&hc, sizeof hc);
}

static int
start(void)
{
	unsigned char key[RHRAND_SEEDLEN], next[32], run[32], now[32];
	char lock[1100];
	int fd, rc = -1;

	if (strlen(rhrand_path()) > sizeof lock - 16)
		return fail("seed path too long", NULL);
	sprintf(lock, "%s.lock", rhrand_path());
	fd = open(lock, O_RDWR | O_CREAT, 0600);
	if (fd < 0 || flock(fd, LOCK_EX) != 0) {
		if (fd >= 0)
			close(fd);
		return fail("cannot lock the seed file (run rhrand-init)",
		    lock);
	}
	if (rhrand_load(key) == 0) {
		fresh(now);
		derive(key, "rhrand next seed", now, next);
		derive(key, "rhrand this run", now, run);
		if (rhrand_store(next) == 0) {
			br_hmac_drbg_init(&drbg, &br_sha256_vtable,
			    run, sizeof run);
			br_hmac_drbg_update(&drbg, now, sizeof now);
			seeded_pid = getpid();
			rc = 0;
		}
		wipe(key, sizeof key);
		wipe(next, sizeof next);
		wipe(run, sizeof run);
	}
	close(fd);
	return rc;
}

/* After fork() the child must not repeat the parent's stream. */
static int
ready(void)
{
	if (seeded_pid == getpid())
		return 0;
	return start();
}

void
rhrand_add(const void *data, size_t len)
{
	if (ready() == 0)
		br_hmac_drbg_update(&drbg, data, len);
}

int
rhrand_bytes(void *buf, size_t len)
{
	unsigned char *p = buf, now[32];
	size_t n;

	if (ready() != 0)
		return -1;
	fresh(now);
	br_hmac_drbg_update(&drbg, now, sizeof now);
	while (len > 0) {
		n = len > 4096 ? 4096 : len;
		br_hmac_drbg_generate(&drbg, p, n);
		p += n;
		len -= n;
	}
	return 0;
}
