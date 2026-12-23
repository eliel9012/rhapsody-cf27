/* DriverKit audio driver for the Yamaha DS-1 family on Rhapsody DR2 (Intel). */
#import <driverkit/IOAudio.h>
#import <driverkit/i386/IOPCIDirectDevice.h>
#import <driverkit/i386/IOPCIDeviceDescription.h>
#include "ymf.h"

@interface YMFAudio : IOAudio
{
	ymf_t		hw;
	unsigned char	*ctrlRaw;
	vm_address_t	regs;
	BOOL		ready;
	BOOL		verbose;
}
@end
