/*
 * VBEDisplayDriver.  See VBEDisplayDriver.h.
 *
 * Nothing here switches the screen for good until the window server asks.
 * If anything goes wrong during initialisation the driver gives up, and
 * DR2 carries on with its VGA driver.
 */
#import <driverkit/generalFuncs.h>
#import <driverkit/kernelDriver.h>
#import <driverkit/displayDefs.h>
#import <driverkit/IODeviceDescription.h>
#import <driverkit/IOConfigTable.h>
#import "VBEDisplayDriver.h"

extern int sprintf(char *, const char *, ...);
extern char *strcpy(char *, const char *);
extern int strcmp(const char *, const char *);

/* ---- port access ---- */

static unsigned int port_in(void *ctx, unsigned int port, int size)
{
    unsigned char b;
    unsigned short w;
    unsigned int l;

    if (size == 1) {
	__asm__ volatile("inb %1,%0" : "=a" (b) : "d" ((unsigned short)port));
	return b;
    }
    if (size == 2) {
	__asm__ volatile("inw %1,%0" : "=a" (w) : "d" ((unsigned short)port));
	return w;
    }
    __asm__ volatile("inl %1,%0" : "=a" (l) : "d" ((unsigned short)port));
    return l;
}

static void port_out(void *ctx, unsigned int port, unsigned int v, int size)
{
    if (size == 1)
	__asm__ volatile("outb %0,%1" : : "a" ((unsigned char)v),
			 "d" ((unsigned short)port));
    else if (size == 2)
	__asm__ volatile("outw %0,%1" : : "a" ((unsigned short)v),
			 "d" ((unsigned short)port));
    else
	__asm__ volatile("outl %0,%1" : : "a" (v),
			 "d" ((unsigned short)port));
}

/*
 * IOLog takes no va_list.  The messages here have at most eight int sized
 * arguments, and the i386 stack convention lets them be passed straight on.
 */
static void vlog(const char *fmt, int a, int b, int c, int d, int e,
		 int f, int g, int h)
{
    IOLog(fmt, a, b, c, d, e, f, g, h);
}

/* ---- configuration ---- */

static const char *find(const char *s, const char *key)
{
    int i;

    for (; *s; s++) {
	for (i = 0; key[i] && s[i] == key[i]; i++)
	    ;
	if (!key[i])
	    return s + i;
    }
    return 0;
}

static int number(const char *s)
{
    int v = 0, base = 10, d;

    while (*s == ' ')
	s++;
    if (s[0] == '0' && s[1] == 'x') {
	base = 16;
	s += 2;
    }
    for (;; s++) {
	if (*s >= '0' && *s <= '9')
	    d = *s - '0';
	else if (base == 16 && *s >= 'a' && *s <= 'f')
	    d = *s - 'a' + 10;
	else
	    return v;
	v = v * base + d;
    }
}

#define MAX_RANGES 4

@implementation VBEDisplayDriver

- (BOOL)setUpBIOS
{
    int i;

    if (IOMapPhysicalIntoIOTask(0, 0x1000, &page0) ||
	IOMapPhysicalIntoIOTask(VBE_VGA_BASE, VBE_VGA_SIZE, &vgaWindow) ||
	IOMapPhysicalIntoIOTask(VBE_ROM_BASE, VBE_ROM_SIZE, &romWindow) ||
	IOMapPhysicalIntoIOTask(VBE_EBDA_BASE, VBE_EBDA_SIZE, &ebdaPhys))
	return NO;
    vbe.low = IOMalloc(VBE_LOW_SIZE);
    vbe.ebda = IOMalloc(VBE_EBDA_SIZE);
    if (!vbe.low || !vbe.ebda)
	return NO;
    /* private copies of the vector table, BIOS data area and EBDA */
    for (i = 0; i < VBE_LOW_SIZE; i++)
	vbe.low[i] = i < 0x1000 ? ((volatile unsigned char *)page0)[i] : 0;
    for (i = 0; i < VBE_EBDA_SIZE; i++)
	vbe.ebda[i] = ((volatile unsigned char *)ebdaPhys)[i];
    vbe.vga = (volatile unsigned char *)vgaWindow;
    vbe.rom = (const unsigned char *)romWindow;
    vbe.in = port_in;
    vbe.out = port_out;
    vbe.ioctx = 0;
    vbe.log = (void (*)(const char *, ...))vlog;
    neoio.in = port_in;
    neoio.out = port_out;
    neoio.ctx = 0;
    return YES;
}

- initFromDeviceDescription:deviceDescription
{
    IOConfigTable *table;
    IODisplayInfo *info;
    neo_pci_t neo;
    const char *s, *p;
    int width = 800, height = 600, want32 = 0, test = 1, pw, ph;
    unsigned int force = 0, phys, len;
    vm_address_t fb;
    IORange range[MAX_RANGES], *old;
    int num, i;

    if ([super initFromDeviceDescription:deviceDescription] == nil)
	return [super free];

    table = [deviceDescription configTable];
    if ((s = [table valueForStringKey:"Display Mode"]) != 0) {
	if ((p = find(s, "Width:")) != 0)
	    width = number(p);
	if ((p = find(s, "Height:")) != 0)
	    height = number(p);
	want32 = find(s, "888") != 0;
    }
    if ((s = [table valueForStringKey:"VBE Mode"]) != 0)
	force = number(s);
    if ((s = [table valueForStringKey:"Test Mode Set"]) != 0)
	test = *s != 'N';

    if (![self setUpBIOS]) {
	IOLog("VBEDisplayDriver: cannot map low memory\n");
	return [self free];
    }
    IOLog("VBEDisplayDriver: int 10h vector %x:%x\n",
	  vbe.low[0x42] | (vbe.low[0x43] << 8),
	  vbe.low[0x40] | (vbe.low[0x41] << 8));

    isNeo = neo_find(&neoio, &neo) == 0;
    if (isNeo) {
	neo_panel(&neoio, &pw, &ph);
	IOLog("VBEDisplayDriver: NeoMagic 10c8:%x, fb %x, mmio %x, "
	      "panel %dx%d\n", neo.device_id, neo.fb_phys, neo.mmio_phys,
	      pw, ph);
	/* never ask for more than the panel can show */
	if (width > pw || height > ph) {
	    width = pw;
	    height = ph;
	}
    }

    if (vbe_find(&vbe, width, height, want32, isNeo, force, &mode) &&
	(width = 640, height = 480,
	 vbe_find(&vbe, width, height, want32, isNeo, force, &mode))) {
	IOLog("VBEDisplayDriver: no usable VBE mode\n");
	return [self free];
    }
    phys = mode.physbase;
    if (!phys && isNeo)
	phys = neo.fb_phys;
    if (!phys) {
	IOLog("VBEDisplayDriver: the BIOS gave no framebuffer address\n");
	return [self free];
    }
    IOLog("VBEDisplayDriver: VBE %x, %d KB, using mode %x\n",
	  vbe.version, vbe.memory >> 10, mode.mode);

    /*
     * Publish all of video memory, rounded up to 64 KB.  The length must be
     * a multiple of the Mach page (8 KB), not just of 4 KB: the window
     * server maps exactly this much, and an odd length left its address
     * space misaligned, which panicked in pmap_remove_range.
     */
    len = mode.rowbytes * mode.height;
    if (vbe.memory > len)
	len = vbe.memory;
    len = (len + 0xffff) & ~0xffff;
    /*
     * The window server reaches the screen through the first memory range
     * of the device.  The framebuffer address is not known before asking
     * the BIOS, so the table lists a placeholder first, and it is replaced
     * here.  The number of ranges stays the same.
     */
    old = [deviceDescription memoryRangeList];
    num = [deviceDescription numMemoryRanges];
    if (num < 1 || num > MAX_RANGES) {
	IOLog("VBEDisplayDriver: bad \"Memory Maps\" in the table\n");
	return [self free];
    }
    for (i = 0; i < num; i++)
	range[i] = old[i];
    range[0].start = phys;
    range[0].size = len;
    if ([deviceDescription setMemoryRangeList:range num:num] != IO_R_SUCCESS) {
	IOLog("VBEDisplayDriver: cannot claim the framebuffer at %x\n", phys);
	return [self free];
    }
    fb = [self mapFrameBufferAtPhysicalAddress:phys length:len];
    if (!fb) {
	IOLog("VBEDisplayDriver: cannot map the framebuffer\n");
	return [self free];
    }

    /* prove that the mode can be set while VGA is still a safe answer */
    if (test) {
	int bad = vbe_set(&vbe, mode.mode);

	vbe_vga(&vbe, 0x12);
	if (bad) {
	    IOLog("VBEDisplayDriver: mode set failed\n");
	    return [self free];
	}
    }

    info = [self displayInfo];
    info->width = mode.width;
    info->height = mode.height;
    info->totalWidth = mode.rowbytes / (mode.depth == 32 ? 4 : 2);
    info->rowBytes = mode.rowbytes;
    info->refreshRate = 60;
    info->frameBuffer = (void *)fb;
    info->colorSpace = IO_RGBColorSpace;
    if (mode.depth == 32) {
	info->bitsPerPixel = IO_24BitsPerPixel;
	strcpy(info->pixelEncoding, "--------RRRRRRRRGGGGGGGGBBBBBBBB");
    } else {
	info->bitsPerPixel = IO_15BitsPerPixel;
	strcpy(info->pixelEncoding, "-RRRRRGGGGGBBBBB");
    }
    info->flags = 0;
    info->parameters = 0;
    info->memorySize = len;

    IOLog("VBEDisplayDriver: %dx%d, %d bpp, framebuffer %x\n",
	  mode.width, mode.height, mode.depth == 32 ? 32 : 15, phys);
    return self;
}

- (void)enterLinearMode
{
    IODisplayInfo *info = [self displayInfo];
    unsigned int *p = (unsigned int *)info->frameBuffer;
    int n = mode.rowbytes * mode.height / 4;

    if (vbe_set(&vbe, mode.mode)) {
	IOLog("VBEDisplayDriver: cannot set mode %x\n", mode.mode);
	return;
    }
    if (mode.depth == 16)
	neo_set_555(&neoio);
    while (n-- > 0)
	*p++ = 0;
}

- (void)revertToVGAMode
{
    vbe_vga(&vbe, 0x12);
    [super revertToVGAMode];
}

- (IOReturn)getIntValues:(unsigned *)a forParameter:(IOParameterName)n
		   count:(unsigned *)c
{
    /* one mode, always the current one; the superclass reports none */
    if (strcmp(n, IO_GET_CURRENT_DISPLAY_MODE) == 0 && *c >= 1) {
	a[0] = 0;
	*c = 1;
	return IO_R_SUCCESS;
    }
    return [super getIntValues:a forParameter:n count:c];
}

- (unsigned int)displayModeCount
{
    return 1;
}

- (IODisplayInfo *)displayModes
{
    return [self displayInfo];
}

- (BOOL)setPendingDisplayMode:(int)displayMode
{
    return displayMode == 0;
}

- (int)pendingDisplayMode
{
    return 0;
}

- setBrightness:(int)level token:(int)t
{
    return self;
}

- free
{
    if (vbe.low)
	IOFree(vbe.low, VBE_LOW_SIZE);
    if (vbe.ebda)
	IOFree(vbe.ebda, VBE_EBDA_SIZE);
    vbe.low = vbe.ebda = 0;
    if (page0)
	IOUnmapPhysicalFromIOTask(page0, 0x1000);
    if (vgaWindow)
	IOUnmapPhysicalFromIOTask(vgaWindow, VBE_VGA_SIZE);
    if (romWindow)
	IOUnmapPhysicalFromIOTask(romWindow, VBE_ROM_SIZE);
    if (ebdaPhys)
	IOUnmapPhysicalFromIOTask(ebdaPhys, VBE_EBDA_SIZE);
    return [super free];
}

@end
