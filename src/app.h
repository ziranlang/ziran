#ifndef APP_H
#define APP_H
#include <math.h>
#include <stddef.h>
#include <string.h>
#include "ui/glide.h"
#include "ui/text_layout.h"
#include "bundle_format.h"
#include "zx/picture_file.h"

#define MAX_TEXT BUNDLE_MAX_NODE
#define MAX_BUTTON BUNDLE_MAX_NODE
#define MAX_RECT (2 * BUNDLE_MAX_NODE)
#define MAX_IMAGE BUNDLE_MAX_NODE
#define MAX_PAINT_ITEMS (MAX_TEXT + MAX_BUTTON + MAX_RECT + MAX_IMAGE)
#define MAX_PAINT (MAX_PAINT_ITEMS + 4 * BUNDLE_MAX_NODE)

enum {
  PaintRect,
  PaintText,
  PaintButton,
  PaintImage,
  PaintBackdrop,
  PaintOpacityBegin,
  PaintOpacityEnd,
  PaintTransformBegin,
  PaintTransformEnd
};

enum {
  AppNativeNone,
  AppNativeButton,
  AppNativePrimaryButton,
  AppNativeFlatButton,
  AppNativeEntry,
  AppNativeSelect,
  AppNativeCheck,
  AppNativeRadio,
  /* From here on only where app_theme_parts is set. A track and what fills it lie in
   * the middle of their box, as thick as the theme makes them. */
  AppNativeDangerButton,
  AppNativeSwitch,
  AppNativeRangeTrack,
  AppNativeRangeFill,
  AppNativeRangeKnob,
  AppNativeProgressTrack,
  AppNativeProgressFill
};

/* STATE has the CSS_ states of the control and the color scheme that its page names. */
enum { APP_SCHEME_LIGHT = 1 << 29, APP_SCHEME_DARK = 1 << 30 };

typedef struct {
  unsigned kind, state;
} AppAppearance;

/* The text color that belongs to the face the platform draws for a control. NULL
 * where the platform draws no faces, so the page's own colors stay. */
extern unsigned long (*app_theme_text)(AppAppearance, unsigned long color);

/* Whether the platform also draws switches, sliders, progress bars and red buttons. */
extern int app_theme_parts;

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
  if (shape->kind == APP_SHAPE_CORNERS) {
    float x = px - shape->x, y = py - shape->y;
    for (int i = 0; i < 4; i++) {
      float rx = shape->corners[2 * i], ry = shape->corners[2 * i + 1];
      float dx = rx - (i == 0 || i == 3 ? x : shape->w - x);
      float dy = ry - (i < 2 ? y : shape->h - y);
      if (dx > 0 && dy > 0) {
        dx /= rx;
        dy /= ry;
        if (dx * dx + dy * dy > 1) {
          return 0;
        }
      }
    }
    return 1;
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
  float dx = px < shape->x + r              ? shape->x + r - px
             : px > shape->x + shape->w - r ? px - (shape->x + shape->w - r)
                                            : 0;
  float dy = py < shape->y + r              ? shape->y + r - py
             : py > shape->y + shape->h - r ? py - (shape->y + shape->h - r)
                                            : 0;
  return !(dx > 0 && dy > 0 && dx * dx + dy * dy > (float)r * r);
}

/* A transform group runs from PaintTransformBegin to PaintTransformEnd. Its
 * commands, their clips and shapes keep the coordinates of the transformed
 * element; the opening command's TRANSFORM maps them into the enclosing
 * coordinates, x' = a x + c y + e and y' = b x + d y + f, where its own clip
 * and shape apply. Layout reserves the opening before it knows the final
 * matrix and leaves it unused, with index zero, for an exact pixel move. A used
 * opening holds the one-based number of its element. */
typedef struct {
  int kind, index, clipped;
  AppClip clip;
  unsigned char shape_count;
  unsigned char fixed; /* Paint belongs to a viewport-fixed subtree. */
  unsigned char stuck; /* Paint belongs to a sticky element held at its box's edge. */
  /* For baseline alignment: 0 where the command paints what it aligns by, -1 where it
   * paints nothing to align by, or how far below the top of a field's rectangle the
   * letters of its first line stand, even while it is empty. */
  short line;
  AppShape shape;
  float transform[6];
  /* What an opacity group does with its finished picture, or NULL. */
  const struct AppEffect *effect;
} AppPaint;

static inline int app_transform_group(const AppPaint *p) {
  return p->kind == PaintTransformBegin && p->index;
}

/* Moving a transformed element together with its enclosing coordinates
 * keeps the mapping between them. */
static inline void app_transform_shift(float *m, float dx, float dy) {
  m[4] += dx - (m[0] * dx + m[2] * dy);
  m[5] += dy - (m[1] * dx + m[3] * dy);
}

static inline void app_transform_point(const float *m, double x, double y,
                                       double *out_x, double *out_y) {
  *out_x = m[0] * x + m[2] * y + m[4];
  *out_y = m[1] * x + m[3] * y + m[5];
}

static inline double app_transform_determinant(const float *m) {
  return (double)m[0] * m[3] - (double)m[1] * m[2];
}

/* Maps a point back into the transformed coordinates. A singular matrix
 * flattens the element, so nothing maps back. */
static inline int app_transform_inverse_point(const float *m, double x, double y,
                                              double *out_x, double *out_y) {
  double det = app_transform_determinant(m);
  if (det == 0) {
    return 0;
  }
  x -= m[4];
  y -= m[5];
  *out_x = (m[3] * x - m[2] * y) / det;
  *out_y = (m[0] * y - m[1] * x) / det;
  return 1;
}

/* Combines OUTER after INNER: the result maps inner coordinates directly
 * into the outer element's enclosing coordinates. */
static inline void app_transform_multiply(const float *outer, const float *inner,
                                          float *out) {
  float result[6] = {outer[0] * inner[0] + outer[2] * inner[1],
                     outer[1] * inner[0] + outer[3] * inner[1],
                     outer[0] * inner[2] + outer[2] * inner[3],
                     outer[1] * inner[2] + outer[3] * inner[3],
                     outer[0] * inner[4] + outer[2] * inner[5] + outer[4],
                     outer[1] * inner[4] + outer[3] * inner[5] + outer[5]};
  memcpy(out, result, sizeof result);
}

/* Whole-pixel bounds of a mapped box, widened by WIDEN pixels. */
static inline AppClip app_transform_extent(const float *m, AppClip box, int widen) {
  if (box.w <= 0 || box.h <= 0 || !app_transform_determinant(m)) {
    return (AppClip){0};
  }
  double left = 1e300, top = 1e300, right = -1e300, bottom = -1e300;
  for (int corner = 0; corner < 4; corner++) {
    double x, y;
    app_transform_point(m, box.x + (corner & 1 ? (double)box.w : 0),
                        box.y + (corner & 2 ? (double)box.h : 0), &x, &y);
    left = x < left ? x : left;
    top = y < top ? y : top;
    right = x > right ? x : right;
    bottom = y > bottom ? y : bottom;
  }
  if (!(left <= right && top <= bottom)) {
    return (AppClip){0};
  }
  /* Unbounded clips stay far outside any window without overflowing. */
  const double limit = 1 << 28;
  if (left > limit || top > limit || right < -limit || bottom < -limit) {
    return (AppClip){0};
  }
  left = left < -limit ? -limit : left;
  top = top < -limit ? -limit : top;
  right = right > limit ? limit : right;
  bottom = bottom > limit ? limit : bottom;
  /* Rounding noise in the matrix must not add a pixel to an exact edge. */
  int x0 = (int)floor(left + 1e-4) - widen, y0 = (int)floor(top + 1e-4) - widen;
  int x1 = (int)ceil(right - 1e-4) + widen, y1 = (int)ceil(bottom - 1e-4) + widen;
  return (AppClip){x0, y0, x1 > x0 ? x1 - x0 : 0, y1 > y0 ? y1 - y0 : 0};
}

/* Bounds of a mapped box including the pixels its antialiased edges touch. */
static inline AppClip app_transform_bounds(const float *m, AppClip box) {
  return app_transform_extent(m, box, 1);
}

typedef struct {
  int visible, x, y, w, h, font, weight, italic, scroll;
  float size;
  int clipped, transformed;
  AppClip clip;
  float transform[6];
  int multiline, scroll_y, upstream;
  int balanced; /* text-wrap-style: balance */
  int line_height;
  float letter_spacing;
  int padding_top, padding_right, padding_bottom, padding_left;
  /* The field's border, top, right, bottom and left, and the radius of its corners. A
   * host that fills the field paints within the border, as its rectangle does. */
  int border[4], radius;
  int align;     /* TEXT_ALIGN_* */
  int direction; /* BIDI_LTR, BIDI_RTL or BIDI_AUTO */
  const char *text;
  size_t cursor, anchor;
  /* Active input-method composition: the underlined byte range inside text,
   * equal bounds when no composition is drawn. */
  size_t comp_start, comp_end;
  const TextRun *runs;
  size_t run_count;
  unsigned long bg, color, selection_bg, selection_color;
  unsigned char selection_style;
  /* Number of scene commands below the active text and caret. */
  int paint_after;
} AppEditor;

/* How far text of a field is from the left when it is aligned to that SIDE: 0 left, 1
 * center, 2 right. Longer text shows its start. */
static inline int app_editor_align_offset(int side, int rtl, int space, int width) {
  const int spare = space - width;
  if (spare <= 0) {
    return rtl ? spare : 0;
  }
  return side == 1 ? spare / 2 : side == 2 ? spare : 0;
}

enum { APP_IMAGE_TINT_CURRENT = 2 };

typedef struct AppImage {
  const struct SvgImage *svg;
  const struct Scene3d *scene3d;
  const unsigned char *bytes;
  size_t length;
  const char *mime;
  int resource, decode_edge;
  int natural_w, natural_h; /* Encoded dimensions, before provider downsampling. */
  unsigned char natural_checked;
  unsigned char sized; /* Layout found both sides without looking at the picture. */
  int (*load)(void *, int, const unsigned char **, size_t *, const char **, int *);
  void (*result)(void *, int, int);
  void *source;
  unsigned short tinted, paged;
  unsigned short blur; /* Dips over which the pixels of the picture run together. */
  unsigned short fade; /* Milliseconds in which a picture that comes late appears. */
  float frame_x,
      frame_y; /* Paint offsets in logical pixels, independent of hit testing. */
  unsigned char live_frame;
  int owner_node; /* One-based source index for live image frames, or zero. */
  unsigned long tint;
  int sx, sy, sw, sh;
  int x, y, w, h;
  int radius;
  unsigned char html, object_fit, object_x, object_y;
  int scene_single_sample;
  int scene_multisample;
  /* The compositor sees scene3d as an opaque handle. */
  float scene_dpr;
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

/* The same for a reader that also takes a ZxPictureFile. */
static inline int app_load_picture(AppImage *image) {
  if (image->load) {
    image->decode_edge = ZX_PICTURE_FILES;
  }
  int loaded = app_load_image(image);
  if (image->decode_edge < 0) {
    image->decode_edge = 0;
  }
  return loaded;
}

static inline void app_image_result(const AppImage *image, int decoded) {
  if (image->result) {
    image->result(image->source, -image->resource, decoded);
  }
}

typedef struct AppText {
  char *text;
  int x, y;
  float size;
  int font;
  unsigned char weight, italic;
  float letter_spacing;
  unsigned long color;
  int clip_x, clip_y, clip_w, clip_h, password;
  unsigned char decoration;
  unsigned long decoration_color;
  /* Pixels from the baseline to the top of an underline, when underline_offset_set. */
  short underline_offset;
  unsigned char underline_offset_set;
} AppText;

typedef struct AppButton {
  int x, y, w, h;
  float size;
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
                         SVG target, 6 choice, 7 label, 8 range, 9 container,
                         10 3D object, 11 list box or its option */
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
  /* For an outline, its line and its distance from the box that it surrounds. */
  unsigned char outline;
  short outline_offset;
} AppRect;

typedef struct {
  int first, end, dy;
} AppScrollPaint;

/* The contents of a scrolled box: the paints FROM up to END stand X and Y units left
 * of and above their unscrolled places, inside the box BOX, which clips them to CLIP.
 * The capture snaps them to the display grid of their unscrolled places, moved by the
 * whole display pixels nearest the scroll, so that a scroll moves every one of them
 * by the same pixels; the frame can then be moved instead of drawn again, and
 * nothing shimmers. A stuck paint stands on the box; a fixed one on the window. The
 * macro lets src/platform and src/ui build with or without this table. */
#define APP_SCROLLED 32

typedef struct {
  int from, end, x, y;
  AppClip clip, box;
} AppScrolled;

/* Light at an end of scrolled contents, part of a circle that reaches into BOX from
 * SIDE: 0 top, 1 right, 2 bottom, 3 left. It is painted after the first AFTER paints.
 */
typedef struct {
  int after, side;
  AppClip box, clip;
  float radius, depth, reach, shift; /* DEPTH is how far it reaches when REACH is 1. */
  unsigned long color;               /* Zero: none. */
} AppGlow;

/* A bar over a list that tells how far it is scrolled, after the first AFTER paints. */
typedef struct {
  int from, after; /* paint range of the list */
  float travel[2]; /* thumb movement per unit of scroll offset */
  float x, y, w, h;
  AppClip clip;
  unsigned long color;
  double fade_from, fade_to; /* frame clock, in milliseconds */
  float radius;              /* of the thumb */
  AppClip track;             /* A desktop bar's track, which stays; none if empty. */
  unsigned long track_color;
} AppScrollbar;

/* More lists at once show none. */
enum { APP_SCROLLBARS = 8 };

/* The paints from FROM up to TO fill BOX and are drawn longer along one axis, by
 * AMOUNT of their length: more than zero moves them away from the start, less from the
 * end. The far side leaves the box. */
typedef struct {
  int from, to, down;
  float amount;
  AppClip box, clip;
} AppStretch;

/* The paints from FROM up to TO lose their strength towards both ends of BOX, over
 * START and END points. */
typedef struct {
  int from, to, down;
  float start, end;
  AppClip box, clip;
} AppFade;

/* More lists at once end sharply. */
enum { APP_FADES = 4 };

/* What a stretched box shows at the place AT, from 0 to SIZE: the shader of Android's
 * StretchEffect. */
static inline float app_stretch_source(float amount, float at, float size) {
  float strength = amount < 0 ? -amount : amount;
  float rest = amount < 0 ? at : size - at;
  float here = strength * (0.3f + 0.7f * (rest / size));
  float place = size / (1 + strength) - rest / (1 + here);
  return amount < 0 ? size - place : place;
}

/* A view that keeps moving after its scene was made. */
typedef struct {
  double time; /* milliseconds of the frame clock */
  float transform[6], opacity;
} AppPose;

typedef struct {
  int index; /* the number of its transform group */
  int count;
  const AppPose *pose; /* rising times, first the place it has in the scene */
  uint64_t owners;     /* a bit for each value that drives it */
} AppMotion;

/* Values share the bits when there are more. The one after them is for all that a
 * finger set gliding, which the next touch stops. */
enum { APP_MOTION_OWNERS = 48, APP_GLIDE_OWNER = APP_MOTION_OWNERS };

/* The clip of the command INDEX, or of an element. */
typedef struct {
  int index;
  AppClip clip;
} AppSlideClip;

/* How contents go on with a finger that holds them. OFFSET is how far they are scrolled
 * in the scene, with the finger at FINGER, in pixels of the display. */
typedef struct {
  int gesture; /* the finger's, or 0 without one */
  int down;    /* along the height */
  float finger, density;
  int offset, least, most, way; /* WAY is -1 where contents are mirrored */
  float friction;               /* of the glide when it lets go, or 0 for none */
} AppFollow;

/* The finger's curve in display pixels and its anchor in layout coordinates. */
typedef struct {
  Glide curve;
  double density;
  int last, way;
} AppGlide;

static inline int app_glide_shift(const AppGlide *g, int start, int least, int most) {
  int place = start + g->way * ((int)lround(g->curve.place / g->density) - g->last);
  place = place < least ? least : place > most ? most : place;
  return start - place;
}

/* Contents that glide on in a frame that stays where it is, such as the rows of a list.
 * The way from the first to the last pose says where they are going and how fast. */
typedef struct {
  int from, to;   /* the paints of the contents */
  AppClip port;   /* where they show */
  AppShape shape; /* the round corners of it or around it, which the paints without
                     their own have, too */
  /* Clips inside the contents, by rising index and from CLIP_X and CLIP_Y. They move
   * along. The clips of the paints themselves are already cut to PORT. */
  const AppSlideClip *clip;
  int clip_count, clip_x, clip_y;
  int count;
  const AppPose *pose; /* shifts, the first one is none */
  AppFollow follow;
  AppGlide glide; /* exact motion when a new finger catches a one-way glide */
} AppSlide;

typedef struct {
  double time; /* the moment the scene shows */
  int count;
  const AppMotion *motion;
  int slides;
  const AppSlide *slide;
} AppAhead;

static inline int app_ahead_moves(const AppAhead *ahead) {
  return ahead && (ahead->count || ahead->slides);
}

/* The place at TIME. Before the first pose and after the last it rests there. */
static inline AppPose app_motion_at(const AppPose *pose, int count, double time) {
  int at = 0;
  while (at + 1 < count && pose[at + 1].time <= time) {
    at++;
  }
  AppPose out = pose[at];
  if (at + 1 < count && time > out.time) {
    const AppPose *next = &pose[at + 1];
    double part = (time - out.time) / (next->time - out.time);
    for (int i = 0; i < 6; i++) {
      out.transform[i] +=
          (float)((next->transform[i] - (double)out.transform[i]) * part);
    }
    out.opacity += (float)((next->opacity - (double)out.opacity) * part);
  }
  out.time = time;
  return out;
}

/* The tables of a window's scene that take memory as they fill. */
enum {
  APP_ROOM_TEXT,
  APP_ROOM_BUTTON,
  APP_ROOM_RECT,
  APP_ROOM_IMAGE,
  APP_ROOM_PAINT,
  APP_ROOM_NODE, /* the elements and every table kept for each of them */
  APP_ROOM_STYLE,
  APP_ROOM_LINE,
  APP_ROOMS
};

/* Windows charges a process for all the memory it was given, used or not, so
 * a window reserves its tables and gives them memory as they fill. READY
 * counts the entries of each table that have memory. GROW gives memory to at
 * least COUNT entries of table KIND, or ends the program: out of memory.
 * Without GROW every entry has memory, as in a scene from calloc. */
typedef struct AppRoom {
  int ready[APP_ROOMS];
  void (*grow)(struct AppRoom *, int kind, int count);
} AppRoom;

/* A detached layer keeps its own input space beside the main viewport. Both
 * windows use the same scene, with disjoint ranges of paint commands. */
typedef struct {
  AppClip box;
  int from, to;
} AppPicture;

/* Ordinary top-level views borrow paint ranges from the same application. */
#define APP_PANELS 32

typedef struct {
  AppPicture layer;
  unsigned serial, raise;
  char title[256];
} AppPanel;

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
  AppGlow glow[2];
  AppScrollbar bar[APP_SCROLLBARS];
  int nbar;
  AppScrolled scrolled[APP_SCROLLED];
  int nscrolled;
  AppStretch stretch;
  AppFade fade[APP_FADES];
  int nfade;
  /* Borrowed only during redraw of a captured pan. */
  const struct ScrollBox *pan;
  /* Borrowed until the next change of the scene. */
  const AppAhead *ahead;
  AppPicture picture;
  AppPanel panels[APP_PANELS];
  AppRoom room;
  AppImage window_icon; /* Optional desktop PNG handle for this scene. */
} App;

/* Gives memory to the first COUNT entries of table KIND before they are
 * written. COUNT is within the limit of the table, which the caller checks. */
static inline void app_room(App *a, int kind, int count) {
  if (count > a->room.ready[kind] && a->room.grow) {
    a->room.grow(&a->room, kind, count);
  }
}

/* Each append initializes its slot. Discard the sequence without touching
 * the unused storage for a maximum-size scene. */
static inline void app_clear_paint(App *a) {
  a->ntext = a->nbutton = a->nrect = a->nimage = a->npaint = 0;
}

#endif
