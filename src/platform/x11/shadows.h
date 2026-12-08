#ifndef ZIRAN_X11_SHADOWS_H
#define ZIRAN_X11_SHADOWS_H
#include <X11/Xlib.h>
#include <X11/extensions/Xrender.h>
#include "../../app.h"
void x11_shadows_draw(Display *, Picture, const BoxShadows *, int, int, int, int, int,
                      const AppClip *);
void x11_shadows_close(Display *);
#endif
