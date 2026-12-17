#ifndef ZIRAN_X11_APPEARANCE_H
#define ZIRAN_X11_APPEARANCE_H

#include "../../app.h"
#include <cairo/cairo.h>

typedef int (*X11AppearanceDraw)(void *state, cairo_t *target, int width, int height,
                                 AppAppearance appearance, unsigned long *foreground);

void x11_appearance_host(X11AppearanceDraw draw, void *state);

void x11_appearance_changed(void);

#endif
