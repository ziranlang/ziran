#ifndef ZIRAN_X11_TEXT_H
#define ZIRAN_X11_TEXT_H

#include <X11/Xft/Xft.h>
#include <pango/pangocairo.h>
#include <stddef.h>
#include <stdint.h>

typedef struct X11TextCache X11TextCache;

typedef struct {
  PangoLayout *layout;
  X11TextCache *cache;
  uint64_t cache_id;
  int ascent;
  int descent;
  int height;
  float spacing;
} X11TextFont;

void x11_text_web_fonts(int enabled);
X11TextFont *x11_text_font_open(const char *families, int size, int weight, int italic);
void x11_text_font_close(X11TextFont *);
int x11_text_width(X11TextFont *, const char *, size_t, float spacing);
PangoLayout *x11_text_layout(X11TextFont *, const char *, size_t, float spacing);
int x11_text_ink_y(X11TextFont *, const char *, float spacing, int baseline, int *top,
                   int *bottom);
void x11_text_draw(cairo_t *, X11TextFont *, const XftColor *, double x,
                   double baseline, const char *, size_t, float spacing);

#endif
