/* Minimal <stdint.h> for Rhapsody DR2 on i386 (GCC 2.7.2.1 has none). */
#ifndef RHAPSODY_STDINT_H
#define RHAPSODY_STDINT_H

#include <sys/types.h>		/* int8_t .. int32_t and u_int*_t */
#include <limits.h>

typedef u_int8_t		uint8_t;
typedef u_int16_t		uint16_t;
typedef u_int32_t		uint32_t;
typedef u_int64_t		uint64_t;
typedef long			intptr_t;
typedef unsigned long		uintptr_t;

#define UINT8_MAX	0xffU
#define UINT16_MAX	0xffffU
#define UINT32_MAX	0xffffffffU
#define UINT64_MAX	0xffffffffffffffffULL
#define INT8_MAX	127
#define INT16_MAX	32767
#define INT32_MAX	2147483647
#define INT32_MIN	(-2147483647 - 1)
#define INT64_MAX	0x7fffffffffffffffLL
#define UINT32_C(x)	x ## U
#define UINT64_C(x)	x ## ULL
#define INT64_C(x)	x ## LL
#ifndef SIZE_MAX
#define SIZE_MAX	UINT32_MAX
#endif

#endif
