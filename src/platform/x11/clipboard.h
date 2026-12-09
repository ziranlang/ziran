#ifndef ZIRAN_X11_CLIPBOARD_H
#define ZIRAN_X11_CLIPBOARD_H
#include <X11/Xlib.h>
void x11_clipboard_open(Display *, Window);
int x11_clipboard_event(const XEvent *);
void x11_clipboard_close(void);
const char *platform_clipboard_read_sync(void);
#endif
