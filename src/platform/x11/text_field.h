#ifndef ZIRAN_X11_TEXT_FIELD_H
#define ZIRAN_X11_TEXT_FIELD_H
#include <X11/Xlib.h>
#include "text.h"
#include "../../app.h"

void x11_text_field_draw(Display *, Window, GC, cairo_t *, X11TextFont *,
                         const XftColor *foreground, const XftColor *selected_text,
                         unsigned long background, unsigned long selection,
                         const AppEditor *,
                         X11TextFont *(*resolve)(int, int, int, int));
#endif
