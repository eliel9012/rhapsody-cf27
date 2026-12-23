/*
 * rm86 - see rm86.h.
 */
#include "rm86.h"

#define MASK(n) ((n) == 1 ? 0xffu : (n) == 2 ? 0xffffu : 0xffffffffu)
#define SIGN(n) ((n) == 1 ? 0x80u : (n) == 2 ? 0x8000u : 0x80000000u)

typedef unsigned long long u64;

/* ---- memory ---- */

static unsigned int lin(rm86_t *c, int s, unsigned int off)
{
    return (((unsigned int)c->sreg[s] << 4) + off) & 0xfffff;
}

static unsigned int rmem(rm86_t *c, int s, unsigned int off, int n)
{
    unsigned int v = 0;
    int i;

    for (i = 0; i < n; i++)
	v |= (unsigned int)c->rd(c->ctx, lin(c, s, off + i)) << (8 * i);
    return v;
}

static void wmem(rm86_t *c, int s, unsigned int off, unsigned int v, int n)
{
    int i;

    for (i = 0; i < n; i++)
	c->wr(c->ctx, lin(c, s, off + i), (unsigned char)(v >> (8 * i)));
}

static unsigned int fetch(rm86_t *c, int n)
{
    unsigned int v = rmem(c, S_CS, c->ip, n);

    c->ip = (c->ip + n) & 0xffff;
    return v;
}

static int sfetch8(rm86_t *c)
{
    return (int)(signed char)fetch(c, 1);
}

/* ---- registers ---- */

static unsigned int getr(rm86_t *c, int r, int n)
{
    if (n == 1)
	return r < 4 ? c->r[r] & 0xff : (c->r[r - 4] >> 8) & 0xff;
    return c->r[r] & MASK(n);
}

static void setr(rm86_t *c, int r, unsigned int v, int n)
{
    if (n == 1) {
	if (r < 4)
	    c->r[r] = (c->r[r] & ~0xffu) | (v & 0xff);
	else
	    c->r[r - 4] = (c->r[r - 4] & ~0xff00u) | ((v & 0xff) << 8);
    } else if (n == 2)
	c->r[r] = (c->r[r] & ~0xffffu) | (v & 0xffff);
    else
	c->r[r] = v;
}

/* ---- stack (16-bit stack segment) ---- */

static void push(rm86_t *c, unsigned int v, int n)
{
    unsigned int sp = (c->r[R_SP] - n) & 0xffff;

    setr(c, R_SP, sp, 2);
    wmem(c, S_SS, sp, v, n);
}

static unsigned int pop(rm86_t *c, int n)
{
    unsigned int sp = c->r[R_SP] & 0xffff;
    unsigned int v = rmem(c, S_SS, sp, n);

    setr(c, R_SP, sp + n, 2);
    return v;
}

/* ---- ModRM ---- */

static void modrm(rm86_t *c)
{
    unsigned int b = fetch(c, 1), off = 0;
    int seg = S_DS;

    c->mod = b >> 6;
    c->reg = (b >> 3) & 7;
    c->rm = b & 7;
    if (c->mod == 3)
	return;

    if (c->asz == 2) {
	switch (c->rm) {
	case 0: off = c->r[R_BX] + c->r[R_SI]; break;
	case 1: off = c->r[R_BX] + c->r[R_DI]; break;
	case 2: off = c->r[R_BP] + c->r[R_SI]; seg = S_SS; break;
	case 3: off = c->r[R_BP] + c->r[R_DI]; seg = S_SS; break;
	case 4: off = c->r[R_SI]; break;
	case 5: off = c->r[R_DI]; break;
	case 6:
	    if (c->mod == 0)
		off = fetch(c, 2);
	    else {
		off = c->r[R_BP];
		seg = S_SS;
	    }
	    break;
	case 7: off = c->r[R_BX]; break;
	}
	if (c->mod == 1)
	    off += sfetch8(c);
	else if (c->mod == 2)
	    off += fetch(c, 2);
	off &= 0xffff;
    } else {
	int base = c->rm;

	if (base == 4) {		/* SIB */
	    unsigned int s = fetch(c, 1);
	    int idx = (s >> 3) & 7;

	    base = s & 7;
	    if (idx != 4)
		off = c->r[idx] << (s >> 6);
	}
	if (base == 5 && c->mod == 0)
	    off += fetch(c, 4);
	else {
	    off += c->r[base];
	    if (base == R_SP || base == R_BP)
		seg = S_SS;
	}
	if (c->mod == 1)
	    off += sfetch8(c);
	else if (c->mod == 2)
	    off += fetch(c, 4);
    }
    c->ea = off;
    c->easeg = c->segovr >= 0 ? c->segovr : seg;
}

static unsigned int getrm(rm86_t *c, int n)
{
    return c->mod == 3 ? getr(c, c->rm, n) : rmem(c, c->easeg, c->ea, n);
}

static void setrm(rm86_t *c, unsigned int v, int n)
{
    if (c->mod == 3)
	setr(c, c->rm, v, n);
    else
	wmem(c, c->easeg, c->ea, v, n);
}

/* ---- flags and arithmetic ---- */

static void setf(rm86_t *c, unsigned int f, int on)
{
    if (on)
	c->flags |= f;
    else
	c->flags &= ~f;
}

static void szp(rm86_t *c, unsigned int v, int n)
{
    unsigned int p = v & 0xff;

    p ^= p >> 4;
    p ^= p >> 2;
    p ^= p >> 1;
    setf(c, F_ZF, (v & MASK(n)) == 0);
    setf(c, F_SF, (v & SIGN(n)) != 0);
    setf(c, F_PF, !(p & 1));
}

/* op: add or adc sbb and sub xor cmp */
unsigned int rm86_alu(rm86_t *c, int op, unsigned int a, unsigned int b, int n)
{
    unsigned int m = MASK(n), s = SIGN(n), res = 0;
    unsigned int cy = (op == 2 || op == 3) ? (c->flags & F_CF) != 0 : 0;

    a &= m;
    b &= m;
    switch (op) {
    case 0: case 2:
	res = (a + b + cy) & m;
	setf(c, F_CF, (u64)a + b + cy > m);
	setf(c, F_OF, (~(a ^ b) & (a ^ res) & s) != 0);
	setf(c, F_AF, ((a ^ b ^ res) & 0x10) != 0);
	break;
    case 3: case 5: case 7:
	res = (a - b - cy) & m;
	setf(c, F_CF, (u64)a < (u64)b + cy);
	setf(c, F_OF, ((a ^ b) & (a ^ res) & s) != 0);
	setf(c, F_AF, ((a ^ b ^ res) & 0x10) != 0);
	break;
    case 1: res = a | b; c->flags &= ~(F_CF | F_OF | F_AF); break;
    case 4: res = a & b; c->flags &= ~(F_CF | F_OF | F_AF); break;
    case 6: res = a ^ b; c->flags &= ~(F_CF | F_OF | F_AF); break;
    }
    szp(c, res, n);
    return res;
}

unsigned int rm86_incdec(rm86_t *c, unsigned int v, int dec, int n)
{
    unsigned int cf = c->flags & F_CF;

    v = rm86_alu(c, dec ? 5 : 0, v, 1, n);
    c->flags = (c->flags & ~F_CF) | cf;
    return v;
}

/* op: rol ror rcl rcr shl shr sal sar */
unsigned int rm86_shift(rm86_t *c, int op, unsigned int v, int cnt, int n)
{
    unsigned int m = MASK(n), s = SIGN(n);
    int cf = (c->flags & F_CF) != 0, of = (c->flags & F_OF) != 0, i, out;

    v &= m;
    cnt &= 31;
    if (cnt == 0)
	return v;
    for (i = 0; i < cnt; i++) {
	switch (op) {
	case 0:			/* rol */
	    cf = (v & s) != 0;
	    v = ((v << 1) | cf) & m;
	    of = ((v & s) != 0) ^ cf;
	    break;
	case 1:			/* ror */
	    cf = v & 1;
	    v = (v >> 1) | (cf ? s : 0);
	    of = ((v & s) != 0) ^ ((v & (s >> 1)) != 0);
	    break;
	case 2:			/* rcl */
	    out = (v & s) != 0;
	    v = ((v << 1) | cf) & m;
	    cf = out;
	    of = ((v & s) != 0) ^ cf;
	    break;
	case 3:			/* rcr */
	    out = v & 1;
	    of = ((v & s) != 0) ^ cf;
	    v = (v >> 1) | (cf ? s : 0);
	    cf = out;
	    break;
	case 4: case 6:		/* shl */
	    cf = (v & s) != 0;
	    v = (v << 1) & m;
	    of = ((v & s) != 0) ^ cf;
	    break;
	case 5:			/* shr */
	    of = (v & s) != 0;
	    cf = v & 1;
	    v >>= 1;
	    break;
	case 7:			/* sar */
	    cf = v & 1;
	    v = (v >> 1) | (v & s);
	    of = 0;
	    break;
	}
    }
    setf(c, F_CF, cf);
    setf(c, F_OF, of);
    if (op >= 4)
	szp(c, v, n);
    return v;
}

/* 64/32 unsigned divide; returns 0 if the quotient does not fit */
int rm86_udiv64(unsigned int hi, unsigned int lo, unsigned int d,
		unsigned int *q, unsigned int *r)
{
    unsigned int quo = 0;
    int i;

    if (d == 0 || hi >= d)
	return 0;
    for (i = 0; i < 32; i++) {
	unsigned int top = hi & 0x80000000u;

	hi = (hi << 1) | (lo >> 31);
	lo <<= 1;
	quo <<= 1;
	if (top || hi >= d) {
	    hi -= d;
	    quo |= 1;
	}
    }
    *q = quo;
    *r = hi;
    return 1;
}

static int sext(unsigned int v, int n)
{
    if (n == 1)
	return (int)(signed char)v;
    if (n == 2)
	return (int)(short)v;
    return (int)v;
}

/* one-operand MUL/IMUL into AX, DX:AX or EDX:EAX */
static void mul(rm86_t *c, unsigned int v, int n, int issigned)
{
    unsigned int a = getr(c, R_AX, n), lo, hi;
    u64 p;
    int over;

    if (issigned)
	p = (u64)((long long)sext(a, n) * sext(v, n));
    else
	p = (u64)a * v;
    if (n == 4) {
	lo = (unsigned int)p;
	hi = (unsigned int)(p >> 32);
    } else {
	lo = (unsigned int)p & MASK(n);
	hi = ((unsigned int)p >> (8 * n)) & MASK(n);
    }
    if (issigned)
	over = hi != ((lo & SIGN(n)) ? MASK(n) : 0);
    else
	over = hi != 0;
    if (n == 1)
	setr(c, R_AX, (hi << 8) | lo, 2);
    else {
	setr(c, R_AX, lo, n);
	setr(c, R_DX, hi, n);
    }
    setf(c, F_CF | F_OF, over);
}

static int divide(rm86_t *c, unsigned int v, int n, int issigned)
{
    unsigned int hi, lo, q, r;
    int nneg = 0, dneg = 0;

    if (n == 1) {
	unsigned int ax = getr(c, R_AX, 2);

	if (issigned)
	    ax = (unsigned int)(int)(short)ax;
	lo = ax;
	hi = (issigned && (ax & 0x80000000u)) ? 0xffffffffu : 0;
    } else if (n == 2) {
	lo = (getr(c, R_DX, 2) << 16) | getr(c, R_AX, 2);
	hi = (issigned && (lo & 0x80000000u)) ? 0xffffffffu : 0;
    } else {
	lo = c->r[R_AX];
	hi = c->r[R_DX];
    }
    v &= MASK(n);
    if (issigned) {
	v = (unsigned int)sext(v, n);
	if (hi & 0x80000000u) {
	    nneg = 1;
	    hi = ~hi;
	    lo = ~lo;
	    if (++lo == 0)
		hi++;
	}
	if (v & 0x80000000u) {
	    dneg = 1;
	    v = 0u - v;
	}
    }
    if (!rm86_udiv64(hi, lo, v, &q, &r))
	return 0;
    if (issigned) {
	unsigned int lim = SIGN(n) - ((nneg ^ dneg) ? 0 : 1);

	if (q > lim)
	    return 0;
	if (nneg ^ dneg)
	    q = 0u - q;
	if (nneg)
	    r = 0u - r;
    } else if (q > MASK(n))
	return 0;
    if (n == 1)
	setr(c, R_AX, ((r & 0xff) << 8) | (q & 0xff), 2);
    else {
	setr(c, R_AX, q, n);
	setr(c, R_DX, r, n);
    }
    return 1;
}

static int cond(rm86_t *c, int cc)
{
    unsigned int f = c->flags;
    int r = 0;
    int lt = ((f & F_SF) != 0) != ((f & F_OF) != 0);

    switch (cc >> 1) {
    case 0: r = (f & F_OF) != 0; break;
    case 1: r = (f & F_CF) != 0; break;
    case 2: r = (f & F_ZF) != 0; break;
    case 3: r = (f & (F_CF | F_ZF)) != 0; break;
    case 4: r = (f & F_SF) != 0; break;
    case 5: r = (f & F_PF) != 0; break;
    case 6: r = lt; break;
    case 7: r = lt || (f & F_ZF); break;
    }
    return (cc & 1) ? !r : r;
}

static void interrupt(rm86_t *c, int num)
{
    unsigned int off, seg;

    push(c, c->flags | 2, 2);
    push(c, c->sreg[S_CS], 2);
    push(c, c->ip, 2);
    off = c->rd(c->ctx, num * 4) | (c->rd(c->ctx, num * 4 + 1) << 8);
    seg = c->rd(c->ctx, num * 4 + 2) | (c->rd(c->ctx, num * 4 + 3) << 8);
    c->flags &= ~(F_IF | F_TF);
    c->sreg[S_CS] = seg;
    c->ip = off;
}

static void jump(rm86_t *c, int rel)
{
    c->ip = (c->ip + rel) & 0xffff;
}

/* ---- string instructions ---- */

static void string_op(rm86_t *c, int op, int rep)
{
    int n = (op & 1) ? c->osz : 1;
    int src = c->segovr >= 0 ? c->segovr : S_DS;
    unsigned int am = MASK(c->asz);
    int step = (c->flags & F_DF) ? -n : n;
    unsigned int si, di, cnt, v, a;

    cnt = rep ? (c->r[R_CX] & am) : 1;
    while (cnt) {
	si = c->r[R_SI] & am;
	di = c->r[R_DI] & am;
	switch (op & 0xfe) {
	case 0x6c:		/* ins */
	    v = c->in(c->ctx, c->r[R_DX] & 0xffff, n);
	    wmem(c, S_ES, di, v, n);
	    setr(c, R_DI, di + step, c->asz);
	    break;
	case 0x6e:		/* outs */
	    c->out(c->ctx, c->r[R_DX] & 0xffff, rmem(c, src, si, n), n);
	    setr(c, R_SI, si + step, c->asz);
	    break;
	case 0xa4:		/* movs */
	    wmem(c, S_ES, di, rmem(c, src, si, n), n);
	    setr(c, R_SI, si + step, c->asz);
	    setr(c, R_DI, di + step, c->asz);
	    break;
	case 0xa6:		/* cmps */
	    a = rmem(c, src, si, n);
	    v = rmem(c, S_ES, di, n);
	    rm86_alu(c, 7, a, v, n);
	    setr(c, R_SI, si + step, c->asz);
	    setr(c, R_DI, di + step, c->asz);
	    break;
	case 0xaa:		/* stos */
	    wmem(c, S_ES, di, getr(c, R_AX, n), n);
	    setr(c, R_DI, di + step, c->asz);
	    break;
	case 0xac:		/* lods */
	    setr(c, R_AX, rmem(c, src, si, n), n);
	    setr(c, R_SI, si + step, c->asz);
	    break;
	case 0xae:		/* scas */
	    v = rmem(c, S_ES, di, n);
	    rm86_alu(c, 7, getr(c, R_AX, n), v, n);
	    setr(c, R_DI, di + step, c->asz);
	    break;
	}
	cnt--;
	if (rep) {
	    setr(c, R_CX, cnt, c->asz);
	    c->icount++;
	    if (((op & 0xfe) == 0xa6 || (op & 0xfe) == 0xae) &&
		((c->flags & F_ZF) != 0) != (rep == 0xf3))
		break;
	}
    }
}

/* ---- two-byte opcodes ---- */

static int op0f(rm86_t *c)
{
    unsigned int op = fetch(c, 1), v, a, bit;
    int n = c->osz, i, cnt;

    if (op >= 0x80 && op <= 0x8f) {
	int rel = sext(fetch(c, n), n);

	if (cond(c, op & 15))
	    jump(c, rel);
	return 0;
    }
    if (op >= 0x90 && op <= 0x9f) {
	modrm(c);
	setrm(c, cond(c, op & 15), 1);
	return 0;
    }
    if (op >= 0xc8 && op <= 0xcf) {
	v = c->r[op & 7];
	c->r[op & 7] = (v << 24) | ((v << 8) & 0xff0000u) |
		       ((v >> 8) & 0xff00u) | (v >> 24);
	return 0;
    }
    switch (op) {
    case 0x01:			/* only smsw */
	modrm(c);
	if (c->reg != 4)
	    return -1;
	setrm(c, 0x10, 2);
	break;
    case 0x08: case 0x09:	/* invd, wbinvd */
	break;
    case 0x1f:			/* long nop */
	modrm(c);
	break;
    case 0x20:			/* mov r32, crN */
	modrm(c);
	c->r[c->rm] = c->reg == 0 ? 0x10 : 0;
	break;
    case 0x22:			/* mov crN, r32: ignored */
	modrm(c);
	if (c->reg == 0 && (c->r[c->rm] & 1))
	    return -1;		/* protected mode */
	break;
    case 0x31:			/* rdtsc */
	c->r[R_AX] = (unsigned int)c->icount;
	c->r[R_DX] = 0;
	break;
    case 0xa0: push(c, c->sreg[S_FS], n); break;
    case 0xa1: c->sreg[S_FS] = pop(c, n); break;
    case 0xa8: push(c, c->sreg[S_GS], n); break;
    case 0xa9: c->sreg[S_GS] = pop(c, n); break;
    case 0xa2:			/* cpuid: a plain 486 */
	c->r[R_AX] = c->r[R_AX] ? 0x480 : 1;
	c->r[R_BX] = c->r[R_CX] = c->r[R_DX] = 0;
	break;
    case 0xa3: case 0xab: case 0xb3: case 0xbb: case 0xba:
	modrm(c);
	if (op == 0xba) {
	    if (c->reg < 4)
		return -1;
	    bit = fetch(c, 1) & (n * 8 - 1);
	    i = c->reg - 4;
	} else {
	    int sbit = sext(getr(c, c->reg, n), n);

	    bit = sbit & (n * 8 - 1);
	    if (c->mod != 3)
		c->ea += ((sbit - (int)bit) / (n * 8)) * n;
	    i = (op >> 3) & 3;
	}
	v = getrm(c, n);
	setf(c, F_CF, (v >> bit) & 1);
	if (i == 1)
	    setrm(c, v | (1u << bit), n);
	else if (i == 2)
	    setrm(c, v & ~(1u << bit), n);
	else if (i == 3)
	    setrm(c, v ^ (1u << bit), n);
	break;
    case 0xa4: case 0xa5: case 0xac: case 0xad:	/* shld, shrd */
	modrm(c);
	cnt = (op & 1) ? getr(c, R_CX, 1) : fetch(c, 1);
	cnt &= 31;
	if (!cnt)
	    break;
	v = getrm(c, n);
	a = getr(c, c->reg, n);
	for (i = 0; i < cnt; i++) {
	    unsigned int out;

	    if (op < 0xa8) {
		out = (v & SIGN(n)) != 0;
		v = ((v << 1) | ((a & SIGN(n)) != 0)) & MASK(n);
		a = (a << 1) & MASK(n);
	    } else {
		out = v & 1;
		v = (v >> 1) | ((a & 1) ? SIGN(n) : 0);
		a >>= 1;
	    }
	    setf(c, F_CF, out);
	}
	setf(c, F_OF, ((v ^ getrm(c, n)) & SIGN(n)) != 0);
	szp(c, v, n);
	setrm(c, v, n);
	break;
    case 0xaf: {		/* imul r, r/m */
	long long p;

	modrm(c);
	p = (long long)sext(getr(c, c->reg, n), n) * sext(getrm(c, n), n);
	setr(c, c->reg, (unsigned int)p, n);
	setf(c, F_CF | F_OF, p != (long long)sext((unsigned int)p, n));
	break;
    }
    case 0xb0: case 0xb1:	/* cmpxchg */
	if (op == 0xb0)
	    n = 1;
	modrm(c);
	v = getrm(c, n);
	rm86_alu(c, 7, getr(c, R_AX, n), v, n);
	if (c->flags & F_ZF)
	    setrm(c, getr(c, c->reg, n), n);
	else
	    setr(c, R_AX, v, n);
	break;
    case 0xc0: case 0xc1:	/* xadd */
	if (op == 0xc0)
	    n = 1;
	modrm(c);
	v = getrm(c, n);
	a = rm86_alu(c, 0, v, getr(c, c->reg, n), n);
	setr(c, c->reg, v, n);
	setrm(c, a, n);
	break;
    case 0xb2: case 0xb4: case 0xb5:	/* lss lfs lgs */
	modrm(c);
	if (c->mod == 3)
	    return -1;
	setr(c, c->reg, rmem(c, c->easeg, c->ea, n), n);
	c->sreg[op == 0xb2 ? S_SS : op == 0xb4 ? S_FS : S_GS] =
	    rmem(c, c->easeg, c->ea + n, 2);
	break;
    case 0xb6: case 0xb7:	/* movzx */
	modrm(c);
	setr(c, c->reg, getrm(c, op == 0xb6 ? 1 : 2), n);
	break;
    case 0xbe: case 0xbf:	/* movsx */
	modrm(c);
	i = op == 0xbe ? 1 : 2;
	setr(c, c->reg, (unsigned int)sext(getrm(c, i), i), n);
	break;
    case 0xbc: case 0xbd:	/* bsf, bsr */
	modrm(c);
	v = getrm(c, n);
	setf(c, F_ZF, v == 0);
	if (v) {
	    i = op == 0xbc ? 0 : n * 8 - 1;
	    while (!((v >> i) & 1))
		i += op == 0xbc ? 1 : -1;
	    setr(c, c->reg, i, n);
	}
	break;
    default:
	return -1;
    }
    return 0;
}

/* ---- one instruction ---- */

static int step(rm86_t *c)
{
    unsigned int op, v, a, t;
    int n, rep = 0, rel;

    c->osz = c->asz = 2;
    c->segovr = -1;
    for (;;) {
	op = fetch(c, 1);
	switch (op) {
	case 0x26: c->segovr = S_ES; continue;
	case 0x2e: c->segovr = S_CS; continue;
	case 0x36: c->segovr = S_SS; continue;
	case 0x3e: c->segovr = S_DS; continue;
	case 0x64: c->segovr = S_FS; continue;
	case 0x65: c->segovr = S_GS; continue;
	case 0x66: c->osz = 4; continue;
	case 0x67: c->asz = 4; continue;
	case 0xf0: continue;
	case 0xf2: case 0xf3: rep = op; continue;
	}
	break;
    }
    c->fail_op = op;
    n = (op & 1) ? c->osz : 1;

    /* 00-3F: the eight ALU operations in six forms */
    if (op < 0x40 && (op & 7) < 6) {
	int alu = op >> 3;

	switch (op & 7) {
	case 0: case 1:
	    modrm(c);
	    v = rm86_alu(c, alu, getrm(c, n), getr(c, c->reg, n), n);
	    if (alu != 7)
		setrm(c, v, n);
	    break;
	case 2: case 3:
	    modrm(c);
	    v = rm86_alu(c, alu, getr(c, c->reg, n), getrm(c, n), n);
	    if (alu != 7)
		setr(c, c->reg, v, n);
	    break;
	default:
	    a = fetch(c, n);
	    v = rm86_alu(c, alu, getr(c, R_AX, n), a, n);
	    if (alu != 7)
		setr(c, R_AX, v, n);
	}
	return 0;
    }
    n = c->osz;
    if (op >= 0x40 && op <= 0x4f) {
	setr(c, op & 7, rm86_incdec(c, getr(c, op & 7, n), op & 8, n), n);
	return 0;
    }
    if (op >= 0x50 && op <= 0x57) {
	push(c, getr(c, op & 7, n), n);
	return 0;
    }
    if (op >= 0x58 && op <= 0x5f) {
	v = pop(c, n);
	setr(c, op & 7, v, n);
	return 0;
    }
    if (op >= 0x70 && op <= 0x7f) {
	rel = sfetch8(c);
	if (cond(c, op & 15))
	    jump(c, rel);
	return 0;
    }
    if (op >= 0x91 && op <= 0x97) {
	v = getr(c, R_AX, n);
	setr(c, R_AX, getr(c, op & 7, n), n);
	setr(c, op & 7, v, n);
	return 0;
    }
    if (op >= 0xb0 && op <= 0xbf) {
	if (op < 0xb8)
	    n = 1;
	setr(c, op & 7, fetch(c, n), n);
	return 0;
    }

    switch (op) {
    case 0x06: push(c, c->sreg[S_ES], n); break;
    case 0x07: c->sreg[S_ES] = pop(c, n); break;
    case 0x0e: push(c, c->sreg[S_CS], n); break;
    case 0x0f: return op0f(c);
    case 0x16: push(c, c->sreg[S_SS], n); break;
    case 0x17: c->sreg[S_SS] = pop(c, n); break;
    case 0x1e: push(c, c->sreg[S_DS], n); break;
    case 0x1f: c->sreg[S_DS] = pop(c, n); break;

    case 0x27: case 0x2f: {	/* daa, das */
	unsigned int al = getr(c, 0, 1), old = al;
	int cf = (c->flags & F_CF) != 0, ncf = 0;
	int sub = op == 0x2f;

	if ((al & 15) > 9 || (c->flags & F_AF)) {
	    ncf = cf || (sub ? al < 6 : al > 0xf9);
	    al = sub ? al - 6 : al + 6;
	    c->flags |= F_AF;
	} else
	    c->flags &= ~F_AF;
	if (old > 0x99 || cf) {
	    al = sub ? al - 0x60 : al + 0x60;
	    ncf = 1;
	}
	setr(c, 0, al, 1);
	setf(c, F_CF, ncf);
	szp(c, al & 0xff, 1);
	break;
    }
    case 0x37: case 0x3f: {	/* aaa, aas */
	unsigned int ax = getr(c, R_AX, 2);
	int adj = (ax & 15) > 9 || (c->flags & F_AF);

	if (adj)
	    ax = op == 0x37 ? ax + 0x106 : ax - 0x106;
	setf(c, F_AF | F_CF, adj);
	setr(c, R_AX, ax & 0xff0f, 2);
	break;
    }

    case 0x60:			/* pusha */
	a = getr(c, R_SP, n);
	for (t = 0; t < 8; t++)
	    push(c, t == R_SP ? a : getr(c, t, n), n);
	break;
    case 0x61:			/* popa */
	for (t = 8; t-- > 0;) {
	    v = pop(c, n);
	    if (t != R_SP)
		setr(c, t, v, n);
	}
	break;
    case 0x68: push(c, fetch(c, n), n); break;
    case 0x6a: push(c, (unsigned int)sfetch8(c), n); break;
    case 0x69: case 0x6b: {	/* imul r, r/m, imm */
	long long p;
	int imm;

	modrm(c);
	v = getrm(c, n);
	imm = op == 0x6b ? sfetch8(c) : sext(fetch(c, n), n);
	p = (long long)sext(v, n) * imm;
	setr(c, c->reg, (unsigned int)p, n);
	setf(c, F_CF | F_OF, p != (long long)sext((unsigned int)p, n));
	break;
    }
    case 0x6c: case 0x6d: case 0x6e: case 0x6f:
    case 0xa4: case 0xa5: case 0xa6: case 0xa7:
    case 0xaa: case 0xab: case 0xac: case 0xad:
    case 0xae: case 0xaf:
	string_op(c, op, rep);
	break;

    case 0x80: case 0x81: case 0x82: case 0x83:
	n = (op == 0x81 || op == 0x83) ? c->osz : 1;
	modrm(c);
	v = getrm(c, n);
	a = op == 0x83 ? (unsigned int)sfetch8(c) : fetch(c, n);
	v = rm86_alu(c, c->reg, v, a, n);
	if (c->reg != 7)
	    setrm(c, v, n);
	break;
    case 0x84: case 0x85:
	n = (op & 1) ? c->osz : 1;
	modrm(c);
	rm86_alu(c, 4, getrm(c, n), getr(c, c->reg, n), n);
	break;
    case 0x86: case 0x87:
	n = (op & 1) ? c->osz : 1;
	modrm(c);
	v = getrm(c, n);
	setrm(c, getr(c, c->reg, n), n);
	setr(c, c->reg, v, n);
	break;
    case 0x88: case 0x89:
	n = (op & 1) ? c->osz : 1;
	modrm(c);
	setrm(c, getr(c, c->reg, n), n);
	break;
    case 0x8a: case 0x8b:
	n = (op & 1) ? c->osz : 1;
	modrm(c);
	setr(c, c->reg, getrm(c, n), n);
	break;
    case 0x8c:
	modrm(c);
	if (c->reg > 5)
	    return -1;
	setrm(c, c->sreg[c->reg], c->mod == 3 ? n : 2);
	break;
    case 0x8e:
	modrm(c);
	if (c->reg > 5)
	    return -1;
	c->sreg[c->reg] = getrm(c, 2);
	break;
    case 0x8d:			/* lea */
	modrm(c);
	setr(c, c->reg, c->ea, n);
	break;
    case 0x8f:
	v = pop(c, n);
	modrm(c);
	setrm(c, v, n);
	break;
    case 0x90: break;
    case 0x98:			/* cbw, cwde */
	setr(c, R_AX, (unsigned int)sext(getr(c, R_AX, n / 2), n / 2), n);
	break;
    case 0x99:			/* cwd, cdq */
	setr(c, R_DX, (getr(c, R_AX, n) & SIGN(n)) ? 0xffffffffu : 0, n);
	break;
    case 0x9a:			/* call far */
	v = fetch(c, n);
	a = fetch(c, 2);
	push(c, c->sreg[S_CS], n);
	push(c, c->ip, n);
	c->sreg[S_CS] = a;
	c->ip = v & 0xffff;
	break;
    case 0x9b: break;		/* wait */
    case 0x9c: push(c, (c->flags | 2) & 0xfcffff, n); break;
    case 0x9d:
	v = pop(c, n);
	c->flags = v & (F_ARITH | F_IF | F_DF | F_TF | 0x7000);
	break;
    case 0x9e:			/* sahf */
	c->flags = (c->flags & ~0xd5u) | (getr(c, 4, 1) & 0xd5);
	break;
    case 0x9f:			/* lahf */
	setr(c, 4, (c->flags & 0xd5) | 2, 1);
	break;
    case 0xa0: case 0xa1: case 0xa2: case 0xa3:
	n = (op & 1) ? c->osz : 1;
	v = fetch(c, c->asz);
	t = c->segovr >= 0 ? c->segovr : S_DS;
	if (op < 0xa2)
	    setr(c, R_AX, rmem(c, t, v, n), n);
	else
	    wmem(c, t, v, getr(c, R_AX, n), n);
	break;
    case 0xa8: case 0xa9:
	n = (op & 1) ? c->osz : 1;
	rm86_alu(c, 4, getr(c, R_AX, n), fetch(c, n), n);
	break;

    case 0xc0: case 0xc1: case 0xd0: case 0xd1: case 0xd2: case 0xd3:
	n = (op & 1) ? c->osz : 1;
	modrm(c);
	v = getrm(c, n);
	a = op < 0xd0 ? fetch(c, 1) : (op < 0xd2 ? 1 : getr(c, R_CX, 1));
	setrm(c, rm86_shift(c, c->reg, v, a, n), n);
	break;
    case 0xc2: case 0xc3:
	a = op == 0xc2 ? fetch(c, 2) : 0;
	c->ip = pop(c, n) & 0xffff;
	setr(c, R_SP, c->r[R_SP] + a, 2);
	break;
    case 0xca: case 0xcb:
	a = op == 0xca ? fetch(c, 2) : 0;
	c->ip = pop(c, n) & 0xffff;
	c->sreg[S_CS] = pop(c, n);
	setr(c, R_SP, c->r[R_SP] + a, 2);
	break;
    case 0xc4: case 0xc5:	/* les, lds */
	modrm(c);
	if (c->mod == 3)
	    return -1;
	v = rmem(c, c->easeg, c->ea, n);
	a = rmem(c, c->easeg, c->ea + n, 2);
	setr(c, c->reg, v, n);
	c->sreg[op == 0xc4 ? S_ES : S_DS] = a;
	break;
    case 0xc6: case 0xc7:
	n = (op & 1) ? c->osz : 1;
	modrm(c);
	setrm(c, fetch(c, n), n);
	break;
    case 0xc8: {		/* enter */
	unsigned int size = fetch(c, 2), level = fetch(c, 1) & 31, frame;

	push(c, getr(c, R_BP, n), n);
	frame = getr(c, R_SP, 2);
	if (level) {
	    for (t = 1; t < level; t++) {
		setr(c, R_BP, getr(c, R_BP, 2) - n, 2);
		push(c, rmem(c, S_SS, getr(c, R_BP, 2), n), n);
	    }
	    push(c, frame, n);
	}
	setr(c, R_BP, frame, 2);
	setr(c, R_SP, getr(c, R_SP, 2) - size, 2);
	break;
    }
    case 0xc9:			/* leave */
	setr(c, R_SP, getr(c, R_BP, 2), 2);
	setr(c, R_BP, pop(c, n), n);
	break;
    case 0xcc: interrupt(c, 3); break;
    case 0xcd: v = fetch(c, 1); interrupt(c, v); break;
    case 0xce:
	if (c->flags & F_OF)
	    interrupt(c, 4);
	break;
    case 0xcf:			/* iret */
	c->ip = pop(c, n) & 0xffff;
	c->sreg[S_CS] = pop(c, n);
	v = pop(c, n);
	c->flags = v & (F_ARITH | F_IF | F_DF | F_TF | 0x7000);
	break;

    case 0xd4:			/* aam */
	a = fetch(c, 1);
	if (!a)
	    return RM86_DIVIDE;
	v = getr(c, 0, 1);
	setr(c, R_AX, ((v / a) << 8) | (v % a), 2);
	szp(c, v % a, 1);
	break;
    case 0xd5:			/* aad */
	a = fetch(c, 1);
	v = (getr(c, 4, 1) * a + getr(c, 0, 1)) & 0xff;
	setr(c, R_AX, v, 2);
	szp(c, v, 1);
	break;
    case 0xd6:			/* salc */
	setr(c, 0, (c->flags & F_CF) ? 0xff : 0, 1);
	break;
    case 0xd7:			/* xlat */
	t = c->segovr >= 0 ? c->segovr : S_DS;
	v = (c->r[R_BX] + getr(c, 0, 1)) & MASK(c->asz);
	setr(c, 0, rmem(c, t, v, 1), 1);
	break;

    case 0xe0: case 0xe1: case 0xe2:	/* loopne, loope, loop */
	rel = sfetch8(c);
	v = (c->r[R_CX] - 1) & MASK(c->asz);
	setr(c, R_CX, v, c->asz);
	if (v && (op == 0xe2 || ((c->flags & F_ZF) != 0) == (op == 0xe1)))
	    jump(c, rel);
	break;
    case 0xe3:			/* jcxz */
	rel = sfetch8(c);
	if (!(c->r[R_CX] & MASK(c->asz)))
	    jump(c, rel);
	break;
    case 0xe4: case 0xe5: case 0xec: case 0xed:
	n = (op & 1) ? c->osz : 1;
	v = op < 0xe8 ? fetch(c, 1) : getr(c, R_DX, 2);
	setr(c, R_AX, c->in(c->ctx, v, n), n);
	break;
    case 0xe6: case 0xe7: case 0xee: case 0xef:
	n = (op & 1) ? c->osz : 1;
	v = op < 0xe8 ? fetch(c, 1) : getr(c, R_DX, 2);
	c->out(c->ctx, v, getr(c, R_AX, n), n);
	break;
    case 0xe8:			/* call near */
	rel = sext(fetch(c, n), n);
	push(c, c->ip, n);
	jump(c, rel);
	break;
    case 0xe9:
	rel = sext(fetch(c, n), n);
	jump(c, rel);
	break;
    case 0xea:			/* jmp far */
	v = fetch(c, n);
	c->sreg[S_CS] = fetch(c, 2);
	c->ip = v & 0xffff;
	break;
    case 0xeb:
	rel = sfetch8(c);
	jump(c, rel);
	break;

    case 0xf4: break;		/* hlt: no interrupts to wait for */
    case 0xf5: c->flags ^= F_CF; break;
    case 0xf6: case 0xf7:
	n = (op & 1) ? c->osz : 1;
	modrm(c);
	v = getrm(c, n);
	switch (c->reg) {
	case 0: case 1:
	    rm86_alu(c, 4, v, fetch(c, n), n);
	    break;
	case 2: setrm(c, ~v, n); break;
	case 3:
	    a = rm86_alu(c, 5, 0, v, n);
	    setrm(c, a, n);
	    break;
	case 4: mul(c, v, n, 0); break;
	case 5: mul(c, v, n, 1); break;
	default:
	    if (!divide(c, v, n, c->reg == 7)) {
		if (!c->rd(c->ctx, 2) && !c->rd(c->ctx, 3))
		    return RM86_DIVIDE;
		interrupt(c, 0);
	    }
	}
	break;
    case 0xf8: c->flags &= ~F_CF; break;
    case 0xf9: c->flags |= F_CF; break;
    case 0xfa: c->flags &= ~F_IF; break;
    case 0xfb: c->flags |= F_IF; break;
    case 0xfc: c->flags &= ~F_DF; break;
    case 0xfd: c->flags |= F_DF; break;
    case 0xfe:
	modrm(c);
	if (c->reg > 1)
	    return -1;
	setrm(c, rm86_incdec(c, getrm(c, 1), c->reg, 1), 1);
	break;
    case 0xff:
	modrm(c);
	switch (c->reg) {
	case 0: case 1:
	    setrm(c, rm86_incdec(c, getrm(c, n), c->reg, n), n);
	    break;
	case 2:
	    v = getrm(c, n);
	    push(c, c->ip, n);
	    c->ip = v & 0xffff;
	    break;
	case 4: c->ip = getrm(c, n) & 0xffff; break;
	case 3: case 5:
	    if (c->mod == 3)
		return -1;
	    v = rmem(c, c->easeg, c->ea, n);
	    a = rmem(c, c->easeg, c->ea + n, 2);
	    if (c->reg == 3) {
		push(c, c->sreg[S_CS], n);
		push(c, c->ip, n);
	    }
	    c->sreg[S_CS] = a;
	    c->ip = v & 0xffff;
	    break;
	case 6: push(c, getrm(c, n), n); break;
	default: return -1;
	}
	break;
    default:
	return -1;
    }
    return 0;
}

int rm86_run(rm86_t *c, unsigned long limit)
{
    unsigned int at;
    int rc;

    c->icount = 0;
    for (;;) {
	at = lin(c, S_CS, c->ip);
	if (at == c->stop_lin)
	    return RM86_OK;
	if (c->icount++ >= limit) {
	    c->fail_lin = at;
	    return RM86_LIMIT;
	}
	rc = step(c);
	if (rc) {
	    c->fail_lin = at;
	    return rc;
	}
    }
}

int rm86_int(rm86_t *c, int num, unsigned long limit)
{
    /* the handler returns to 0000:0600, where nothing else executes */
    c->stop_lin = 0x600;
    c->sreg[S_CS] = 0;
    c->ip = 0x600;
    interrupt(c, num);
    return rm86_run(c, limit);
}
