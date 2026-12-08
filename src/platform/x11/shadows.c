#include "shadows.h"
#include <X11/Xutil.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Cache shape masks, never frame pixels. Moving a card or changing its tone
 * reuses the same blurred mask; bounded LRU eviction only changes work. */
typedef struct {
  int width, height, radius, blur, spread, pad, mw, mh, dx, dy;
  Pixmap pixels;
  Picture picture;
  uint64_t used;
  size_t bytes;
} ShadowMask;

static ShadowMask masks[32];
static size_t bytes;
static uint64_t clock_value;

static void discard(Display *d, ShadowMask *m) {
  if (m->picture) {
    XRenderFreePicture(d, m->picture);
  }
  if (m->pixels) {
    XFreePixmap(d, m->pixels);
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

static int inside(float x, float y, float w, float h, float r) {
  if (x < 0 || y < 0 || x >= w || y >= h) {
    return 0;
  }
  if (r > w / 2) {
    r = w / 2;
  }
  if (r > h / 2) {
    r = h / 2;
  }
  float dx = x < r ? r - x : x > w - r ? x - (w - r) : 0;
  float dy = y < r ? r - y : y > h - r ? y - (h - r) : 0;
  return dx * dx + dy * dy <= r * r;
}

static void blur_axis(const unsigned char *in, unsigned char *out, int w, int h,
                      int radius, int vertical) {
  int rows = vertical ? w : h, columns = vertical ? h : w;
  int step = vertical ? w : 1, row_step = vertical ? 1 : w, diameter = 2 * radius + 1;
  for (int row = 0; row < rows; row++) {
    int base = row * row_step, sum = 0;
    for (int x = 0; x <= radius && x < columns; x++) {
      sum += in[base + x * step];
    }
    for (int x = 0; x < columns; x++) {
      out[base + x * step] = (unsigned char)((sum + diameter / 2) / diameter);
      if (x - radius >= 0) {
        sum -= in[base + (x - radius) * step];
      }
      if (x + radius + 1 < columns) {
        sum += in[base + (x + radius + 1) * step];
      }
    }
  }
}

static ShadowMask *mask(Display *d, int w, int h, int r, int blur, int spread, int dx,
                        int dy) {
  for (size_t i = 0; i < 32; i++) {
    ShadowMask *m = &masks[i];
    if (m->picture && m->width == w && m->height == h && m->radius == r &&
        m->blur == blur && m->spread == spread && m->dx == dx && m->dy == dy) {
      m->used = ++clock_value;
      return m;
    }
  }
  int box_radius = (int)ceilf(blur * .5f), pad = 3 * box_radius + abs(spread) + 2;
  int mw = w + 2 * pad, mh = h + 2 * pad;
  if (w <= 0 || h <= 0 || mw <= 0 || mh <= 0 || mw > 16384 || mh > 16384 ||
      (size_t)mw * mh > 8 * 1024 * 1024) {
    fputs("x11: shadow mask exceeds 8 MiB\n", stderr);
    exit(1);
  }
  size_t size = (size_t)mw * mh;
  ShadowMask *m = NULL;
  for (size_t i = 0; i < 32; i++) {
    if (!masks[i].picture) {
      m = &masks[i];
      break;
    }
  }
  while (!m || bytes + size > 8 * 1024 * 1024) {
    ShadowMask *oldest = NULL;
    for (size_t i = 0; i < 32; i++) {
      if (masks[i].picture && (!oldest || masks[i].used < oldest->used)) {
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
  unsigned char *pixels = calloc(size, 1), *scratch = malloc(size);
  if (!pixels || !scratch) {
    fputs("x11: cannot allocate shadow mask\n", stderr);
    exit(1);
  }
  for (int y = 0; y < mh; y++) {
    for (int x = 0; x < mw; x++) {
      int samples = 0;
      for (int sy = 0; sy < 2; sy++) {
        for (int sx = 0; sx < 2; sx++) {
          samples += inside(x + .25f + .5f * sx - pad + spread,
                            y + .25f + .5f * sy - pad + spread, w + 2 * spread,
                            h + 2 * spread, fmaxf(0, r + spread));
        }
      }
      pixels[(size_t)y * mw + x] = (unsigned char)((samples * 255 + 2) / 4);
    }
  }
  /* Three box passes approximate a Gaussian. CSS blur radius is 2 sigma. */
  if (box_radius) {
    for (int i = 0; i < 3; i++) {
      blur_axis(pixels, scratch, mw, mh, box_radius, 0);
      blur_axis(scratch, pixels, mw, mh, box_radius, 1);
    }
  }
  /* Outer box shadows never cover the inside of a transparent element. */
  for (int y = 0; y < h; y++) {
    for (int x = 0; x < w; x++) {
      int samples = 0;
      for (int sy = 0; sy < 2; sy++) {
        for (int sx = 0; sx < 2; sx++) {
          samples += inside(x + .25f + .5f * sx, y + .25f + .5f * sy, w, h, r);
        }
      }
      int px = x + pad - dx, py = y + pad - dy;
      if (px >= 0 && py >= 0 && px < mw && py < mh) {
        pixels[(size_t)py * mw + px] =
            (unsigned char)(pixels[(size_t)py * mw + px] * (4 - samples) / 4);
      }
    }
  }
  free(scratch);
  XImage *image = XCreateImage(d, DefaultVisual(d, DefaultScreen(d)), 8, ZPixmap, 0,
                               (char *)pixels, mw, mh, 8, 0);
  if (!image || image->bits_per_pixel != 8 || image->bytes_per_line != mw) {
    fputs("x11: cannot create A8 shadow image\n", stderr);
    exit(1);
  }
  Pixmap pixmap = XCreatePixmap(d, DefaultRootWindow(d), mw, mh, 8);
  GC gc = XCreateGC(d, pixmap, 0, NULL);
  XPutImage(d, pixmap, gc, image, 0, 0, 0, 0, mw, mh);
  XFreeGC(d, gc);
  XDestroyImage(image);
  Picture picture = XRenderCreatePicture(
      d, pixmap, XRenderFindStandardFormat(d, PictStandardA8), 0, NULL);
  *m = (ShadowMask){w,  h,  r,  blur,   spread,  pad,           mw,
                    mh, dx, dy, pixmap, picture, ++clock_value, size};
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
    ShadowMask *m = mask(d, w, h, radius, s->blur, s->spread, s->x, s->y);
    unsigned alpha = s->color >> 24;
    XRenderColor color = {
        (unsigned short)(((s->color >> 16) & 255) * alpha * 257 / 255),
        (unsigned short)(((s->color >> 8) & 255) * alpha * 257 / 255),
        (unsigned short)((s->color & 255) * alpha * 257 / 255),
        (unsigned short)(alpha * 257)};
    Picture fill = XRenderCreateSolidFill(d, &color);
    XRenderComposite(d, PictOpOver, fill, m->picture, destination, 0, 0, 0, 0,
                     x + s->x - m->pad, y + s->y - m->pad, m->mw, m->mh);
    XRenderFreePicture(d, fill);
  }
}
