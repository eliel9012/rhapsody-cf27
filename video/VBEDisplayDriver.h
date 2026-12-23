/*
 * Generic VESA (VBE 2.0) linear framebuffer display driver for Rhapsody,
 * with extras for the NeoMagic NM2200.
 */
#import <driverkit/IOFrameBufferDisplay.h>
#import "vbe.h"
#import "neomagic.h"

@interface VBEDisplayDriver : IOFrameBufferDisplay
{
    vbe_t vbe;
    vbe_mode_t mode;
    neo_io_t neoio;
    int isNeo;
    vm_address_t page0, vgaWindow, romWindow, ebdaPhys;
}

- initFromDeviceDescription:deviceDescription;
- free;
- (void)enterLinearMode;
- (void)revertToVGAMode;
- setBrightness:(int)level token:(int)t;

@end
