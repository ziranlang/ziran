#ifndef ZIRAN_GPU_CONTROLS_H
#define ZIRAN_GPU_CONTROLS_H
#include "scene.h"
#include "decoration.h"
#include <math.h>
#include "../../ui/css/css.h"
#include "../../platform.h"
#include "../../ui/text_field.h"

typedef int (*GpuPaintText)(void *, GpuBuilder *, const AppText *);

/* Platform font providers measure the label. Its placement and style are common. */
static inline AppText gpu_button_text(const AppButton *button, int width, int height,
                                      unsigned long foreground) {
  return (AppText){.text = button->label,
                   .x = button->x + (button->w - width) / 2,
                   .y = button->y + (button->h - height) / 2,
                   .size = button->size,
                   .font = button->font,
                   .weight = button->weight,
                   .italic = button->italic,
                   .letter_spacing = button->letter_spacing,
                   .color = foreground};
}

static inline int gpu_button_label(void *user, GpuBuilder *b, const AppButton *button,
                                   GpuPaintText draw) {
  if (!button->label || !*button->label) {
    return 1;
  }
  int width =
      platform_text_width(button->font, button->size, button->weight, button->italic,
                          button->letter_spacing, button->label);
  int height =
      platform_text_height(button->font, button->size, button->weight, button->italic);
  AppText label = gpu_button_text(button, width, height, button->foreground);
  return draw(user, b, &label);
}

typedef struct {
  GpuPaintText draw;
  void *user;
  GpuBuilder *builder;
} GpuEditorCanvas;

static inline int gpu_editor_fill(void *context, int x, int y, int w, int h,
                                  unsigned long color) {
  const GpuEditorCanvas *canvas = context;
  return gpu_builder_rect(canvas->builder, x, y, w, h, 0, 0, color, 0);
}

static inline int gpu_editor_text(void *context, const AppText *text, int width) {
  const GpuEditorCanvas *canvas = context;
  (void)width;
  return canvas->draw(canvas->user, canvas->builder, text);
}

static inline int gpu_editor_line(void *context, int x, int y, int w, int h,
                                  unsigned long color) {
  const GpuEditorCanvas *canvas = context;
  return gpu_builder_line(canvas->builder, x, y, w, h, color);
}

static inline int gpu_editor_paint_metrics(void *user, GpuBuilder *b,
                                           const AppEditor *editor, GpuPaintText draw,
                                           int height, int underline) {
  AppClip area;
  if (editor->w <= 0 || editor->h <= 0 || !text_field_area(editor, &area)) {
    return 1;
  }
  if (!gpu_builder_push(b, editor->transformed ? editor->transform : NULL, &area)) {
    return 0;
  }
  GpuEditorCanvas canvas = {draw, user, b};
  const TextFieldPainter painter = {.font_height = height,
                                    .underline = underline,
                                    .fill = gpu_editor_fill,
                                    .line = gpu_editor_line,
                                    .text = gpu_editor_text};
  const int ok = text_field_paint(editor, &painter, &canvas);
  gpu_builder_pop(b);
  return ok;
}

static inline int gpu_editor_paint(void *user, GpuBuilder *b, const AppEditor *editor,
                                   GpuPaintText draw) {
  const int height =
      platform_text_height(editor->font, editor->size, editor->weight, editor->italic);
  return gpu_editor_paint_metrics(user, b, editor, draw, height, height - 1);
}

static inline int gpu_control_face(GpuPaintText draw, void *user, GpuBuilder *b, int x,
                                   int y, int w, int h, AppAppearance appearance) {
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
      ok = draw(user, b, &mark);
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
static inline unsigned long gpu_control_text(AppAppearance appearance,
                                             unsigned long color) {
  if (appearance.kind == AppNativePrimaryButton) {
    return 0xffffff;
  }
  if (appearance.state & CSS_DISABLED) {
    return 0x6d6d6d;
  }
  return appearance.kind == AppNativeFlatButton ? color : 0;
}

static inline int gpu_control_box(GpuPaintText draw, void *user, GpuBuilder *b,
                                  const AppRect *r) {
  return gpu_control_face(draw, user, b, r->x, r->y, r->w, r->h, r->appearance);
}

static inline int gpu_control_button(GpuPaintText draw, void *user, GpuBuilder *b,
                                     const AppButton *button) {
  if (button->appearance.kind &&
      !gpu_control_face(draw, user, b, button->x, button->y, button->w, button->h,
                        button->appearance)) {
    return 0;
  }
  return gpu_button_label(user, b, button, draw);
}

static inline int gpu_text_decoration(GpuBuilder *b, const AppText *text, float ascent,
                                      float descent, float width) {
  float baseline = text->y + ascent;
  const unsigned kinds[] = {DECORATION_UNDERLINE, DECORATION_LINE_THROUGH};
  const float lines[] = {baseline + descent / 2 + 1, baseline - ascent / 3};
  for (int i = 0; i < 2; i++) {
    if (!(text->decoration & kinds[i])) {
      continue;
    }
    if (text->decoration & DECORATION_STYLES) {
      if (!gpu_decoration_line(b, text, floorf(lines[i]), width)) {
        return 0;
      }
      continue;
    }
    AppClip line = {text->x, (int)lines[i], (int)ceilf(width), 1};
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
#endif
