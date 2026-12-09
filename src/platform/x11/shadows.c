#include "shadows.h"
#include "../../ui/masks.h"
#include <X11/Xutil.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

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
  int pad = ui_mask_shadow_pad(blur, spread);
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
