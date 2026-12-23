#ifndef ZIRAN_X11_TEXT_FIELD_H
#define ZIRAN_X11_TEXT_FIELD_H
#include "text.h"
#include "../../app.h"

/* At a SCALE other than 1, lines, text and edges start on whole device pixels. */
void x11_text_field_draw(cairo_t *, X11TextFont *, const XftColor *selected_text,
                         const AppEditor *,
                         X11TextFont *(*resolve)(int, float, int, int), float scale);
#endif
