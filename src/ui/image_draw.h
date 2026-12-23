#ifndef ZIRAN_IMAGE_DRAW_H
#define ZIRAN_IMAGE_DRAW_H
#include "../app.h"
#include "../platform/gpu/scene.h"
#include "../bundle_format.h"
#include <math.h>
#include <stdint.h>

/* Draws a decoded picture into its box: crop, object-fit, position and tint. */
static inline int image_draw(GpuBuilder *builder, GpuImage *pixels,
                             const AppImage *image) {
  double full_w = image->natural_w > 0 ? image->natural_w : gpu_image_width(pixels);
  double full_h = image->natural_h > 0 ? image->natural_h : gpu_image_height(pixels);
  int cropped = image->sw > 0 && image->sh > 0;
  double sx = cropped ? image->sx : 0, sy = cropped ? image->sy : 0;
  double sw = cropped ? image->sw : full_w, sh = cropped ? image->sh : full_h;
  double width = sw, height = sh;
  int x = image->x, y = image->y, w = image->w, h = image->h;
  int wide = w * sh > h * sw;
  if (image->object_fit == OBJECT_COVER) {
    if (wide) {
      height = h * sw / w;
      sy += (sh - height) * image->object_y / 100;
    } else {
      width = w * sh / h;
      sx += (sw - width) * image->object_x / 100;
    }
  } else if (image->object_fit == OBJECT_CONTAIN || image->resource < 0) {
    int contain = image->object_fit == OBJECT_CONTAIN;
    int fitted = (int)(wide ? h * sw / sh : w * sh / sw);
    fitted = fitted > 0 ? fitted : 1;
    if (wide) {
      x += (w - fitted) * (contain ? image->object_x : 50) / 100;
      w = fitted;
    } else {
      y += (h - fitted) * (contain ? image->object_y : 50) / 100;
      h = fitted;
    }
  }
  /* Layout has added the whole pixels of the frame offset. */
  float left = x + (image->frame_x - roundf(image->frame_x));
  float top = y + (image->frame_y - roundf(image->frame_y));
  uint32_t tint =
      image->tinted ? (uint32_t)(image->tint << 8) | style_background_alpha(image->tint)
                    : 0xffffffff;
  return gpu_builder_image(builder, pixels, left, top, w, h, image->radius, tint,
                           (float)(sx / full_w), (float)(sy / full_h),
                           (float)((sx + width) / full_w),
                           (float)((sy + height) / full_h));
}
#endif
