/*
 * cputest.cpp - runs 68k code on the Basilisk II CPU core.
 *
 * Without arguments: one line per instruction with a hash of the results for
 * many operands. The lines must be the same on every machine and compiler.
 * With a ROM file: the emulated CPU computes the checksum of the ROM, which
 * is compared with the one stored in the ROM, and the speed is printed.
 */
#include "sysdeps.h"
#include "cpu_emulation.h"
#include "main.h"
#include "emul_op.h"
#include "rom_patches.h"
#include "m68k.h"
#include "memory.h"
#include "readcpu.h"
#include "newcpu.h"

int CPUType = 4, FPUType = 1;
bool CPUIs68060 = false, TwentyFourBitAddressing = false;
uint32 InterruptFlags = 0;
uint16 ROMVersion = ROM_VERSION_32;

void EmulOp(uint16 op, M68kRegisters *r) { printf("emul_op %04x\n", op); exit(1); }
void QuitEmulator(void) { printf("quit\n"); exit(1); }
extern void m68k_reset(void);

static uint32 seed;
static uint32 rnd(void)
{
	static const uint32 edge[] = {0, 1, 0x7f, 0x80, 0xff, 0x7fff, 0x8000, 0xffff, 0x7fffffff, 0x80000000, 0xffffffff};
	seed = seed * 1103515245 + 12345;
	uint32 a = seed >> 16;
	seed = seed * 1103515245 + 12345;
	if ((a & 3) == 0) return edge[(seed >> 16) % 11];
	return (a << 16) ^ (seed >> 8);
}

struct op { const char *name; uint16 w[8]; int n; };
static struct op ops[] = {
	{"add.b", {0xd001}, 1}, {"add.w", {0xd041}, 1}, {"add.l", {0xd081}, 1},
	{"sub.b", {0x9001}, 1}, {"sub.w", {0x9041}, 1}, {"sub.l", {0x9081}, 1},
	{"addx.b", {0xd101}, 1}, {"addx.l", {0xd181}, 1}, {"subx.w", {0x9141}, 1}, {"subx.l", {0x9181}, 1},
	{"abcd", {0xc101}, 1}, {"sbcd", {0x8101}, 1}, {"nbcd", {0x4800}, 1},
	{"cmp.b", {0xb001}, 1}, {"cmp.w", {0xb041}, 1}, {"cmp.l", {0xb081}, 1}, {"tst.w", {0x4a40}, 1},
	{"and.l", {0xc081}, 1}, {"or.w", {0x8041}, 1}, {"eor.l", {0xb380}, 1}, {"not.b", {0x4600}, 1},
	{"neg.w", {0x4440}, 1}, {"neg.l", {0x4480}, 1}, {"negx.l", {0x4080}, 1}, {"clr.b", {0x4200}, 1},
	{"swap", {0x4840}, 1}, {"ext.w", {0x4880}, 1}, {"ext.l", {0x48c0}, 1}, {"extb.l", {0x49c0}, 1},
	{"asl.b", {0xe320}, 1}, {"asl.w", {0xe360}, 1}, {"asl.l", {0xe3a0}, 1},
	{"asr.b", {0xe220}, 1}, {"asr.w", {0xe260}, 1}, {"asr.l", {0xe2a0}, 1},
	{"lsl.w", {0xe368}, 1}, {"lsl.l", {0xe3a8}, 1}, {"lsr.b", {0xe228}, 1}, {"lsr.l", {0xe2a8}, 1},
	{"rol.b", {0xe338}, 1}, {"rol.l", {0xe3b8}, 1}, {"ror.w", {0xe278}, 1}, {"ror.l", {0xe2b8}, 1},
	{"roxl.b", {0xe330}, 1}, {"roxl.l", {0xe3b0}, 1}, {"roxr.w", {0xe270}, 1}, {"roxr.l", {0xe2b0}, 1},
	{"mulu.w", {0xc0c1}, 1}, {"muls.w", {0xc1c1}, 1},
	{"mulu.l", {0x4c01, 0x0000}, 2}, {"muls.l", {0x4c01, 0x0800}, 2}, {"mulu.q", {0x4c01, 0x0402}, 2}, {"muls.q", {0x4c01, 0x0c02}, 2},
	{"divu.w", {0x8241, 0x80fc, 0x1235}, 3}, {"divs.w", {0x81fc, 0xfedc}, 2},
	{"divu.l", {0x4c7c, 0x0002, 0x0001, 0x2345}, 4}, {"divs.l", {0x4c7c, 0x0802, 0xffff, 0x2345}, 4},
	{"divu.q", {0x4c7c, 0x0402, 0x7123, 0x4567}, 4},
	{"btst", {0x0300}, 1}, {"bset", {0x03c0}, 1}, {"bclr", {0x0380}, 1}, {"bchg", {0x0340}, 1},
	{"bfextu", {0xe9c0, 0x2843}, 2}, {"bfexts", {0xebc0, 0x2843}, 2}, {"bfins", {0xefc0, 0x1843}, 2}, {"bfffo", {0xedc0, 0x2843}, 2},
	{"scc", {0x54c0}, 1}, {"sgt", {0x5ec0}, 1}, {"sls", {0x53c0}, 1},
	{"mem.l", {0x2080, 0x2210, 0xd290, 0x3428, 0x0001}, 5},
	{"mem.b", {0x1140, 0x0003, 0x5228, 0x0003, 0x2410}, 5},
	{"movep", {0x01c8, 0x0000, 0x0548, 0x0000}, 4},
	{"rol.mem", {0x3080, 0xe7d0, 0x3410}, 3},
	{"fadd", {0xf200, 0x4000, 0xf201, 0x4022, 0xf202, 0x6000}, 6},
	{"fmul", {0xf200, 0x5000, 0xf201, 0x5023, 0xf202, 0x6000}, 6},
	{"fdivs", {0xf23c, 0x4400, 0x3f80, 0x0000, 0xf200, 0x4020}, 6},	/* 1/d0, left in fp0 */
	{"fmove.s", {0xf202, 0x6400}, 2},
	{"fmove.l", {0xf202, 0x6000}, 2},
	{"fround.l", {0xf200, 0x4000, 0xf23c, 0x5820, 0x0003, 0xf202, 0x6000}, 7}
};

int main(int argc, char **argv)
{
	const uint32 ram = 8 * 1024 * 1024, code = 0x10000, data = 0x20000;
	uint8 *mem = (uint8 *)malloc(ram + 0x100000);
	M68kRegisters r;
	int i, j, k;

	memset(mem, 0, ram + 0x100000);
	RAMBaseHost = mem; RAMSize = ram; ROMBaseHost = mem + ram; ROMSize = 0x100000;
	MEMBaseDiff = (uintptr)mem;
	if (!Init680x0()) { printf("Init680x0 failed\n"); return 1; }
	m68k_reset();

	const char *show = argc > 2 && strcmp(argv[1], "-v") == 0 ? argv[2] : 0;	/* -v add.l: every result */
	if (argc < 2 || show) {
		for (i = 0; i < (int)(sizeof(ops) / sizeof(ops[0])); i++) {
			uint32 h = 0, a = code;
			if (show && strcmp(show, ops[i].name)) continue;
			put_word(a, 0x44c4); a += 2;			/* move d4,ccr */
			for (j = 0; j < ops[i].n; j++, a += 2) put_word(a, ops[i].w[j]);
			put_word(a, 0x42c3); put_word(a + 2, 0x4e75);	/* move ccr,d3; rts */
			seed = 1;
			for (k = 0; k < 2000; k++) {
				memset(&r, 0, sizeof(r));
				regs.fp[0] = 1.5 * (int)rnd();
				r.d[0] = rnd() | 1; r.d[1] = rnd(); r.d[2] = rnd(); r.d[4] = rnd() & 31; r.a[0] = data;
				put_long(data, 0); put_long(data + 4, 0);
				if (show) printf("%08x %08x %08x %02x -> ", (unsigned)r.d[0], (unsigned)r.d[1], (unsigned)r.d[2], (unsigned)r.d[4]);
				Execute68k(code, &r);
				uint32 v[5]; v[0] = r.d[0]; v[1] = r.d[1]; v[2] = r.d[2]; v[3] = r.d[3] & 31; v[4] = get_long(data);
				if (show) printf("%08x %08x %08x %02x %08x\n", (unsigned)v[0], (unsigned)v[1], (unsigned)v[2], (unsigned)v[3], (unsigned)v[4]);
				for (j = 0; j < 5; j++) h = (h ^ v[j]) * 16777619 + (h >> 15);
			}
			printf("%-8s %08x\n", ops[i].name, (unsigned)h);
		}
		return 0;
	}

	FILE *f = fopen(argv[1], "rb");
	if (!f || fread(mem + ram, 1, 0x100000, f) != 0x100000) { printf("no ROM\n"); return 1; }
	static const uint16 sum[] = {0x7000, 0x7400, 0x3418, 0xd082, 0x5381, 0x66f6, 0x4e75};
	for (i = 0; i < 7; i++) put_word(code + 2 * i, sum[i]);
	struct timeval t0, t1;
	gettimeofday(&t0, 0);
	for (i = 0; i < 10; i++) {
		memset(&r, 0, sizeof(r));
		r.a[0] = ROMBaseMac + 4; r.d[1] = 0x7fffe;
		Execute68k(code, &r);
	}
	gettimeofday(&t1, 0);
	double s = (t1.tv_sec - t0.tv_sec) + (t1.tv_usec - t0.tv_usec) / 1e6;
	printf("ROM %08x emulated %08x %s, %.2f s, %.2f million instructions/s\n",
		(unsigned)get_long(ROMBaseMac), (unsigned)r.d[0], get_long(ROMBaseMac) == r.d[0] ? "OK" : "WRONG", s, 26.21 / s);
	return 0;
}
