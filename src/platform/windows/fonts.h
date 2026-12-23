#ifndef ZIRAN_WINDOWS_FONTS_H
#define ZIRAN_WINDOWS_FONTS_H
#include "../../app.h"
#include "../gpu/scene.h"
#include <dwrite_2.h>
#include <stddef.h>
#include <stdint.h>

/* One resolved font: the DirectWrite match behind a stack/size/weight/
 * italic combination, its metrics in layout units, and an identity the mask
 * cache can key on. boost is the extra contrast DirectWrite gives a few
 * families whose strokes are too thin. */
typedef struct WindowsTextFont WindowsTextFont;

struct WindowsTextFont {
  IDWriteFont *font;
  IDWriteFontFace2 *face;
  IDWriteTextFormat *format;
  int stack;
  float size;
  int weight, italic;
  float boost;
  int ascent, descent, gap;
  uint64_t cache_id, used;
};

/* Follows the page's font lists. A list means its first installed family, or the font
 * of Windows' own controls. Returns 1 when a list is new or changed, 0 when not, -1
 * when DirectWrite cannot be used; windows_fonts_error then says why. */
int windows_fonts_set_stacks(const App *app);
const char *windows_fonts_error(void);
/* Adds a font file of the page to a CSS family: TrueType, OpenType, WOFF or WOFF2. It
 * goes before an installed family of that name. Returns 0 when DirectWrite cannot use
 * it. windows_fonts_remove forgets all of them. */
int windows_fonts_add(const char *family, const unsigned char *bytes, size_t length);
void windows_fonts_remove(void);
WindowsTextFont *windows_font(int stack, float size, int weight, int italic);
int windows_text_width(WindowsTextFont *, const char *, size_t, float spacing);
int windows_text_height(WindowsTextFont *);
/* Reads the user's text settings for one display: smooth edges and ClearType on
 * or off, the order of the panel's stripes, gamma and contrast. Returns 1 when they
 * differ from the ones in use, 0 when not, -1 when DirectWrite has none. */
int windows_text_settings(HMONITOR monitor);
/* The gamma factors of those settings, for GpuCapture.text_gamma. */
const float *windows_text_gamma(void);
/* The kind to rasterize where the scene allows ALLOWED: gray when the user
 * turned ClearType off or the text is large enough to be drawn as outlines. */
int windows_text_kind(WindowsTextFont *, float scale, int allowed);
/* How much stronger a mask of KIND is drawn in this color. */
float windows_text_contrast(const WindowsTextFont *, int kind, unsigned long color);
/* Rasterizes a line at its real size, SCALE device pixels per layout unit,
 * into a freshly allocated mask of KIND; the caller owns pixels.pixels.
 * left/top are device pixels from the line's start on the baseline. Glyphs that bring
 * their own colors, such as emoji, are missing there. COLORS has them, a picture of the
 * same size that the caller owns too, or is empty. */
int windows_text_mask(WindowsTextFont *, const char *text, size_t length, float spacing,
                      float scale, int kind, GpuPixels *pixels, GpuPixels *colors,
                      int *left, int *top);
void windows_fonts_close(void);

#endif
