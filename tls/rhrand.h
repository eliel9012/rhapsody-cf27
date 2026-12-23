/*
 * rhrand: random numbers for Rhapsody DR2, which has no /dev/random.
 *
 * A secret seed file, made once by rhrand-init, is mixed with fresh timing
 * and system data in an HMAC-DRBG (SHA-256, from BearSSL).  The seed file is
 * replaced before the first byte of output is handed out.  Without a valid
 * seed file every call fails: there is no weak fallback.
 */
#ifndef RHRAND_H
#define RHRAND_H

#include <stddef.h>

#define RHRAND_SEEDLEN	32

/* Fill buf with len random bytes.  0 on success, -1 on failure. */
int rhrand_bytes(void *buf, size_t len);

/* Stir extra data (network timing, user input) into the generator. */
void rhrand_add(const void *data, size_t len);

/* Why the last call failed. */
const char *rhrand_error(void);

/* $RHRAND_SEED, else $HOME/.rhrand.seed */
const char *rhrand_path(void);

/* For rhrand-init only. */
int rhrand_load(unsigned char key[RHRAND_SEEDLEN]);
int rhrand_store(const unsigned char key[RHRAND_SEEDLEN]);

#endif
