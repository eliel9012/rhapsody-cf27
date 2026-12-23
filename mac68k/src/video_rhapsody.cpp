/*
 *  video_rhapsody.cpp - screen, keyboard and mouse on Rhapsody DR2
 *
 *  GNU General Public License, version 2 or later.
 */
#include "sysdeps.h"
#include "cpu_emulation.h"
#include "main.h"
#include "adb.h"
#include "prefs.h"
#include "user_strings.h"
#include "video.h"
#include "rh_window.h"

extern uint8 *FrameMem;
extern const uint32 FrameMemSize;

static uint8 *shown;		/* what the window has, in the format of the Mac */
static uint8 *rgb;		/* the part being drawn, 24 bit */
static uint8 pal[256][3];
static bool all = true;		/* draw everything next time */
static bool busy;		/* inside rh_events() */

static void add_modes(uint32 x, uint32 y, uint32 id)
{
	for (int d = VDEPTH_1BIT; d <= VDEPTH_32BIT; d++) {
		video_mode m;
		m.x = x;
		m.y = y;
		m.resolution_id = id;
		m.depth = (video_depth)d;
		m.bytes_per_row = TrivialBytesPerRow(x, m.depth);
		if (m.bytes_per_row * y <= FrameMemSize)
			VideoModes.push_back(m);
	}
}

static bool open_mode(const video_mode &m)
{
	fprintf(stderr, "video: %ux%u, %d bit\n", m.x, m.y, 1 << m.depth);
	VideoMonitor.mode = m;
	VideoMonitor.mac_frame_base = Host2MacAddr(FrameMem);
	free(shown);
	free(rgb);
	shown = (uint8 *)malloc(m.bytes_per_row * m.y);
	rgb = (uint8 *)malloc(m.x * m.y * 3);
	all = true;
	if (!shown || !rgb)
		return false;
	InitFrameBufferMapping();
	return rh_window(m.x, m.y, GetString(STR_WINDOW_TITLE)) != 0;
}

bool VideoInit(bool classic)
{
	uint32 w = 640, h = 480;
	const char *s = PrefsFindString("screen");
	int depth = 8;

	if (s)
		sscanf(s, "win/%u/%u/%d", &w, &h, &depth);
	if (classic) {
		video_mode m;
		m.x = 512; m.y = 342; m.resolution_id = 0x80; m.bytes_per_row = 64; m.depth = VDEPTH_1BIT;
		VideoModes.push_back(m);
		w = 512; h = 342; depth = 1;
	} else {
		add_modes(512, 384, 0x80);
		add_modes(640, 480, 0x81);
		add_modes(800, 600, 0x82);
	}
	video_init_depth_list();
	for (int i = 0; i < 256; i++)
		pal[i][0] = pal[i][1] = pal[i][2] = 255 - i;
	ADBSetRelMouseMode(false);

	video_mode *pick = VideoModes.begin();
	for (video_mode *m = VideoModes.begin(); m != VideoModes.end(); m++)
		if (m->x == w && m->y == h && m->depth <= DepthModeForPixelDepth(depth))
			pick = m;
	video_mode chosen = *pick;
	return open_mode(chosen);
}

void VideoExit(void) {}
void VideoQuitFullScreen(void) {}
void VideoRefresh(void) {}

void video_set_palette(uint8 *p, int num)
{
	if (!IsDirectMode(VideoMonitor.mode)) {
		for (int i = 0; i < 256; i++)
			memcpy(pal[i], p + (i & (num - 1)) * 3, 3);
		all = true;
	}
}

void video_switch_to_mode(const video_mode &mode)
{
	video_mode m = mode;
	if (!open_mode(m)) {
		ErrorAlert(STR_OPEN_WINDOW_ERR);
		QuitEmulator();
	}
}

/* Columns x to x+w of line y as 24 bit */
static void convert(uint8 *out, int x, int y, int w)
{
	const uint8 *in = FrameMem + y * VideoMonitor.mode.bytes_per_row;
	int bits = 1 << VideoMonitor.mode.depth;

	switch (VideoMonitor.mode.depth) {
	case VDEPTH_8BIT:
		for (in += x; w--; in++, out += 3) {
			const uint8 *c = pal[*in];
			out[0] = c[0]; out[1] = c[1]; out[2] = c[2];
		}
		break;
	case VDEPTH_16BIT:
		for (in += x * 2; w--; in += 2, out += 3) {
			int v = in[0] << 8 | in[1], r = v >> 10 & 31, g = v >> 5 & 31, b = v & 31;
			out[0] = r << 3 | r >> 2; out[1] = g << 3 | g >> 2; out[2] = b << 3 | b >> 2;
		}
		break;
	case VDEPTH_32BIT:
		for (in += x * 4; w--; in += 4, out += 3) {
			out[0] = in[1]; out[1] = in[2]; out[2] = in[3];
		}
		break;
	default:
		for (; w--; x++, out += 3) {
			int bit = x * bits;
			const uint8 *c = pal[in[bit >> 3] >> (8 - bits - (bit & 7)) & ((1 << bits) - 1)];
			out[0] = c[0]; out[1] = c[1]; out[2] = c[2];
		}
	}
}

/* Draws the smallest rectangle that holds every change */
static void refresh(void)
{
	const video_mode &m = VideoMonitor.mode;
	uint32 skip = m.bytes_per_row, y0 = 0, y1 = m.y, b0 = skip, b1 = 0;

	if (all) {
		b0 = 0; b1 = skip;
	} else {
		while (y0 < y1 && memcmp(FrameMem + y0 * skip, shown + y0 * skip, skip) == 0) y0++;
		if (y0 == y1)
			return;
		while (memcmp(FrameMem + (y1 - 1) * skip, shown + (y1 - 1) * skip, skip) == 0) y1--;
		for (uint32 y = y0; y < y1; y++) {
			const uint8 *a = FrameMem + y * skip, *b = shown + y * skip;
			uint32 i = 0;
			while (i < b0 && a[i] == b[i]) i++;
			if (i < b0) b0 = i;
			i = skip;
			while (i > b1 && a[i - 1] == b[i - 1]) i--;
			if (i > b1) b1 = i;
		}
	}
	all = false;
	memcpy(shown + y0 * skip, FrameMem + y0 * skip, (y1 - y0) * skip);

	int bits = 1 << m.depth, x0 = b0 * 8 / bits, x1 = (b1 * 8 + bits - 1) / bits;
	if (x1 > (int)m.x) x1 = m.x;
	for (uint32 y = y0; y < y1; y++)
		convert(rgb + (y - y0) * (x1 - x0) * 3, x0, y, x1 - x0);
	rh_draw(rgb, (x1 - x0) * 3, x0, y0, x1 - x0, y1 - y0);
}

/* 60 times a second, on the main thread */
void VideoInterrupt(void)
{
	static int n;

	if (busy)
		return;
	n++;
	if ((n & 1) == 0) {
		busy = true;
		rh_events();
		busy = false;
	}
	if ((n & 3) == 1)
		refresh();
}

extern "C" void mac_key(int code, int down)
{
	if (down) ADBKeyDown(code); else ADBKeyUp(code);
}
extern "C" void mac_mouse(int x, int y) { ADBMouseMoved(x, y); }
extern "C" void mac_button(int down)
{
	if (down) ADBMouseDown(0); else ADBMouseUp(0);
}
extern "C" void mac_redraw(void) { all = true; }
extern "C" void mac_quit(void) { QuitEmulator(); }
