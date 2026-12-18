#ifndef ZIRAN_WINDOWS_FONTS_H
#define ZIRAN_WINDOWS_FONTS_H
#include "../../app.h"
#include "../gpu/scene.h"
#include <dwrite.h>
#include <stddef.h>
#include <stdint.h>

/* One resolved font: the DirectWrite match behind a stack/size/weight/
 * italic combination, its scaled pixel metrics, and an identity the mask
 * cache can key on. */
typedef struct WindowsTextFont WindowsTextFont;
struct WindowsTextFont {
  IDWriteFont *font;
  IDWriteFontFace *face;
  int stack, size, weight, italic;
  float em;
  int ascent, descent;
  uint64_t cache_id, used;
};

int windows_fonts_set_stacks(const App *app);
WindowsTextFont *windows_font(int stack, int size, int weight, int italic);
int windows_text_width(WindowsTextFont *, const char *, size_t, float spacing);
int windows_text_height(WindowsTextFont *);
/* Rasterizes grayscale coverage into a freshly allocated single-channel
 * mask; the caller owns pixels.pixels. left/top offset the mask from the
 * draw position, with the baseline one ascent below the position's y. */
int windows_text_mask(WindowsTextFont *, const char *text, size_t length,
                      float spacing, GpuPixels *pixels, int *left, int *top);
void windows_fonts_close(void);

#endif
