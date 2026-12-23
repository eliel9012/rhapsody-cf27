/* Dropbear client for Rhapsody DR2.  See ssh/README.md. */

/* random numbers come from rhrand (patch 0001), not from a device */
#define DROPBEAR_URANDOM_DEV "/dev/urandom"

/* post-quantum exchanges are C99 and very slow here */
#define DROPBEAR_SNTRUP761 0
#define DROPBEAR_MLKEM768 0
#define DROPBEAR_SK_KEYS 0
#define DROPBEAR_DH_GROUP1 0
#define DROPBEAR_DH_GROUP1_CLIENTONLY 0
#define DROPBEAR_CLI_AGENTFWD 0
#define DROPBEAR_SVR_AGENTFWD 0

/* curve25519 first: without this the NIST P-384 exchange is preferred, which
 * is several times slower here.  DH group14 stays for old servers. */
#define DROPBEAR_ECDH 0
