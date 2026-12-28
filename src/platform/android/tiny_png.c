#include "../gpu/premultiply.h"
#include "tiny_png.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

enum { Gray = 0, Rgb = 2, Palette = 3, GrayAlpha = 4, RgbAlpha = 6, KINDS };

typedef struct {
  uint32_t width, height;
  int kind;
  const unsigned char *colors, *alpha;
  size_t color_bytes, alpha_bytes;
  size_t packed; /* the bytes of all IDAT parts */
} TinyPng;

static uint32_t number(const unsigned char *b) {
  return (uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 8 | b[3];
}

/* Collects the parts of a file into PNG and its packed rows into OUT. Another color
 * space than sRGB is left to Java. */
static int parts(const unsigned char *b, size_t length, TinyPng *png,
                 unsigned char out[TINY_PNG_BYTES]) {
  if (length < 33 || length > TINY_PNG_BYTES ||
      memcmp(b, "\x89PNG\r\n\x1a\n\0\0\0\rIHDR", 16) != 0) {
    return 0;
  }
  png->width = number(b + 16);
  png->height = number(b + 20);
  png->kind = b[25];
  if (!png->width || !png->height || png->width > TINY_PNG_PIXELS ||
      png->height > TINY_PNG_PIXELS || png->width * png->height > TINY_PNG_PIXELS ||
      b[24] != 8 || b[26] || b[27] || b[28]) {
    return 0;
  }
  for (size_t at = 33; length - at >= 12;) {
    const uint32_t size = number(b + at);
    const unsigned char *name = b + at + 4, *data = b + at + 8;
    if (size > length - at - 12) {
      return 0;
    }
    if (!memcmp(name, "IEND", 4)) {
      return png->packed > 0;
    }
    if (!memcmp(name, "IDAT", 4)) {
      memcpy(out + png->packed, data, size);
      png->packed += size;
    } else if (!memcmp(name, "PLTE", 4)) {
      png->colors = data;
      png->color_bytes = size;
    } else if (!memcmp(name, "tRNS", 4)) {
      png->alpha = data;
      png->alpha_bytes = size;
    } else if (!(name[0] & 0x20) || !memcmp(name, "iCCP", 4) ||
               !memcmp(name, "gAMA", 4) || !memcmp(name, "cHRM", 4) ||
               !memcmp(name, "cICP", 4)) {
      return 0;
    }
    at += size + 12;
  }
  return 0;
}

static unsigned char predicted(int left, int above, int corner) {
  const int guess = left + above - corner;
  const int l = abs(guess - left), a = abs(guess - above), c = abs(guess - corner);
  return (unsigned char)(l <= a && l <= c ? left : a <= c ? above : corner);
}

/* Undoes the filter of a row, which its first byte names. */
static int unfilter(unsigned char *row, const unsigned char *above, size_t length,
                    size_t step) {
  const int filter = *row++;
  if (filter > 4) {
    return 0;
  }
  for (size_t i = 0; i < length; i++) {
    const int left = i < step ? 0 : row[i - step], up = above ? above[i + 1] : 0;
    const int corner = above && i >= step ? above[i + 1 - step] : 0;
    row[i] += (unsigned char)(filter == 1   ? left
                              : filter == 2 ? up
                              : filter == 3 ? (left + up) / 2
                              : filter == 4 ? predicted(left, up, corner)
                                            : 0);
  }
  return 1;
}

/* One pixel as RGBA. Returns 0 for one that the palette lacks. */
static int color(const TinyPng *png, const unsigned char *in, unsigned char out[4]) {
  switch (png->kind) {
  case Palette:
    if (*in >= png->color_bytes / 3) {
      return 0;
    }
    memcpy(out, png->colors + (size_t)*in * 3, 3);
    out[3] = *in < png->alpha_bytes ? png->alpha[*in] : 255;
    return 1;
  case Gray:
  case GrayAlpha:
    out[0] = out[1] = out[2] = in[0];
    out[3] = png->kind == GrayAlpha ? in[1] : 255;
    return 1;
  default:
    memcpy(out, in, 3);
    out[3] = png->kind == RgbAlpha ? in[3] : 255;
    return 1;
  }
}

int tiny_png(const unsigned char *file, size_t length,
             unsigned char rgba[TINY_PNG_PIXELS * 4], int *width, int *height) {
  static const unsigned char steps[KINDS + 1] = {
      [Gray] = 1, [Rgb] = 3, [Palette] = 1, [GrayAlpha] = 2, [RgbAlpha] = 4};
  unsigned char packed[TINY_PNG_BYTES], rows[TINY_PNG_PIXELS * 5];
  TinyPng png = {0};
  if (!parts(file, length, &png, packed)) {
    return 0;
  }
  const size_t step = png.kind <= KINDS ? steps[png.kind] : 0;
  /* One color that stands for clear is rare, too. */
  if (!step || (png.alpha && png.kind != Palette)) {
    return 0;
  }
  const size_t row = png.width * step + 1;
  uLongf size = sizeof rows;
  if (uncompress(rows, &size, packed, (uLong)png.packed) != Z_OK ||
      size != row * png.height) {
    return 0;
  }
  unsigned char *out = rgba;
  for (uint32_t y = 0; y < png.height; y++) {
    unsigned char *line = rows + y * row;
    if (!unfilter(line, y ? line - row : NULL, row - 1, step)) {
      return 0;
    }
    if (png.kind == RgbAlpha) {
      gpu_premultiply(out, line + 1, png.width);
      out += png.width * 4;
      continue;
    }
    for (uint32_t x = 0; x < png.width; x++, out += 4) {
      if (!color(&png, line + 1 + x * step, out)) {
        return 0;
      }
      for (int i = 0; i < 3; i++) {
        out[i] = (unsigned char)((out[i] * out[3] + 127) / 255);
      }
    }
  }
  *width = (int)png.width;
  *height = (int)png.height;
  return 1;
}
