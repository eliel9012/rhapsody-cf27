/*
 * Loadable module glue for Rhapsody DR2: put PPP in the line discipline table
 * at load time.  Nothing is taken out again, since DR2 has no if_detach().
 */
#include "compat.h"
#include <sys/ioctl.h>
#include <sys/tty.h>
#include <sys/conf.h>
#include <kernserv/kern_server_types.h>

kern_server_t instance;

extern int pppopen(), pppclose(), pppread(), pppwrite(), ppptioctl();
extern int pppinput(), pppstart(), ttymodem();
extern void pppattach(), pppintr();

static struct linesw pppdisc = {
	pppopen, pppclose, pppread, pppwrite, ppptioctl,
	pppinput, pppstart, ttymodem
};
static int attached, pending;

static void
ppp_soft(arg)
	void *arg;
{
	pending = 0;
	pppintr();
}

void
ppp_schedintr()
{
	int s = splhigh();

	if (!pending) {
		pending = 1;
		timeout(ppp_soft, (void *)0, 1);
	}
	splx(s);
}

void
ppp_load()
{
	if (attached)
		return;
	attached = 1;
	pppattach();
	ldisc_register(PPPDISC, &pppdisc);
	printf("ppp: %d units, line discipline %d\n", NPPP, PPPDISC);
}

void
ppp_unload()
{
	printf("ppp: cannot be unloaded, restart instead\n");
}
