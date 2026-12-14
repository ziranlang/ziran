#ifndef ZIRAN_X11_GRADIENT_H
#define ZIRAN_X11_GRADIENT_H
#include <X11/Xlib.h>
#include <cairo/cairo.h>
#include "../../app.h"
void x11_gradient_close(void);
int x11_gradient_draw(Display *, Drawable, int, int, const AppRect *, const AppClip *);
void x11_round_path(cairo_t *, double, double, double, double, double);
int x11_transformed_box(cairo_t *, const AppRect *);
#endif
