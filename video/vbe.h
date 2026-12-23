/*
 * VBE 2.0 through the rm86 interpreter.  Portable: the caller supplies the
 * memory windows and the port access functions.
 */
#ifndef VBE_H
#define VBE_H

#include "rm86.h"

#define VBE_LOW_SIZE   0x10000u	/* private copy of 0x00000-0x0FFFF */
#define VBE_EBDA_BASE  0x80000u	/* private copy of 0x80000-0x9FFFF */
#define VBE_EBDA_SIZE  0x20000u
#define VBE_VGA_BASE   0xA0000u	/* real video window */
#define VBE_VGA_SIZE   0x20000u
#define VBE_ROM_BASE   0xC0000u	/* real ROMs, writes dropped */
#define VBE_ROM_SIZE   0x40000u

typedef struct {
    unsigned char *low;			/* VBE_LOW_SIZE, writable */
    unsigned char *ebda;		/* VBE_EBDA_SIZE, writable */
    volatile unsigned char *vga;	/* physical 0xA0000 */
    const unsigned char *rom;		/* physical 0xC0000 */
    unsigned int (*in)(void *ctx, unsigned int port, int size);
    void (*out)(void *ctx, unsigned int port, unsigned int v, int size);
    void *ioctx;
    void (*log)(const char *fmt, ...);	/* printf subset: %s %d %x */
    unsigned int ticks;
    rm86_t cpu;
    /* from the controller information block */
    int version;
    unsigned int memory;		/* bytes */
} vbe_t;

typedef struct {
    unsigned int mode;
    int width, height;
    int depth;				/* 15, 16 (565) or 32 */
    unsigned int rowbytes;
    unsigned int physbase;
} vbe_mode_t;

/* One int 10h call; regs in/out are vbe->cpu.r.  0 on success. */
int vbe_int10(vbe_t *v, unsigned int ax, unsigned int bx, unsigned int cx,
	      unsigned int es, unsigned int di);
/* Read controller information.  0 on success. */
int vbe_info(vbe_t *v);
/*
 * Find the best mode of width x height.  want32 prefers 32 bpp over 15.
 * allow16 also accepts 5:6:5 (only when the caller can turn it into 5:5:5).
 * force, if non-zero, restricts the search to that mode number.
 * 0 on success.
 */
int vbe_find(vbe_t *v, int width, int height, int want32, int allow16,
	     unsigned int force, vbe_mode_t *out);
int vbe_set(vbe_t *v, unsigned int mode);	/* with linear framebuffer */
int vbe_vga(vbe_t *v, unsigned int vgamode);	/* plain VGA mode set */

#endif
