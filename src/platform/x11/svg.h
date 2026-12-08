#ifndef ZIRAN_X11_SVG_H
#define ZIRAN_X11_SVG_H
#include <X11/Xlib.h>
#include "../../app.h"
void x11_svg_host(void (*draw)(Display *, Drawable, const AppImage *, int, int,
                               const AppClip *));
void x11_svg_prepare(void);
#endif
