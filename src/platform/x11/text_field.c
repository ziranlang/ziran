#include "text_field.h"
#include "../../ui/text_field.h"
#include "../../ui/decoration.h"
#include <math.h>
#include <string.h>

typedef struct {
  double x, y;
} Place;

/* A place moved onto whole device pixels, unless the field is turned or resized. */
static Place place(cairo_t *draw, double x, double y, float scale) {
  cairo_matrix_t m;
  cairo_get_matrix(draw, &m);
  if (scale != 1 && !m.xy && !m.yx && fabs(m.xx - scale) < .001 &&
      fabs(m.yy - scale) < .001) {
    cairo_user_to_device(draw, &x, &y);
    x = round(x);
    y = round(y);
    cairo_device_to_user(draw, &x, &y);
  }
  return (Place){x, y};
}

/* W and H of at least one device pixel. */
static void box(cairo_t *draw, int x, int y, int w, int h, float scale) {
  Place from = place(draw, x, y, scale), to = place(draw, x + w, y + h, scale);
  double least = scale == 1 ? 0 : 1 / scale;
  double across = to.x - from.x, down = to.y - from.y;
  cairo_rectangle(draw, from.x, from.y, w > 0 && across < least ? least : across,
                  h > 0 && down < least ? least : down);
}

static void fill(cairo_t *draw, unsigned long color, int x, int y, int w, int h,
                 float scale) {
  cairo_set_source_rgba(draw, ((color >> 16) & 255) / 255.0,
                        ((color >> 8) & 255) / 255.0, (color & 255) / 255.0,
                        style_background_alpha(color) / 255.0);
  box(draw, x, y, w, h, scale);
  cairo_fill(draw);
}

typedef struct {
  cairo_t *draw;
  X11TextFont *(*resolve)(int, float, int, int);
  float scale;
} Canvas;

static int canvas_fill(void *context, int x, int y, int w, int h, unsigned long color) {
  const Canvas *canvas = context;
  fill(canvas->draw, color, x, y, w, h, canvas->scale);
  return 1;
}

static int canvas_line(void *context, float x, float y, float w, float h) {
  const Canvas *canvas = context;
  Place from = place(canvas->draw, x, y, canvas->scale),
        to = place(canvas->draw, x + w, y + h, canvas->scale);
  cairo_rectangle(canvas->draw, from.x, from.y, to.x - from.x, to.y - from.y);
  return 1;
}

static int canvas_text(void *context, const AppText *text, int width) {
  const Canvas *canvas = context;
  cairo_t *draw = canvas->draw;
  X11TextFont *face =
      canvas->resolve(text->font, text->size, text->weight, text->italic);
  const XftColor ink = x11_text_ink(text->color);
  const Place start = place(draw, text->x, text->y + face->ascent, canvas->scale);
  x11_text_draw(draw, face, &ink, start.x, start.y, text->text, strlen(text->text),
                text->letter_spacing);
  if (text->decoration) {
    cairo_set_source_rgba(draw, ink.color.red / 65535.0, ink.color.green / 65535.0,
                          ink.color.blue / 65535.0, ink.color.alpha / 65535.0);
    const int tops[] = {text->y + face->ascent + 1, text->y + face->ascent / 2};
    for (int i = 0; i < 2; i++) {
      if (!(text->decoration >> i & 1)) {
        continue;
      }
      if (text->decoration & DECORATION_STYLES) {
        decoration_line(text->decoration, (float)text->x, (float)tops[i], (float)width,
                        -INFINITY, INFINITY, canvas_line, context);
      } else {
        box(draw, text->x, tops[i], width, 1, canvas->scale);
      }
    }
    cairo_fill(draw);
  }
  return 1;
}

void x11_text_field_draw(cairo_t *draw, X11TextFont *font, const AppEditor *editor,
                         X11TextFont *(*resolve)(int, float, int, int), float scale) {
  AppClip area;
  if (!text_field_area(editor, &area)) {
    return;
  }
  cairo_save(draw);
  if (editor->transformed) {
    const float *m = editor->transform;
    cairo_matrix_t matrix = {m[0], m[1], m[2], m[3], m[4], m[5]};
    cairo_transform(draw, &matrix);
  }
  box(draw, area.x, area.y, area.w, area.h, scale);
  cairo_clip(draw);
  Canvas canvas = {draw, resolve, scale};
  const TextFieldPainter painter = {.font_height = font->height,
                                    .underline = font->ascent + 1,
                                    .fill = canvas_fill,
                                    .line = canvas_fill,
                                    .text = canvas_text};
  text_field_paint(editor, &painter, &canvas);
  cairo_restore(draw);
}
