/* rh_window.h - what the AppKit side and the emulator say to each other */
#ifdef __cplusplus
extern "C" {
#endif

/* rh_window.m */
void rh_start(void);					/* sets up the application and its menus */
int rh_window(int w, int h, const char *title);
void rh_draw(const unsigned char *rgb, int skip, int x, int y, int w, int h);	/* 24 bit */
void rh_events(void);
int rh_alert(const char *title, const char *text, const char *yes, const char *no);

/* called from rh_window.m */
void mac_key(int code, int down);		/* ADB key code */
void mac_mouse(int x, int y);
void mac_button(int down);
void mac_redraw(void);
void mac_quit(void);

#ifdef __cplusplus
}
#endif
