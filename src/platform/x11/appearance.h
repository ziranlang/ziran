#ifndef ZIRAN_X11_APPEARANCE_H
#define ZIRAN_X11_APPEARANCE_H

#include "../../app.h"
#include <X11/Xlib.h>

typedef void (*X11AppearanceDraw)(void *state, Display *display, Drawable target,
                                  int width, int height, AppClip bounds, AppClip clip,
                                  AppAppearance appearance, unsigned long *foreground);

void x11_appearance_host(X11AppearanceDraw draw, void *state);

void x11_appearance_changed(void);

#endif
