#include "gpu_capture.h"
#include "../../platform.h"
#include "../../ui/text_input.h"
#include "../../ui/text_layout.h"
#include <emscripten.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void web_text_measure(const char *, double, double, const char *, float *);
int web_text_draw(const char *, double, double, const char *, double, double, int, int,
                  unsigned char *);
void web_text_colors(const char *, int, int, unsigned char *, unsigned char *);

enum { TEXT_ENTRIES = 1024, TEXT_BYTES = 16 << 20 };

typedef struct {
  char *key;
  size_t length;
  uint64_t hash, used;
  GpuImage *mask, *colors; /* the text's own color, and emoji */
  float metrics[7];
  size_t bytes;
} TextRaster;

static struct {
  TextRaster *entries;
  size_t count, capacity, bytes;
  uint64_t clock;
} texts;

static uint64_t hash(const char *p, size_t n) {
  uint64_t h = 14695981039346656037ull;
  for (size_t i = 0; i < n; i++) {
    h = (h ^ (unsigned char)p[i]) * 1099511628211ull;
  }
  return h;
}

static void evict(size_t bytes) {
  while (texts.count &&
         (texts.count == TEXT_ENTRIES || texts.bytes + bytes > TEXT_BYTES)) {
    size_t oldest = 0;
    for (size_t i = 1; i < texts.count; i++) {
      if (texts.entries[i].used < texts.entries[oldest].used) {
        oldest = i;
      }
    }
    TextRaster *t = &texts.entries[oldest];
    texts.bytes -= t->bytes;
    free(t->key);
    gpu_image_release(t->mask);
    gpu_image_release(t->colors);
    *t = texts.entries[--texts.count];
  }
}

/* Draws one line into its mask and, where glyphs bring colors, a picture of those. */
static int rasterize(TextRaster *t, const char *font, float spacing, float scale,
                     const char *value) {
  int width = (int)t->metrics[2], height = (int)t->metrics[3];
  if (width <= 0 || height <= 0 || width > 16384 || height > 16384) {
    return 0;
  }
  t->bytes = (size_t)width * (size_t)height;
  unsigned char *mask = malloc(t->bytes), *colors = NULL;
  int ok = mask != NULL;
  if (ok && web_text_draw(font, spacing, scale, value, t->metrics[0], t->metrics[1],
                          width, height, mask)) {
    colors = malloc(t->bytes * 4);
    ok = colors != NULL;
    if (ok) {
      web_text_colors(value, width, height, mask, colors);
      t->colors = gpu_image_create(
          &(GpuPixels){colors, width, height, (size_t)width * 4, GPU_COLOR});
      ok = t->colors != NULL;
      t->bytes *= 5;
    }
  }
  if (ok) {
    t->mask =
        gpu_image_create(&(GpuPixels){mask, width, height, (size_t)width, GPU_MASK});
  }
  free(mask);
  free(colors);
  if (!t->mask) {
    gpu_image_release(t->colors);
    return 0;
  }
  return 1;
}

void web_gpu_forget_text(void) {
  evict(TEXT_BYTES);
}

static const TextRaster *raster(const char *font, float spacing, float scale,
                                const char *value) {
  char numbers[64];
  int prefix = snprintf(numbers, sizeof numbers, "\n%.4f %.4f\n", spacing, scale);
  size_t font_length = strlen(font), value_length = strlen(value);
  size_t length = font_length + (size_t)prefix + value_length;
  char *key = malloc(length + 1);
  if (!key) {
    return NULL;
  }
  memcpy(key, font, font_length);
  memcpy(key + font_length, numbers, (size_t)prefix);
  memcpy(key + font_length + prefix, value, value_length + 1);
  uint64_t h = hash(key, length);
  for (size_t i = 0; i < texts.count; i++) {
    TextRaster *t = &texts.entries[i];
    if (t->hash == h && t->length == length && !memcmp(t->key, key, length)) {
      free(key);
      t->used = ++texts.clock;
      return t;
    }
  }
  TextRaster entry = {.key = key, .length = length, .hash = h};
  web_text_measure(font, spacing, scale, value, entry.metrics);
  if (!rasterize(&entry, font, spacing, scale, value)) {
    free(key);
    return NULL;
  }
  evict(entry.bytes);
  if (texts.count == texts.capacity) {
    size_t capacity = texts.capacity ? texts.capacity * 2 : 64;
    TextRaster *grown = realloc(texts.entries, capacity * sizeof *grown);
    if (!grown) {
      free(entry.key);
      gpu_image_release(entry.mask);
      gpu_image_release(entry.colors);
      return NULL;
    }
    texts.entries = grown;
    texts.capacity = capacity;
  }
  entry.used = ++texts.clock;
  texts.entries[texts.count] = entry;
  texts.bytes += entry.bytes;
  return &texts.entries[texts.count++];
}

static int emit(GpuBuilder *b, const TextRaster *t, const AppText *text, float scale,
                float x0, float y0) {
  float width = t->metrics[2], height = t->metrics[3];
  float left = 0, top = 0, right = width, bottom = height;
  if (text->clip_w > 0) {
    left = floorf(fmaxf(0, (text->clip_x - x0) * scale));
    top = floorf(fmaxf(0, (text->clip_y - y0) * scale));
    right = ceilf(fminf(width, (text->clip_x + text->clip_w - x0) * scale));
    bottom = ceilf(fminf(height, (text->clip_y + text->clip_h - y0) * scale));
  }
  if (right <= left || bottom <= top) {
    return 1;
  }
  float x = x0 + left / scale, y = y0 + top / scale;
  float w = (right - left) / scale, h = (bottom - top) / scale;
  float u0 = left / width, v0 = top / height, u1 = right / width, v1 = bottom / height;
  return (!t->colors || gpu_builder_text_colors(b, t->colors, text->color, x, y, w, h,
                                                u0, v0, u1, v1)) &&
         gpu_builder_glyph_image(b, t->mask, x, y, w, h, text->color, u0, v0, u1, v1);
}

void web_gpu_font(char *out, size_t capacity, const char *family, float size,
                  int weight, int italic) {
  snprintf(out, capacity, "%s%d %gpx %s", italic ? "italic " : "",
           weight == 1    ? 700
           : weight >= 10 ? weight * 10
                          : 400,
           size, family);
}

int web_gpu_capture_text(void *user, GpuBuilder *b, const AppText *text) {
  WebGpuCapture *host = user;
  const char *family = host->family ? host->family(host->user, text->font) : NULL;
  if (!family || !text->text) {
    return 0;
  }
  char *masked = text->password ? text_input_mask(text->text) : NULL;
  const char *value = text->password ? masked : text->text;
  if (!value) {
    return 0;
  }
  if (!*value) {
    free(masked);
    return 1;
  }
  float scale = host->scale > 0 ? host->scale : 1;
  char font[640];
  web_gpu_font(font, sizeof font, family, text->size, text->weight, text->italic);
  const TextRaster *t = raster(font, text->letter_spacing, scale, value);
  free(masked);
  if (!t) {
    return 0;
  }
  float ascent = t->metrics[4], descent = t->metrics[5], baseline = text->y + ascent;
  float x0 = text->x + t->metrics[0], y0 = baseline + t->metrics[1];
  if (!emit(b, t, text, scale, x0, y0)) {
    return 0;
  }
  const unsigned kinds[] = {DECORATION_UNDERLINE, DECORATION_LINE_THROUGH};
  const float lines[] = {baseline + descent / 2 + 1, baseline - ascent / 3};
  for (int i = 0; i < 2; i++) {
    if (!(text->decoration & kinds[i])) {
      continue;
    }
    AppClip line = {text->x, (int)lines[i], (int)ceilf(t->metrics[6]), 1};
    if (text->clip_w > 0) {
      line = app_clip_intersect(
          line, (AppClip){text->clip_x, text->clip_y, text->clip_w, text->clip_h});
    }
    if (line.w > 0 && line.h > 0 &&
        !gpu_builder_rect(b, line.x, line.y, line.w, line.h, 0, 0,
                          text->decoration_color, 0)) {
      return 0;
    }
  }
  return 1;
}

enum {
  CSS_HOVER = 1,
  CSS_ACTIVE = 2,
  CSS_FOCUS = 4,
  CSS_DISABLED = 16,
  CSS_CHECKED = 64
};

static int face(void *user, GpuBuilder *b, int x, int y, int w, int h,
                AppAppearance appearance) {
  unsigned state = appearance.state;
  int disabled = (state & CSS_DISABLED) != 0, checked = (state & CSS_CHECKED) != 0;
  unsigned long edge = disabled               ? 0x4c767676
                       : (state & CSS_HOVER)  ? 0x4f4f4f
                       : (state & CSS_ACTIVE) ? 0x8d8d8d
                                              : 0x767676;
  unsigned long accent = disabled ? 0x4c0075ff : 0x0075ff;
  int ok = 1;
  switch (appearance.kind) {
  case AppNativeCheck: {
    int side = w < h ? w : h;
    int bx = x + (w - side) / 2, by = y + (h - side) / 2;
    ok = gpu_builder_rect(b, bx, by, side, side, 2, 1, checked ? accent : 0xffffff,
                          checked ? accent : edge);
    if (ok && checked) {
      AppText mark = {.text = "\u2713",
                      .x = bx + side / 8,
                      .y = by - side / 8,
                      .size = side,
                      .weight = 70,
                      .color = 0xffffff};
      ok = web_gpu_capture_text(user, b, &mark);
    }
    break;
  }
  case AppNativeRadio: {
    int side = w < h ? w : h;
    int bx = x + (w - side) / 2, by = y + (h - side) / 2;
    ok = gpu_builder_rect(b, bx, by, side, side, side / 2.f, checked ? 2 : 1, 0xffffff,
                          checked ? accent : edge);
    if (ok && checked) {
      int inset = side / 4;
      ok = gpu_builder_rect(b, bx + inset, by + inset, side - 2 * inset,
                            side - 2 * inset, (side - 2 * inset) / 2.f, 0, accent, 0);
    }
    break;
  }
  case AppNativeEntry:
  case AppNativeSelect: {
    unsigned long fill = disabled ? 0x4cefefef : 0xffffff;
    ok = gpu_builder_rect(b, x, y, w, h, 2, 1, fill, edge);
    if (ok && appearance.kind == AppNativeSelect && h > 8) {
      int size = h / 4 > 3 ? h / 4 : 3;
      for (int row = 0; ok && row < size; row++) {
        ok = gpu_builder_rect(b, x + w - 8 - size * 2 + row, y + (h - size) / 2 + row,
                              2 * (size - row), 1, 0, 0, 0x202020, 0);
      }
    }
    if (ok && (state & CSS_FOCUS)) {
      ok = gpu_builder_rect(b, x - 1, y - 1, w + 2, h + 2, 3, 2, STYLE_TRANSPARENT,
                            0x101010);
    }
    break;
  }
  default: {
    int primary = appearance.kind == AppNativePrimaryButton;
    int flat = appearance.kind == AppNativeFlatButton;
    unsigned long fill = primary                ? accent
                         : disabled             ? 0x4cefefef
                         : (state & CSS_ACTIVE) ? 0xf5f5f5
                         : (state & CSS_HOVER)  ? 0xe5e5e5
                         : flat                 ? STYLE_TRANSPARENT
                                                : 0xefefef;
    ok =
        gpu_builder_rect(b, x, y, w, h, 2, flat ? 0 : 1, fill, primary ? accent : edge);
    if (ok && (state & CSS_FOCUS)) {
      ok = gpu_builder_rect(b, x - 1, y - 1, w + 2, h + 2, 3, 2, STYLE_TRANSPARENT,
                            0x101010);
    }
    break;
  }
  }
  return ok;
}

/* The text color for the faces above. A flat button shows the page behind it. */
unsigned long web_gpu_control_text(AppAppearance appearance, unsigned long color) {
  if (appearance.kind == AppNativePrimaryButton) {
    return 0xffffff;
  }
  if (appearance.state & CSS_DISABLED) {
    return 0x6d6d6d;
  }
  return appearance.kind == AppNativeFlatButton ? color : 0;
}

int web_gpu_capture_box(void *user, GpuBuilder *b, const AppRect *r) {
  return face(user, b, r->x, r->y, r->w, r->h, r->appearance);
}

int web_gpu_capture_button(void *user, GpuBuilder *b, const AppButton *button) {
  if (button->appearance.kind &&
      !face(user, b, button->x, button->y, button->w, button->h, button->appearance)) {
    return 0;
  }
  if (!button->label || !*button->label) {
    return 1;
  }
  int width =
      platform_text_width(button->font, button->size, button->weight, button->italic,
                          button->letter_spacing, button->label);
  int height =
      platform_text_height(button->font, button->size, button->weight, button->italic);
  AppText label = {.text = button->label,
                   .x = button->x + (button->w - width) / 2,
                   .y = button->y + (button->h - height) / 2,
                   .size = button->size,
                   .font = button->font,
                   .weight = button->weight,
                   .italic = button->italic,
                   .letter_spacing = button->letter_spacing,
                   .color = button->foreground};
  return web_gpu_capture_text(user, b, &label);
}

static int span(void *user, GpuBuilder *b, const AppEditor *editor, const TextRun *run,
                size_t start, size_t end, int x, int y, unsigned long color) {
  char *text = malloc(end - start + 1);
  if (!text) {
    return 0;
  }
  memcpy(text, editor->text + start, end - start);
  text[end - start] = 0;
  AppText t = {.text = text,
               .x = x,
               .y = y,
               .size = run->font.size,
               .font = run->font.font,
               .weight = (unsigned char)run->font.weight,
               .italic = (unsigned char)run->font.italic,
               .letter_spacing = run->font.spacing,
               .color = color,
               .decoration = (unsigned char)(run->decoration & 3),
               .decoration_color = color};
  int ok = web_gpu_capture_text(user, b, &t);
  free(text);
  return ok;
}

int web_gpu_capture_editor(void *user, GpuBuilder *b, const AppEditor *editor) {
  if (editor->w <= 0 || editor->h <= 0) {
    return 1;
  }
  int width = editor->w - editor->padding_left - editor->padding_right;
  int height = editor->h - editor->padding_top - editor->padding_bottom;
  width = width < 1 ? 1 : width;
  height = height < 1 ? 1 : height;
  int font_height =
      platform_text_height(editor->font, editor->size, editor->weight, editor->italic);
  int line_height = editor->line_height > 0 ? editor->line_height : font_height;
  int x = editor->x + editor->padding_left - editor->scroll;
  int y = editor->y + editor->padding_top +
          (editor->multiline ? -editor->scroll_y : (height - font_height) / 2);
  AppClip area = {editor->x + editor->padding_left, editor->y + editor->padding_top,
                  width, height};
  if (editor->clipped) {
    area = app_clip_intersect(area, editor->clip);
  }
  if (area.w <= 0 || area.h <= 0) {
    return 1;
  }
  if (!gpu_builder_push(b, editor->transformed ? editor->transform : NULL, &area)) {
    return 0;
  }
  int ok = !*editor->text || style_background_alpha(editor->bg) != 255 ||
           gpu_builder_rect(b, area.x, area.y, area.w, area.h, 0, 0, editor->bg, 0);
  TextLayout layout;
  text_layout_init_runs(&layout, editor->text, width, editor->multiline,
                        (TextFont){editor->font, editor->size, editor->weight,
                                   editor->italic, editor->letter_spacing},
                        editor->runs, editor->run_count);
  if (!editor->multiline && layout.count) {
    x += app_editor_align_offset(
        editor->align, width,
        text_layout_width(&layout, layout.lines[0].start, layout.lines[0].end));
  }
  size_t low = editor->cursor < editor->anchor ? editor->cursor : editor->anchor;
  size_t high = editor->cursor > editor->anchor ? editor->cursor : editor->anchor;
  for (size_t i = 0; ok && i < layout.count; i++) {
    TextLine line = layout.lines[i];
    int top = y + (int)i * line_height +
              (editor->multiline ? (line_height - font_height) / 2 : 0);
    if (top + font_height <= area.y || top >= area.y + area.h) {
      continue;
    }
    if (high > line.start && low < line.next &&
        editor->selection_bg != STYLE_TRANSPARENT) {
      size_t a = low > line.start ? low : line.start;
      size_t z = high < line.end ? high : line.end;
      a = a > line.end ? line.end : a;
      z = z < a ? a : z;
      int left = text_layout_width(&layout, line.start, a);
      int right = text_layout_width(&layout, line.start, z);
      if (high > line.end && line.next > line.end) {
        right += 3;
      }
      ok = gpu_builder_rect(b, x + left, top, right - left, font_height, 0, 0,
                            editor->selection_bg, 0);
    }
    for (size_t at = line.start; ok && at < line.end;) {
      size_t index = text_layout_run(&layout, at);
      TextRun run = index < editor->run_count
                        ? editor->runs[index]
                        : (TextRun){line.end,
                                    {editor->font, editor->size, editor->weight,
                                     editor->italic, editor->letter_spacing},
                                    editor->color,
                                    0,
                                    0};
      size_t end = run.end < line.end ? run.end : line.end;
      end = at < low && end > low ? low : end;
      end = at < high && end > high ? high : end;
      unsigned long ink = at >= low && at < high ? editor->selection_color : run.color;
      ok = span(user, b, editor, &run, at, end,
                x + text_layout_width(&layout, line.start, at), top, ink);
      at = end;
    }
  }
  if (ok && editor->comp_start != editor->comp_end && layout.count) {
    /* The input-method composition underlines inside the line that holds
     * its start. */
    size_t row = text_layout_row(&layout, editor->comp_start, 0);
    TextLine line = layout.lines[row];
    size_t a = editor->comp_start < line.start ? line.start : editor->comp_start;
    size_t z = editor->comp_end < line.next ? editor->comp_end : line.next;
    if (z > line.end) {
      z = line.end;
    }
    if (z > a) {
      int left = text_layout_width(&layout, line.start, a);
      int right = text_layout_width(&layout, line.start, z);
      int top = y + (int)row * line_height +
                (editor->multiline ? (line_height - font_height) / 2 : 0);
      ok = gpu_builder_rect(b, x + left, top + font_height - 1, right - left, 1, 0, 0,
                            editor->color, 0);
    }
  }
  if (ok && layout.count) {
    size_t row = text_layout_row(&layout, editor->cursor, editor->upstream);
    TextLine line = layout.lines[row];
    int caret = text_layout_width(&layout, line.start, editor->cursor);
    int top = y + (int)row * line_height +
              (editor->multiline ? (line_height - font_height) / 2 : 0);
    ok = gpu_builder_rect(b, x + caret, top, 1, font_height, 0, 0, editor->color, 0);
  }
  text_layout_dispose(&layout);
  gpu_builder_pop(b);
  return ok;
}
