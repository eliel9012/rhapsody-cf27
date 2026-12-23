/*
 * The little the driver needs to know about NeoMagic MagicMedia 256AV
 * (NM2200) and relatives.  Register facts as used by the MIT-licensed
 * XFree86 "neomagic" driver; no code taken from it.
 */
#ifndef NEOMAGIC_H
#define NEOMAGIC_H

typedef struct {
    unsigned int (*in)(void *ctx, unsigned int port, int size);
    void (*out)(void *ctx, unsigned int port, unsigned int v, int size);
    void *ctx;
} neo_io_t;

typedef struct {
    int bus, dev, func;
    unsigned int device_id;
    unsigned int fb_phys;	/* BAR 0 */
    unsigned int mmio_phys;	/* BAR 1 */
} neo_pci_t;

/* Scan PCI configuration space (mechanism 1) for a NeoMagic display. */
int neo_find(neo_io_t *io, neo_pci_t *out);
/* Panel size from graphics register 0x20.  0 on success. */
int neo_panel(neo_io_t *io, int *width, int *height);
/* After a 16 bpp mode set, switch the RAMDAC to 5:5:5. */
void neo_set_555(neo_io_t *io);

#endif
