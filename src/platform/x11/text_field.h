#ifndef ZIRAN_X11_TEXT_FIELD_H
#define ZIRAN_X11_TEXT_FIELD_H
#include <X11/Xlib.h>
#include <X11/Xft/Xft.h>
#include "../../app.h"

void x11_text_field_draw(Display *, Window, GC, XftDraw *, XftFont *,
                         const XftColor *foreground, const XftColor *selected_text,
                         unsigned long background, unsigned long selection,
                         const AppEditor *);
#endif
