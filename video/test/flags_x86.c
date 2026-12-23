/*
 * Differential test: rm86's arithmetic and flags against the real CPU.
 * Host: cc -arch x86_64 (runs under Rosetta on Apple silicon).
 */
#include <stdio.h>
#include <stdlib.h>
#include "../rm86.h"

static unsigned int rnd(void)
{
    static unsigned int s = 12345;
    unsigned int v;

    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    v = s;
    switch (v & 7) {		/* favour the edges */
    case 0: return 0;
    case 1: return 0xffffffffu;
    case 2: return 0x80000000u >> ((v >> 3) & 31);
    case 3: return (0x80000000u >> ((v >> 3) & 31)) - 1;
    }
    return s;
}

#define NATIVE(ins, suf, type, a, b, cin, res, fl)			\
    do {								\
	type x = (type)(a), y = (type)(b);				\
	unsigned long f = (cin) ? 0x203 : 0x202;			\
	__asm__ volatile("pushq %1; popfq; " ins suf " %2,%0; "	\
			 "pushfq; popq %1"				\
			 : "+q"(x), "+r"(f) : "q"(y) : "cc");	\
	res = x;							\
	fl = f;								\
    } while (0)

#define SHIFT(ins, suf, type, a, cnt, cin, res, fl)			\
    do {								\
	type x = (type)(a);						\
	unsigned long f = (cin) ? 0x203 : 0x202;			\
	__asm__ volatile("pushq %1; popfq; " ins suf " %%cl,%0; "	\
			 "pushfq; popq %1"				\
			 : "+q"(x), "+r"(f) : "c"(cnt) : "cc");		\
	res = x;							\
	fl = f;								\
    } while (0)

#define BYSIZE(M, ins, ...)						\
    do {								\
	if (n == 1) M(ins, "b", unsigned char, __VA_ARGS__);		\
	else if (n == 2) M(ins, "w", unsigned short, __VA_ARGS__);	\
	else M(ins, "l", unsigned int, __VA_ARGS__);			\
    } while (0)

int main(void)
{
    static const char *an[] = { "add","or","adc","sbb","and","sub","xor","cmp" };
    static const char *sn[] = { "rol","ror","rcl","rcr","shl","shr","sal","sar" };
    long i, bad = 0, tests = 0;
    rm86_t c;

    for (i = 0; i < 3000000; i++) {
	unsigned int a = rnd(), b = rnd(), res = 0, got, mask, q, r;
	int n = 1 << (rnd() % 3), cin = rnd() & 1, op = rnd() & 7;
	int cnt = rnd() & 31;
	unsigned long fl = 0;

	/* ALU */
	c.flags = cin ? F_CF : 0;
	got = rm86_alu(&c, op, a, b, n);
	switch (op) {
	case 0: BYSIZE(NATIVE, "add", a, b, cin, res, fl); break;
	case 1: BYSIZE(NATIVE, "or", a, b, cin, res, fl); break;
	case 2: BYSIZE(NATIVE, "adc", a, b, cin, res, fl); break;
	case 3: BYSIZE(NATIVE, "sbb", a, b, cin, res, fl); break;
	case 4: BYSIZE(NATIVE, "and", a, b, cin, res, fl); break;
	case 5: BYSIZE(NATIVE, "sub", a, b, cin, res, fl); break;
	case 6: BYSIZE(NATIVE, "xor", a, b, cin, res, fl); break;
	default: BYSIZE(NATIVE, "cmp", a, b, cin, res, fl);
	    res = rm86_alu(&c, 5, a, b, n); break;
	}
	mask = F_ARITH;
	if (op == 1 || op == 4 || op == 6)
	    mask &= ~F_AF;		/* undefined */
	tests++;
	if (got != res || (c.flags & mask) != (fl & mask)) {
	    if (bad++ < 8)
		printf("%s%d %08x %08x c%d: %08x/%03x real %08x/%03lx\n",
		       an[op], n * 8, a, b, cin, got, c.flags & mask,
		       res, fl & mask);
	}

	/* shifts and rotates */
	c.flags = cin ? F_CF : 0;
	got = rm86_shift(&c, op, a, cnt, n);
	switch (op) {
	case 0: BYSIZE(SHIFT, "rol", a, cnt, cin, res, fl); break;
	case 1: BYSIZE(SHIFT, "ror", a, cnt, cin, res, fl); break;
	case 2: BYSIZE(SHIFT, "rcl", a, cnt, cin, res, fl); break;
	case 3: BYSIZE(SHIFT, "rcr", a, cnt, cin, res, fl); break;
	case 5: BYSIZE(SHIFT, "shr", a, cnt, cin, res, fl); break;
	case 7: BYSIZE(SHIFT, "sar", a, cnt, cin, res, fl); break;
	default: BYSIZE(SHIFT, "shl", a, cnt, cin, res, fl); break;
	}
	mask = 0;
	if (cnt) {
	    mask = F_CF;
	    if (cnt == 1)
		mask |= F_OF;
	    if (op >= 4) {
		mask |= F_ZF | F_SF | F_PF;
		if (cnt >= n * 8)
		    mask &= ~F_CF;	/* undefined for shl/shr */
	    }
	}
	tests++;
	if (got != res || (c.flags & mask) != (fl & mask)) {
	    if (bad++ < 16)
		printf("%s%d %08x %d c%d: %08x/%03x real %08x/%03lx\n",
		       sn[op], n * 8, a, cnt, cin, got, c.flags & mask,
		       res, fl & mask);
	}

	/* 64/32 divide */
	{
	    unsigned int hi = rnd(), d = rnd(), hq, hr;

	    if (d && hi < d) {
		__asm__("divl %2" : "=a"(hq), "=d"(hr)
			: "r"(d), "a"(a), "d"(hi));
		tests++;
		if (!rm86_udiv64(hi, a, d, &q, &r) || q != hq || r != hr)
		    bad++;
	    }
	}
    }
    printf("%ld tests, %ld differences\n", tests, bad);
    return bad != 0;
}
