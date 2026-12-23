/*
 * DriverKit audio driver for the Yamaha DS-1 family (YMF724, 740, 744, 754)
 * on Rhapsody Developer Release 2 for Intel: playback only.
 *
 * IOAudio owns a cyclic buffer in low memory and wants one interrupt per
 * piece of it.  The chip plays that buffer in a loop with one voice per
 * channel and interrupts every 5.33 ms; ymf_interrupt() filters those down
 * to one per piece.
 */
#import <driverkit/generalFuncs.h>
#import <driverkit/kernelDriver.h>
#import <driverkit/i386/kernelDriver.h>
#import <driverkit/interruptMsg.h>
#import "YMFAudio.h"

#define YAMAHA		0x1073
#define REGS_BYTES	0x8000

/* PCI configuration registers */
#define PCI_COMMAND	0x04
#define PCI_REVISION	0x08
#define PCI_MBA		0x10
#define PCI_LEGACY	0x40
#define PCI_DSCTRL	0x48
#define PCI_PWRCTRL1	0x4a

/*
 * Runs at interrupt level.  On a shared line DriverKit disables this
 * driver's interrupt before calling the handler (also when another device
 * raised it), and the line stays masked until everyone has enabled it
 * again.  So enable it on every path, after the chip has been quietened.
 */
static void
ymfInterrupt(void *identity, void *state, unsigned int arg)
{
	int wake = ymf_interrupt((ymf_t *)arg);

	IOEnableInterrupt(identity);
	if (wake)
		IOSendInterrupt(identity, state, IO_DEVICE_INTERRUPT_MSG);
}

/* attenuation in dB (0 to -84) to a 14-bit linear gain */
static unsigned int
gainForAttenuation(int db)
{
	static const unsigned short step[6] =	/* 0 to -5 dB */
	    { 0x3fff, 0x390a, 0x32d6, 0x2d4e, 0x2861, 0x23fd };

	if (db > 0)
		db = 0;
	if (db <= -84)
		return 0;
	/* 6 dB is a factor of two */
	return step[-db % 6] >> (-db / 6);
}

static BOOL
contiguous(void *addr, unsigned int len, unsigned int *phys)
{
	unsigned int first, next, off;

	if (IOPhysicalFromVirtual(IOVmTaskSelf(), (vm_address_t)addr,
	    &first) != IO_R_SUCCESS)
		return NO;
	for (off = 4096 - (first & 4095); off < len; off += 4096) {
		if (IOPhysicalFromVirtual(IOVmTaskSelf(),
		    (vm_address_t)addr + off, &next) != IO_R_SUCCESS ||
		    next != first + off)
			return NO;
	}
	*phys = first;
	return YES;
}

@implementation YMFAudio

+ (BOOL)probe:deviceDescription
{
	id audio;
	unsigned long data;
	unsigned int irq;

	/*
	 * DR2 may describe a PCI device without its interrupt; take the line
	 * the BIOS wrote in configuration space.  It must be in the
	 * description before IOAudio starts its I/O thread.
	 */
	if ([deviceDescription numInterrupts] == 0) {
		if ([self getPCIConfigData:&data atRegister:0x3c
		    withDeviceDescription:deviceDescription] != IO_R_SUCCESS)
			return NO;
		irq = data & 0xff;
		if (irq == 0 || irq > 15) {
			IOLog("YMFAudio: the BIOS gave the chip no IRQ\n");
			return NO;
		}
		if ([deviceDescription setInterruptList:&irq num:1] !=
		    IO_R_SUCCESS) {
			IOLog("YMFAudio: cannot use IRQ %d\n", irq);
			return NO;
		}
	}
	audio = [self alloc];
	if (audio == nil)
		return NO;
	/* IOAudio calls -reset, then registers the device */
	return [audio initFromDeviceDescription:deviceDescription] != nil;
}

- (BOOL)setUpHardware:deviceDescription
{
	unsigned long devid, rev, cmd, bar, data;
	unsigned int phys;
	unsigned char *ctrl;
	int words, bad, codecID1, codecID2;

	if ([self getPCIConfigData:&devid atRegister:0x00] != IO_R_SUCCESS ||
	    (devid & 0xffff) != YAMAHA)
		return NO;
	[self getPCIConfigData:&rev atRegister:PCI_REVISION];
	[self getPCIConfigData:&bar atRegister:PCI_MBA];
	rev &= 0xff;
	switch (devid >> 16) {
	case 0x0004: case 0x000a:		/* YMF724, 740 */
		hw.is_1e = 0;
		break;
	case 0x000c: case 0x000d:		/* YMF740C, 724F */
	case 0x0010: case 0x0012:		/* YMF744, 754 */
		hw.is_1e = 1;
		break;
	default:
		return NO;
	}
	hw.slow_codec = (devid >> 16) == 0x0010 && rev < 2;
	bar &= ~0xf;
	if (!bar) {
		IOLog("YMFAudio: the BIOS gave the chip no memory address\n");
		return NO;
	}

	/* memory space and bus master on; all blocks powered */
	[self getPCIConfigData:&cmd atRegister:PCI_COMMAND];
	[self setPCIConfigData:(cmd & 0xffff) | 0x06 atRegister:PCI_COMMAND];
	[self getPCIConfigData:&data atRegister:PCI_DSCTRL];	/* and 4Ah */
	[self setPCIConfigData:data & 0x0000ffff atRegister:PCI_DSCTRL];
	/* no Sound Blaster emulation: it would raise the shared IRQ too */
	[self getPCIConfigData:&data atRegister:PCI_LEGACY];
	[self setPCIConfigData:data | 0x8000 atRegister:PCI_LEGACY];

	if (IOMapPhysicalIntoIOTask(bar, REGS_BYTES, &regs) != IO_R_SUCCESS) {
		IOLog("YMFAudio: cannot map registers at %08x\n",
		    (unsigned int)bar);
		return NO;
	}
	hw.mmio = (volatile unsigned char *)regs;

	ctrlRaw = IOMallocLow(YMF_CTRL_BYTES + 256);
	if (!ctrlRaw)
		return NO;
	ctrl = (unsigned char *)(((unsigned int)ctrlRaw + 255) & ~255);
	if (!contiguous(ctrl, YMF_CTRL_BYTES, &phys)) {
		IOLog("YMFAudio: control memory is not contiguous\n");
		return NO;
	}
	ymf_setup_memory(&hw, ctrl, phys);

	bad = ymf_load_microcode(&hw, &words);
	if (bad < 0) {
		IOLog("YMFAudio: the DSP does not stop\n");
		return NO;
	}
	ymf_start_dsp(&hw);

	/* reset the AC'97 link, then wait for the codec */
	[self getPCIConfigData:&data atRegister:PCI_DSCTRL];
	[self setPCIConfigData:data & ~0x03 atRegister:PCI_DSCTRL];
	[self setPCIConfigData:data | 0x03 atRegister:PCI_DSCTRL];
	[self setPCIConfigData:data & ~0x03 atRegister:PCI_DSCTRL];
	IOSleep(500);
	codecID1 = ymf_codec_read(&hw, 0x7c);
	codecID2 = ymf_codec_read(&hw, 0x7e);
	if (codecID1 < 0 || codecID2 < 0) {
		IOLog("YMFAudio: no AC'97 codec answers\n");
		return NO;
	}
	ymf_codec_write(&hw, 0x26, 0x0000);	/* power up, amplifier on */
	ymf_codec_write(&hw, 0x02, 0x0000);	/* master 0 dB */
	ymf_codec_write(&hw, 0x04, 0x0000);	/* headphone or surround */
	ymf_codec_write(&hw, 0x06, 0x0000);	/* mono out */
	ymf_codec_write(&hw, 0x18, 0x0808);	/* PCM 0 dB */

	IOLog("YMFAudio: %04x rev %02x at %08x irq %d, codec %04x%04x, "
	    "microcode %d words (%d read back different)\n",
	    (unsigned int)(devid >> 16), (unsigned int)rev, (unsigned int)bar,
	    [deviceDescription interrupt], codecID1, codecID2, words, bad);
	return YES;
}

- (BOOL)reset
{
	const char *s;

	if (!ready) {
		s = [[[self deviceDescription] configTable]
		    valueForStringKey:"Verbose"];
		verbose = s && (*s == 'Y' || *s == 'y');
		if (![self setUpHardware:[self deviceDescription]])
			return NO;
		ready = YES;
		[self setName:"YMFAudio0"];
		[self setDeviceKind:"Audio"];
	}
	return YES;
}

- free
{
	if (ready)
		ymf_shutdown(&hw);
	if (regs)
		IOUnmapPhysicalFromIOTask(regs, REGS_BYTES);
	if (ctrlRaw)
		IOFreeLow(ctrlRaw, YMF_CTRL_BYTES + 256);
	ready = NO;
	return [super free];
}

- (BOOL)getHandler:(IOInterruptHandler *)handler level:(unsigned int *)ipl
    argument:(unsigned int *)arg forInterrupt:(unsigned int)localInterrupt
{
	*handler = ymfInterrupt;
	*ipl = 3;	/* what IOAudio itself uses */
	*arg = (unsigned int)&hw;
	return YES;
}

- (BOOL)startDMAForChannel:(unsigned int)localChannel read:(BOOL)isRead
    buffer:(IODMABuffer)buffer bufferSizeForInterrupts:(unsigned int)bufferSize
{
	void *ring;
	unsigned int bytes, phys, rate, channels, frame;
	int bits;

	if (isRead || !ready)
		return NO;
	rate = [self sampleRate];
	channels = [self channelCount] == 1 ? 1 : 2;
	bits = [self dataEncoding] == NX_SoundStreamDataEncoding_Linear8 ? 8 : 16;
	frame = channels * (bits / 8);

	[self getOutputChannelBuffer:&ring size:&bytes];
	if (!ring || bufferSize < frame || bytes < bufferSize ||
	    !contiguous(ring, bytes, &phys)) {
		IOLog("YMFAudio: unusable DMA buffer (%d bytes)\n", bytes);
		return NO;
	}

	[self updateOutputMute];
	ymf_play(&hw, phys, bytes / frame, bufferSize / frame, rate,
	    channels, bits);
	/* IOAudio attaches its interrupt port but leaves the line off */
	if ([self enableAllInterrupts] != IO_R_SUCCESS)
		IOLog("YMFAudio: cannot enable the interrupt\n");
	if (verbose)
		IOLog("YMFAudio: play %d Hz, %d ch, %d bit, %d/%d bytes\n",
		    rate, channels, bits, bufferSize, bytes);
	return YES;
}

- (void)stopDMAForChannel:(unsigned int)localChannel read:(BOOL)isRead
{
	if (isRead || !ready || !hw.running)
		return;
	ymf_stop(&hw);
	IOSleep(12);		/* let the frame in progress end */
	if (verbose)
		IOLog("YMFAudio: stop; %d frame irqs, %d periods, %d foreign\n",
		    hw.frame_irqs, hw.periods, hw.foreign_irqs);
}

- (void)interruptOccurredForInput:(BOOL *)serviceInput
    forOutput:(BOOL *)serviceOutput
{
	*serviceInput = NO;
	*serviceOutput = hw.running ? YES : NO;
}

- (void)timeoutOccurred
{
}

- (IOAudioInterruptClearFunc)interruptClearFunc
{
	return 0;	/* ymfInterrupt clears the source itself */
}

- (BOOL)acceptsContinuousSamplingRates
{
	return YES;
}

- (void)getSamplingRatesLow:(int *)lowRate high:(int *)highRate
{
	*lowRate = 4000;
	*highRate = 48000;
}

- (void)getSamplingRates:(int *)rates count:(unsigned int *)numRates
{
	static const int r[] = { 8000, 11025, 16000, 22050, 32000, 44100,
	    48000 };
	unsigned int i;

	for (i = 0; i < sizeof(r) / sizeof(r[0]); i++)
		rates[i] = r[i];
	*numRates = i;
}

/*
 * Linear8 on this system is signed and the chip's 8-bit format is not, so
 * only 16 bit is offered; the sound system converts the rest.
 */
- (void)getDataEncodings:(NXSoundParameterTag *)encodings
    count:(unsigned int *)numEncodings
{
	encodings[0] = NX_SoundStreamDataEncoding_Linear16;
	*numEncodings = 1;
}

- (unsigned int)channelCountLimit
{
	return 2;
}

- (void)updateOutputVolume
{
	if (!ready)
		return;
	if ([self isOutputMuted])
		ymf_set_volume(&hw, 0, 0);
	else
		ymf_set_volume(&hw,
		    gainForAttenuation([self outputAttenuationLeft]),
		    gainForAttenuation([self outputAttenuationRight]));
}

- (void)updateOutputMute
{
	[self updateOutputVolume];
}

- (void)updateOutputAttenuationLeft
{
	[self updateOutputVolume];
}

- (void)updateOutputAttenuationRight
{
	[self updateOutputVolume];
}

@end
