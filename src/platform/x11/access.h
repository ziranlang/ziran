#ifndef ZIRAN_X11_ACCESS_H
#define ZIRAN_X11_ACCESS_H
#include <poll.h>
void x11_access_update(unsigned dpi);
void x11_access_focus(int active, unsigned dpi);
void x11_access_close(void);
void x11_access_origin(int *x, int *y);
int x11_access_poll(struct pollfd *watch, int count, int timeout);
#endif
