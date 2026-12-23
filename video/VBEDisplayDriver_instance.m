/*
 * What Project Builder would generate for a kernel server
 * (CreateKLLDInstance.sh), written out by hand.
 */
#import <driverkit/IODevice.h>
#import <kernserv/kern_server_types.h>

kern_server_t VBEDisplayDriver_instance;

@interface VBEDisplayDriverKernelServerInstance : Object
+ (kern_server_t *)kernelServerInstance;
@end

@implementation VBEDisplayDriverKernelServerInstance
+ (kern_server_t *)kernelServerInstance
{
    return &VBEDisplayDriver_instance;
}
@end

@interface VBEDisplayDriverVersion : IODevice
+ (int)driverKitVersionForVBEDisplayDriver;
@end

@implementation VBEDisplayDriverVersion
+ (int)driverKitVersionForVBEDisplayDriver
{
    return IO_DRIVERKIT_VERSION;
}
@end
