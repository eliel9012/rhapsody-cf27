/*
 * rh_cocoa.m -- the AppKit (Yellow Box) window of the Links driver for
 * Rhapsody DR2: one window, a 24-bit framebuffer blitted with NSDrawBitmap,
 * mouse, keyboard, menus and pasteboard.  Events are not handled by
 * [NSApp run]: Links keeps its own loop and calls rh_pump() when idle.
 *
 * (c) 2026 the rhapsody-cf27 authors.  This file is free software; you can
 * redistribute it and/or modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation; either version 2 of
 * the License, or (at your option) any later version.  No warranty.
 */
#import <AppKit/AppKit.h>
#include <stdlib.h>
#include <string.h>
#include "rh_gui.h"

static NSWindow *window;
static id view, delegate;
static const unsigned char *fb;
static int fbw, fbh, fbskip;

#define BAR	34		/* height of the toolbar */
static id address, backButton, forwardButton, reloadButton;
static NSImage *reloadIcon, *stopIcon;
static NSString *shown;		/* the address of the page */
static char *typed;

static NSString *
utf8(const char *s)
{
	NSString *r = [[[NSString alloc] initWithData:
	    [NSData dataWithBytes:s length:strlen(s)]
	    encoding:NSUTF8StringEncoding] autorelease];

	return r ? r : @"?";
}

static void
draw(int x1, int y1, int x2, int y2)
{
	const unsigned char *planes[5];

	if (x1 < 0) x1 = 0;
	if (y1 < 0) y1 = 0;
	if (x2 > fbw) x2 = fbw;
	if (y2 > fbh) y2 = fbh;
	if (!fb || x1 >= x2 || y1 >= y2)
		return;
	planes[0] = fb + y1 * fbskip + x1 * 3;
	planes[1] = planes[2] = planes[3] = planes[4] = NULL;
	NSDrawBitmap(NSMakeRect(x1, y1, x2 - x1, y2 - y1), x2 - x1, y2 - y1,
	    8, 3, 24, fbskip, NO, NO, NSCalibratedRGBColorSpace, planes);
}

/*
 * Dead keys.  DR2 gives a plain view the accent itself (Alternate-E gives an
 * acute accent) and does not join it with the next letter, so it is done here.
 */
static const struct {
	unsigned short accent;
	const char *plain;
	unsigned short made[14];
} accents[] = {
	{ 0x00b4, "aeiouyAEIOUY", { 0xe1, 0xe9, 0xed, 0xf3, 0xfa, 0xfd,
	    0xc1, 0xc9, 0xcd, 0xd3, 0xda, 0xdd } },
	{ 0x0060, "aeiouAEIOU", { 0xe0, 0xe8, 0xec, 0xf2, 0xf9,
	    0xc0, 0xc8, 0xcc, 0xd2, 0xd9 } },
	{ 0x02c6, "aeiouAEIOU", { 0xe2, 0xea, 0xee, 0xf4, 0xfb,
	    0xc2, 0xca, 0xce, 0xd4, 0xdb } },
	{ 0x02dc, "anoANO", { 0xe3, 0xf1, 0xf5, 0xc3, 0xd1, 0xd5 } },
	{ 0x00a8, "aeiouyAEIOU", { 0xe4, 0xeb, 0xef, 0xf6, 0xfc, 0xff,
	    0xc4, 0xcb, 0xcf, 0xd6, 0xdc } },
	{ 0x00b8, "cC", { 0xe7, 0xc7 } }
};
#define ACCENTS	(sizeof accents / sizeof accents[0])

static int
is_accent(unsigned int c)
{
	unsigned int i;

	for (i = 0; i < ACCENTS; i++)
		if (accents[i].accent == c)
			return 1;
	return 0;
}

static unsigned int
compose(unsigned int accent, unsigned int c)
{
	unsigned int i;
	const char *p;

	for (i = 0; i < ACCENTS; i++)
		if (accents[i].accent == accent && c < 128 && c &&
		    (p = strchr(accents[i].plain, c)) != NULL)
			return accents[i].made[p - accents[i].plain];
	return 0;
}

@interface RHView : NSView
{
	int button;
	unsigned int accent;	/* a dead key waiting for its letter */
}
@end

@implementation RHView

- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return YES; }
- (BOOL)acceptsFirstResponder { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return NO; }

- (void)drawRect:(NSRect)r
{
	draw((int)r.origin.x, (int)r.origin.y,
	    (int)(r.origin.x + r.size.width + 1),
	    (int)(r.origin.y + r.size.height + 1));
}

- (void)mouse:(NSEvent *)e action:(int)action button:(int)b
{
	NSPoint p = [self convertPoint:[e locationInWindow] fromView:nil];
	int x = (int)p.x, y = (int)p.y;

	if (x < 0) x = 0;
	if (y < 0) y = 0;
	if (x >= fbw) x = fbw - 1;
	if (y >= fbh) y = fbh - 1;
	rh_event(RH_EV_MOUSE, x, y, b | action);
}

- (void)mouseDown:(NSEvent *)e
{
	button = ([e modifierFlags] & NSControlKeyMask) ?
	    RH_BUT_RIGHT : RH_BUT_LEFT;
	[self mouse:e action:RH_ACT_DOWN button:button];
}
- (void)mouseDragged:(NSEvent *)e
{
	[self mouse:e action:RH_ACT_DRAG button:button];
}
- (void)mouseUp:(NSEvent *)e
{
	[self mouse:e action:RH_ACT_UP button:button];
}
- (void)rightMouseDown:(NSEvent *)e
{
	[self mouse:e action:RH_ACT_DOWN button:RH_BUT_RIGHT];
}
- (void)rightMouseDragged:(NSEvent *)e
{
	[self mouse:e action:RH_ACT_DRAG button:RH_BUT_RIGHT];
}
- (void)rightMouseUp:(NSEvent *)e
{
	[self mouse:e action:RH_ACT_UP button:RH_BUT_RIGHT];
}
- (void)mouseMoved:(NSEvent *)e
{
	NSPoint p = [self convertPoint:[e locationInWindow] fromView:nil];

	if (p.x >= 0 && p.y >= 0 && p.x < fbw && p.y < fbh)
		[self mouse:e action:RH_ACT_MOVE button:RH_BUT_LEFT];
}

static int
modifiers(unsigned int f)
{
	int m = 0;

	if (f & NSShiftKeyMask) m |= RH_MOD_SHIFT;
	if (f & NSControlKeyMask) m |= RH_MOD_CTRL;
	if (f & NSAlternateKeyMask) m |= RH_MOD_ALT;
	if (f & NSCommandKeyMask) m |= RH_MOD_COMMAND;
	return m;
}

- (void)keyDown:(NSEvent *)e
{
	NSString *s = [e characters], *u = [e charactersIgnoringModifiers];
	int m = modifiers([e modifierFlags]);
	unsigned int i;

	if (m & RH_MOD_COMMAND)
		return;		/* the menu had its chance */
	if ([s length] == 0) {	/* nothing yet: ask the input system */
		[self interpretKeyEvents:[NSArray arrayWithObject:e]];
		return;
	}
	for (i = 0; i < [s length]; i++) {
		unsigned int c = [s characterAtIndex:i], made;

		if (!accent && (m & RH_MOD_ALT) && is_accent(c)) {
			accent = c;
			continue;
		}
		if (accent) {
			made = compose(accent, c);
			if (!made && c != ' ' && c != accent)
				rh_event(RH_EV_KEY, accent, 0, 0);
			if (made || c == ' ' || c == accent) {
				rh_event(RH_EV_KEY, made ? made : accent, 0, 0);
				accent = 0;
				continue;
			}
			accent = 0;
		}
		rh_event(RH_EV_KEY, c,
		    i < [u length] ? [u characterAtIndex:i] : 0, m);
	}
}

- (void)insertText:(id)text
{
	unsigned int i;

	for (i = 0; i < [text length]; i++)
		rh_event(RH_EV_KEY, [text characterAtIndex:i], 0, 0);
}

- (void)doCommandBySelector:(SEL)s
{
}

@end

@interface RHDelegate : NSObject
@end

@implementation RHDelegate

- (void)windowDidResize:(NSNotification *)n
{
	NSSize s = [view frame].size;

	rh_event(RH_EV_RESIZE, (int)s.width, (int)s.height, 0);
}

- (BOOL)windowShouldClose:(id)sender
{
	rh_event(RH_EV_COMMAND, RH_CMD_CLOSE, 0, 0);
	return NO;
}

- (void)command:(id)sender
{
	id first = [window firstResponder];
	int tag = [sender tag];

	/* while the address box is being edited, these are about its text */
	if ([first isKindOfClass:[NSText class]]) {
		switch (tag) {
		case RH_CMD_COPY:	[first copy:sender]; return;
		case RH_CMD_PASTE:	[first paste:sender]; return;
		case RH_CMD_CUT:	[first cut:sender]; return;
		case RH_CMD_ALL:	[first selectAll:sender]; return;
		}
	}
	switch (tag) {
	case RH_CMD_CUT:
	case RH_CMD_ALL:
		return;
	case RH_CMD_ADDRESS:
		[address selectText:sender];
		return;
	}
	rh_event(RH_EV_COMMAND, tag, 0, 0);
}

/* Return in the address box, or the button beside it */
- (void)go:(id)sender
{
	NSData *d = [[address stringValue]
	    dataUsingEncoding:NSUTF8StringEncoding];

	if ([d length] == 0)
		return;
	if (typed)
		free(typed);
	typed = malloc([d length] + 1);
	if (!typed)
		return;
	memcpy(typed, [d bytes], [d length]);
	typed[[d length]] = 0;
	[window makeFirstResponder:view];
	rh_event(RH_EV_COMMAND, RH_CMD_GO, 0, 0);
}

/* Escape in the address box: give up and show the page's address again */
- (BOOL)control:(NSControl *)c textView:(NSTextView *)t
    doCommandBySelector:(SEL)s
{
	NSString *name = NSStringFromSelector(s);

	if (![name isEqualToString:@"cancel:"] &&
	    ![name isEqualToString:@"cancelOperation:"] &&
	    ![name isEqualToString:@"complete:"])
		return NO;
	[window makeFirstResponder:view];
	[address setStringValue:shown ? shown : @""];
	return YES;
}

- (void)hide:(id)sender
{
	[NSApp hide:sender];
}

@end

static void
item(NSMenu *menu, const char *title, int command, NSString *key)
{
	id i = [menu addItemWithTitle:utf8(title) action:@selector(command:)
	    keyEquivalent:key];

	[i setTarget:delegate];
	[i setTag:command];
}

static NSMenu *
submenu(NSMenu *bar, const char *title)
{
	NSMenu *m = [[NSMenu alloc] initWithTitle:utf8(title)];
	id i = [bar addItemWithTitle:utf8(title) action:NULL
	    keyEquivalent:@""];

	[bar setSubmenu:m forItem:i];
	return m;
}

static void
menus(void)
{
	NSMenu *bar = [[NSMenu alloc] initWithTitle:@"Links"], *m;

	m = submenu(bar, "Arquivo");
	item(m, "Abrir endere\303\247o", RH_CMD_ADDRESS, @"l");
	item(m, "Favoritos...", RH_CMD_BOOKMARKS, @"b");
	item(m, "Menu do Links", RH_CMD_MENU, @"m");
	item(m, "Fechar", RH_CMD_CLOSE, @"w");
	item(m, "Sair", RH_CMD_QUIT, @"q");
	m = submenu(bar, "Editar");
	item(m, "Recortar", RH_CMD_CUT, @"x");
	item(m, "Copiar", RH_CMD_COPY, @"c");
	item(m, "Colar", RH_CMD_PASTE, @"v");
	item(m, "Selecionar tudo", RH_CMD_ALL, @"a");
	item(m, "Procurar na p\303\241gina...", RH_CMD_FIND, @"f");
	m = submenu(bar, "Exibir");
	item(m, "Aumentar o texto", RH_CMD_BIGGER, @"=");
	item(m, "Diminuir o texto", RH_CMD_SMALLER, @"-");
	m = submenu(bar, "Ir");
	item(m, "Voltar", RH_CMD_BACK, @"[");
	item(m, "Avan\303\247ar", RH_CMD_FORWARD, @"]");
	item(m, "Recarregar", RH_CMD_RELOAD, @"r");
	item(m, "Parar", RH_CMD_STOP, @".");
	item(m, "P\303\241gina inicial", RH_CMD_HOME, @"H");
	[NSApp setMainMenu:bar];
}

static void
application(void)
{
	static int done;

	if (!done) {
		done = 1;
		[NSApplication sharedApplication];
		delegate = [[RHDelegate alloc] init];
		menus();
		[NSApp finishLaunching];
	}
}

/* ---- toolbar ---- */

@interface RHBar : NSView
@end

@implementation RHBar
- (BOOL)isOpaque { return YES; }
- (void)drawRect:(NSRect)r
{
	NSRect b = [self bounds];

	[[NSColor controlColor] set];
	NSRectFill(r);
	b.size.height = 1;
	[[NSColor darkGrayColor] set];
	NSRectFill(b);
}
@end

enum { I_BACK, I_FORWARD, I_RELOAD, I_STOP, I_HOME };

/* 16x16 pictures, drawn here so that there are no image files to carry */
static NSImage *
icon(int which)
{
	NSImage *i = [[NSImage alloc] initWithSize:NSMakeSize(16, 16)];

	[i lockFocus];
	[[NSColor colorWithCalibratedRed:0.15 green:0.2 blue:0.5 alpha:1]
	    set];
	PSnewpath();
	switch (which) {
	case I_FORWARD:
		PStranslate(16, 0);
		PSscale(-1, 1);
		/* fall through */
	case I_BACK:
		PSmoveto(1, 8);
		PSlineto(8, 15);
		PSlineto(8, 11);
		PSlineto(15, 11);
		PSlineto(15, 5);
		PSlineto(8, 5);
		PSlineto(8, 1);
		PSclosepath();
		PSfill();
		break;
	case I_RELOAD:
		PSsetlinewidth(2.2);
		PSarc(8, 8, 5.2, 75, 360);
		PSstroke();
		PSnewpath();
		PSmoveto(9.4, 7.5);
		PSlineto(16, 7.5);
		PSlineto(12.7, 12.5);
		PSclosepath();
		PSfill();
		break;
	case I_STOP:
		[[NSColor colorWithCalibratedRed:0.75 green:0.1 blue:0.1
		    alpha:1] set];
		PSsetlinewidth(3);
		PSmoveto(3, 3);
		PSlineto(13, 13);
		PSmoveto(3, 13);
		PSlineto(13, 3);
		PSstroke();
		break;
	case I_HOME:
		PSmoveto(0.5, 8);
		PSlineto(8, 15.5);
		PSlineto(15.5, 8);
		PSlineto(13, 8);
		PSlineto(13, 1);
		PSlineto(9.5, 1);
		PSlineto(9.5, 6);
		PSlineto(6.5, 6);
		PSlineto(6.5, 1);
		PSlineto(3, 1);
		PSlineto(3, 8);
		PSclosepath();
		PSfill();
		break;
	}
	[i unlockFocus];
	return i;
}

static id
button(NSView *bar, float x, float w, NSImage *image, int command,
    const char *tip)
{
	NSButton *b = [[NSButton alloc] initWithFrame:NSMakeRect(x, 5, w, 24)];

	[b setButtonType:NSMomentaryPushButton];
	[b setTarget:delegate];
	[b setAction:@selector(command:)];
	[b setTag:command];
	if (image) {
		[b setImage:image];
		[b setImagePosition:NSImageOnly];
	}
	if ([b respondsToSelector:@selector(setToolTip:)])
		[b setToolTip:utf8(tip)];
	[bar addSubview:b];
	return b;
}

static NSView *
toolbar(float y, float width)
{
	NSView *bar = [[RHBar alloc]
	    initWithFrame:NSMakeRect(0, y, width, BAR)];
	id go;

	[bar setAutoresizingMask:NSViewWidthSizable | NSViewMinYMargin];
	reloadIcon = icon(I_RELOAD);
	stopIcon = icon(I_STOP);
	backButton = button(bar, 5, 32, icon(I_BACK), RH_CMD_BACK, "Voltar");
	forwardButton = button(bar, 38, 32, icon(I_FORWARD), RH_CMD_FORWARD,
	    "Avan\303\247ar");
	reloadButton = button(bar, 71, 32, reloadIcon, RH_CMD_RELOAD,
	    "Recarregar ou parar");
	button(bar, 104, 32, icon(I_HOME), RH_CMD_HOME,
	    "P\303\241gina inicial");
	address = [[NSTextField alloc]
	    initWithFrame:NSMakeRect(144, 6, width - 144 - 54, 22)];
	[address setFont:[NSFont systemFontOfSize:12]];
	[[address cell] setScrollable:YES];
	[address setAutoresizingMask:NSViewWidthSizable];
	[address setTarget:delegate];
	[address setAction:@selector(go:)];
	[address setDelegate:delegate];
	[bar addSubview:address];
	go = button(bar, width - 48, 42, nil, 0, "Abrir o endere\303\247o");
	[go setTitle:@"Ir"];
	[go setAction:@selector(go:)];
	[go setAutoresizingMask:NSViewMinXMargin];
	[backButton setEnabled:NO];
	[forwardButton setEnabled:NO];
	return bar;
}

void
rh_toolbar(const char *url, int back, int forward, int busy)
{
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
	static int is_busy;
	NSString *s = utf8(url);

	if (!shown || ![shown isEqualToString:s]) {
		[shown release];
		shown = [s retain];
		if ([address currentEditor] == nil)	/* not while typing */
			[address setStringValue:s];
	}
	if ([backButton isEnabled] != (back ? YES : NO))
		[backButton setEnabled:back ? YES : NO];
	if ([forwardButton isEnabled] != (forward ? YES : NO))
		[forwardButton setEnabled:forward ? YES : NO];
	if (is_busy != busy) {
		is_busy = busy;
		[reloadButton setImage:busy ? stopIcon : reloadIcon];
		[reloadButton setTag:busy ? RH_CMD_STOP : RH_CMD_RELOAD];
	}
	[pool release];
}

const char *
rh_typed_address(void)
{
	return typed ? typed : "";
}

int
rh_open(int width, int height)
{
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
	/* the resize bar is below the content: keep it on the screen */
	NSRect r = NSMakeRect(2, 12, width, height + BAR);
	NSView *content;

	application();
	window = [[NSWindow alloc] initWithContentRect:r styleMask:
	    NSTitledWindowMask | NSClosableWindowMask |
	    NSMiniaturizableWindowMask | NSResizableWindowMask
	    backing:NSBackingStoreBuffered defer:NO];
	view = [[RHView alloc] initWithFrame:NSMakeRect(0, 0, width, height)];
	[view setAutoresizingMask:NSViewWidthSizable | NSViewHeightSizable];
	content = [[NSView alloc]
	    initWithFrame:NSMakeRect(0, 0, width, height + BAR)];
	[content setAutoresizesSubviews:YES];
	[content addSubview:view];
	[content addSubview:toolbar(height, width)];
	[window setContentView:content];
	[window setDelegate:delegate];
	[window setReleasedWhenClosed:NO];
	[window setMinSize:NSMakeSize(400, 240)];
	[window setTitle:@"Links"];
	[window setAcceptsMouseMovedEvents:YES];
	[window makeFirstResponder:view];
	[window makeKeyAndOrderFront:nil];
	[NSApp activateIgnoringOtherApps:YES];
	[pool release];
	return window == nil ? -1 : 0;
}

void
rh_close(void)
{
	[window orderOut:nil];
}

void
rh_framebuffer(const unsigned char *rgb, int width, int height, int skip)
{
	fb = rgb;
	fbw = width;
	fbh = height;
	fbskip = skip;
}

void
rh_blit(int x1, int y1, int x2, int y2)
{
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

	if (window && ![window isMiniaturized] && [view canDraw]) {
		[view lockFocus];
		draw(x1, y1, x2, y2);
		[view unlockFocus];
		[window flushWindow];
		PSflush();
	}
	[pool release];
}

void
rh_title(const char *title)
{
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

	[window setTitle:utf8(title)];
	[pool release];
}

void
rh_clipboard_set(const char *text)
{
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
	NSPasteboard *pb = [NSPasteboard generalPasteboard];

	[pb declareTypes:[NSArray arrayWithObject:NSStringPboardType]
	    owner:nil];
	[pb setString:utf8(text) forType:NSStringPboardType];
	[pool release];
}

char *
rh_clipboard_get(void)
{
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
	NSPasteboard *pb = [NSPasteboard generalPasteboard];
	char *r = NULL;
	NSString *s;
	NSData *d;

	if ([pb availableTypeFromArray:
	    [NSArray arrayWithObject:NSStringPboardType]]
	    && (s = [pb stringForType:NSStringPboardType]) != nil
	    && (d = [s dataUsingEncoding:NSUTF8StringEncoding]) != nil
	    && (r = malloc([d length] + 1)) != NULL) {
		memcpy(r, [d bytes], [d length]);
		r[[d length]] = 0;
	}
	[pool release];
	return r;
}

void
rh_pump(double seconds)
{
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
	NSDate *until = [NSDate dateWithTimeIntervalSinceNow:seconds];
	NSEvent *e;

	while ((e = [NSApp nextEventMatchingMask:NSAnyEventMask untilDate:until
	    inMode:NSDefaultRunLoopMode dequeue:YES]) != nil) {
		[NSApp sendEvent:e];
		until = [NSDate distantPast];
	}
	[NSApp updateWindows];
	[pool release];
}

void
rh_alert(const char *title, const char *text)
{
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

	application();
	[NSApp activateIgnoringOtherApps:YES];
	NSRunAlertPanel(utf8(title), @"%@", @"OK", nil, nil, utf8(text));
	[pool release];
}
