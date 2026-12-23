/*
 * rh_window.m - the window of the 68k Mac on Rhapsody DR2
 *
 * GNU General Public License, version 2 or later.
 */
#import <AppKit/AppKit.h>
#include "rh_window.h"

static NSWindow *window;
static NSView *view;
static int vw, vh, inside;
static unsigned mods;
static signed char held[256];		/* key of this keyboard -> key sent to the Mac */

/* ADB codes. DR2 gives other key numbers on a PC, so the character decides. */
static const struct { unsigned char code, plain, shifted; } keys[] = {
	{0x00,'a','A'},{0x0b,'b','B'},{0x08,'c','C'},{0x02,'d','D'},{0x0e,'e','E'},{0x03,'f','F'},
	{0x05,'g','G'},{0x04,'h','H'},{0x22,'i','I'},{0x26,'j','J'},{0x28,'k','K'},{0x25,'l','L'},
	{0x2e,'m','M'},{0x2d,'n','N'},{0x1f,'o','O'},{0x23,'p','P'},{0x0c,'q','Q'},{0x0f,'r','R'},
	{0x01,'s','S'},{0x11,'t','T'},{0x20,'u','U'},{0x09,'v','V'},{0x0d,'w','W'},{0x07,'x','X'},
	{0x10,'y','Y'},{0x06,'z','Z'},{0x12,'1','!'},{0x13,'2','@'},{0x14,'3','#'},{0x15,'4','$'},
	{0x17,'5','%'},{0x16,'6','^'},{0x1a,'7','&'},{0x1c,'8','*'},{0x19,'9','('},{0x1d,'0',')'},
	{0x1b,'-','_'},{0x18,'=','+'},{0x21,'[','{'},{0x1e,']','}'},{0x2a,'\\','|'},{0x29,';',':'},
	{0x27,'\'','"'},{0x2b,',','<'},{0x2f,'.','>'},{0x2c,'/','?'},{0x32,'`','~'},{0x31,' ',' '},
	{0x24,'\r','\r'},{0x4c,3,3},{0x30,'\t',25},{0x33,127,8},{0x35,27,27}
};

static int
adb(unsigned c)
{
	int i;

	switch (c) {
	case NSUpArrowFunctionKey: return 0x3e;
	case NSDownArrowFunctionKey: return 0x3d;
	case NSLeftArrowFunctionKey: return 0x3b;
	case NSRightArrowFunctionKey: return 0x3c;
	case NSDeleteFunctionKey: return 0x75;
	case NSHomeFunctionKey: return 0x73;
	case NSEndFunctionKey: return 0x77;
	case NSPageUpFunctionKey: return 0x74;
	case NSPageDownFunctionKey: return 0x79;
	}
	if (c >= 1 && c <= 26 && c != 3 && c != 8 && c != 9 && c != 13 && c != 25)
		c += 'a' - 1;			/* Control-letter */
	for (i = 0; i < (int)(sizeof(keys) / sizeof(keys[0])); i++)
		if (keys[i].plain == c || keys[i].shifted == c)
			return keys[i].code;
	return -1;
}

static void
modifiers(unsigned now)
{
	static const struct { unsigned mask; int code; } m[] = {
		{NSShiftKeyMask, 0x38}, {NSControlKeyMask, 0x36}, {NSAlternateKeyMask, 0x3a},
		{NSCommandKeyMask, 0x37}, {NSAlphaShiftKeyMask, 0x39}
	};
	int i;

	for (i = 0; i < 5; i++)
		if ((now ^ mods) & m[i].mask)
			mac_key(m[i].code, (now & m[i].mask) != 0);
	mods = now;
}

static void
release_keys(void)
{
	int i;

	for (i = 0; i < 256; i++)
		if (held[i] >= 0) {
			mac_key(held[i], 0);
			held[i] = -1;
		}
	modifiers(mods & NSAlphaShiftKeyMask);
}

@interface MacView : NSView
@end

@implementation MacView
- (BOOL)isFlipped { return YES; }
- (BOOL)isOpaque { return YES; }
- (BOOL)acceptsFirstResponder { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent *)e { return YES; }
- (void)drawRect:(NSRect)r { mac_redraw(); }

- (void)where:(NSEvent *)e
{
	NSPoint p = [self convertPoint:[e locationInWindow] fromView:nil];
	int x = p.x, y = p.y;

	inside = x >= 0 && y >= 0 && x < vw && y < vh;
	if (x < 0) x = 0;
	if (y < 0) y = 0;
	if (x >= vw) x = vw - 1;
	if (y >= vh) y = vh - 1;
	mac_mouse(x, y);
}
- (void)mouseMoved:(NSEvent *)e { [self where:e]; }
- (void)mouseDragged:(NSEvent *)e { [self where:e]; }
- (void)mouseDown:(NSEvent *)e { [self where:e]; mac_button(1); }
- (void)mouseUp:(NSEvent *)e { [self where:e]; mac_button(0); }

/* The Mac draws its own pointer */
- (void)resetCursorRects
{
	static NSCursor *none;

	if (!none) {
		NSImage *i = [[NSImage alloc] initWithSize:NSMakeSize(16, 16)];
		NSBitmapImageRep *b = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:NULL
		    pixelsWide:16 pixelsHigh:16 bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES
		    isPlanar:NO colorSpaceName:NSCalibratedRGBColorSpace bytesPerRow:64 bitsPerPixel:32];
		memset([b bitmapData], 0, 16 * 64);
		[i addRepresentation:b];
		none = [[NSCursor alloc] initWithImage:i hotSpot:NSMakePoint(0, 0)];
	}
	[self addCursorRect:[self bounds] cursor:none];
}
@end

@interface MacDelegate : NSObject
@end

@implementation MacDelegate
- (void)quit:(id)sender
{
	if (rh_alert("Desligar o Mac?", "Use Desligar dentro do Mac OS para fechar os discos com seguran\347a. "
	    "Desligar por aqui \351 como tirar da tomada.", "Cancelar", "Desligar") == 0)
		mac_quit();
}
- (BOOL)windowShouldClose:(id)sender { [self quit:sender]; return NO; }
- (BOOL)applicationShouldTerminate:(id)sender { [self quit:sender]; return NO; }
- (void)windowDidResignKey:(NSNotification *)n { release_keys(); }
@end

static MacDelegate *delegate;

static NSString *
str(const char *s)
{
	return [[[NSString alloc] initWithData:[NSData dataWithBytes:s length:strlen(s)]
	    encoding:NSISOLatin1StringEncoding] autorelease];
}

void
rh_start(void)
{
	NSAutoreleasePool *pool;
	NSMenu *bar, *m;
	id item;

	if (delegate)
		return;
	pool = [[NSAutoreleasePool alloc] init];
	memset(held, -1, sizeof(held));
	[NSApplication sharedApplication];
	delegate = [[MacDelegate alloc] init];
	bar = [[NSMenu alloc] initWithTitle:@"Mac 68k"];
	m = [[NSMenu alloc] initWithTitle:@"Mac"];
	[[m addItemWithTitle:str("Desligar...") action:@selector(quit:) keyEquivalent:@""] setTarget:delegate];
	item = [bar addItemWithTitle:@"Mac" action:NULL keyEquivalent:@""];
	[bar setSubmenu:m forItem:item];
	[NSApp setMainMenu:bar];
	[NSApp setDelegate:delegate];
	[NSApp finishLaunching];
	[pool release];
}

int
rh_window(int w, int h, const char *title)
{
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];

	rh_start();
	vw = w;
	vh = h;
	if (!window) {
		window = [[NSWindow alloc] initWithContentRect:NSMakeRect(60, 60, w, h)
		    styleMask:NSTitledWindowMask | NSMiniaturizableWindowMask | NSClosableWindowMask
		    backing:NSBackingStoreBuffered defer:NO];
		[window setReleasedWhenClosed:NO];
		view = [[MacView alloc] initWithFrame:NSMakeRect(0, 0, w, h)];
		/* As the content view itself, DR2 puts it some pixels off */
		[[window contentView] addSubview:view];
		[window setDelegate:delegate];
		[window setAcceptsMouseMovedEvents:YES];
		[window center];
	} else {
		[window setContentSize:NSMakeSize(w, h)];
		[view setFrame:NSMakeRect(0, 0, w, h)];
		[window invalidateCursorRectsForView:view];
	}
	[window setTitle:str(title)];
	[window makeFirstResponder:view];
	[window makeKeyAndOrderFront:nil];
	[NSApp activateIgnoringOtherApps:YES];
	[pool release];
	return 1;
}

void
rh_draw(const unsigned char *rgb, int skip, int x, int y, int w, int h)
{
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
	const unsigned char *planes[5];

	if (window && ![window isMiniaturized] && [view canDraw]) {
		planes[0] = rgb;
		planes[1] = planes[2] = planes[3] = planes[4] = NULL;
		[view lockFocus];
		NSDrawBitmap(NSMakeRect(x, y, w, h), w, h, 8, 3, 24, skip, NO, NO,
		    NSCalibratedRGBColorSpace, planes);
		[view unlockFocus];
		[window flushWindow];
		PSflush();
	}
	[pool release];
}

static void
key(NSEvent *e, int down)
{
	int k = [e keyCode] & 255, code;
	NSString *s;

	if (!down) {
		if (held[k] >= 0)
			mac_key(held[k], 0);
		held[k] = -1;
		return;
	}
	modifiers([e modifierFlags]);
	if ([e isARepeat])
		return;				/* the Mac repeats by itself */
	s = [e charactersIgnoringModifiers];
	if ([s length] == 0)
		s = [e characters];
	if ([s length] && (code = adb([s characterAtIndex:0])) >= 0) {
		if (held[k] >= 0)
			mac_key(held[k], 0);
		held[k] = code;
		mac_key(code, 1);
	}
}

void
rh_events(void)
{
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
	NSEvent *e;

	while ((e = [NSApp nextEventMatchingMask:NSAnyEventMask untilDate:[NSDate distantPast]
	    inMode:NSDefaultRunLoopMode dequeue:YES]) != nil) {
		/* Command keys belong to the Mac, not to the menus out here */
		if ([window isKeyWindow])
			switch ([e type]) {
			case NSKeyDown: key(e, 1); continue;
			case NSKeyUp: key(e, 0); continue;
			case NSFlagsChanged: modifiers([e modifierFlags]); continue;
			default: break;
			}
		[NSApp sendEvent:e];
		/* The Mac looks at the button once per interrupt: a press and its
		   release read together would be no click at all */
		if ([e type] == NSLeftMouseDown || [e type] == NSLeftMouseUp)
			break;
	}
	[pool release];
}

/* 1 for the first button, 0 for the second */
int
rh_alert(const char *title, const char *text, const char *yes, const char *no)
{
	NSAutoreleasePool *pool = [[NSAutoreleasePool alloc] init];
	int r;

	rh_start();
	[NSApp activateIgnoringOtherApps:YES];
	r = NSRunAlertPanel(str(title), @"%@", str(yes), no ? str(no) : nil, nil, str(text));
	[pool release];
	return r == NSAlertDefaultReturn;
}
