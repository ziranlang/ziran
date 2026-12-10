#include "shadows.h"
#include "../../ui/masks.h"
#include <X11/Xutil.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

/* Keep the corners and edges of a blurred rounded box. A repeated middle
 * row or column replaces only samples outside both ends' blur reach. */
typedef struct {
  int count, lengths[3];
} Slices;

typedef struct {
  int width, height, radius, blur, spread, dx, dy;
  Picture pictures[3][3];
  uint64_t used;
  size_t bytes;
} ShadowMask;

static Slices slices(int length, int pad, int radius, int offset) {
  int edge = (radius > 0 ? radius : 0) + 2 * pad + abs(offset);
  int middle = length - 2 * edge;
  return middle >= 1 ? (Slices){3, {edge, middle, edge}} : (Slices){1, {length}};
}

static int slice_length(Slices slices, int index) {
  return slices.count == 3 && index == 1 ? 1 : slices.lengths[index];
}

static int compact_length(Slices slices) {
  return slices.count == 3 ? 2 * slices.lengths[0] + 1 : slices.lengths[0];
}

static ShadowMask masks[32];
static size_t bytes;
static uint64_t clock_value;

static void discard(Display *d, ShadowMask *m) {
  for (int y = 0; y < 3; y++) {
    for (int x = 0; x < 3; x++) {
      if (m->pictures[y][x]) {
        XRenderFreePicture(d, m->pictures[y][x]);
      }
    }
  }
  bytes -= m->bytes;
  *m = (ShadowMask){0};
}

void x11_shadows_close(Display *d) {
  for (size_t i = 0; i < 32; i++) {
    discard(d, &masks[i]);
  }
  clock_value = 0;
}

static ShadowMask *mask(Display *d, Slices columns, Slices rows, int pad, int r,
                        int blur, int spread, int dx, int dy) {
  int mw = compact_length(columns), mh = compact_length(rows);
  int w = mw - 2 * pad, h = mh - 2 * pad;
  for (size_t i = 0; i < 32; i++) {
    ShadowMask *m = &masks[i];
    if (m->pictures[0][0] && m->width == w && m->height == h && m->radius == r &&
        m->blur == blur && m->spread == spread && m->dx == dx && m->dy == dy) {
      m->used = ++clock_value;
      return m;
    }
  }
  size_t size = (size_t)mw * mh;
  ShadowMask *m = NULL;
  for (size_t i = 0; i < 32; i++) {
    if (!masks[i].pictures[0][0]) {
      m = &masks[i];
      break;
    }
  }
  while (!m || bytes + size > 8 * 1024 * 1024) {
    ShadowMask *oldest = NULL;
    for (size_t i = 0; i < 32; i++) {
      if (masks[i].pictures[0][0] && (!oldest || masks[i].used < oldest->used)) {
        oldest = &masks[i];
      }
    }
    if (!oldest) {
      fputs("x11: cannot cache shadow mask\n", stderr);
      exit(1);
    }
    discard(d, oldest);
    if (!m) {
      m = oldest;
    }
  }
  unsigned char *pixels = ui_mask_shadow(w, h, r,
                                         &(BoxShadow){.x = (short)dx,
                                                      .y = (short)dy,
                                                      .blur = (short)blur,
                                                      .spread = (short)spread,
                                                      .color = 0},
                                         UI_MASK_SAMPLES_4, &mw, &mh);
  if (!pixels) {
    fputs("x11: cannot allocate shadow mask\n", stderr);
    exit(1);
  }
  XImage *image = XCreateImage(d, DefaultVisual(d, DefaultScreen(d)), 8, ZPixmap, 0,
                               (char *)pixels, mw, mh, 8, 0);
  if (!image || image->bits_per_pixel != 8 || image->bytes_per_line != mw) {
    fputs("x11: cannot create A8 shadow image\n", stderr);
    exit(1);
  }
  Pixmap pixmap = XCreatePixmap(d, DefaultRootWindow(d), mw, mh, 8);
  GC gc = XCreateGC(d, pixmap, 0, NULL);
  XPutImage(d, pixmap, gc, image, 0, 0, 0, 0, mw, mh);
  XDestroyImage(image);
  XRenderPictFormat *format = XRenderFindStandardFormat(d, PictStandardA8);
  *m = (ShadowMask){.width = w,
                    .height = h,
                    .radius = r,
                    .blur = blur,
                    .spread = spread,
                    .dx = dx,
                    .dy = dy,
                    .used = ++clock_value,
                    .bytes = size};
  if (columns.count == 1 && rows.count == 1) {
    m->pictures[0][0] = XRenderCreatePicture(d, pixmap, format, 0, NULL);
  } else {
    XRenderPictureAttributes attributes = {.repeat = RepeatNormal};
    int top = 0;
    for (int row = 0; row < rows.count; row++) {
      int height = slice_length(rows, row), left = 0;
      for (int col = 0; col < columns.count; col++) {
        int width = slice_length(columns, col);
        Pixmap tile = XCreatePixmap(d, DefaultRootWindow(d), width, height, 8);
        XCopyArea(d, pixmap, tile, gc, left, top, width, height, 0, 0);
        m->pictures[row][col] =
            XRenderCreatePicture(d, tile, format, CPRepeat, &attributes);
        XFreePixmap(d, tile);
        left += width;
      }
      top += height;
    }
  }
  XFreeGC(d, gc);
  XFreePixmap(d, pixmap);
  bytes += size;
  return m;
}

void x11_shadows_draw(Display *d, Picture destination, const BoxShadows *shadows, int x,
                      int y, int w, int h, int radius, const AppClip *clip) {
  if (!shadows->count) {
    return;
  }
  XRectangle region = {clip->x, clip->y, (unsigned short)clip->w,
                       (unsigned short)clip->h};
  XRenderSetPictureClipRectangles(d, destination, 0, 0, &region, 1);
  for (int i = shadows->count - 1; i >= 0; i--) {
    const BoxShadow *s = &shadows->layers[i];
    if (!(s->color >> 24)) {
      continue;
    }
    int pad = ui_mask_shadow_pad(s->blur, s->spread);
    int mw = w + 2 * pad, mh = h + 2 * pad;
    if (w <= 0 || h <= 0 || mw <= 0 || mh <= 0 || mw > 16384 || mh > 16384 ||
        (size_t)mw * mh > 8 * 1024 * 1024) {
      fputs("x11: shadow mask exceeds 8 MiB\n", stderr);
      exit(1);
    }
    Slices columns = slices(mw, pad, radius, s->x);
    Slices rows = slices(mh, pad, radius, s->y);
    ShadowMask *m = mask(d, columns, rows, pad, radius, s->blur, s->spread, s->x, s->y);
    unsigned alpha = s->color >> 24;
    XRenderColor color = {
        (unsigned short)(((s->color >> 16) & 255) * alpha * 257 / 255),
        (unsigned short)(((s->color >> 8) & 255) * alpha * 257 / 255),
        (unsigned short)((s->color & 255) * alpha * 257 / 255),
        (unsigned short)(alpha * 257)};
    Picture fill = XRenderCreateSolidFill(d, &color);
    int x0 = x + s->x - pad, top = y + s->y - pad;
    for (int row = 0; row < rows.count; row++) {
      int height = rows.lengths[row], left = x0;
      for (int col = 0; col < columns.count; col++) {
        int width = columns.lengths[col];
        if (left < clip->x + clip->w && left + width > clip->x &&
            top < clip->y + clip->h && top + height > clip->y) {
          XRenderComposite(d, PictOpOver, fill, m->pictures[row][col], destination, 0,
                           0, 0, 0, left, top, width, height);
        }
        left += width;
      }
      top += height;
    }
    XRenderFreePicture(d, fill);
  }
}
