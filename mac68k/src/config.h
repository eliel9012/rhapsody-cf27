/* config.h - for slirp, the network library, on Rhapsody DR2 */
#define STDC_HEADERS 1
#define HAVE_UNISTD_H 1
#define HAVE_STDLIB_H 1
#define HAVE_STRING_H 1
#define HAVE_SYS_SELECT_H 1
#define HAVE_SYS_WAIT_H 1
#define HAVE_SYS_SIGNAL_H 1
#define HAVE_SYS_FILIO_H 1
#define SIZEOF_SHORT 2
#define SIZEOF_INT 4
#define SIZEOF_LONG 4
#define SIZEOF_VOID_P 4
#ifndef RH_SOCKLEN
#define RH_SOCKLEN
#include <sys/types.h>
typedef int socklen_t;
typedef unsigned char uint8_t;
typedef unsigned short uint16_t;
typedef unsigned int uint32_t;
#define HAVE_STRERROR 1
#define HAVE_STRDUP 1
#define HAVE_INET_ATON 1
#define INET_ADDRSTRLEN 16
#define inet_ntop rh_ntop
const char *rh_ntop(int family, const void *address, char *text, int size);
#endif
