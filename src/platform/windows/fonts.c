#include "fonts.h"
#include "host.h"
#include <dwrite.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Slice-4 text provider: DirectWrite resolves each font stack to one family
 * (the first name the system collection knows, else the collection's first
 * family) and glyph masks rasterize grayscale — NATURAL antialiasing, whose
 * coverage DirectWrite reports through the ClearType 3x1 texture (three
 * subpixel bytes per pixel), averaged here into one grayscale byte per
 * pixel; the 1x1 alias texture only carries ink under ALIASED rendering.
 * dwrite.dll loads at runtime like the DPI helper, so GUI builds carry no
 * import library. Metrics, measurement and rasterization all come from the
 * same resolved font and size, and scene pixels are DirectWrite DIPs
 * one-to-one because the DPI helper keeps the window unscaled. */

enum { FONT_SETS = 64, FAMILY_MAX = 64 };

typedef HRESULT (WINAPI *DWriteCreateFactoryFn)(DWRITE_FACTORY_TYPE, REFIID,
                                                IUnknown **);

static const IID windows_dwrite_factory_iid = {
    0xb859ee5a, 0xd838, 0x4b5b, {0xa2, 0xe8, 0x1a, 0xdc, 0x7d, 0x93, 0xdb, 0x48}};

static struct {
  IDWriteFactory *factory;
  IDWriteFontCollection *collection;
  WCHAR fallback[FAMILY_MAX];
  int stacks;
  WCHAR family[64][FAMILY_MAX];
  WindowsTextFont table[FONT_SETS];
  size_t used;
  uint64_t clock, next_id;
  int failed;
} fonts;

static int windows_fonts_init(void) {
  if (fonts.factory || fonts.failed) {
    return fonts.factory != NULL;
  }
  HMODULE library = LoadLibraryW(L"dwrite.dll");
  DWriteCreateFactoryFn create =
      library ? (DWriteCreateFactoryFn)(void *)GetProcAddress(
                    library, "DWriteCreateFactory")
              : NULL;
  if (!create ||
      FAILED(create(DWRITE_FACTORY_TYPE_SHARED, &windows_dwrite_factory_iid,
                    (IUnknown **)&fonts.factory)) ||
      !fonts.factory ||
      FAILED(fonts.factory->lpVtbl->GetSystemFontCollection(
          fonts.factory, &fonts.collection, FALSE)) ||
      !fonts.collection) {
    fonts.failed = 1;
    return 0;
  }
  IDWriteFontFamily *family = NULL;
  if (FAILED(fonts.collection->lpVtbl->GetFontFamily(fonts.collection, 0,
                                                     &family)) ||
      !family) {
    fonts.failed = 1;
    return 0;
  }
  IDWriteLocalizedStrings *names = NULL;
  if (SUCCEEDED(family->lpVtbl->GetFamilyNames(family, &names)) && names) {
    UINT32 length = 0;
    if (SUCCEEDED(names->lpVtbl->GetStringLength(names, 0, &length)) &&
        length < FAMILY_MAX) {
      names->lpVtbl->GetString(names, 0, fonts.fallback, length + 1);
      fonts.fallback[length] = 0;
    }
    names->lpVtbl->Release(names);
  }
  family->lpVtbl->Release(family);
  return 1;
}

int windows_fonts_set_stacks(const App *app) {
  if (!windows_fonts_init()) {
    return 0;
  }
  fonts.stacks = app->nfontstacks < 64 ? app->nfontstacks : 64;
  for (int stack = 0; stack < fonts.stacks; stack++) {
    fonts.family[stack][0] = 0;
    for (int i = 0; i < 8 && i < app->fontstack_len[stack]; i++) {
      const char *name = app->fontstacks[stack][i];
      if (!*name) {
        continue;
      }
      WCHAR wide[FAMILY_MAX];
      if (MultiByteToWideChar(CP_UTF8, 0, name, -1, wide, FAMILY_MAX) <= 0) {
        continue;
      }
      UINT32 index = 0;
      BOOL exists = FALSE;
      fonts.collection->lpVtbl->FindFamilyName(fonts.collection, wide, &index,
                                               &exists);
      if (exists) {
        lstrcpynW(fonts.family[stack], wide, FAMILY_MAX);
        break;
      }
    }
  }
  return 1;
}

static void windows_font_release(WindowsTextFont *font) {
  if (font->face) {
    font->face->lpVtbl->Release(font->face);
  }
  if (font->font) {
    font->font->lpVtbl->Release(font->font);
  }
  memset(font, 0, sizeof *font);
}

static DWRITE_FONT_WEIGHT windows_font_weight(int weight) {
  int value = weight == 1 ? 700 : weight >= 10 ? weight * 10 : 400;
  return (DWRITE_FONT_WEIGHT)(value > 1000 ? 1000 : value);
}

static const WCHAR *fallback_family(int stack) {
  if (stack >= 0 && stack < fonts.stacks && fonts.family[stack][0]) {
    return fonts.family[stack];
  }
  return fonts.fallback;
}

WindowsTextFont *windows_font(int stack, int size, int weight, int italic) {
  if (size < 1 || !windows_fonts_init()) {
    return NULL;
  }
  for (size_t i = 0; i < fonts.used; i++) {
    WindowsTextFont *entry = fonts.table + i;
    if (entry->face && entry->stack == stack && entry->size == size &&
        entry->weight == weight && entry->italic == italic) {
      entry->used = ++fonts.clock;
      return entry;
    }
  }
  WindowsTextFont *slot = fonts.table;
  if (fonts.used < FONT_SETS) {
    slot = fonts.table + fonts.used++;
  } else {
    for (size_t i = 1; i < FONT_SETS; i++) {
      if (fonts.table[i].used < slot->used) {
        slot = fonts.table + i;
      }
    }
    windows_font_release(slot);
  }
  const WCHAR *name = fallback_family(stack);
  UINT32 index = 0;
  BOOL exists = FALSE;
  fonts.collection->lpVtbl->FindFamilyName(fonts.collection, name, &index,
                                           &exists);
  if (!exists) {
    index = 0;
  }
  IDWriteFontFamily *family = NULL;
  if (FAILED(fonts.collection->lpVtbl->GetFontFamily(fonts.collection, index,
                                                     &family)) ||
      !family) {
    return NULL;
  }
  IDWriteFont *match = NULL;
  HRESULT found = family->lpVtbl->GetFirstMatchingFont(
      family, windows_font_weight(weight), DWRITE_FONT_STRETCH_NORMAL,
      italic ? DWRITE_FONT_STYLE_ITALIC : DWRITE_FONT_STYLE_NORMAL, &match);
  family->lpVtbl->Release(family);
  if (FAILED(found) || !match) {
    return NULL;
  }
  DWRITE_FONT_METRICS metrics;
  match->lpVtbl->GetMetrics(match, &metrics);
  IDWriteFontFace *face = NULL;
  if (FAILED(match->lpVtbl->CreateFontFace(match, &face)) || !face) {
    match->lpVtbl->Release(match);
    return NULL;
  }
  float em = (float)size / metrics.designUnitsPerEm;
  *slot = (WindowsTextFont){.font = match,
                            .face = face,
                            .stack = stack,
                            .size = size,
                            .weight = weight,
                            .italic = italic,
                            .em = em,
                            .ascent = metrics.ascent * em > 1
                                          ? (int)(metrics.ascent * em + 0.5f)
                                          : 1,
                            .descent = metrics.descent * em > 1
                                           ? (int)(metrics.descent * em + 0.5f)
                                           : 1,
                            .cache_id = ++fonts.next_id,
                            .used = ++fonts.clock};
  return slot;
}

/* UTF-8 into codepoints; broken sequences arrive as the replacement
 * character so the width stays a plain sum over the string. */
static size_t windows_codepoints(const char *text, size_t length, UINT32 *out,
                                 size_t max) {
  size_t count = 0;
  for (size_t i = 0; i < length && count < max;) {
    unsigned char first = (unsigned char)text[i];
    int extra = first < 0x80    ? 0
                : first >= 0xf0 ? 3
                : first >= 0xe0 ? 2
                : first >= 0xc0 ? 1
                                : -1;
    if (extra < 0 || i + (size_t)extra >= length) {
      out[count++] = 0xfffd;
      i++;
      continue;
    }
    UINT32 point = first & (UINT32)(0x7f >> extra);
    int whole = 1;
    for (int k = 1; k <= extra; k++) {
      unsigned char byte = (unsigned char)text[i + k];
      if ((byte & 0xc0) != 0x80) {
        whole = 0;
        break;
      }
      point = (point << 6) | (byte & 0x3f);
    }
    if (whole) {
      out[count++] = point;
      i += (size_t)extra + 1;
    } else {
      out[count++] = 0xfffd;
      i++;
    }
  }
  return count;
}

int windows_text_width(WindowsTextFont *font, const char *text, size_t length,
                       float spacing) {
  if (!font || !font->face || !length) {
    return 0;
  }
  UINT32 points[512];
  UINT16 glyphs[512];
  DWRITE_GLYPH_METRICS metrics[512];
  size_t count = windows_codepoints(text, length, points, 512);
  double total = 0;
  for (size_t start = 0; start < count; start += 512) {
    size_t chunk = count - start < 512 ? count - start : 512;
    if (FAILED(font->face->lpVtbl->GetGlyphIndices(font->face,
                                                   points + start, (UINT32)chunk,
                                                   glyphs))) {
      return 0;
    }
    if (FAILED(font->face->lpVtbl->GetDesignGlyphMetrics(
            font->face, glyphs, (UINT32)chunk, metrics, FALSE))) {
      return 0;
    }
    for (size_t i = 0; i < chunk; i++) {
      total += metrics[i].advanceWidth;
    }
  }
  total = total * font->em + (double)spacing * (count - 1);
  return (int)(total + 0.5);
}

int windows_text_height(WindowsTextFont *font) {
  return font ? font->ascent + font->descent : 0;
}

int windows_text_mask(WindowsTextFont *font, const char *text, size_t length,
                      float spacing, GpuPixels *pixels, int *left, int *top) {
  *pixels = (GpuPixels){0};
  *left = 0;
  *top = font ? font->ascent : 0;
  if (!font || !font->face || !font->em || !length || !fonts.factory) {
    return 1;
  }
  UINT32 stack_points[512];
  UINT16 stack_glyphs[512];
  DWRITE_GLYPH_METRICS stack_metrics[512];
  FLOAT stack_advances[512];
  UINT32 *points = stack_points;
  UINT16 *glyphs = stack_glyphs;
  DWRITE_GLYPH_METRICS *metrics = stack_metrics;
  FLOAT *advances = stack_advances;
  if (length > 512) {
    points = malloc(length * sizeof *points);
    glyphs = malloc(length * sizeof *glyphs);
    metrics = malloc(length * sizeof *metrics);
    advances = malloc(length * sizeof *advances);
    if (!points || !glyphs || !metrics || !advances) {
      free(points);
      free(glyphs);
      free(metrics);
      free(advances);
      return 0;
    }
  }
  size_t count = windows_codepoints(text, length, points, length);
  if (!count ||
      FAILED(font->face->lpVtbl->GetGlyphIndices(font->face, points,
                                                 (UINT32)count, glyphs)) ||
      FAILED(font->face->lpVtbl->GetDesignGlyphMetrics(font->face, glyphs,
                                                       (UINT32)count, metrics,
                                                       FALSE))) {
    if (points != stack_points) {
      free(points);
      free(glyphs);
      free(metrics);
      free(advances);
    }
    return 0;
  }
  for (size_t i = 0; i < count; i++) {
    advances[i] = metrics[i].advanceWidth * font->em +
                  (i + 1 < count ? spacing : 0.0f);
  }
  DWRITE_GLYPH_RUN run = {font->face, (float)font->size, (UINT32)count, glyphs,
                          advances, NULL, FALSE, 0};
  IDWriteGlyphRunAnalysis *analysis = NULL;
  if (FAILED(fonts.factory->lpVtbl->CreateGlyphRunAnalysis(
          fonts.factory, &run, 1.0f, NULL, DWRITE_RENDERING_MODE_NATURAL,
          DWRITE_MEASURING_MODE_NATURAL, 0.0f, 0.0f, &analysis)) ||
      !analysis) {
    if (points != stack_points) {
      free(points);
      free(glyphs);
      free(metrics);
      free(advances);
    }
    return 0;
  }
  if (points != stack_points) {
    free(points);
    free(glyphs);
    free(metrics);
    free(advances);
  }
  RECT bounds = {0, 0, 0, 0};
  int ok = FAILED(analysis->lpVtbl->GetAlphaTextureBounds(
              analysis, DWRITE_TEXTURE_CLEARTYPE_3x1, &bounds))
               ? 0
               : 1;
  if (ok && bounds.left < bounds.right && bounds.top < bounds.bottom) {
    bounds.left--;
    bounds.top--;
    bounds.right++;
    bounds.bottom++;
    int w = bounds.right - bounds.left;
    int h = bounds.bottom - bounds.top;
    unsigned char *mask = calloc((size_t)w * h, 1);
    unsigned char *sub = malloc((size_t)w * 3 * h);
    if (sub && FAILED(analysis->lpVtbl->CreateAlphaTexture(
                    analysis, DWRITE_TEXTURE_CLEARTYPE_3x1, &bounds, sub,
                    (UINT32)(w * 3 * h)))) {
      free(sub);
      sub = NULL;
    }
    if (sub) {
      /* NATURAL coverage arrives as three subpixel bytes per pixel
       * (ClearType texture); average them into one grayscale byte. */
      for (int i = 0; i < w * h; i++) {
        mask[i] = (unsigned char)((sub[i * 3] + sub[i * 3 + 1] +
                                   sub[i * 3 + 2]) / 3);
      }
      *pixels = (GpuPixels){mask, w, h, (size_t)w, 1};
      *left = bounds.left;
      *top = font->ascent + bounds.top;
    } else {
      ok = 0;
      free(mask);
    }
    free(sub);
  }
  analysis->lpVtbl->Release(analysis);
  return ok;
}

void windows_fonts_close(void) {
  for (size_t i = 0; i < FONT_SETS; i++) {
    windows_font_release(fonts.table + i);
  }
  fonts.used = 0;
  fonts.clock = 0;
  if (fonts.collection) {
    fonts.collection->lpVtbl->Release(fonts.collection);
    fonts.collection = NULL;
  }
  if (fonts.factory) {
    fonts.factory->lpVtbl->Release(fonts.factory);
    fonts.factory = NULL;
  }
  memset(fonts.family, 0, sizeof fonts.family);
  fonts.stacks = 0;
  fonts.failed = 0;
}
