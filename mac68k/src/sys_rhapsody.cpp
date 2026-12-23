/*
 *  sys_rhapsody.cpp - disk images on Rhapsody DR2 (files only)
 *
 *  GNU General Public License, version 2 or later.
 */
#include "sysdeps.h"
#include <sys/stat.h>
extern "C" {
#include <mach/mach.h>
extern port_t mig_get_reply_port(void);
}
#include "main.h"
#include "macos_util.h"
#include "prefs.h"
#include "user_strings.h"
#include "sys.h"

struct file_handle {
	int fd;
	bool read_only, inserted;
	loff_t start, size;
};

void SysInit(void) {}
void SysExit(void) {}
void SysAddFloppyPrefs(void) {}
void SysAddDiskPrefs(void) {}
void SysAddCDROMPrefs(void) {}
void SysAddSerialPrefs(void) {}

void *Sys_open(const char *name, bool read_only)
{
	struct stat st;
	uint8 head[256];

	if (stat(name, &st) < 0 || !S_ISREG(st.st_mode)) {
		fprintf(stderr, "cannot open %s\n", name);
		return NULL;
	}
	if ((st.st_mode & 0222) == 0)
		read_only = true;
	int fd = open(name, read_only ? O_RDONLY : O_RDWR);
	if (fd < 0 && !read_only) {
		read_only = true;
		fd = open(name, O_RDONLY);
	}
	if (fd < 0)
		return NULL;
	file_handle *fh = new file_handle;
	fh->fd = fd;
	fh->read_only = read_only;
	fh->inserted = true;
	memset(head, 0, sizeof(head));
	read(fd, head, sizeof(head));
	FileDiskLayout(st.st_size, head, fh->start, fh->size);
	return fh;
}

void Sys_close(void *arg)
{
	file_handle *fh = (file_handle *)arg;
	if (fh) {
		close(fh->fd);
		delete fh;
	}
}

size_t Sys_read(void *arg, void *buffer, loff_t offset, size_t length)
{
	file_handle *fh = (file_handle *)arg;
	if (!fh || lseek(fh->fd, offset + fh->start, SEEK_SET) < 0)
		return 0;
	int n = read(fh->fd, buffer, length);
	return n < 0 ? 0 : n;
}

size_t Sys_write(void *arg, void *buffer, loff_t offset, size_t length)
{
	file_handle *fh = (file_handle *)arg;
	if (!fh || fh->read_only || lseek(fh->fd, offset + fh->start, SEEK_SET) < 0)
		return 0;
	int n = write(fh->fd, buffer, length);
	return n < 0 ? 0 : n;
}

loff_t SysGetFileSize(void *arg) { return arg ? ((file_handle *)arg)->size : 0; }
void SysEject(void *arg) { if (arg) ((file_handle *)arg)->inserted = false; }
bool SysFormat(void *) { return true; }
bool SysIsReadOnly(void *arg) { return arg ? ((file_handle *)arg)->read_only : true; }
bool SysIsFixedDisk(void *) { return true; }
bool SysIsDiskInserted(void *arg) { return arg && ((file_handle *)arg)->inserted; }
void SysPreventRemoval(void *) {}
void SysAllowRemoval(void *) {}
bool SysCDReadTOC(void *, uint8 *) { return false; }
bool SysCDGetPosition(void *, uint8 *) { return false; }
bool SysCDPlay(void *, uint8, uint8, uint8, uint8, uint8, uint8) { return false; }
bool SysCDPause(void *) { return false; }
bool SysCDResume(void *) { return false; }
bool SysCDStop(void *, uint8, uint8, uint8) { return false; }
bool SysCDScan(void *, uint8, uint8, uint8, bool) { return false; }
void SysCDSetVolume(void *, uint8, uint8) {}
void SysCDGetVolume(void *, uint8 &left, uint8 &right) { left = right = 0; }

/*
 *  Not select(): once the Mac stopped with both threads asleep in it for
 *  good, one having asked for 3.6 ms and the other for 8.  Why is not known,
 *  test/sleepers.c does not show it.  Waiting for a Mach message that nobody
 *  sends keeps the BSD side out of it.
 */
void Delay_usec(uint32 usec)
{
	msg_header_t m;

	m.msg_size = sizeof(m);
	m.msg_local_port = mig_get_reply_port();	/* each thread has its own */
	msg_receive(&m, RCV_TIMEOUT, (usec + 999) / 1000);
}
