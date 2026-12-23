/*
 * https_bear.c -- https for Links on Rhapsody DR2 with BearSSL.  Takes the
 * place of Links' https.c (which needs OpenSSL).
 *
 * The checks are those of tls/rhtls.c, and its code is used for them: the
 * certificate chain, dates and host name are always verified, TLS 1.2 only,
 * no MD5 or SHA-1 signatures, RSA of 2048 bits or more, a seed from rhrand
 * and a plausible clock.  There is no way to accept a bad certificate.
 * Not checked: revocation.
 *
 * (c) 2026 the rhapsody-cf27 authors.  This file is free software; you can
 * redistribute it and/or modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation; either version 2 of
 * the License, or (at your option) any later version.  No warranty.
 */

/* rhtls.c gives the trust anchors, the suites and the error texts. */
#include "rhtls.c"

#include "links.h"

struct rhssl_ctx {
	rhtls_ctx *ta;		/* also holds the session cache */
};

struct rhssl {
	br_ssl_client_context sc;
	br_x509_minimal_context xc;
	unsigned char iobuf[BR_SSL_BUFSIZE_BIDI];
	SSL_CTX *ctx;
	int fd, started, done, error;
	int accepted;		/* bytes taken by SSL_write, not yet all sent */
	char host[256];
	int port;
	br_ssl_session_parameters offered;
	int resume;
};

static SSL_CTX *the_ctx = NULL;

static SSL_CTX *
get_ctx(void)
{
	SSL_CTX *c;

	if (the_ctx)
		return the_ctx;
	c = calloc(1, sizeof *c);
	if (c == NULL)
		return NULL;
	c->ta = rhtls_ctx_new(NULL);
	if (c->ta == NULL) {
		fprintf(stderr, "https: %s\n", rhtls_error());
		free(c);
		return NULL;
	}
	return the_ctx = c;
}

static int
reported(SSL *s, const char *why)
{
	fprintf(stderr, "https: %s: %s\n", s->host, why);
	s->error = SSL_ERROR_SSL;
	return -1;
}

static int
engine_failed(SSL *s)
{
	int err = br_ssl_engine_last_error(&s->sc.eng);

	return reported(s, err == BR_ERR_OK ? "connection closed" :
	    describe(err));
}

int
rhssl_certificate_error(SSL *s)
{
	int err;

	if (s == NULL || s == (SSL *)DUMMY)
		return 0;
	err = br_ssl_engine_last_error(&s->sc.eng);
	return err > BR_ERR_X509_OK && err <= BR_ERR_X509_NOT_TRUSTED;
}

int
SSL_set_fd(SSL *s, int fd)
{
	s->fd = fd;
	return 1;
}

void
SSL_set_tlsext_host_name(SSL *s, const char *host)
{
	if (strlen(host) < sizeof s->host)
		strcpy(s->host, host);
}

static int
start(SSL *s)
{
	unsigned char seed[32];
	rhtls_ctx *ta = s->ctx->ta;
	int i;

	/* without a name BearSSL would not check the name: refuse */
	if (s->host[0] == '\0')
		return reported(s, "https to an IP address is not supported");
	if ((long)time(NULL) < EARLIEST_TIME)
		return reported(s, "the clock is wrong; set it with date(1)");
	if (rhrand_bytes(seed, sizeof seed) != 0)
		return reported(s, rhrand_error());
	br_ssl_client_init_full(&s->sc, &s->xc, ta->ta, ta->num);
	br_ssl_engine_set_versions(&s->sc.eng, BR_TLS12, BR_TLS12);
	br_ssl_engine_set_suites(&s->sc.eng, suites,
	    sizeof suites / sizeof suites[0]);
	br_ssl_engine_add_flags(&s->sc.eng, BR_OPT_NO_RENEGOTIATION);
	br_x509_minimal_set_minrsa(&s->xc, 256);	/* 2048 bits */
	br_x509_minimal_set_hash(&s->xc, br_md5_ID, 0);
	br_x509_minimal_set_hash(&s->xc, br_sha1_ID, 0);
	br_ssl_engine_set_buffer(&s->sc.eng, s->iobuf, sizeof s->iobuf, 1);
	br_ssl_engine_inject_entropy(&s->sc.eng, seed, sizeof seed);
	memset(seed, 0, sizeof seed);
	for (i = 0; i < CACHE; i++)
		if (ta->cache[i].port == s->port
		    && strcmp(ta->cache[i].host, s->host) == 0) {
			s->offered = ta->cache[i].pp;
			br_ssl_engine_set_session_parameters(&s->sc.eng,
			    &s->offered);
			s->resume = 1;
		}
	if (!br_ssl_client_reset(&s->sc, s->host, s->resume))
		return engine_failed(s);
	s->started = 1;
	return 0;
}

static void
remember(SSL *s)
{
	rhtls_ctx *ta = s->ctx->ta;
	br_ssl_session_parameters pp;
	int i;

	br_ssl_engine_get_session_parameters(&s->sc.eng, &pp);
	if (pp.session_id_len == 0)
		return;
	for (i = 0; i < CACHE; i++)
		if (ta->cache[i].port == s->port
		    && strcmp(ta->cache[i].host, s->host) == 0)
			break;
	if (i == CACHE) {
		i = ta->next;
		ta->next = (i + 1) % CACHE;
	}
	strcpy(ta->cache[i].host, s->host);
	ta->cache[i].port = s->port;
	ta->cache[i].pp = pp;
}

/* Send one piece of a waiting record.  1 sent something, -1 cannot now. */
static int
push_out(SSL *s)
{
	unsigned char *p;
	size_t len;
	int n;

	p = br_ssl_engine_sendrec_buf(&s->sc.eng, &len);
	EINTRLOOP(n, (int)write(s->fd, p, len));
	if (n <= 0) {
		if (n < 0 && (errno == EWOULDBLOCK || errno == EAGAIN))
			s->error = SSL_ERROR_WANT_WRITE;
		else
			s->error = SSL_ERROR_SYSCALL;
		return -1;
	}
	br_ssl_engine_sendrec_ack(&s->sc.eng, n);
	return 1;
}

/* Read a piece of a record.  1 got something, 0 end of file, -1 cannot. */
static int
pull_in(SSL *s)
{
	unsigned char *p;
	size_t len;
	int n;

	p = br_ssl_engine_recvrec_buf(&s->sc.eng, &len);
	EINTRLOOP(n, (int)read(s->fd, p, len));
	if (n == 0) {
		/* cut without the TLS close message: maybe truncated */
		errno = ECONNRESET;
		s->error = SSL_ERROR_SYSCALL;
		return 0;
	}
	if (n < 0) {
		s->error = errno == EWOULDBLOCK || errno == EAGAIN ?
		    SSL_ERROR_WANT_READ : SSL_ERROR_SYSCALL;
		return -1;
	}
	br_ssl_engine_recvrec_ack(&s->sc.eng, n);
	return 1;
}

int
SSL_connect(SSL *s)
{
	unsigned st;

	if (!s->started && start(s))
		return -1;
	for (;;) {
		st = br_ssl_engine_current_state(&s->sc.eng);
		if (st & BR_SSL_CLOSED)
			return engine_failed(s);
		if (st & BR_SSL_SENDREC) {
			if (push_out(s) < 0)
				return -1;
		} else if (st & BR_SSL_SENDAPP) {
			s->done = 1;
			remember(s);
			return 1;
		} else if (st & BR_SSL_RECVREC) {
			if (pull_in(s) <= 0)
				return -1;
		} else
			return reported(s, "TLS engine stuck");
	}
}

int
SSL_read(SSL *s, void *buf, int len)
{
	unsigned st;
	unsigned char *p;
	size_t n;

	for (;;) {
		st = br_ssl_engine_current_state(&s->sc.eng);
		if (st & BR_SSL_RECVAPP) {
			p = br_ssl_engine_recvapp_buf(&s->sc.eng, &n);
			if (n > (size_t)len)
				n = len;
			memcpy(buf, p, n);
			br_ssl_engine_recvapp_ack(&s->sc.eng, n);
			return (int)n;
		}
		if (st & BR_SSL_CLOSED) {
			if (br_ssl_engine_last_error(&s->sc.eng) == BR_ERR_OK) {
				s->error = SSL_ERROR_SYSCALL;
				errno = ECONNRESET;
				return 0;	/* closed properly */
			}
			return engine_failed(s);
		}
		if (st & BR_SSL_SENDREC) {
			if (push_out(s) < 0)
				return -1;
		} else if (st & BR_SSL_RECVREC) {
			/* 0 here means cut off: report it as an error, not
			 * as the end of the document */
			if (pull_in(s) <= 0)
				return -1;
		} else
			return reported(s, "TLS engine stuck");
	}
}

int
SSL_write(SSL *s, const void *buf, int len)
{
	unsigned st;
	unsigned char *p;
	size_t n;
	int r;

	for (;;) {
		st = br_ssl_engine_current_state(&s->sc.eng);
		if (st & BR_SSL_CLOSED)
			return engine_failed(s);
		if (st & BR_SSL_SENDREC) {
			if (push_out(s) < 0)
				return -1;
			continue;
		}
		if (s->accepted) {	/* everything is on the wire */
			r = s->accepted;
			s->accepted = 0;
			return r;
		}
		if (!(st & BR_SSL_SENDAPP))
			return reported(s, "cannot send now");
		p = br_ssl_engine_sendapp_buf(&s->sc.eng, &n);
		if (n > (size_t)len)
			n = len;
		memcpy(p, buf, n);
		br_ssl_engine_sendapp_ack(&s->sc.eng, n);
		br_ssl_engine_flush(&s->sc.eng, 0);
		s->accepted = (int)n;
	}
}

int
SSL_get_error(SSL *s, int ret)
{
	return ret > 0 ? SSL_ERROR_NONE : s->error;
}

const char *
SSLeay_version(int what)
{
	return "BearSSL 0.6 (TLS 1.2)";
}

/* ---- what the rest of Links calls ---------------------------------- */

int ssl_asked_for_password;

links_ssl *
getSSL(void)
{
	links_ssl *ssl;
	SSL_CTX *ctx = get_ctx();

	if (ctx == NULL)
		return NULL;
	ssl = mem_alloc(sizeof(links_ssl));
	memset(ssl, 0, sizeof(links_ssl));
	ssl->ctx = ctx;
	ssl->ssl = calloc(1, sizeof(SSL));
	if (ssl->ssl == NULL) {
		mem_free(ssl);
		return NULL;
	}
	ssl->ssl->ctx = ctx;
	ssl->ssl->fd = -1;
	ssl->ssl->port = 443;	/* only tells cached sessions apart */
	return ssl;
}

void
freeSSL(links_ssl *ssl)
{
	if (ssl == NULL || ssl == DUMMY)
		return;
	/* the socket is closed by Links; no close message is sent */
	if (ssl->ssl->done &&
	    br_ssl_engine_last_error(&ssl->ssl->sc.eng) == BR_ERR_OK)
		remember(ssl->ssl);
	memset(ssl->ssl, 0, sizeof(SSL));
	free(ssl->ssl);
	if (ssl->ca)
		mem_free(ssl->ca);
	mem_free(ssl);
}

void
ssl_finish(void)
{
	if (the_ctx) {
		rhtls_ctx_free(the_ctx->ta);
		free(the_ctx);
		the_ctx = NULL;
	}
}

void
https_func(struct connection *c)
{
	c->ssl = DUMMY;
	http_func(c);
}

int
ssl_not_reusable(links_ssl *ssl)
{
	return 0;
}

unsigned char *
get_cipher_string(links_ssl *ssl)
{
	br_ssl_session_parameters pp;
	char text[64];
	unsigned char *s = init_str();
	int l = 0;

	br_ssl_engine_get_session_parameters(&ssl->ssl->sc.eng, &pp);
	sprintf(text, "TLSv1.%d suite 0x%04x (BearSSL)",
	    (pp.version & 0xff) - 1, pp.cipher_suite);
	add_to_str(&s, &l, cast_uchar text);
	return s;
}
