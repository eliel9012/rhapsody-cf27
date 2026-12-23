/*
 * What Project Builder would generate for a kernel server
 * (CreateKLLDInstance.sh), written out by hand.
 */
#import <driverkit/IODevice.h>
#import <kernserv/kern_server_types.h>

kern_server_t YMFAudio_instance;

@interface YMFAudioKernelServerInstance : Object
+ (kern_server_t *)kernelServerInstance;
@end

@implementation YMFAudioKernelServerInstance
+ (kern_server_t *)kernelServerInstance
{
    return &YMFAudio_instance;
}
@end

@interface YMFAudioVersion : IODevice
+ (int)driverKitVersionForYMFAudio;
@end

@implementation YMFAudioVersion
+ (int)driverKitVersionForYMFAudio
{
    return IO_DRIVERKIT_VERSION;
}
@end
