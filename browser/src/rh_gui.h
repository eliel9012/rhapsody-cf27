/*
 * rh_gui.h -- the line between the Links driver (rhapsody_drv.c, plain C)
 * and the AppKit window (rh_cocoa.m).  Neither side includes the other's
 * headers: links.h and Foundation do not mix.
 *
 * (c) 2026 the rhapsody-cf27 authors.  This file is free software; you can
 * redistribute it and/or modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation; either version 2 of
 * the License, or (at your option) any later version.  No warranty.
 */
#ifndef RH_GUI_H
#define RH_GUI_H

/* events, window to driver */
#define RH_EV_KEY	1	/* a: character, b: same without modifiers, c: RH_MOD_ */
#define RH_EV_MOUSE	2	/* a: x, b: y, c: RH_BUT_ | RH_ACT_ */
#define RH_EV_RESIZE	3	/* a: width, b: height */
#define RH_EV_COMMAND	4	/* a: RH_CMD_ */

#define RH_MOD_SHIFT	1
#define RH_MOD_CTRL	2
#define RH_MOD_ALT	4
#define RH_MOD_COMMAND	8

#define RH_BUT_LEFT	0
#define RH_BUT_RIGHT	2
#define RH_ACT_DOWN	16
#define RH_ACT_UP	32
#define RH_ACT_DRAG	48
#define RH_ACT_MOVE	64

#define RH_CMD_OPEN	1
#define RH_CMD_BACK	2
#define RH_CMD_FORWARD	3
#define RH_CMD_RELOAD	4
#define RH_CMD_STOP	5
#define RH_CMD_COPY	6
#define RH_CMD_PASTE	7
#define RH_CMD_QUIT	8
#define RH_CMD_CLOSE	9
#define RH_CMD_MENU	10
#define RH_CMD_FIND	11
#define RH_CMD_HOME	12
#define RH_CMD_ADDRESS	13	/* handled in the window: go to the address box */
#define RH_CMD_GO	14	/* open what rh_typed_address() gives */
#define RH_CMD_CUT	15	/* only in the address box */
#define RH_CMD_ALL	16
#define RH_CMD_BIGGER	17
#define RH_CMD_SMALLER	18
#define RH_CMD_BOOKMARKS 19

/* in rh_cocoa.m */
int rh_open(int width, int height);
void rh_close(void);
void rh_framebuffer(const unsigned char *rgb, int width, int height, int skip);
void rh_blit(int x1, int y1, int x2, int y2);
void rh_title(const char *utf8);
/* what the toolbar shows; busy turns the reload button into stop */
void rh_toolbar(const char *url_utf8, int back, int forward, int busy);
const char *rh_typed_address(void);	/* UTF-8, valid until the next call */
void rh_clipboard_set(const char *utf8);
char *rh_clipboard_get(void);		/* malloc'd UTF-8, or NULL */
void rh_pump(double seconds);		/* wait that long for events, at most */
void rh_alert(const char *title_utf8, const char *text_utf8);

/* in rhapsody_drv.c */
void rh_event(int type, int a, int b, int c);

#endif
