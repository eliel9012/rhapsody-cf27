/*
 * Host test for vbe.c and neomagic.c.  The "video BIOS" is three
 * instructions that trap to the host through an I/O port, so the mode lists
 * can be whatever a case needs.  Register access is faked for NeoMagic.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "../vbe.h"
#include "../neomagic.h"

struct fmode { unsigned int num, w, h, bpp, model, r, g, b, attr; };

static const struct fmode *modes;
static int version, fails;
static unsigned int blocks;
static unsigned char low[VBE_LOW_SIZE], ebda[VBE_EBDA_SIZE], vga[VBE_VGA_SIZE];
static unsigned char rom[VBE_ROM_SIZE];
static vbe_t v;

static void put16(unsigned int a, unsigned int x)
{
    low[a] = x;
    low[a + 1] = x >> 8;
}

static void bios(void)
{
    unsigned int ax = v.cpu.r[R_AX] & 0xffff, cx = v.cpu.r[R_CX] & 0xffff;
    unsigned int at = v.cpu.sreg[S_ES] * 16 + (v.cpu.r[R_DI] & 0xffff);
    const struct fmode *m;
    int i = 0;

    v.cpu.r[R_AX] = 0x4f;
    if (ax == 0x4f00) {
	memcpy(low + at, "VESA", 4);
	put16(at + 4, version);
	put16(at + 0x0e, 0x100);	/* list at 0200:0100 */
	put16(at + 0x10, 0x200);
	put16(at + 0x12, blocks);
	for (m = modes; m->num; m++)
	    put16(at + 0x100 + 2 * i++, m->num);
	put16(at + 0x100 + 2 * i, 0xffff);
    } else if (ax == 0x4f01) {
	for (m = modes; m->num && m->num != cx; m++)
	    ;
	put16(at, m->attr);
	put16(at + 0x10, m->w * ((m->bpp + 7) / 8));
	put16(at + 0x12, m->w);
	put16(at + 0x14, m->h);
	low[at + 0x19] = m->bpp;
	low[at + 0x1b] = m->model;
	low[at + 0x1f] = m->r;
	low[at + 0x20] = m->g + m->b;
	low[at + 0x21] = m->g;
	low[at + 0x22] = m->b;
	low[at + 0x23] = m->b;
	low[at + 0x24] = 0;
	put16(at + 0x28, 0);
	put16(at + 0x2a, 0xe000);
    }
}

static unsigned int in(void *ctx, unsigned int port, int size)
{
    return 0;
}

static void out(void *ctx, unsigned int port, unsigned int val, int size)
{
    if (port == 0x1234)
	bios();
}

static void quiet(const char *fmt, ...)
{
}

static void check(const char *name, int ok)
{
    printf("%-52s %s\n", name, ok ? "ok" : "FAIL");
    fails += !ok;
}

static int find(const struct fmode *list, int ver, unsigned int kb,
		int want32, int allow16, vbe_mode_t *m)
{
    static const unsigned char handler[] =	/* mov dx,1234; out; iret */
	{ 0xba, 0x34, 0x12, 0xee, 0xcf };

    memset(low, 0, sizeof low);
    memset(&v, 0, sizeof v);
    modes = list;
    version = ver;
    blocks = kb / 64;
    memcpy(rom, handler, sizeof handler);
    put16(0x42, 0xc000);
    v.low = low;
    v.ebda = ebda;
    v.vga = vga;
    v.rom = rom;
    v.in = in;
    v.out = out;
    v.log = quiet;
    memset(m, 0, sizeof *m);
    return vbe_find(&v, 800, 600, want32, allow16, 0, m);
}

/* NeoMagic registers: device 1:0.0 is the display, 0:8.0 the audio */
static unsigned int addr;
static unsigned char gr[256];
static int grx, unlocked_at_read;

static unsigned int nin(void *ctx, unsigned int port, int size)
{
    unsigned int reg = addr & 0xfc, where = (addr >> 8) & 0xffff;

    if (port == 0x3cf) {
	if (grx == 0x20)
	    unlocked_at_read = gr[0x09] == 0x26;
	return gr[grx];
    }
    if (where == 0x40)		/* audio: class 04 */
	return reg == 0 ? 0x800510c8u : reg == 8 ? 0x04010000u : 0;
    if (where == 0x100) {
	if (reg == 0)
	    return 0x000510c8u;
	if (reg == 8)
	    return 0x03000012u;
	if (reg == 0x10)
	    return 0xfd000008u;
	if (reg == 0x14)
	    return 0xfec00000u;
	return 0;
    }
    return 0xffffffffu;
}

static void nout(void *ctx, unsigned int port, unsigned int val, int size)
{
    if (port == 0xcf8)
	addr = val;
    else if (port == 0x3ce)
	grx = val;
    else if (port == 0x3cf)
	gr[grx] = val;
}

int main(void)
{
    static const struct fmode nm[] = {
	{ 0x111, 640, 480, 16, 6, 5, 6, 5, 0x9b },
	{ 0x113, 800, 600, 15, 6, 5, 5, 5, 0x9b },
	{ 0x114, 800, 600, 16, 6, 5, 6, 5, 0x9b },
	{ 0x115, 800, 600, 32, 6, 8, 8, 8, 0x9b },
	{ 0 } };
    static const struct fmode only565[] = {
	{ 0x114, 800, 600, 16, 6, 5, 6, 5, 0x9b }, { 0 } };
    static const struct fmode banked[] = {
	{ 0x113, 800, 600, 15, 6, 5, 5, 5, 0x1b }, { 0 } };
    neo_io_t io = { nin, nout, 0 };
    neo_pci_t pci;
    vbe_mode_t m;
    int w, h;

    check("555 preferred", !find(nm, 0x200, 2560, 0, 1, &m) &&
	  m.mode == 0x113 && m.depth == 15 && m.physbase == 0xe0000000u);
    check("888 asked for", !find(nm, 0x200, 2560, 1, 1, &m) &&
	  m.mode == 0x115 && m.depth == 32);
    check("32 bpp too big for 1 MB falls to 15",
	  !find(nm, 0x200, 1024, 1, 0, &m) && m.mode == 0x113);
    check("565 refused without a DAC that can do 555",
	  find(only565, 0x200, 2560, 0, 0, &m) != 0);
    check("565 accepted on NeoMagic",
	  !find(only565, 0x200, 2560, 0, 1, &m) && m.depth == 16);
    check("VBE 1.2 refused", find(nm, 0x102, 2560, 0, 1, &m) != 0);
    check("mode without linear framebuffer refused",
	  find(banked, 0x200, 2560, 0, 1, &m) != 0);

    check("NeoMagic display found, audio skipped",
	  !neo_find(&io, &pci) && pci.bus == 1 && pci.dev == 0 &&
	  pci.device_id == 5 && pci.fb_phys == 0xfd000000u &&
	  pci.mmio_phys == 0xfec00000u);
    gr[0x20] = 0x0a;
    neo_panel(&io, &w, &h);
    check("panel 800x600, read unlocked, locked after",
	  w == 800 && h == 600 && unlocked_at_read && gr[0x09] == 0);
    gr[0x90] = 0x53;
    neo_set_555(&io);
    check("GR90 to 555, bits 6:4 kept", gr[0x90] == 0x52);
    return fails != 0;
}
