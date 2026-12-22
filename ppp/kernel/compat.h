/*
 * What the NetBSD 1.2 PPP code expects and the Rhapsody DR2 kernel
 * (kernel-105.6) spells differently.  Included ahead of every source file.
 */
#ifndef PPP_COMPAT_H
#define PPP_COMPAT_H

#define _KERNEL		1
#define KERNEL		1
#define INET		1
#define VJC		1
#define PPP_COMPRESS	1
#define DO_BSD_COMPRESS	0
#define DO_DEFLATE	0
#define NPPP		2
#define NBPFILTER	0

#include <sys/types.h>
#include <sys/param.h>
#include <sys/time.h>
#include <mach/machine/vm_types.h>

/* 4.4BSD's curproc: the task's proc, as ttyclose() finds it in kernel-105.6. */
extern char *current_thread_EXTERNAL();
#define curproc	(*(struct proc **) \
	(*(char **)(current_thread_EXTERNAL() + 0xc) + 0x38))

#define splsoftnet()	splnet()

/*
 * The network thread only looks at the protocols it was built with, so PPP's
 * soft interrupt runs from a one tick timeout instead.
 */
extern void ppp_schedintr();
#define NETISR_PPP	0
#undef sched_ppp
#define sched_ppp()	ppp_schedintr()

#endif
