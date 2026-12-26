#ifndef ZIRAN_GPU_CONTROLS_H
#define ZIRAN_GPU_CONTROLS_H
#include "scene.h"
#include "../../platform.h"
#include "../../ui/text_field.h"

typedef int (*GpuPaintText)(void *, GpuBuilder *, const AppText *);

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
  AppText label = {.text = button->label,
                   .x = button->x + (button->w - width) / 2,
                   .y = button->y + (button->h - height) / 2,
                   .size = button->size,
                   .font = button->font,
                   .weight = button->weight,
                   .italic = button->italic,
                   .letter_spacing = button->letter_spacing,
                   .color = button->foreground};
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

static inline int gpu_editor_paint(void *user, GpuBuilder *b, const AppEditor *editor,
                                   GpuPaintText draw) {
  AppClip area;
  if (editor->w <= 0 || editor->h <= 0 || !text_field_area(editor, &area)) {
    return 1;
  }
  if (!gpu_builder_push(b, editor->transformed ? editor->transform : NULL, &area)) {
    return 0;
  }
  GpuEditorCanvas canvas = {draw, user, b};
  const int height =
      platform_text_height(editor->font, editor->size, editor->weight, editor->italic);
  const TextFieldPainter painter = {.font_height = height,
                                    .underline = height - 1,
                                    .fill = gpu_editor_fill,
                                    .line = gpu_editor_fill,
                                    .text = gpu_editor_text};
  const int ok = text_field_paint(editor, &painter, &canvas);
  gpu_builder_pop(b);
  return ok;
}
#endif
