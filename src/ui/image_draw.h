#ifndef ZIRAN_IMAGE_DRAW_H
#define ZIRAN_IMAGE_DRAW_H
#include "../app.h"
#include "../platform/gpu/scene.h"
#include "../bundle_format.h"
#include <math.h>
#include <stdint.h>

typedef struct {
  double sx, sy, sw, sh; /* Crop in the original image, before downsampling. */
  float box[4];          /* Destination in layout units, before pixel snapping. */
} ImagePlacement;

/* Cover crops the source. Contain reduces the destination. Fragment lookup
 * textures have no intrinsic aspect ratio and always fill the given box. */
static inline ImagePlacement image_placement(const AppImage *image, int sx, int sy,
                                             int sw, int sh, int fragment) {
  ImagePlacement fit = {.sx = sx, .sy = sy, .sw = sw, .sh = sh};
  int x = image->x, y = image->y, w = image->w, h = image->h;
  int wide = (int64_t)w * sh > (int64_t)h * sw;
  if (!fragment && image->object_fit == OBJECT_COVER) {
    if (wide) {
      fit.sh = (double)h * sw / w;
      fit.sy += (sh - fit.sh) * image->object_y / 100;
    } else {
      fit.sw = (double)w * sh / h;
      fit.sx += (sw - fit.sw) * image->object_x / 100;
    }
  } else if (!fragment &&
             (image->object_fit == OBJECT_CONTAIN || image->resource < 0)) {
    int contain = image->object_fit == OBJECT_CONTAIN;
    int fitted = (int)(wide ? (int64_t)h * sw / sh : (int64_t)w * sh / sw);
    fitted = fitted > 0 ? fitted : 1;
    if (wide) {
      x += (int)((int64_t)(w - fitted) * (contain ? image->object_x : 50) / 100);
      w = fitted;
    } else {
      y += (int)((int64_t)(h - fitted) * (contain ? image->object_y : 50) / 100);
      h = fitted;
    }
  }
  /* Layout has added the whole pixels of the frame offset. */
  fit.box[0] = x + (image->frame_x - roundf(image->frame_x));
  fit.box[1] = y + (image->frame_y - roundf(image->frame_y));
  fit.box[2] = w;
  fit.box[3] = h;
  return fit;
}

static inline uint32_t image_tint(const AppImage *image) {
  return image->tinted
             ? (uint32_t)(image->tint << 8) | style_background_alpha(image->tint)
             : 0xffffffff;
}

/* Draw a complete decode, including any transparent margins. */
static inline int image_draw(GpuBuilder *builder, GpuImage *pixels,
                             const AppImage *image) {
  int full_w = image->natural_w > 0 ? image->natural_w : gpu_image_width(pixels);
  int full_h = image->natural_h > 0 ? image->natural_h : gpu_image_height(pixels);
  int cropped = image->sw > 0 && image->sh > 0;
  ImagePlacement fit =
      image_placement(image, cropped ? image->sx : 0, cropped ? image->sy : 0,
                      cropped ? image->sw : full_w, cropped ? image->sh : full_h, 0);
  return gpu_builder_image(
      builder, pixels, fit.box[0], fit.box[1], fit.box[2], fit.box[3], image->radius,
      image_tint(image), (float)(fit.sx / full_w), (float)(fit.sy / full_h),
      (float)((fit.sx + fit.sw) / full_w), (float)((fit.sy + fit.sh) / full_h));
}
#endif
