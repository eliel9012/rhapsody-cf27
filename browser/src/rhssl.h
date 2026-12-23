/*
 * rhssl.h -- the few OpenSSL names that Links uses, on top of BearSSL, for
 * Rhapsody DR2.  Non-blocking: Links runs everything from one select loop.
 *
 * (c) 2026 the rhapsody-cf27 authors.  This file is free software; you can
 * redistribute it and/or modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation; either version 2 of
 * the License, or (at your option) any later version.  No warranty.
 */
#ifndef RHSSL_H
#define RHSSL_H

#include <stddef.h>

typedef struct rhssl SSL;
typedef struct rhssl_ctx SSL_CTX;

#define SSL_ERROR_NONE		0
#define SSL_ERROR_SSL		1
#define SSL_ERROR_WANT_READ	2
#define SSL_ERROR_WANT_WRITE	3
#define SSL_ERROR_SYSCALL	5

int SSL_set_fd(SSL *s, int fd);
void SSL_set_tlsext_host_name(SSL *s, const char *host);
#define SSL_CTRL_SET_TLSEXT_HOSTNAME 55

int SSL_connect(SSL *s);
int SSL_read(SSL *s, void *buf, int len);
int SSL_write(SSL *s, const void *buf, int len);
int SSL_get_error(SSL *s, int ret);

#define SSLEAY_VERSION	0
const char *SSLeay_version(int what);

/* BearSSL keeps no error queue */
#define ERR_get_error()			0UL
#define ERR_peek_error()		0UL
#define ERR_error_string_n(e, b, n)	((b)[0] = 0)

/* True when the handshake failed because of the server certificate. */
int rhssl_certificate_error(SSL *s);

#endif
