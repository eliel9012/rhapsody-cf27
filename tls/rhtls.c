/*
 * rhtls.c -- see rhtls.h.  C89, Rhapsody DR2.
 */
#include <sys/types.h>
#include <sys/time.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "bearssl.h"
#include "rhrand.h"
#include "rhtls.h"

#define CACHE	8
/* A clock earlier than this (mid 2025) is certainly wrong: DR2 machines
 * tend to say 1998, and every certificate would be refused. */
#define EARLIEST_TIME	1750000000L

struct rhtls_ctx {
	br_x509_trust_anchor *ta;
	size_t num, max;
	struct {
		char host[256];
		int port;
		br_ssl_session_parameters pp;
	} cache[CACHE];
	int next;
};

struct rhtls {
	br_ssl_client_context sc;
	br_x509_minimal_context xc;
	br_sslio_context io;
	unsigned char iobuf[BR_SSL_BUFSIZE_BIDI];
	int fd, timeout, resumed, timed_out, ioerr;
	rhtls_ctx *ctx;
	char host[256];
	int port;
	char info[64];
};

static char errbuf[1200];

static void
fail(const char *a, const char *b)
{
	sprintf(errbuf, "%.200s%s%.900s", a, b ? ": " : "", b ? b : "");
}

const char *
rhtls_error(void)
{
	return errbuf;
}

/* ---- trust anchors ------------------------------------------------- */

struct buf {
	unsigned char *p;
	size_t len, max;
	int bad;
};

static void
append(void *cc, const void *data, size_t len)
{
	struct buf *b = cc;

	if (b->bad)
		return;
	if (b->len + len > b->max) {
		size_t max = (b->len + len) * 2 + 256;
		unsigned char *p = realloc(b->p, max);

		if (p == NULL) {
			b->bad = 1;
			return;
		}
		b->p = p;
		b->max = max;
	}
	memcpy(b->p + b->len, data, len);
	b->len += len;
}

static unsigned char *
dup_bytes(const unsigned char *p, size_t len)
{
	unsigned char *q = malloc(len ? len : 1);

	if (q != NULL)
		memcpy(q, p, len);
	return q;
}

/* One certificate of the bundle.  Unreadable ones are skipped. */
static int
add_anchor(rhtls_ctx *ctx, const unsigned char *der, size_t len)
{
	static br_x509_decoder_context dc;
	struct buf dn;
	br_x509_pkey *k;
	br_x509_trust_anchor ta;

	memset(&dn, 0, sizeof dn);
	br_x509_decoder_init(&dc, append, &dn);
	br_x509_decoder_push(&dc, der, len);
	k = br_x509_decoder_get_pkey(&dc);
	if (k == NULL || dn.bad) {
		free(dn.p);
		return 0;
	}
	memset(&ta, 0, sizeof ta);
	ta.dn.data = dn.p;
	ta.dn.len = dn.len;
	ta.flags = br_x509_decoder_isCA(&dc) ? BR_X509_TA_CA : 0;
	ta.pkey.key_type = k->key_type;
	if (k->key_type == BR_KEYTYPE_RSA) {
		ta.pkey.key.rsa.n = dup_bytes(k->key.rsa.n, k->key.rsa.nlen);
		ta.pkey.key.rsa.nlen = k->key.rsa.nlen;
		ta.pkey.key.rsa.e = dup_bytes(k->key.rsa.e, k->key.rsa.elen);
		ta.pkey.key.rsa.elen = k->key.rsa.elen;
		if (ta.pkey.key.rsa.n == NULL || ta.pkey.key.rsa.e == NULL)
			return -1;
	} else if (k->key_type == BR_KEYTYPE_EC) {
		ta.pkey.key.ec.curve = k->key.ec.curve;
		ta.pkey.key.ec.q = dup_bytes(k->key.ec.q, k->key.ec.qlen);
		ta.pkey.key.ec.qlen = k->key.ec.qlen;
		if (ta.pkey.key.ec.q == NULL)
			return -1;
	} else {
		free(dn.p);
		return 0;
	}
	if (ctx->num == ctx->max) {
		size_t max = ctx->max * 2 + 64;
		br_x509_trust_anchor *p = realloc(ctx->ta, max * sizeof *p);

		if (p == NULL)
			return -1;
		ctx->ta = p;
		ctx->max = max;
	}
	ctx->ta[ctx->num++] = ta;
	return 0;
}

static int
load_bundle(rhtls_ctx *ctx, FILE *f)
{
	static br_pem_decoder_context pc;
	struct buf der;
	char in[1024];
	const char *p;
	size_t n, used;
	int inside = 0, rc = 0;

	memset(&der, 0, sizeof der);
	br_pem_decoder_init(&pc);
	while (rc == 0 && (n = fread(in, 1, sizeof in, f)) > 0) {
		p = in;
		while (rc == 0 && n > 0) {
			used = br_pem_decoder_push(&pc, p, n);
			p += used;
			n -= used;
			switch (br_pem_decoder_event(&pc)) {
			case BR_PEM_BEGIN_OBJ:
				inside = strcmp(br_pem_decoder_name(&pc),
				    "CERTIFICATE") == 0;
				der.len = 0;
				br_pem_decoder_setdest(&pc,
				    inside ? append : 0, &der);
				break;
			case BR_PEM_END_OBJ:
				if (inside && !der.bad)
					rc = add_anchor(ctx, der.p, der.len);
				inside = 0;
				break;
			case BR_PEM_ERROR:
				rc = -1;
				break;
			}
		}
	}
	if (der.bad)
		rc = -1;
	free(der.p);
	return rc;
}

rhtls_ctx *
rhtls_ctx_new(const char *cafile)
{
	rhtls_ctx *ctx;
	FILE *f;

	if (cafile == NULL)
		cafile = getenv("RHTLS_CA");
	if (cafile == NULL)
		cafile = RHTLS_DEFAULT_CA;
	f = fopen(cafile, "r");
	if (f == NULL) {
		fail("cannot open the CA bundle", cafile);
		return NULL;
	}
	ctx = calloc(1, sizeof *ctx);
	if (ctx == NULL || load_bundle(ctx, f) != 0 || ctx->num == 0) {
		fail("cannot load the CA bundle", cafile);
		rhtls_ctx_free(ctx);
		ctx = NULL;
	}
	fclose(f);
	return ctx;
}

void
rhtls_ctx_free(rhtls_ctx *ctx)
{
	size_t i;

	if (ctx == NULL)
		return;
	for (i = 0; i < ctx->num; i++) {
		br_x509_trust_anchor *ta = &ctx->ta[i];

		free(ta->dn.data);
		if (ta->pkey.key_type == BR_KEYTYPE_RSA) {
			free(ta->pkey.key.rsa.n);
			free(ta->pkey.key.rsa.e);
		} else
			free(ta->pkey.key.ec.q);
	}
	free(ctx->ta);
	free(ctx);
}

/* ---- sockets ------------------------------------------------------- */

static int
wait_fd(int fd, int writing, int timeout)
{
	fd_set set;
	struct timeval tv;
	int rc;

	do {
		FD_ZERO(&set);
		FD_SET(fd, &set);
		tv.tv_sec = timeout;
		tv.tv_usec = 0;
		rc = select(fd + 1, writing ? NULL : &set,
		    writing ? &set : NULL, NULL, timeout > 0 ? &tv : NULL);
	} while (rc < 0 && errno == EINTR);
	return rc;
}

int
rhtls_tcp(const char *host, int port, int timeout)
{
	struct sockaddr_in sa;
	struct hostent *he = NULL;
	unsigned long addr;
	char **ap, *list[2];
	struct in_addr one;
	int fd, on, off = 0, err, i;
	int len;

	signal(SIGPIPE, SIG_IGN);
	addr = inet_addr(host);
	if (addr != (unsigned long)-1) {
		one.s_addr = addr;
		list[0] = (char *)&one;
		list[1] = NULL;
		ap = list;
	} else {
		he = gethostbyname(host);
		if (he == NULL || he->h_addrtype != AF_INET) {
			fail("unknown host", host);
			return -1;
		}
		ap = he->h_addr_list;
	}
	err = 0;
	for (i = 0; ap[i] != NULL; i++) {
		fd = socket(AF_INET, SOCK_STREAM, 0);
		if (fd < 0) {
			err = errno;
			break;
		}
		memset(&sa, 0, sizeof sa);
		sa.sin_family = AF_INET;
		sa.sin_port = htons(port);
		memcpy(&sa.sin_addr, ap[i], 4);
		on = 1;
		ioctl(fd, FIONBIO, &on);
		err = 0;
		if (connect(fd, (struct sockaddr *)&sa, sizeof sa) != 0) {
			if (errno != EINPROGRESS)
				err = errno;
			else if (wait_fd(fd, 1, timeout) <= 0)
				err = ETIMEDOUT;
			else {
				len = sizeof err;
				if (getsockopt(fd, SOL_SOCKET, SO_ERROR,
				    (char *)&err, &len) != 0)
					err = errno;
			}
		}
		if (err == 0) {
			ioctl(fd, FIONBIO, &off);
			return fd;
		}
		close(fd);
	}
	fail("cannot connect", strerror(err));
	return -1;
}

static int
low_read(void *cc, unsigned char *buf, size_t len)
{
	rhtls *t = cc;
	int n;

	for (;;) {
		if (wait_fd(t->fd, 0, t->timeout) <= 0) {
			t->timed_out = 1;
			return -1;
		}
		n = read(t->fd, buf, len);
		if (n < 0 && errno == EINTR)
			continue;
		if (n < 0)
			t->ioerr = errno;
		return n > 0 ? n : -1;
	}
}

static int
low_write(void *cc, const unsigned char *buf, size_t len)
{
	rhtls *t = cc;
	int n;

	for (;;) {
		if (wait_fd(t->fd, 1, t->timeout) <= 0) {
			t->timed_out = 1;
			return -1;
		}
		n = write(t->fd, buf, len);
		if (n < 0 && errno == EINTR)
			continue;
		if (n < 0)
			t->ioerr = errno;
		return n > 0 ? n : -1;
	}
}

/* ---- TLS ----------------------------------------------------------- */

static const char *
describe(int err)
{
	static char other[80];

	switch (err) {
	case BR_ERR_X509_EXPIRED:
		return "certificate expired or not yet valid (check the date)";
	case BR_ERR_X509_NOT_TRUSTED:
		return "certificate not signed by a trusted authority";
	case BR_ERR_X509_BAD_SERVER_NAME:
		return "certificate is for another host name";
	case BR_ERR_X509_WEAK_PUBLIC_KEY:
		return "certificate key too weak";
	case BR_ERR_X509_BAD_SIGNATURE:
		return "bad signature in certificate chain";
	case BR_ERR_X509_CRITICAL_EXTENSION:
		return "certificate has an unsupported critical extension";
	case BR_ERR_X509_UNSUPPORTED:
		return "unsupported feature in certificate chain";
	case BR_ERR_UNSUPPORTED_VERSION:
		return "the server does not speak TLS 1.2";
	case BR_ERR_BAD_VERSION:
		return "bad protocol version from the server";
	case BR_ERR_NO_RANDOM:
		return "no random seed";
	}
	if (err >= BR_ERR_RECV_FATAL_ALERT && err < BR_ERR_SEND_FATAL_ALERT) {
		sprintf(other, "the server refused (TLS alert %d)",
		    err - BR_ERR_RECV_FATAL_ALERT);
		return other;
	}
	sprintf(other, "TLS error %d", err);
	return other;
}

static void
why(rhtls *t, const char *what)
{
	int err = br_ssl_engine_last_error(&t->sc.eng);

	if (t->timed_out)
		fail(what, "timed out");
	else if (err != BR_ERR_OK && err != BR_ERR_IO)
		fail(what, describe(err));
	else
		fail(what, t->ioerr ? strerror(t->ioerr) :
		    "connection closed without the TLS close message");
}

static const uint16_t suites[] = {
	BR_TLS_ECDHE_ECDSA_WITH_CHACHA20_POLY1305_SHA256,
	BR_TLS_ECDHE_RSA_WITH_CHACHA20_POLY1305_SHA256,
	BR_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256,
	BR_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256,
	BR_TLS_ECDHE_ECDSA_WITH_AES_256_GCM_SHA384,
	BR_TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384,
	BR_TLS_ECDHE_ECDSA_WITH_AES_128_CBC_SHA256,
	BR_TLS_ECDHE_RSA_WITH_AES_128_CBC_SHA256,
	BR_TLS_ECDHE_ECDSA_WITH_AES_128_CBC_SHA,
	BR_TLS_ECDHE_RSA_WITH_AES_128_CBC_SHA,
	BR_TLS_ECDHE_ECDSA_WITH_AES_256_CBC_SHA,
	BR_TLS_ECDHE_RSA_WITH_AES_256_CBC_SHA
};

rhtls *
rhtls_start(rhtls_ctx *ctx, int fd, const char *host, int port, int timeout)
{
	rhtls *t = NULL;
	unsigned char seed[32];
	br_ssl_session_parameters pp;
	int i, resume = 0;

	if ((long)time(NULL) < EARLIEST_TIME) {
		fail("the clock is wrong; set it with date(1)", NULL);
		goto bad;
	}
	if (strlen(host) >= sizeof t->host || *host == '\0') {
		fail("bad host name", NULL);
		goto bad;
	}
	if (rhrand_bytes(seed, sizeof seed) != 0) {
		fail(rhrand_error(), NULL);
		goto bad;
	}
	t = calloc(1, sizeof *t);
	if (t == NULL) {
		fail("out of memory", NULL);
		goto bad;
	}
	t->ctx = ctx;
	t->fd = fd;
	t->timeout = timeout;
	t->port = port;
	strcpy(t->host, host);

	br_ssl_client_init_full(&t->sc, &t->xc, ctx->ta, ctx->num);
	br_ssl_engine_set_versions(&t->sc.eng, BR_TLS12, BR_TLS12);
	br_ssl_engine_set_suites(&t->sc.eng, suites,
	    sizeof suites / sizeof suites[0]);
	br_ssl_engine_add_flags(&t->sc.eng, BR_OPT_NO_RENEGOTIATION);
	br_x509_minimal_set_minrsa(&t->xc, 256);	/* 2048 bits */
	br_x509_minimal_set_hash(&t->xc, br_md5_ID, 0);
	br_x509_minimal_set_hash(&t->xc, br_sha1_ID, 0);
	br_ssl_engine_set_buffer(&t->sc.eng, t->iobuf, sizeof t->iobuf, 1);
	br_ssl_engine_inject_entropy(&t->sc.eng, seed, sizeof seed);
	memset(seed, 0, sizeof seed);
	for (i = 0; i < CACHE; i++)
		if (ctx->cache[i].port == port
		    && strcmp(ctx->cache[i].host, host) == 0) {
			pp = ctx->cache[i].pp;
			br_ssl_engine_set_session_parameters(&t->sc.eng, &pp);
			resume = 1;
		}
	if (!br_ssl_client_reset(&t->sc, t->host, resume)) {
		fail("TLS set up", describe(
		    br_ssl_engine_last_error(&t->sc.eng)));
		goto bad;
	}
	br_sslio_init(&t->io, &t->sc.eng, low_read, t, low_write, t);
	/* flush drives the handshake to the point where data may be sent */
	if (br_sslio_flush(&t->io) != 0) {
		why(t, "TLS handshake failed");
		goto bad;
	}
	if (resume) {
		br_ssl_session_parameters now;

		br_ssl_engine_get_session_parameters(&t->sc.eng, &now);
		t->resumed = now.session_id_len == pp.session_id_len
		    && memcmp(now.session_id, pp.session_id,
		    pp.session_id_len) == 0;
	}
	return t;
bad:
	close(fd);
	free(t);
	return NULL;
}

rhtls *
rhtls_connect(rhtls_ctx *ctx, const char *host, int port, int timeout)
{
	int fd = rhtls_tcp(host, port, timeout);

	return fd < 0 ? NULL : rhtls_start(ctx, fd, host, port, timeout);
}

int
rhtls_read(rhtls *t, void *buf, size_t len)
{
	int n = br_sslio_read(&t->io, buf, len);

	if (n > 0)
		return n;
	if ((br_ssl_engine_current_state(&t->sc.eng) & BR_SSL_CLOSED)
	    && br_ssl_engine_last_error(&t->sc.eng) == BR_ERR_OK)
		return 0;
	why(t, "read");
	return -1;
}

int
rhtls_write(rhtls *t, const void *buf, size_t len)
{
	if (br_sslio_write_all(&t->io, buf, len) != 0
	    || br_sslio_flush(&t->io) != 0) {
		why(t, "write");
		return -1;
	}
	return 0;
}

int
rhtls_fd(rhtls *t)
{
	return t->fd;
}

const char *
rhtls_info(rhtls *t)
{
	br_ssl_session_parameters pp;

	br_ssl_engine_get_session_parameters(&t->sc.eng, &pp);
	sprintf(t->info, "TLSv1.%d suite 0x%04x%s", (pp.version & 0xff) - 1,
	    pp.cipher_suite, t->resumed ? " resumed" : "");
	return t->info;
}

void
rhtls_close(rhtls *t)
{
	br_ssl_session_parameters pp;
	rhtls_ctx *ctx;
	int i, err;

	if (t == NULL)
		return;
	ctx = t->ctx;
	err = br_ssl_engine_last_error(&t->sc.eng);
	if (err == BR_ERR_OK || err == BR_ERR_IO) {
		br_ssl_engine_get_session_parameters(&t->sc.eng, &pp);
		if (pp.session_id_len > 0) {
			for (i = 0; i < CACHE; i++)
				if (ctx->cache[i].port == t->port
				    && strcmp(ctx->cache[i].host, t->host) == 0)
					break;
			if (i == CACHE) {
				i = ctx->next;
				ctx->next = (i + 1) % CACHE;
			}
			strcpy(ctx->cache[i].host, t->host);
			ctx->cache[i].port = t->port;
			ctx->cache[i].pp = pp;
		}
	}
	/* send our close message; do not wait long for the server's */
	if (err == BR_ERR_OK) {
		br_ssl_engine_close(&t->sc.eng);
		t->timeout = 2;
		br_sslio_flush(&t->io);
	}
	close(t->fd);
	free(t);
}
