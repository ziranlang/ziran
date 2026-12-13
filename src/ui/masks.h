#ifndef ZIRAN_UI_MASKS_H
#define ZIRAN_UI_MASKS_H

#include "../bundle_format.h"

typedef enum {
  /* Four by four samples per pixel: love's masks and shadows. */
  UI_MASK_SAMPLES_16,
  /* Two by two samples per pixel: the X11 shadow host. */
  UI_MASK_SAMPLES_4
} UiMaskSamples;

/* Coverage of the rounded rectangle whose top left corner is at (x, y),
   sampled around the pixel's center. */
float ui_mask_coverage(float x, float y, float w, float h, float r,
                       UiMaskSamples samples);

/* Pixel span of a clip shape on one pixel row, clamped to [x0, x1). */
int ui_shape_row(const AppShape *shape, int y, int x0, int x1, int *span_x,
                 int *span_w);

/* Box blur of an alpha mask along one axis; IN and OUT may not alias. */
void ui_mask_blur(const unsigned char *in, unsigned char *out, int w, int h, int radius,
                  int vertical);

/* Alpha bytes of a filled rounded rectangle, or of its border LINE pixels
   wide. NULL only when memory is out. */
unsigned char *ui_mask_shape(int w, int h, int radius, int line, UiMaskSamples samples);
unsigned char *ui_mask_shape_scaled(int w, int h, int radius, int line, float scale,
                                    UiMaskSamples samples);

/* Padding that a shadow mask adds around the element. */
int ui_mask_shadow_pad(int blur, int spread);

/* Alpha bytes of the outer box shadow of a W by H rounded element: the
   blurred, spread shape with the element's own coverage removed. MW and MH
   receive the padded mask size even when the mask is too large. */
unsigned char *ui_mask_shadow(int w, int h, int radius, const BoxShadow *shadow,
                              UiMaskSamples samples, int *mw, int *mh);
unsigned char *ui_mask_shadow_scaled(int w, int h, int radius, const BoxShadow *shadow,
                                     float scale, UiMaskSamples samples, int *mw,
                                     int *mh);

#endif
