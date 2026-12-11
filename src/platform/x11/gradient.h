#ifndef ZIRAN_X11_GRADIENT_H
#define ZIRAN_X11_GRADIENT_H
#include <X11/Xlib.h>
#include "../../app.h"
int x11_gradient_draw(Display *, Drawable, int, int, const AppRect *, const AppClip *);
#endif
