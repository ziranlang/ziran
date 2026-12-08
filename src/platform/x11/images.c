#include "images.h"
#include "image_mask.h"
#include <X11/Xutil.h>
#include <X11/extensions/Xrender.h>
#include <png.h>
#include <webp/decode.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Encoded resources belong to the program; decoded server images belong to
 * this display. A source sheet is decoded once, regardless of its crops. */
typedef struct Image {
  const unsigned char *bytes;
  Picture picture;
  Pixmap pixmap;
  int w, h;
  struct Image *next;
} Image;

static Image *images;
static Picture destination;
static Drawable destination_drawable;

void x11_images_prepare(void) {
  x11_image_host(x11_image_draw, x11_images_close);
}

static _Noreturn void fail(const char *message) {
  fprintf(stderr, "x11 image: %s\n", message);
  exit(1);
}

static void dimensions(unsigned w, unsigned h) {
  if (!w || !h || w > 16384 || h > 16384 || (uint64_t)w * h > 16777216) {
    fail("image dimensions exceed the 64 MiB decoded image limit");
  }
}

static Image *load(Display *d, Window win, const AppImage *source) {
  for (Image *image = images; image; image = image->next) {
    if (image->bytes == source->bytes) {
      return image;
    }
  }
  unsigned char *rgba;
  int w, h;
  if (!strcmp(source->mime, "image/png")) {
    png_image png = {.version = PNG_IMAGE_VERSION};
    if (!png_image_begin_read_from_memory(&png, source->bytes, source->length)) {
      fail("invalid PNG resource");
    }
    dimensions(png.width, png.height);
    png.format = PNG_FORMAT_RGBA;
    rgba = malloc(PNG_IMAGE_SIZE(png));
    if (!rgba) {
      fail("out of memory");
    }
    if (!png_image_finish_read(&png, NULL, rgba, 0, NULL)) {
      fail("cannot decode PNG resource");
    }
    w = (int)png.width;
    h = (int)png.height;
    png_image_free(&png);
  } else if (!strcmp(source->mime, "image/webp")) {
    if (!WebPGetInfo(source->bytes, source->length, &w, &h)) {
      fail("invalid WebP resource");
    }
    dimensions((unsigned)w, (unsigned)h);
    rgba = malloc((size_t)w * h * 4);
    if (!rgba) {
      fail("out of memory");
    }
    if (!WebPDecodeRGBAInto(source->bytes, source->length, rgba, (size_t)w * h * 4,
                            w * 4)) {
      fail("cannot decode WebP resource");
    }
  } else {
    fail("unsupported image MIME type");
  }
  Image *image = calloc(1, sizeof *image);
  if (!image) {
    fail("out of memory");
  }
  image->bytes = source->bytes;
  image->w = w;
  image->h = h;
  image->pixmap = XCreatePixmap(d, win, (unsigned)w, (unsigned)h, 32);
  XImage *pixels = XCreateImage(d, DefaultVisual(d, DefaultScreen(d)), 32, ZPixmap, 0,
                                NULL, (unsigned)w, (unsigned)h, 32, 0);
  if (!pixels) {
    fail("cannot allocate X image");
  }
  pixels->data = calloc((size_t)pixels->bytes_per_line, (size_t)h);
  if (!pixels->data) {
    fail("out of memory");
  }
  for (int y = 0; y < h; y++) {
    for (int x = 0; x < w; x++) {
      const unsigned char *p = rgba + ((size_t)y * w + x) * 4;
      unsigned a = p[3];
      unsigned long pixel = (a << 24) | (((p[0] * a + 127) / 255) << 16) |
                            (((p[1] * a + 127) / 255) << 8) | ((p[2] * a + 127) / 255);
      XPutPixel(pixels, x, y, pixel);
    }
  }
  free(rgba);
  GC gc = XCreateGC(d, image->pixmap, 0, NULL);
  XPutImage(d, image->pixmap, gc, pixels, 0, 0, 0, 0, (unsigned)w, (unsigned)h);
  XFreeGC(d, gc);
  XDestroyImage(pixels);
  image->picture = XRenderCreatePicture(
      d, image->pixmap, XRenderFindStandardFormat(d, PictStandardARGB32), 0, NULL);
  image->next = images;
  images = image;
  return image;
}

void x11_image_draw(Display *d, Drawable win, const AppImage *source,
                    const AppClip *clip) {
  if (destination_drawable != win) {
    if (destination) {
      XRenderFreePicture(d, destination);
    }
    destination = XRenderCreatePicture(
        d, win, XRenderFindVisualFormat(d, DefaultVisual(d, DefaultScreen(d))), 0,
        NULL);
    destination_drawable = win;
  }
  XRectangle rectangle = {clip->x, clip->y, (unsigned short)clip->w,
                          (unsigned short)clip->h};
  XRenderSetPictureClipRectangles(d, destination, 0, 0, &rectangle, 1);
  Image *image = load(d, win, source);
  int sw = source->sw ? source->sw : image->w;
  int sh = source->sh ? source->sh : image->h;
  if (source->sx < 0 || source->sy < 0 || sw <= 0 || sh <= 0 ||
      sw > image->w - source->sx || sh > image->h - source->sy) {
    fail("source rectangle exceeds image");
  }
  if (source->w <= 0 || source->h <= 0) {
    return;
  }
  Picture rounded = x11_image_mask(d, win, source->w, source->h, source->radius);
  XTransform transform = {
      {{XDoubleToFixed((double)sw / source->w), 0, XDoubleToFixed(source->sx)},
       {0, XDoubleToFixed((double)sh / source->h), XDoubleToFixed(source->sy)},
       {0, 0, XDoubleToFixed(1)}}};
  XRenderSetPictureTransform(d, image->picture, &transform);
  XRenderSetPictureFilter(d, image->picture, FilterBilinear, NULL, 0);
  if (source->tinted) {
    XRenderColor color = {.red = (unsigned short)(((source->tint >> 16) & 255) * 257),
                          .green = (unsigned short)(((source->tint >> 8) & 255) * 257),
                          .blue = (unsigned short)((source->tint & 255) * 257),
                          .alpha = 65535};
    Picture solid = XRenderCreateSolidFill(d, &color);
    if (rounded) {
      Pixmap pixels =
          XCreatePixmap(d, win, (unsigned)source->w, (unsigned)source->h, 32);
      Picture tinted = XRenderCreatePicture(
          d, pixels, XRenderFindStandardFormat(d, PictStandardARGB32), 0, NULL);
      XRenderComposite(d, PictOpSrc, solid, image->picture, tinted, 0, 0, 0, 0, 0, 0,
                       (unsigned)source->w, (unsigned)source->h);
      XRenderComposite(d, PictOpOver, tinted, rounded, destination, 0, 0, 0, 0,
                       source->x, source->y, (unsigned)source->w, (unsigned)source->h);
      XRenderFreePicture(d, tinted);
      XFreePixmap(d, pixels);
    } else {
      XRenderComposite(d, PictOpOver, solid, image->picture, destination, 0, 0, 0, 0,
                       source->x, source->y, (unsigned)source->w, (unsigned)source->h);
    }
    XRenderFreePicture(d, solid);
  } else {
    XRenderComposite(d, PictOpOver, image->picture, rounded, destination, 0, 0, 0, 0,
                     source->x, source->y, (unsigned)source->w, (unsigned)source->h);
  }
}

void x11_images_close(Display *d) {
  x11_image_masks_close(d);
  while (images) {
    Image *next = images->next;
    XRenderFreePicture(d, images->picture);
    XFreePixmap(d, images->pixmap);
    free(images);
    images = next;
  }
  if (destination) {
    XRenderFreePicture(d, destination);
  }
  destination = 0;
  destination_drawable = 0;
}
