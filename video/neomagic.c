/*
 * NeoMagic helpers.  See neomagic.h.
 */
#include "neomagic.h"

static unsigned int pci_read(neo_io_t *io, int bus, int dev, int fn, int reg)
{
    io->out(io->ctx, 0xcf8, 0x80000000u | (bus << 16) | (dev << 11) |
	    (fn << 8) | (reg & 0xfc), 4);
    return io->in(io->ctx, 0xcfc, 4);
}

int neo_find(neo_io_t *io, neo_pci_t *out)
{
    int bus, dev, fn;
    unsigned int id;

    for (bus = 0; bus < 8; bus++)
	for (dev = 0; dev < 32; dev++)
	    for (fn = 0; fn < 8; fn++) {
		id = pci_read(io, bus, dev, fn, 0);
		if ((id & 0xffff) != 0x10c8)
		    continue;
		/* base class 03: the audio function has another class */
		if ((pci_read(io, bus, dev, fn, 8) >> 24) != 0x03)
		    continue;
		out->bus = bus;
		out->dev = dev;
		out->func = fn;
		out->device_id = id >> 16;
		out->fb_phys = pci_read(io, bus, dev, fn, 0x10) & ~0xfu;
		out->mmio_phys = pci_read(io, bus, dev, fn, 0x14) & ~0xfu;
		return 0;
	    }
    return -1;
}

static unsigned int gr_read(neo_io_t *io, int index)
{
    io->out(io->ctx, 0x3ce, index, 1);
    return io->in(io->ctx, 0x3cf, 1);
}

static void gr_write(neo_io_t *io, int index, unsigned int v)
{
    io->out(io->ctx, 0x3ce, index, 1);
    io->out(io->ctx, 0x3cf, v, 1);
}

/* GR09 = 0x26 unlocks the extended graphics registers; 0 locks them */
int neo_panel(neo_io_t *io, int *width, int *height)
{
    static const int w[] = { 640, 800, 1024, 1280 };
    static const int h[] = { 480, 600, 768, 1024 };
    int i;

    gr_write(io, 0x09, 0x26);
    i = (gr_read(io, 0x20) & 0x18) >> 3;
    gr_write(io, 0x09, 0x00);
    *width = w[i];
    *height = h[i];
    return 0;
}

/* GR90 colour mode: low bits 2 = 5:5:5, 3 = 5:6:5; bits 6:4 are kept */
void neo_set_555(neo_io_t *io)
{
    gr_write(io, 0x09, 0x26);
    gr_write(io, 0x90, (gr_read(io, 0x90) & 0x70) | 0x12);
    gr_write(io, 0x09, 0x00);
}
