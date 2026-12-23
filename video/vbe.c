/*
 * VBE 2.0 through the rm86 interpreter.  See vbe.h.
 */
#include "vbe.h"

#define STEP_LIMIT 20000000ul
#define STACK_SEG  0x0000
#define STACK_TOP  0xf000
#define BUF_SEG    0x0200		/* information blocks, linear 0x2000 */
#define BUF_LIN    0x2000
#define MAX_MODES  160

static unsigned char mem_rd(void *ctx, unsigned int a)
{
    vbe_t *v = (vbe_t *)ctx;

    /*
     * The BIOS data area tick count.  No timer interrupt reaches the
     * private copy, so advance it on every read to end delay loops.
     */
    if (a == 0x46c)
	v->ticks++;
    if (a >= 0x46c && a < 0x470)
	return (unsigned char)((v->ticks >> 4) >> (8 * (a - 0x46c)));
    if (a < VBE_LOW_SIZE)
	return v->low[a];
    if (a >= VBE_ROM_BASE && a < VBE_ROM_BASE + VBE_ROM_SIZE)
	return v->rom[a - VBE_ROM_BASE];
    if (a >= VBE_VGA_BASE && a < VBE_VGA_BASE + VBE_VGA_SIZE)
	return v->vga[a - VBE_VGA_BASE];
    if (a >= VBE_EBDA_BASE && a < VBE_EBDA_BASE + VBE_EBDA_SIZE)
	return v->ebda[a - VBE_EBDA_BASE];
    return 0xff;
}

static void mem_wr(void *ctx, unsigned int a, unsigned char b)
{
    vbe_t *v = (vbe_t *)ctx;

    if (a < VBE_LOW_SIZE)
	v->low[a] = b;
    else if (a >= VBE_VGA_BASE && a < VBE_VGA_BASE + VBE_VGA_SIZE)
	v->vga[a - VBE_VGA_BASE] = b;
    else if (a >= VBE_EBDA_BASE && a < VBE_EBDA_BASE + VBE_EBDA_SIZE)
	v->ebda[a - VBE_EBDA_BASE] = b;
}

static unsigned int io_in(void *ctx, unsigned int port, int size)
{
    vbe_t *v = (vbe_t *)ctx;

    return v->in(v->ioctx, port, size);
}

/*
 * A video BIOS has no business with the interrupt controllers, keyboard
 * controller or disks.  Dropping such writes protects the running kernel.
 */
static void io_out(void *ctx, unsigned int port, unsigned int val, int size)
{
    vbe_t *v = (vbe_t *)ctx;

    if (port == 0x20 || port == 0x21 || port == 0xa0 || port == 0xa1 ||
	port == 0x60 || port == 0x64 || (port >= 0x1f0 && port <= 0x1f7) ||
	(port >= 0x170 && port <= 0x177) || port == 0x3f6)
	return;
    v->out(v->ioctx, port, val, size);
}

static unsigned int get16(vbe_t *v, unsigned int a)
{
    return mem_rd(v, a) | (mem_rd(v, a + 1) << 8);
}

static unsigned int get32(vbe_t *v, unsigned int a)
{
    return get16(v, a) | (get16(v, a + 2) << 16);
}

int vbe_int10(vbe_t *v, unsigned int ax, unsigned int bx, unsigned int cx,
	      unsigned int es, unsigned int di)
{
    rm86_t *c = &v->cpu;
    int i, rc;

    for (i = 0; i < 8; i++)
	c->r[i] = 0;
    for (i = 0; i < 6; i++)
	c->sreg[i] = 0;
    c->r[R_AX] = ax;
    c->r[R_BX] = bx;
    c->r[R_CX] = cx;
    c->r[R_DI] = di;
    c->r[R_SP] = STACK_TOP;
    c->sreg[S_SS] = STACK_SEG;
    c->sreg[S_ES] = es;
    c->sreg[S_DS] = 0x40;
    c->flags = F_IF;
    c->ctx = v;
    c->rd = mem_rd;
    c->wr = mem_wr;
    c->in = io_in;
    c->out = io_out;
    rc = rm86_int(c, 0x10, STEP_LIMIT);
    if (rc)
	v->log("VBE: int 10h ax=%x: interpreter error %d at %x, opcode %x\n",
	       ax, rc, c->fail_lin, c->fail_op);
    return rc;
}

/* a VBE function returns AX=004F on success */
static int vbe_call(vbe_t *v, unsigned int ax, unsigned int bx,
		    unsigned int cx, unsigned int es, unsigned int di)
{
    if (vbe_int10(v, ax, bx, cx, es, di))
	return -1;
    if ((v->cpu.r[R_AX] & 0xffff) != 0x004f) {
	v->log("VBE: function %x (bx=%x cx=%x) returned %x\n",
	       ax, bx, cx, v->cpu.r[R_AX] & 0xffff);
	return -1;
    }
    return 0;
}

int vbe_info(vbe_t *v)
{
    static const char sig[] = "VBE2";
    int i;

    if (get16(v, 0x10 * 4 + 2) == 0) {
	v->log("VBE: the int 10h vector is empty\n");
	return -1;
    }
    for (i = 0; i < 512; i++)
	v->low[BUF_LIN + i] = i < 4 ? sig[i] : 0;
    if (vbe_call(v, 0x4f00, 0, 0, BUF_SEG, 0))
	return -1;
    if (v->low[BUF_LIN] != 'V' || v->low[BUF_LIN + 1] != 'E' ||
	v->low[BUF_LIN + 2] != 'S' || v->low[BUF_LIN + 3] != 'A') {
	v->log("VBE: no VESA signature\n");
	return -1;
    }
    v->version = get16(v, BUF_LIN + 4);
    v->memory = get16(v, BUF_LIN + 0x12) * 0x10000u;
    return 0;
}

int vbe_find(vbe_t *v, int width, int height, int want32, int allow16,
	     unsigned int force, vbe_mode_t *out)
{
    unsigned short list[MAX_MODES];
    unsigned int far, m, at;
    int i, n, score, best = 0;

    if (vbe_info(v))
	return -1;
    if (v->version < 0x200) {
	v->log("VBE: version %x has no linear framebuffer\n", v->version);
	return -1;
    }
    /* copy the list first: it may live in the buffer 4F01 overwrites */
    far = get32(v, BUF_LIN + 0x0e);
    at = ((far >> 16) << 4) + (far & 0xffff);
    for (n = 0; n < MAX_MODES; n++) {
	m = get16(v, at + 2 * n);
	if (m == 0xffff)
	    break;
	list[n] = m;
    }

    for (i = 0; i < n; i++) {
	unsigned int attr, bpp, model, r, rp, g, gp, b, bp, row, phys;
	int w, h, depth = 0, j, mask;

	if (force && list[i] != force)
	    continue;
	for (j = 0; j < 256; j++)
	    v->low[BUF_LIN + j] = 0;
	if (vbe_call(v, 0x4f01, 0, list[i], BUF_SEG, 0))
	    continue;
	attr = get16(v, BUF_LIN);
	row = get16(v, BUF_LIN + 0x10);
	w = get16(v, BUF_LIN + 0x12);
	h = get16(v, BUF_LIN + 0x14);
	bpp = mem_rd(v, BUF_LIN + 0x19);
	model = mem_rd(v, BUF_LIN + 0x1b);
	phys = get32(v, BUF_LIN + 0x28);
	mask = 0x1f;
	if (v->version >= 0x300 && get16(v, BUF_LIN + 0x32)) {
	    row = get16(v, BUF_LIN + 0x32);
	    mask = 0x36;
	}
	r = mem_rd(v, BUF_LIN + mask);
	rp = mem_rd(v, BUF_LIN + mask + 1);
	g = mem_rd(v, BUF_LIN + mask + 2);
	gp = mem_rd(v, BUF_LIN + mask + 3);
	b = mem_rd(v, BUF_LIN + mask + 4);
	bp = mem_rd(v, BUF_LIN + mask + 5);

	/* supported, colour, graphics, with a linear framebuffer */
	if ((attr & 0x99) != 0x99)
	    continue;
	if (model == 6 && (bpp == 15 || bpp == 16) && r == 5 && g == 5 &&
	    b == 5 && rp == 10 && gp == 5 && bp == 0)
	    depth = 15;
	else if (model == 4 && bpp == 15)
	    depth = 15;
	else if (model == 6 && bpp == 16 && r == 5 && g == 6 && b == 5 &&
		 rp == 11 && gp == 5 && bp == 0)
	    depth = 16;
	else if (model == 6 && bpp == 32 && r == 8 && g == 8 && b == 8 &&
		 rp == 16 && gp == 8 && bp == 0)
	    depth = 32;
	if (!depth)
	    continue;
	if (w == width && h == height)
	    v->log("VBE: mode %x %dx%d depth %d, %d bytes/line, at %x\n",
		   list[i], w, h, depth, row, phys);
	else
	    continue;
	if (depth == 16 && !allow16)
	    continue;
	if (v->memory && row * (unsigned int)h > v->memory)
	    continue;
	score = depth == 15 ? 3 : depth == 32 ? 2 : 1;
	if (want32 && depth == 32)
	    score = 4;
	if (score > best) {
	    best = score;
	    out->mode = list[i];
	    out->width = w;
	    out->height = h;
	    out->depth = depth;
	    out->rowbytes = row;
	    out->physbase = phys;
	}
    }
    return best ? 0 : -1;
}

int vbe_set(vbe_t *v, unsigned int mode)
{
    return vbe_call(v, 0x4f02, mode | 0x4000, 0, BUF_SEG, 0);
}

int vbe_vga(vbe_t *v, unsigned int vgamode)
{
    return vbe_int10(v, vgamode & 0xff, 0, 0, BUF_SEG, 0);
}
