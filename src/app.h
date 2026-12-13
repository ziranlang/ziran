#ifndef APP_H
#define APP_H
#include <stddef.h>
#include <string.h>
#include "ui/text_layout.h"
#include "bundle_format.h"

#define MAX_TEXT 1024
#define MAX_BUTTON 512
#define MAX_RECT 2048
#define MAX_IMAGE 512
#define MAX_PAINT_ITEMS (MAX_TEXT + MAX_BUTTON + MAX_RECT + MAX_IMAGE)
#define MAX_PAINT (MAX_PAINT_ITEMS + 2 * BUNDLE_MAX_NODE)

enum {
  PaintRect,
  PaintText,
  PaintButton,
  PaintImage,
  PaintBackdrop,
  PaintOpacityBegin,
  PaintOpacityEnd
};

enum {
  AppNativeNone,
  AppNativeButton,
  AppNativePrimaryButton,
  AppNativeFlatButton,
  AppNativeEntry,
  AppNativeSelect,
  AppNativeCheck,
  AppNativeRadio
};

typedef struct {
  unsigned kind, state;
} AppAppearance;

typedef struct {
  int x, y, w, h;
} AppClip;

static inline AppClip app_clip_intersect(AppClip a, AppClip b) {
  int left = a.x > b.x ? a.x : b.x, top = a.y > b.y ? a.y : b.y;
  int right = a.x + a.w < b.x + b.w ? a.x + a.w : b.x + b.w;
  int bottom = a.y + a.h < b.y + b.h ? a.y + a.h : b.y + b.h;
  return (AppClip){left, top, right > left ? right - left : 0,
                   bottom > top ? bottom - top : 0};
}

static inline int app_clip_contains(AppClip box, int x, int y) {
  return x >= box.x && y >= box.y && x < box.x + box.w && y < box.y + box.h;
}

/* Membership samples the pixel center, matching the renderer's fills.
 * An empty shape contains nothing. */
static inline int app_shape_contains(const AppShape *shape, float px, float py) {
  if (!shape->kind || shape->w <= 0 || shape->h <= 0 || px < shape->x ||
      py < shape->y || px >= shape->x + shape->w || py >= shape->y + shape->h) {
    return 0;
  }
  if (shape->kind == APP_SHAPE_CIRCLE) {
    float dx = px - (shape->x + shape->w * 0.5f);
    float dy = py - (shape->y + shape->h * 0.5f);
    float rx = shape->w * 0.5f, ry = shape->h * 0.5f;
    return dx * dx / (rx * rx) + dy * dy / (ry * ry) <= 1.0f;
  }
  int r = shape->radius;
  if (2 * r > shape->w) {
    r = shape->w / 2;
  }
  if (2 * r > shape->h) {
    r = shape->h / 2;
  }
  if (r <= 0) {
    return 1;
  }
  float dx = px < shape->x + r               ? shape->x + r - px
             : px > shape->x + shape->w - r ? px - (shape->x + shape->w - r)
                                            : 0;
  float dy = py < shape->y + r               ? shape->y + r - py
             : py > shape->y + shape->h - r ? py - (shape->y + shape->h - r)
                                            : 0;
  return !(dx > 0 && dy > 0 && dx * dx + dy * dy > (float)r * r);
}

typedef struct {
  int kind, index, clipped;
  AppClip clip;
  unsigned char shape_count;
  AppShape shape;
} AppPaint;

typedef struct {
  int visible, x, y, w, h, size, font, weight, italic, scroll;
  int clipped;
  AppClip clip;
  int multiline, scroll_y, upstream;
  int line_height;
  float letter_spacing;
  int padding_top, padding_right, padding_bottom, padding_left;
  int align;
  const char *text;
  size_t cursor, anchor;
  const TextRun *runs;
  size_t run_count;
  unsigned long bg, color, selection_bg, selection_color;
  unsigned char selection_style;
} AppEditor;

static inline int app_editor_align_offset(int align, int space, int width) {
  int spare = space - width;
  if (spare <= 0 || align <= 0) {
    return 0;
  }
  return align == 1 ? spare / 2 : spare;
}

enum { APP_IMAGE_TINT_CURRENT = 2 };

typedef struct AppImage {
  const struct SvgImage *svg;
  const struct Scene3d *scene3d;
  const unsigned char *bytes;
  size_t length;
  const char *mime;
  int resource, decode_edge;
  int (*load)(void *, int, const unsigned char **, size_t *, const char **, int *);
  void (*result)(void *, int, int);
  void *source;
  unsigned short tinted, paged;
  int owner_node; /* One-based source index for live image frames, or zero. */
  unsigned long tint;
  int sx, sy, sw, sh;
  int x, y, w, h;
  int radius;
  unsigned char html, object_fit, object_x, object_y;
} AppImage;

// Queued resources must outlive scene changes. Never retain provider handles
// or call their loaders outside the frame that produced them.
static inline int app_page_image(const AppImage *image) {
  return image->paged && image->resource >= 0 && image->bytes && !image->load &&
         !image->svg && !image->scene3d && image->length <= 1024 * 1024 &&
         image->mime && !strcmp(image->mime, "image/webp");
}

static inline int app_load_image(AppImage *image) {
  return image->load ? image->load(image->source, -image->resource, &image->bytes,
                                   &image->length, &image->mime, &image->decode_edge)
                     : image->bytes != NULL;
}

static inline void app_image_result(const AppImage *image, int decoded) {
  if (image->result) {
    image->result(image->source, -image->resource, decoded);
  }
}

typedef struct AppText {
  char *text;
  int x, y, size;
  int font;
  unsigned char weight, italic;
  float letter_spacing;
  unsigned long color;
  int clip_x, clip_y, clip_w, clip_h, password;
  unsigned char decoration;
  unsigned long decoration_color;
} AppText;

typedef struct AppButton {
  int x, y, w, h;
  int size;
  int font;
  unsigned char weight, italic;
  float letter_spacing;
  unsigned long color;
  char *label;
  unsigned long foreground;
  int event;
  int arg;
  unsigned char radius;
  unsigned char border;
  unsigned long border_color;
  BoxShadows shadows;
  CssBorderPaint css_box;
  const struct CssGradient *background_gradient;
  AppAppearance appearance;
  void *owner;
  unsigned char kind; /* 0 click, 1 drag-start, 2 drop, 3 input focus, 4 select focus, 5
                         SVG target, 6 choice, 7 label, 8 range, 9 container */
} AppButton;

typedef struct AppRect {
  int x, y, w, h;
  unsigned long color;
  unsigned char radius;
  unsigned char border;
  unsigned long border_color;
  BoxShadows shadows;
  AppAppearance appearance;
  const struct CssGradient *background_gradient;
  CssBorderPaint css_box;
} AppRect;

typedef struct {
  int first, end, dy;
} AppScrollPaint;

typedef struct App {
  char *title;
  int w, h;
  int cursor;
  unsigned long bg;
  int ntext;
  AppText text[MAX_TEXT];
  int nbutton;
  AppButton button[MAX_BUTTON];
  int nrect;
  AppRect rect[MAX_RECT];
  int nimage;
  AppImage image[MAX_IMAGE];
  int npaint;
  AppPaint paint[MAX_PAINT];
  int nfontstacks;
  int fontstack_len[64];
  char fontstacks[64][8][64];
  AppEditor editor;
  /* Nonzero only while presenting an identical scene translated vertically. */
  int scroll_dy;
  AppScrollPaint scrollport;
  /* Borrowed only during redraw of a captured pan. */
  const struct ScrollBox *pan;
} App;

/* Each append initializes its slot. Discard the sequence without touching
 * the unused storage for a maximum-size scene. */
static inline void app_clear_paint(App *a) {
  a->ntext = a->nbutton = a->nrect = a->nimage = a->npaint = 0;
}

#endif
