/*
 * rhapsody_drv.c -- Links graphics driver for Rhapsody DR2.  Links draws into
 * a 24-bit memory framebuffer; the changed rectangle is blitted to an AppKit
 * window (rh_cocoa.m) when Links is done drawing.
 *
 * DR2 has no way to wait for window events and sockets in one call, so
 * rh_select(), used by Links' main loop, polls the sockets and waits for
 * events in short slices.
 *
 * (c) 2026 the rhapsody-cf27 authors.  This file is free software; you can
 * redistribute it and/or modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation; either version 2 of
 * the License, or (at your option) any later version.  No warranty.
 */
#include "links.h"

#ifdef GRDRV_RHAPSODY

#include <time.h>
#include "rh_gui.h"

#define BPP	3
#define QUEUE	256

struct graphics_driver rhapsody_driver;

static struct graphics_device *the_dev;
static unsigned char *fb;
static int fbw, fbh, fbskip;
static struct rect dirty;
static int flush_queued;

static struct {
	int type, a, b, c;
} evq[QUEUE];
static int q_head, q_tail, q_pipe[2] = { -1, -1 };
static struct session *the_ses;		/* the one window's session */
int rh_busy;				/* set by change_screen_status() */
static char start_page[1100];		/* set when run from Links.app */

/* ---- framebuffer ----------------------------------------------------- */

static int
new_fb(int w, int h)
{
	unsigned char *p;

	if (w < 1) w = 1;
	if (h < 1) h = 1;
	/* one row more: NSDrawBitmap may look past the last partial row */
	p = mem_alloc_mayfail((size_t)w * BPP * (h + 1));
	if (p == NULL)
		return -1;
	memset(p, 0xc0, (size_t)w * BPP * (h + 1));
	if (fb)
		mem_free(fb);
	fb = p;
	fbw = w;
	fbh = h;
	fbskip = w * BPP;
	dirty.x1 = dirty.y1 = dirty.x2 = dirty.y2 = 0;
	rh_framebuffer(fb, fbw, fbh, fbskip);
	return 0;
}

static void
do_flush(void)
{
	struct rect r = dirty;

	dirty.x1 = dirty.y1 = dirty.x2 = dirty.y2 = 0;
	if (is_rect_valid(&r))
		rh_blit(r.x1, r.y1, r.x2, r.y2);
}

static void
flush_later(void *p)
{
	flush_queued = 0;
	do_flush();
}

static void
touch(int x1, int y1, int x2, int y2)
{
	if (!is_rect_valid(&dirty)) {
		dirty.x1 = x1, dirty.y1 = y1, dirty.x2 = x2, dirty.y2 = y2;
	} else {
		if (x1 < dirty.x1) dirty.x1 = x1;
		if (y1 < dirty.y1) dirty.y1 = y1;
		if (x2 > dirty.x2) dirty.x2 = x2;
		if (y2 > dirty.y2) dirty.y2 = y2;
	}
	if (!flush_queued) {
		flush_queued = 1;
		register_bottom_half(flush_later, NULL);
	}
}

/* ---- events ---------------------------------------------------------- */

void
rh_event(int type, int a, int b, int c)
{
	int next = (q_head + 1) % QUEUE;
	char byte = 0;
	int rs, prev = (q_head + QUEUE - 1) % QUEUE;

	/* only the last pointer position and window size matter */
	if (q_head != q_tail && evq[prev].type == type &&
	    ((type == RH_EV_MOUSE && evq[prev].c == c &&
	    ((c & ~7) == RH_ACT_MOVE || (c & ~7) == RH_ACT_DRAG)) ||
	    type == RH_EV_RESIZE)) {
		evq[prev].a = a;
		evq[prev].b = b;
		return;
	}
	if (next == q_tail)
		return;
	evq[q_head].type = type;
	evq[q_head].a = a;
	evq[q_head].b = b;
	evq[q_head].c = c;
	q_head = next;
	if (q_pipe[1] >= 0)
		EINTRLOOP(rs, (int)write(q_pipe[1], &byte, 1));
}

static void
key_event(int ch, int plain, int mod)
{
	static const struct {
		int from, to;
	} special[] = {
		{ 0xf700, KBD_UP }, { 0xf701, KBD_DOWN },
		{ 0xf702, KBD_LEFT }, { 0xf703, KBD_RIGHT },
		{ 0xf727, KBD_INS }, { 0xf728, KBD_DEL },
		{ 0xf729, KBD_HOME }, { 0xf72b, KBD_END },
		{ 0xf72c, KBD_PAGE_UP }, { 0xf72d, KBD_PAGE_DOWN },
		{ 3, KBD_ENTER }, { 10, KBD_ENTER }, { 13, KBD_ENTER },
		{ 8, KBD_BS }, { 127, KBD_BS }, { 9, KBD_TAB },
		{ 27, KBD_ESC }
	};
	int key = 0, flags = 0, i;

	if (mod & RH_MOD_SHIFT) flags |= KBD_SHIFT;
	if (mod & RH_MOD_CTRL) flags |= KBD_CTRL;
	if (ch == 25) {			/* shift-tab */
		key = KBD_TAB;
		flags |= KBD_SHIFT;
	}
	for (i = 0; !key && i < (int)array_elements(special); i++)
		if (special[i].from == ch)
			key = special[i].to;
	if (!key && ch >= 0xf704 && ch <= 0xf70f)
		key = KBD_F1 - (ch - 0xf704);
	if (!key) {
		if (mod & RH_MOD_CTRL) {
			key = plain;
			if (upcase(key) == 'C' && key < 128)
				key = KBD_CTRL_C;
		} else {
			key = ch;
			flags = 0;
		}
		if (key >= 0xf700 && key <= 0xf8ff)
			return;		/* other function keys */
	}
	the_dev->keyboard_handler(the_dev, key, flags);
}

/*
 * What was typed in the address box: an address, or words to search for.
 * Words have a space, or neither a dot, a slash nor a colon.
 */
static void
open_typed(void)
{
	static const char search[] = "https://lite.duckduckgo.com/lite/?q=";
	const unsigned char *t = (const unsigned char *)rh_typed_address();
	unsigned char *url;
	int l, i;

	while (*t == ' ')
		t++;
	if (!*t || !the_dev->extra_handler)
		return;
	url = init_str();
	l = 0;
	if (strstr((const char *)t, "://") == NULL &&
	    (strchr((const char *)t, ' ') || (!strpbrk((const char *)t, "./:")
	    && strcmp((const char *)t, "localhost")))) {
		add_to_str(&url, &l, cast_uchar search);
		for (i = 0; t[i]; i++) {
			char hex[4];

			if (t[i] < 128 && isalnum(t[i]))
				add_chr_to_str(&url, &l, t[i]);
			else {
				sprintf(hex, "%%%02X", t[i]);
				add_to_str(&url, &l, cast_uchar hex);
			}
		}
	} else
		add_to_str(&url, &l, (unsigned char *)t);
	the_dev->extra_handler(the_dev, EV_EXTRA_OPEN_URL, url);
	mem_free(url);
}

static void
text_size(int change)
{
	int size;

	if (!the_ses || !the_ses->screen)
		return;
	size = the_ses->ds.font_size + change;
	if (size < 10 || size > 40)
		return;
	the_ses->ds.font_size = size;
	html_interpret_recursive(the_ses->screen);
	draw_formatted(the_ses);
}

/* Links calls this whenever its status line may have changed. */
void
rh_session_changed(struct session *ses)
{
	unsigned char *url = NULL, *text;

	the_ses = ses;
	if (ses->rq && ses->rq->url)
		url = ses->rq->url;
	else if (!list_empty(ses->history))
		url = cur_loc(ses)->url;
	/* the start page is not worth an address */
	if (url && strcmp(cast_const_char url, start_page))
		text = display_url(ses->term, url, 1);
	else
		text = stracpy(cast_uchar "");
	rh_toolbar(cast_const_char text, !list_empty(ses->history) &&
	    ses->history.next != ses->history.prev,
	    !list_empty(ses->forward_history), rh_busy);
	mem_free(text);
}

static void
command(int c)
{
	int key, flags = 0;

	switch (c) {
	case RH_CMD_OPEN:	key = KBD_OPEN; break;
	case RH_CMD_BACK:	key = KBD_BACK; break;
	case RH_CMD_FORWARD:	key = KBD_FORWARD; break;
	case RH_CMD_RELOAD:	key = KBD_RELOAD; break;
	case RH_CMD_STOP:	key = KBD_STOP; break;
	case RH_CMD_COPY:	key = KBD_COPY; break;
	case RH_CMD_PASTE:	key = KBD_PASTE; break;
	case RH_CMD_QUIT:	key = KBD_CTRL_C; break;
	case RH_CMD_CLOSE:	key = KBD_CLOSE; break;
	case RH_CMD_MENU:	key = KBD_F10; break;
	case RH_CMD_FIND:	key = KBD_FIND; break;
	case RH_CMD_BOOKMARKS:	key = 's'; break;
	case RH_CMD_BIGGER:	text_size(2); return;
	case RH_CMD_SMALLER:	text_size(-2); return;
	case RH_CMD_GO:		open_typed(); return;
	case RH_CMD_HOME:
		if (*start_page && the_dev->extra_handler)
			the_dev->extra_handler(the_dev, EV_EXTRA_OPEN_URL,
			    cast_uchar start_page);
		return;
	default:		return;
	}
	the_dev->keyboard_handler(the_dev, key, flags);
}

static void
resize(int w, int h)
{
	if (w == fbw && h == fbh)
		return;
	if (new_fb(w, h))
		return;
	the_dev->size.x2 = fbw;
	the_dev->size.y2 = fbh;
	the_dev->clip = the_dev->size;
	the_dev->resize_handler(the_dev);
}

/* one queued event per round of the main loop, so that Links' bottom halves
 * run between events */
static void
deliver(void *p)
{
	char byte;
	int rs, type, a, b, c;

	EINTRLOOP(rs, (int)read(q_pipe[0], &byte, 1));
	if (q_head == q_tail || !the_dev)
		return;
	type = evq[q_tail].type;
	a = evq[q_tail].a;
	b = evq[q_tail].b;
	c = evq[q_tail].c;
	q_tail = (q_tail + 1) % QUEUE;
	switch (type) {
	case RH_EV_KEY:
		if (the_dev->keyboard_handler)
			key_event(a, b, c);
		break;
	case RH_EV_MOUSE: {
		int buttons = c & 7;

		switch (c & ~7) {
		case RH_ACT_DOWN:	buttons |= B_DOWN; break;
		case RH_ACT_UP:		buttons |= B_UP; break;
		case RH_ACT_DRAG:	buttons |= B_DRAG; break;
		default:		buttons |= B_MOVE; break;
		}
		if (the_dev->mouse_handler)
			the_dev->mouse_handler(the_dev, a, b, buttons);
		break;
	}
	case RH_EV_RESIZE:
		if (the_dev->resize_handler)
			resize(a, b);
		break;
	case RH_EV_COMMAND:
		if (the_dev->keyboard_handler)
			command(a);
		break;
	}
}

/*
 * select() for Links' main loop: the same results, but window events are
 * handled while waiting.  With a transfer going on, the sockets are looked
 * at every 10 ms; otherwise, every 200 ms.
 */
int
rh_select(int n, fd_set *r, fd_set *w, struct timeval *tv)
{
	fd_set rr, ww;
	struct timeval zero, now, end;
	double left, slice;
	int rc, i, others;

	if (tv) {
		gettimeofday(&end, NULL);
		end.tv_sec += tv->tv_sec;
		end.tv_usec += tv->tv_usec;
	}
	for (others = 0, i = 0; i < n; i++)
		if ((FD_ISSET(i, r) || FD_ISSET(i, w)) && i != q_pipe[0])
			others++;
	rh_pump(0);
	for (;;) {
		rr = *r;
		ww = *w;
		zero.tv_sec = zero.tv_usec = 0;
		rc = select(n, &rr, &ww, NULL, &zero);
		if (rc != 0) {
			*r = rr;
			*w = ww;
			return rc;
		}
		/* the signal pipe is always there */
		slice = others > 1 ? 0.01 : 0.2;
		if (tv) {
			gettimeofday(&now, NULL);
			left = end.tv_sec - now.tv_sec +
			    (end.tv_usec - now.tv_usec) / 1e6;
			if (left <= 0)
				break;
			if (left < slice)
				slice = left;
		}
		rh_pump(slice);
	}
	FD_ZERO(r);
	FD_ZERO(w);
	return 0;
}

/* ---- driver ---------------------------------------------------------- */

static unsigned char *
rh_init_driver(unsigned char *param, unsigned char *display)
{
	if (c_pipe(q_pipe))
		return stracpy(cast_uchar "Cannot create a pipe.\n");
	set_nonblock(q_pipe[0]);
	set_nonblock(q_pipe[1]);
	set_handlers(q_pipe[0], deliver, NULL, NULL);
	rhapsody_driver.depth = 451;	/* 3 bytes, 24 bits, R G B */
	return NULL;
}

static struct graphics_device *
rh_init_device(void)
{
	/* what fits the 800x600 screen of the CF-27 */
	int w = 794, h = 502;

	if (the_dev)
		return NULL;
	if (new_fb(w, h))
		return NULL;
	if (rh_open(w, h))
		return NULL;
	the_dev = mem_calloc(sizeof(struct graphics_device));
	the_dev->size.x2 = w;
	the_dev->size.y2 = h;
	the_dev->clip = the_dev->size;
	return the_dev;
}

static void
rh_shutdown_device(struct graphics_device *dev)
{
	if (dev == the_dev)
		the_dev = NULL;
	mem_free(dev);
}

static void
rh_shutdown_driver(void)
{
	unregister_bottom_half(flush_later, NULL);
	flush_queued = 0;
	rh_close();
	if (q_pipe[0] >= 0) {
		int rs;

		set_handlers(q_pipe[0], NULL, NULL, NULL);
		EINTRLOOP(rs, close(q_pipe[0]));
		EINTRLOOP(rs, close(q_pipe[1]));
		q_pipe[0] = q_pipe[1] = -1;
	}
	rh_framebuffer(NULL, 0, 0, 0);
	if (fb)
		mem_free(fb);
	fb = NULL;
}

static int
rh_get_empty_bitmap(struct bitmap *bmp)
{
	bmp->data = NULL;
	bmp->flags = NULL;
	if (bmp->x && (unsigned)bmp->x * (unsigned)bmp->y / (unsigned)bmp->x !=
	    (unsigned)bmp->y)
		return -1;
	if ((unsigned)bmp->x * (unsigned)bmp->y > MAXINT / 2 / BPP)
		return -1;
	bmp->data = mem_alloc_mayfail((size_t)bmp->x * bmp->y * BPP);
	if (!bmp->data)
		return -1;
	bmp->skip = (ssize_t)bmp->x * BPP;
	return 0;
}

static void
rh_register_bitmap(struct bitmap *bmp)
{
}

static void *
rh_prepare_strip(struct bitmap *bmp, int top, int lines)
{
	return bmp->data ? (unsigned char *)bmp->data + bmp->skip * top : NULL;
}

static void
rh_commit_strip(struct bitmap *bmp, int top, int lines)
{
}

static void
rh_unregister_bitmap(struct bitmap *bmp)
{
	if (bmp->data)
		mem_free(bmp->data);
}

static void
rh_draw_bitmap(struct graphics_device *dev, struct bitmap *bmp, int x, int y)
{
	int x1, y1, x2, y2, i;
	unsigned char *from, *to;

	CLIP_DRAW_BITMAP
	if (!bmp->data)
		return;
	x1 = x < dev->clip.x1 ? dev->clip.x1 : x;
	y1 = y < dev->clip.y1 ? dev->clip.y1 : y;
	x2 = x + bmp->x > dev->clip.x2 ? dev->clip.x2 : x + bmp->x;
	y2 = y + bmp->y > dev->clip.y2 ? dev->clip.y2 : y + bmp->y;
	from = (unsigned char *)bmp->data + (y1 - y) * bmp->skip +
	    (x1 - x) * BPP;
	to = fb + y1 * fbskip + x1 * BPP;
	for (i = y1; i < y2; i++) {
		memcpy(to, from, (x2 - x1) * BPP);
		from += bmp->skip;
		to += fbskip;
	}
	touch(x1, y1, x2, y2);
}

static long
rh_get_color(int rgb)
{
	long c = 0;

	((unsigned char *)&c)[0] = rgb >> 16;
	((unsigned char *)&c)[1] = rgb >> 8;
	((unsigned char *)&c)[2] = rgb;
	return c;
}

static void
fill(int x1, int y1, int x2, int y2, long color)
{
	const unsigned char *c = (const unsigned char *)&color;
	unsigned char *first = fb + y1 * fbskip + x1 * BPP, *p = first;
	int i;

	for (i = x1; i < x2; i++) {
		*p++ = c[0];
		*p++ = c[1];
		*p++ = c[2];
	}
	for (i = y1 + 1; i < y2; i++)
		memcpy(first + (i - y1) * fbskip, first, (x2 - x1) * BPP);
	touch(x1, y1, x2, y2);
}

static void
rh_fill_area(struct graphics_device *dev, int x1, int y1, int x2, int y2,
    long color)
{
	CLIP_FILL_AREA
	fill(x1, y1, x2, y2, color);
}

static void
rh_draw_hline(struct graphics_device *dev, int x1, int y, int x2, long color)
{
	CLIP_DRAW_HLINE
	fill(x1, y, x2, y + 1, color);
}

static void
rh_draw_vline(struct graphics_device *dev, int x, int y1, int y2, long color)
{
	CLIP_DRAW_VLINE
	fill(x, y1, x + 1, y2, color);
}

/* Move what is inside the clip area; Links redraws the uncovered strips. */
static int
rh_scroll(struct graphics_device *dev, struct rect_set **set, int scx, int scy)
{
	struct rect c = dev->clip;
	int w = c.x2 - c.x1 - abs(scx), h = c.y2 - c.y1 - abs(scy), i, row;
	int sx = c.x1 + (scx < 0 ? -scx : 0), sy = c.y1 + (scy < 0 ? -scy : 0);
	int dx = c.x1 + (scx > 0 ? scx : 0), dy = c.y1 + (scy > 0 ? scy : 0);

	if (w > 0 && h > 0) {
		for (i = 0; i < h; i++) {
			row = scy > 0 ? h - 1 - i : i;
			memmove(fb + (dy + row) * fbskip + dx * BPP,
			    fb + (sy + row) * fbskip + sx * BPP, w * BPP);
		}
		touch(c.x1, c.y1, c.x2, c.y2);
	}
	return 1;
}

static void
rh_flush(struct graphics_device *dev)
{
	do_flush();
}

static void
rh_set_title(struct graphics_device *dev, unsigned char *title)
{
	rh_title(cast_const_char title);
}

static void
rh_set_clipboard_text(unsigned char *text)
{
	rh_clipboard_set(cast_const_char text);
}

static unsigned char *
rh_get_clipboard_text(void)
{
	char *s = rh_clipboard_get();
	unsigned char *r;

	if (!s)
		return NULL;
	r = stracpy(cast_uchar s);
	free(s);
	return r;
}

struct graphics_driver rhapsody_driver = {
	cast_uchar "rhapsody",
	rh_init_driver,
	rh_init_device,
	rh_shutdown_device,
	rh_shutdown_driver,
	NULL,			/* emergency_shutdown */
	NULL,			/* after_fork */
	NULL,			/* get_driver_param */
	NULL,			/* get_af_unix_name */
	NULL,			/* get_margin */
	NULL,			/* set_margin */
	rh_get_empty_bitmap,
	rh_register_bitmap,
	rh_prepare_strip,
	rh_commit_strip,
	rh_unregister_bitmap,
	rh_draw_bitmap,
	rh_get_color,
	rh_fill_area,
	rh_draw_hline,
	rh_draw_vline,
	rh_scroll,
	NULL,			/* set_clip_area */
	rh_flush,
	NULL,			/* block */
	NULL,			/* unblock */
	NULL,			/* set_palette */
	NULL,			/* get_real_colors */
	rh_set_title,
	NULL,			/* exec */
	rh_set_clipboard_text,
	rh_get_clipboard_text,
	451,			/* depth */
	0, 0,
	GD_UNICODE_KEYS | GD_ONLY_1_WINDOW | GD_NO_OS_SHELL,
	NULL			/* param */
};

/* ---- started from the Workspace --------------------------------------- */

/*
 * Inside Links.app the arguments of the Workspace are replaced: graphics
 * mode, Portuguese and the start page on the first run, downloads in the
 * home directory.  Outside it nothing changes.
 */
void
rh_arguments(int *argc, char ***argv)
{
	static char *nv[32];
	static char app[1024], cfg[1024], seed[1024], dl[1024];
	char *home = getenv("HOME"), *p;
	struct stat st;
	int n = 0, rs;

	if (!strstr((*argv)[0], ".app/") || strlen((*argv)[0]) >= sizeof app)
		return;
	strcpy(app, (*argv)[0]);
	p = strrchr(app, '/');
	*p = 0;
	if (!home || strlen(home) > 900)
		home = "/tmp";
	sprintf(start_page, "file://%s/Resources/inicio.html", app);
	sprintf(cfg, "%s/.links/links.cfg", home);
	sprintf(seed, "%s/.rhrand.seed", home);
	sprintf(dl, "%s/", home);
	EINTRLOOP(rs, chdir(home));

	if (time(NULL) < 1750000000L)
		rh_alert("Rel\303\263gio errado",
		    "A data do computador est\303\241 errada e nenhum site "
		    "https vai abrir. Acerte o rel\303\263gio (no Terminal, "
		    "como root: date -u AAAAMMDDhhmm).");
	if (stat(seed, &st) != 0 && !getenv("RHRAND_SEED"))
		rh_alert("Falta a semente aleat\303\263ria",
		    "Sites https n\303\243o v\303\243o abrir. Uma vez s\303\263, "
		    "abra o Terminal e rode: /usr/local/bin/rhrand-init");

	nv[n++] = (*argv)[0];
	nv[n++] = "-g";
	nv[n++] = "-download-dir";
	nv[n++] = dl;
	if (stat(cfg, &st) != 0) {
		nv[n++] = "-language";
		nv[n++] = "Brazilian Portuguese";
		/* each laid out page also holds its pictures: with Links' own
		 * limit of 5 the program grew to 60 MB, half of the CF-27 */
		nv[n++] = "-format-cache-size";
		nv[n++] = "1";
		/* white pages, and menus and scroll bars in the greys of the
		 * system */
		nv[n++] = "-html-g-background-color";
		nv[n++] = "0xffffff";
		nv[n++] = "-menu-background-color";
		nv[n++] = "0xdddddd";
		nv[n++] = "-scroll-bar-area-color";
		nv[n++] = "0xcccccc";
		nv[n++] = "-scroll-bar-bar-color";
		nv[n++] = "0x8888bb";
		nv[n++] = "-scroll-bar-frame-color";
		nv[n++] = "0x666666";
	}
	nv[n++] = start_page;
	nv[n] = NULL;
	*argc = n;
	*argv = nv;
}

#endif
