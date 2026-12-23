/*
 *  main_rhapsody.cpp - Basilisk II on Rhapsody DR2 for Intel
 *
 *  Based on main_unix.cpp, Basilisk II (C) 1997-2002 Christian Bauer.
 *  GNU General Public License, version 2 or later.
 */
#include "sysdeps.h"
#include <mach/cthreads.h>
#include "cpu_emulation.h"
#include "sys.h"
#include "rom_patches.h"
#include "xpram.h"
#include "timer.h"
#include "video.h"
#include "emul_op.h"
#include "prefs.h"
#include "macos_util.h"
#include "user_strings.h"
#include "version.h"
#include "main.h"
#include "rh_window.h"

const char ROM_FILE_NAME[] = "ROM";

int CPUType;
bool CPUIs68060;
int FPUType;
bool TwentyFourBitAddressing;
uint8 *ScratchMem;
uint32 InterruptFlags = 0;

const uint32 SCRATCH = 0x10000, FRAME = 0x200000;
uint8 *FrameMem;				/* the screen, inside the block of the Mac */
extern const uint32 FrameMemSize;
const uint32 FrameMemSize = FRAME;
static volatile int ticking;

extern "C" char *strdup(const char *s)
{
	char *n = (char *)malloc(strlen(s) + 1);
	return n ? strcpy(n, s) : n;
}

/* One instruction each, so that the two threads do not lose a flag */
void SetInterruptFlag(uint32 flag)
{
	__asm__ __volatile__ ("orl %1,%0" : "=m" (InterruptFlags) : "r" (flag));
}

void ClearInterruptFlag(uint32 flag)
{
	__asm__ __volatile__ ("andl %1,%0" : "=m" (InterruptFlags) : "r" (~flag));
}

/* 60.15 Hz clock of the Mac */
extern bool audio_wants(void);

static any_t tick_thread(any_t)
{
	uint64 next = GetTicks_usec();
	int n = 0;

	while (ticking) {
		next += 16625;
		int64 left = next - GetTicks_usec();
		if (left > 0)
			Delay_usec((uint32)left);
		else if (left < -500000)
			next = GetTicks_usec();		/* the machine was asleep or too busy */
		if (++n > 60) {
			n = 0;
			WriteMacInt32(0x20c, TimerDateTime());
			SetInterruptFlag(INTFLAG_1HZ);
		}
		if (ROMVersion != ROM_VERSION_CLASSIC || HasMacStarted())
			SetInterruptFlag(INTFLAG_60HZ | INTFLAG_ETHER);
		if (audio_wants())
			SetInterruptFlag(INTFLAG_AUDIO);
		TriggerInterrupt();
	}
	return 0;
}

int main(int argc, char **argv)
{
	RAMBaseHost = NULL;
	ROMBaseHost = NULL;
	/* ~/Mac68k holds the ROM and the disks; names in the settings start there */
	const char *home = getenv("HOME");
	char folder[1024];
	if (home && strlen(home) < 1000) {
		strcat(strcpy(folder, home), "/Mac68k");
		if (chdir(folder) == 0 && !getenv("TERM")) {	/* opened from the Workspace */
			freopen("log", "w", stderr);
			setbuf(stderr, NULL);
			dup2(fileno(stderr), 1);
			setbuf(stdout, NULL);
		}
	}
	srand(time(NULL));
	tzset();
	rh_start();
	PrefsInit(argc, argv);
	for (int i = 1; i < argc; i++)
		if (strncmp(argv[i], "-NS", 3) == 0) i++;	/* for the AppKit */
	SysInit();

	RAMSize = PrefsFindInt32("ramsize") & 0xfff00000;
	if (RAMSize < 1024 * 1024)
		RAMSize = 1024 * 1024;

	/* RAM, ROM, scratch memory and screen in one block */
	uint32 all = RAMSize + 0x100000 + SCRATCH + FRAME;
	vm_address_t block = 0;
	if (vm_allocate(task_self(), &block, all, 1) != KERN_SUCCESS) {
		ErrorAlert(STR_NO_MEM_ERR);
		QuitEmulator();
	}
	RAMBaseHost = (uint8 *)block;
	ROMBaseHost = RAMBaseHost + RAMSize;
	ScratchMem = ROMBaseHost + 0x100000 + SCRATCH / 2;
	FrameMem = ROMBaseHost + 0x100000 + SCRATCH;
	MEMBaseDiff = (uintptr)RAMBaseHost;

	const char *rom = PrefsFindString("rom");
	int fd = open(rom ? rom : ROM_FILE_NAME, O_RDONLY);
	if (fd < 0) {
		ErrorAlert(STR_NO_ROM_FILE_ERR);
		QuitEmulator();
	}
	ROMSize = lseek(fd, 0, SEEK_END);
	if (ROMSize != 64*1024 && ROMSize != 128*1024 && ROMSize != 256*1024 && ROMSize != 512*1024 && ROMSize != 1024*1024) {
		ErrorAlert(STR_ROM_SIZE_ERR);
		QuitEmulator();
	}
	lseek(fd, 0, SEEK_SET);
	if (read(fd, ROMBaseHost, ROMSize) != (ssize_t)ROMSize) {
		ErrorAlert(STR_ROM_FILE_READ_ERR);
		QuitEmulator();
	}
	close(fd);

	if (!InitAll())
		QuitEmulator();
	ticking = 1;
	cthread_detach(cthread_fork((cthread_fn_t)tick_thread, (any_t)0));
	Start680x0();
	QuitEmulator();
	return 0;
}

void QuitEmulator(void)
{
	static int done;

	if (!done++) {
		ticking = 0;
		if (RAMBaseHost) {
			Exit680x0();
			ExitAll();
		}
		SysExit();
		PrefsExit();
	}
	exit(0);
}

void FlushCodeCache(void *start, uint32 size) {}

/* Everything that uses these runs on the main thread */
struct B2_mutex { int dummy; };
B2_mutex *B2_create_mutex(void) { return new B2_mutex; }
void B2_lock_mutex(B2_mutex *mutex) {}
void B2_unlock_mutex(B2_mutex *mutex) {}
void B2_delete_mutex(B2_mutex *mutex) { delete mutex; }

void ErrorAlert(const char *text)
{
	fprintf(stderr, "error: %s\n", text);
	rh_alert(GetString(STR_ERROR_ALERT_TITLE), text, GetString(STR_QUIT_BUTTON), 0);
}

void WarningAlert(const char *text)
{
	fprintf(stderr, "warning: %s\n", text);
	rh_alert(GetString(STR_WARNING_ALERT_TITLE), text, GetString(STR_OK_BUTTON), 0);
}

bool ChoiceAlert(const char *text, const char *pos, const char *neg)
{
	return rh_alert(GetString(STR_WARNING_ALERT_TITLE), text, pos, neg) != 0;
}
