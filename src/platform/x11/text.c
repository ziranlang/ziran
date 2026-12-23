#include "text.h"
#include "../../bundle_format.h"
#include <cairo-ft.h>
#include <cairo-xlib.h>
#include <hb.h>
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

enum {
  TEXT_CACHE_SLOTS = 128,
  TEXT_CACHE_BYTES = 128,
  WIDTH_CACHE_SETS = 4096,
  WIDTH_CACHE_WAYS = 4,
  WIDTH_CACHE_BYTES = 256
};

typedef struct {
  uint64_t hash, font_id;
  float spacing;
  int width, ink_top, ink_bottom;
  unsigned short length, capacity;
  unsigned char width_valid, ink_valid;
  char text[];
} TextMetrics;

static TextMetrics *widths[WIDTH_CACHE_SETS][WIDTH_CACHE_WAYS];
static size_t font_count;
static int web_fonts;
static cairo_font_options_t *display_options;

void x11_text_web_fonts(int enabled) {
  web_fonts = enabled;
}

void x11_text_display(void) {
  Display *display = display_options ? NULL : XOpenDisplay(NULL);
  if (!display) {
    return;
  }
  int screen = DefaultScreen(display);
  cairo_surface_t *surface = cairo_xlib_surface_create(
      display, RootWindow(display, screen), DefaultVisual(display, screen), 1, 1);
  display_options = cairo_font_options_create();
  cairo_surface_get_font_options(surface, display_options);
  cairo_surface_destroy(surface);
  /* A letter's mask has one coverage per pixel. */
  if (cairo_font_options_get_antialias(display_options) == CAIRO_ANTIALIAS_SUBPIXEL) {
    cairo_font_options_set_antialias(display_options, CAIRO_ANTIALIAS_GRAY);
  }
  XCloseDisplay(display);
}

int x11_text_emoji_family(const char *family) {
  FcPattern *pattern = FcPatternCreate();
  if (!pattern) {
    abort();
  }
  FcPatternAddString(pattern, FC_FAMILY, (const FcChar8 *)family);
  FcConfigSubstitute(NULL, pattern, FcMatchPattern);
  FcChar8 *name;
  int emoji = 0;
  for (int i = 0;
       !emoji && FcPatternGetString(pattern, FC_FAMILY, i, &name) == FcResultMatch;
       i++) {
    emoji = !strcmp((const char *)name, "emoji");
  }
  FcPatternDestroy(pattern);
  return emoji;
}

static uint64_t next_font_id;

struct X11TextCache {
  PangoLayout *layout;
  size_t length;
  float spacing;
  char text[TEXT_CACHE_BYTES];
};

/* Pango uses the same Fontconfig matching and shaping as GTK. Reuse the
 * same shaped layout for measurement and paint when short text repeats. */
X11TextFont *x11_text_font_open(const char *families, float size, int weight,
                                int italic) {
  X11TextFont *font = calloc(1, sizeof *font);
  if (!font) {
    abort();
  }
  PangoFontMap *map = pango_cairo_font_map_get_default();
  PangoContext *context = pango_font_map_create_context(map);
  PangoFontDescription *description = pango_font_description_new();
  if (web_fonts) {
    /* CSS optical sizing follows the used font size in CSS pixels. */
    char number[G_ASCII_DTOSTR_BUF_SIZE], variation[sizeof number + 5];
    g_ascii_dtostr(number, sizeof number, size);
    snprintf(variation, sizeof variation, "opsz=%s", number);
    pango_font_description_set_variations(description, variation);
    pango_context_set_round_glyph_positions(context, FALSE);
  } else if (display_options) {
    pango_cairo_context_set_font_options(context, display_options);
  }
  pango_font_description_set_family(description, families);
  pango_font_description_set_absolute_size(description, (double)size * PANGO_SCALE);
  pango_font_description_set_weight(description, weight);
  pango_font_description_set_style(description,
                                   italic ? PANGO_STYLE_ITALIC : PANGO_STYLE_NORMAL);
  pango_context_set_font_description(context, description);
  PangoFontMetrics *metrics = pango_context_get_metrics(
      context, description, pango_context_get_language(context));
  font_count++;
  font->cache_id = ++next_font_id;
  font->ascent = PANGO_PIXELS_CEIL(pango_font_metrics_get_ascent(metrics));
  font->descent = PANGO_PIXELS_CEIL(pango_font_metrics_get_descent(metrics));
  font->height = font->ascent + font->descent;
  PangoFont *face = pango_context_load_font(context, description);
  hb_font_extents_t line;
  if (face && hb_font_get_h_extents(pango_font_get_hb_font(face), &line)) {
    font->above = PANGO_PIXELS(line.ascender);
    font->below = PANGO_PIXELS(-line.descender);
    font->gap = PANGO_PIXELS(line.line_gap);
  } else {
    font->above = font->ascent;
    font->below = font->descent;
  }
  if (face) {
    g_object_unref(face);
  }
  font->layout = pango_layout_new(context);
  pango_layout_set_single_paragraph_mode(font->layout, TRUE);
  pango_font_metrics_unref(metrics);
  pango_font_description_free(description);
  g_object_unref(context);
  return font;
}

void x11_text_font_close(X11TextFont *font) {
  if (font) {
    if (font->cache) {
      for (size_t i = 0; i < TEXT_CACHE_SLOTS; i++) {
        if (font->cache[i].layout) {
          g_object_unref(font->cache[i].layout);
        }
      }
      free(font->cache);
    }
    g_object_unref(font->layout);
    free(font);
    if (!--font_count) {
      for (size_t i = 0; i < WIDTH_CACHE_SETS; i++) {
        for (size_t j = 0; j < WIDTH_CACHE_WAYS && widths[i][j]; j++) {
          free(widths[i][j]);
          widths[i][j] = NULL;
        }
      }
    }
  }
}

static void set_spacing(PangoLayout *layout, float spacing) {
  PangoAttrList *attributes = pango_attr_list_new();
  if (spacing) {
    pango_attr_list_insert(
        attributes, pango_attr_letter_spacing_new((int)lroundf(spacing * PANGO_SCALE)));
  }
  pango_layout_set_attributes(layout, attributes);
  pango_attr_list_unref(attributes);
}

static PangoLayout *prepare(X11TextFont *font, const char *text, size_t length,
                            float spacing) {
  if (length > INT_MAX || !isfinite(spacing) ||
      fabs((double)spacing * PANGO_SCALE) > INT_MAX) {
    abort();
  }
  if (length >= TEXT_CACHE_BYTES) {
    if (font->spacing != spacing) {
      set_spacing(font->layout, spacing);
      font->spacing = spacing;
    }
    pango_layout_set_text(font->layout, text, (int)length);
    return font->layout;
  }
  if (!font->cache) {
    font->cache = calloc(TEXT_CACHE_SLOTS, sizeof *font->cache);
    if (!font->cache) {
      abort();
    }
  }
  uint32_t hash = 2166136261u ^ (uint32_t)lroundf(spacing * PANGO_SCALE);
  for (size_t i = 0; i < length; i++) {
    hash = (hash ^ (unsigned char)text[i]) * 16777619u;
  }
  X11TextCache *entry = &font->cache[hash % TEXT_CACHE_SLOTS];
  if (entry->layout && entry->length == length && entry->spacing == spacing &&
      !memcmp(entry->text, text, length)) {
    return entry->layout;
  }
  if (!entry->layout) {
    entry->layout = pango_layout_new(pango_layout_get_context(font->layout));
    pango_layout_set_single_paragraph_mode(entry->layout, TRUE);
  }
  if (entry->spacing != spacing) {
    set_spacing(entry->layout, spacing);
    entry->spacing = spacing;
  }
  memcpy(entry->text, text, length);
  entry->length = length;
  pango_layout_set_text(entry->layout, text, (int)length);
  return entry->layout;
}

/* Metrics live longer than the shaped layouts. Wrapping measures prefixes
 * that are never painted, and scroll damage reuses ink extents after a move. */
static TextMetrics *text_metrics(X11TextFont *font, const char *text, size_t length,
                                 float spacing) {
  if (length > WIDTH_CACHE_BYTES) {
    return NULL;
  }
  uint32_t tracking;
  memcpy(&tracking, &spacing, sizeof tracking);
  uint64_t hash = font->cache_id ^ ((uint64_t)tracking << 32) ^ length;
  size_t at = 0;
  while (at + sizeof(uint64_t) <= length) {
    uint64_t chunk;
    memcpy(&chunk, text + at, sizeof chunk);
    hash = (hash ^ chunk) * UINT64_C(0x9e3779b185ebca87);
    at += sizeof chunk;
  }
  uint64_t tail = 0;
  memcpy(&tail, text + at, length - at);
  hash = (hash ^ tail) * UINT64_C(0x9e3779b185ebca87);
  /* Mix the high bytes of the tail too. Numbered labels often differ only
   * there, so selecting the low bits directly thrashes a single set. */
  hash ^= hash >> 33;
  hash *= UINT64_C(0xff51afd7ed558ccd);
  hash ^= hash >> 33;
  TextMetrics **set = widths[hash % WIDTH_CACHE_SETS];
  size_t i = 0;
  while (i < WIDTH_CACHE_WAYS && set[i]) {
    TextMetrics *entry = set[i];
    if (entry->hash == hash && entry->font_id == font->cache_id &&
        entry->length == length && entry->spacing == spacing &&
        !memcmp(entry->text, text, length)) {
      if (i) {
        memmove(set + 1, set, i * sizeof *set);
        set[0] = entry;
      }
      return entry;
    }
    i++;
  }
  /* Reuse the least recently used allocation when the set is full. */
  if (i == WIDTH_CACHE_WAYS) {
    i--;
  }
  TextMetrics *entry = set[i];
  if (!entry || entry->capacity < length) {
    entry = realloc(entry, sizeof *entry + length);
    if (!entry) {
      abort();
    }
    entry->capacity = length;
  }
  memmove(set + 1, set, i * sizeof *set);
  set[0] = entry;
  entry->hash = hash;
  entry->font_id = font->cache_id;
  entry->length = length;
  entry->spacing = spacing;
  entry->width_valid = entry->ink_valid = 0;
  memcpy(entry->text, text, length);
  return entry;
}

PangoLayout *x11_text_layout(X11TextFont *font, const char *text, size_t length,
                             float spacing) {
  return prepare(font, text, length, spacing);
}

int x11_text_width(X11TextFont *font, const char *text, size_t length, float spacing) {
  TextMetrics *entry = text_metrics(font, text, length, spacing);
  if (entry && entry->width_valid) {
    return entry->width;
  }
  int width;
  PangoLayout *layout = prepare(font, text, length, spacing);
  if (web_fonts) {
    pango_layout_get_size(layout, &width, NULL);
    width = PANGO_PIXELS(width);
  } else {
    pango_layout_get_pixel_size(layout, &width, NULL);
  }
  if (entry) {
    entry->width = width;
    entry->width_valid = 1;
  }
  return width;
}

int x11_text_ink_y(X11TextFont *font, const char *text, float spacing, int baseline,
                   int *top, int *bottom) {
  size_t length = strlen(text);
  TextMetrics *entry = text_metrics(font, text, length, spacing);
  int ink_top = 0, ink_bottom = 0;
  if (entry && entry->ink_valid) {
    ink_top = entry->ink_top;
    ink_bottom = entry->ink_bottom;
  } else {
    PangoLayout *layout = prepare(font, text, length, spacing);
    PangoRectangle ink;
    pango_layout_get_extents(layout, &ink, NULL);
    if (ink.height > 0) {
      int origin = pango_layout_get_baseline(layout);
      ink_top = PANGO_PIXELS_FLOOR(ink.y - origin) - 1;
      ink_bottom = PANGO_PIXELS_CEIL(ink.y + ink.height - origin) + 1;
    }
    if (entry) {
      entry->ink_top = ink_top;
      entry->ink_bottom = ink_bottom;
      entry->ink_valid = 1;
    }
  }
  if (ink_top == ink_bottom) {
    return 0;
  }
  *top = baseline + ink_top;
  *bottom = baseline + ink_bottom;
  return 1;
}

static int font_colored(PangoFont *font) {
  cairo_scaled_font_t *scaled =
      font ? pango_cairo_font_get_scaled_font(PANGO_CAIRO_FONT(font)) : NULL;
  if (!scaled || cairo_scaled_font_get_type(scaled) != CAIRO_FONT_TYPE_FT) {
    return 0;
  }
  FT_Face face = cairo_ft_scaled_font_lock_face(scaled);
  int colored = face && FT_HAS_COLOR(face);
  if (face) {
    cairo_ft_scaled_font_unlock_face(scaled);
  }
  return colored;
}

int x11_text_colored(X11TextFont *font, const char *text, size_t length,
                     float spacing) {
  PangoLayoutIter *runs = pango_layout_get_iter(prepare(font, text, length, spacing));
  int colored = 0;
  do {
    PangoLayoutRun *run = pango_layout_iter_get_run_readonly(runs);
    colored = run && font_colored(run->item->analysis.font);
  } while (!colored && pango_layout_iter_next_run(runs));
  pango_layout_iter_free(runs);
  return colored;
}

XftColor x11_text_ink(unsigned long color) {
  uint32_t c = style_argb(color);
  return (XftColor){.color = {(unsigned short)(((c >> 16) & 255) * 257),
                              (unsigned short)(((c >> 8) & 255) * 257),
                              (unsigned short)((c & 255) * 257),
                              (unsigned short)((c >> 24) * 257)}};
}

void x11_text_draw(cairo_t *draw, X11TextFont *font, const XftColor *color, double x,
                   double baseline, const char *text, size_t length, float spacing) {
  PangoLayout *layout = prepare(font, text, length, spacing);
  cairo_surface_t *surface = cairo_get_target(draw);
  cairo_surface_mark_dirty(surface);
  cairo_save(draw);
  cairo_set_source_rgba(draw, color->color.red / 65535.0, color->color.green / 65535.0,
                        color->color.blue / 65535.0, color->color.alpha / 65535.0);
  cairo_move_to(draw, x,
                baseline - pango_layout_get_baseline(layout) / (double)PANGO_SCALE);
  pango_cairo_show_layout(draw, layout);
  cairo_restore(draw);
  cairo_surface_flush(surface);
}
