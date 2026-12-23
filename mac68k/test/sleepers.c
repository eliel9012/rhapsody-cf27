/* Two threads that nap at the same time: do both always wake up?
   cc -o sleepers sleepers.c; ./sleepers 0 (select) ; ./sleepers 1 (Mach); seconds may follow */
#include <mach/mach.h>
#include <mach/cthreads.h>
#include <sys/time.h>
#include <stdio.h>
#include <stdlib.h>

static int way;
static volatile int count[2];

static void nap(int ms)
{
	struct timeval tv;
	msg_header_t m;

	if (way == 0) {
		tv.tv_sec = 0;
		tv.tv_usec = ms * 1000;
		select(0, 0, 0, 0, &tv);
	} else {
		m.msg_size = sizeof(m);
		m.msg_local_port = mig_get_reply_port();
		msg_receive(&m, RCV_TIMEOUT, ms);
	}
}

static any_t loop(any_t a)
{
	int n = (int)a;
	for (;;) { nap(n ? 8 : 1 + count[0] * 7 % 16); count[n]++; }
	return 0;
}

int main(int argc, char **argv)
{
	int i, a = 0, b = 0, last[2], secs = argc > 2 ? atoi(argv[2]) : 18;

	way = argc > 1 ? atoi(argv[1]) : 0;
	last[0] = last[1] = 0;
	cthread_detach(cthread_fork(loop, (any_t)0));
	cthread_detach(cthread_fork(loop, (any_t)1));
	for (i = 1; i <= secs; i++) {
		sleep(1);
		a = count[0]; b = count[1];
		if (a == last[0] || b == last[1]) {
			printf("way %d: stuck after %d s (%d, %d naps)\n", way, i, a, b);
			return 1;
		}
		last[0] = a; last[1] = b;
	}
	printf("way %d: fine, %d and %d naps\n", way, a, b);
	return 0;
}
