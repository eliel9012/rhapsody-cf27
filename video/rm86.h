/*
 * rm86 - a small real-mode x86 interpreter, enough to run a video BIOS.
 * C89 plus "long long"; no 64-bit division, so it links into a kernel.
 *
 * 8086/186 instructions plus the 386 operand/address size prefixes and the
 * common 0F opcodes.  No protected mode, no FPU, no paging.
 */
#ifndef RM86_H
#define RM86_H

enum { R_AX, R_CX, R_DX, R_BX, R_SP, R_BP, R_SI, R_DI };
enum { S_ES, S_CS, S_SS, S_DS, S_FS, S_GS };

#define F_CF 0x0001
#define F_PF 0x0004
#define F_AF 0x0010
#define F_ZF 0x0040
#define F_SF 0x0080
#define F_TF 0x0100
#define F_IF 0x0200
#define F_DF 0x0400
#define F_OF 0x0800
#define F_ARITH (F_CF | F_PF | F_AF | F_ZF | F_SF | F_OF)

/* rm86_run results */
#define RM86_OK       0		/* reached the return sentinel */
#define RM86_BADOP   -1		/* unsupported instruction */
#define RM86_LIMIT   -2		/* instruction limit */
#define RM86_DIVIDE  -3		/* divide error and no handler */

typedef struct rm86 {
    unsigned int r[8];
    unsigned short sreg[6];
    unsigned int ip;
    unsigned int flags;

    /* supplied by the host; addresses are below 0x110000 */
    void *ctx;
    unsigned char (*rd)(void *ctx, unsigned int addr);
    void (*wr)(void *ctx, unsigned int addr, unsigned char v);
    unsigned int (*in)(void *ctx, unsigned int port, int size);
    void (*out)(void *ctx, unsigned int port, unsigned int v, int size);

    unsigned int stop_lin;	/* executing at this address ends the run */
    unsigned long icount;
    unsigned int fail_lin;	/* address of the instruction that failed */
    unsigned char fail_op;

    /* per-instruction decode state */
    int osz, asz, segovr;
    int mod, reg, rm;
    unsigned int ea;
    int easeg;
} rm86_t;

int rm86_run(rm86_t *c, unsigned long limit);
/* Run the interrupt handler whose vector is in the IVT, then return. */
int rm86_int(rm86_t *c, int num, unsigned long limit);

/* exported for the flag tests */
unsigned int rm86_alu(rm86_t *c, int op, unsigned int a, unsigned int b, int n);
unsigned int rm86_shift(rm86_t *c, int op, unsigned int v, int cnt, int n);
unsigned int rm86_incdec(rm86_t *c, unsigned int v, int dec, int n);
int rm86_udiv64(unsigned int hi, unsigned int lo, unsigned int d,
		unsigned int *q, unsigned int *r);

#endif
