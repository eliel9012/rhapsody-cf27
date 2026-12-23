/* what CreateKLLDInstance.sh generates for a kernel server called UHCIUSB */
#import <driverkit/IODevice.h>
#import <kernserv/kern_server_types.h>

kern_server_t UHCIUSB_instance;

@interface UHCIUSBKernelServerInstance : Object
+ (kern_server_t *) kernelServerInstance;
@end
@implementation UHCIUSBKernelServerInstance
+ (kern_server_t *) kernelServerInstance
{
    return &UHCIUSB_instance;
}
@end

@interface UHCIUSBVersion : IODevice
+ (int) driverKitVersionForUHCIUSB;
@end
@implementation UHCIUSBVersion
+ (int) driverKitVersionForUHCIUSB
{
    return IO_DRIVERKIT_VERSION;
}
@end
