#ifndef ZIRAN_X11_SVG_H
#define ZIRAN_X11_SVG_H
#include <cairo/cairo.h>
#include "../../app.h"
void x11_svg_host(int (*paint)(cairo_t *, const AppImage *));
void x11_svg_prepare(void);
#endif
