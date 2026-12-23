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
  int above, below, gap; /* The font's own ascent, descent and line gap, rounded. */
  float spacing;
} X11TextFont;

void x11_text_web_fonts(int enabled);
/* Takes the smoothing and hinting of letters from the display, as GTK does. */
void x11_text_display(void);
/* Whether Fontconfig counts a family as an emoji font. In a list it would prefer such a
 * font for the letters too; Pango finds the one for emoji without its name. */
int x11_text_emoji_family(const char *family);
X11TextFont *x11_text_font_open(const char *families, float size, int weight,
                                int italic);
void x11_text_font_close(X11TextFont *);
int x11_text_width(X11TextFont *, const char *, size_t, float spacing);
PangoLayout *x11_text_layout(X11TextFont *, const char *, size_t, float spacing);
int x11_text_ink_y(X11TextFont *, const char *, float spacing, int baseline, int *top,
                   int *bottom);
/* Whether a font of this line brings its own colors, as those of emoji do. */
int x11_text_colored(X11TextFont *, const char *, size_t, float spacing);
/* A color of the shared scene, with its alpha. */
XftColor x11_text_ink(unsigned long color);
void x11_text_draw(cairo_t *, X11TextFont *, const XftColor *, double x,
                   double baseline, const char *, size_t, float spacing);

#endif
