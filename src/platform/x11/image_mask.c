#include "image_mask.h"
#include <X11/Xutil.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

/* Display-owned alpha masks. Different images and atlas crops share a mask;
 * the cache is bounded to 16 MiB and never depends on Cairo. */
typedef struct ImageMask {
  int width, height, radius;
  size_t size;
  Pixmap pixels;
  Picture picture;
  struct ImageMask *next;
} ImageMask;

static ImageMask *masks;
static size_t mask_bytes;

static _Noreturn void fail(void) {
  fputs("x11 image: cannot allocate rounded image mask\n", stderr);
  exit(1);
}

static void remove_mask(Display *d) {
  ImageMask *mask = masks;
  masks = mask->next;
  mask_bytes -= mask->size;
  XRenderFreePicture(d, mask->picture);
  XFreePixmap(d, mask->pixels);
  free(mask);
}

Picture x11_image_mask(Display *d, Window win, int width, int height, int radius) {
  if (radius <= 0) {
    return None;
  }
  if (radius > width / 2) {
    radius = width / 2;
  }
  if (radius > height / 2) {
    radius = height / 2;
  }
  if (!radius) {
    return None;
  }
  uint64_t size = (uint64_t)width * (uint64_t)height;
  if (width <= 0 || height <= 0 || size > 16777216) {
    fail();
  }
  for (ImageMask *mask = masks; mask; mask = mask->next) {
    if (mask->width == width && mask->height == height && mask->radius == radius) {
      return mask->picture;
    }
  }
  while (masks && mask_bytes + size > 16777216) {
    remove_mask(d);
  }
  ImageMask *mask = calloc(1, sizeof *mask);
  XImage *image = XCreateImage(d, DefaultVisual(d, DefaultScreen(d)), 8, ZPixmap, 0,
                               NULL, (unsigned)width, (unsigned)height, 8, 0);
  if (!mask || !image) {
    fail();
  }
  image->data = calloc((size_t)image->bytes_per_line, (size_t)height);
  if (!image->data) {
    fail();
  }
  for (int y = 0; y < height; y++) {
    for (int x = 0; x < width; x++) {
      int coverage = 16;
      if ((x < radius || x >= width - radius) && (y < radius || y >= height - radius)) {
        float cx = x < radius ? (float)radius : (float)(width - radius);
        float cy = y < radius ? (float)radius : (float)(height - radius);
        coverage = 0;
        for (int sy = 0; sy < 4; sy++) {
          for (int sx = 0; sx < 4; sx++) {
            float dx = x + (sx + 0.5f) * 0.25f - cx, dy = y + (sy + 0.5f) * 0.25f - cy;
            if (dx * dx + dy * dy <= (float)radius * radius) {
              coverage++;
            }
          }
        }
      }
      XPutPixel(image, x, y, (unsigned long)((coverage * 255 + 8) / 16));
    }
  }
  mask->pixels = XCreatePixmap(d, win, (unsigned)width, (unsigned)height, 8);
  GC gc = XCreateGC(d, mask->pixels, 0, NULL);
  XPutImage(d, mask->pixels, gc, image, 0, 0, 0, 0, (unsigned)width, (unsigned)height);
  XFreeGC(d, gc);
  XDestroyImage(image);
  mask->picture = XRenderCreatePicture(
      d, mask->pixels, XRenderFindStandardFormat(d, PictStandardA8), 0, NULL);
  mask->width = width;
  mask->height = height;
  mask->radius = radius;
  mask->size = (size_t)size;
  mask->next = masks;
  masks = mask;
  mask_bytes += mask->size;
  return mask->picture;
}

void x11_image_masks_close(Display *d) {
  while (masks) {
    remove_mask(d);
  }
}
