/*
 * rhtls: a small blocking TLS 1.2 client on top of BearSSL.
 *
 * The server certificate is always checked: chain up to the CA bundle,
 * validity dates, and host name.  There is no switch to turn this off.
 * Not checked: revocation.  Host given as an IP address: not supported
 * for https.
 *
 *	ctx = rhtls_ctx_new(NULL);
 *	t = rhtls_connect(ctx, "example.com", 443, 30);
 *	rhtls_write(t, request, strlen(request));
 *	while ((n = rhtls_read(t, buf, sizeof buf)) > 0) ...
 *	rhtls_close(t);
 *
 * Link with rhrand.o and libbearssl.a.  Not thread safe.
 */
#ifndef RHTLS_H
#define RHTLS_H

#include <stddef.h>

#define RHTLS_DEFAULT_CA "/usr/local/etc/ssl/cacert.pem"

typedef struct rhtls_ctx rhtls_ctx;
typedef struct rhtls rhtls;

/* Load the CA bundle: cafile, or $RHTLS_CA, or RHTLS_DEFAULT_CA. */
rhtls_ctx *rhtls_ctx_new(const char *cafile);
void rhtls_ctx_free(rhtls_ctx *ctx);

/* TCP connection with a timeout.  Returns a socket or -1. */
int rhtls_tcp(const char *host, int port, int timeout);

/* TCP and TLS handshake.  timeout: seconds of silence before giving up. */
rhtls *rhtls_connect(rhtls_ctx *ctx, const char *host, int port, int timeout);

/* TLS handshake on a connected socket (after a proxy CONNECT, say).
 * The socket is closed by rhtls_close, or here on failure. */
rhtls *rhtls_start(rhtls_ctx *ctx, int fd, const char *host, int port,
    int timeout);

/* >0 bytes read; 0 the server closed properly; -1 error, including a
 * connection cut without the TLS close message (possible truncation). */
int rhtls_read(rhtls *t, void *buf, size_t len);

/* Send everything and flush.  0 or -1. */
int rhtls_write(rhtls *t, const void *buf, size_t len);

int rhtls_fd(rhtls *t);
/* "TLSv1.2 suite 0xcca8", plus "resumed" for a resumed session */
const char *rhtls_info(rhtls *t);
void rhtls_close(rhtls *t);

/* Why the last call failed. */
const char *rhtls_error(void);

#endif
