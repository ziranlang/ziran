#ifndef ZIRAN_UI_MASKS_H
#define ZIRAN_UI_MASKS_H

#include "../bundle_format.h"

struct AppRect;

/* A box as its shadow needs it. RADIUS has the x and y radius of each corner, from the
   top left one clockwise. An OPAQUE box hides the shadow behind it. */
typedef struct {
  int w, h;
  float radius[8];
  int opaque;
} UiMaskBox;

UiMaskBox ui_mask_box(const struct AppRect *r);

/* How much of the pixel whose top left corner is at (X, Y) a box of W by H covers. */
float ui_mask_coverage(float x, float y, float w, float h, const float radius[8]);

/* Pixel span of a clip shape on one pixel row, clamped to [x0, x1). */
int ui_shape_row(const AppShape *shape, int y, int x0, int x1, int *span_x,
                 int *span_w);

/* Box blur of an alpha mask along one axis; IN and OUT may not alias. */
void ui_mask_blur(const unsigned char *in, unsigned char *out, int w, int h, int radius,
                  int vertical);

/* Alpha bytes of a filled rounded rectangle, or of its border LINE pixels
   wide. NULL only when memory is out. */
unsigned char *ui_mask_shape(int w, int h, int radius, int line, float scale);

/* The outer shadow of a box in pixels, without equal columns and rows in its middle, so
   that boxes of all sizes with the same corners share its picture. */
typedef struct {
  int w, h; /* of the picture */
  /* So many more columns like the one at w / 2 and rows like the one at h / 2 */
  int across, down;
  int box[4]; /* the left, top, right and bottom of the box in the whole shadow */
} UiShadowFrame;

UiShadowFrame ui_shadow_frame(const UiMaskBox *box, const BoxShadow *shadow,
                              float scale);

/* The alpha bytes of that picture, or NULL when it is too large or memory is out. */
unsigned char *ui_shadow_pixels(const UiMaskBox *box, const BoxShadow *shadow,
                                float scale);

/* Alpha bytes of the outer shadow of BOX: the blurred, spread shape, without the part
   behind the box unless the box hides it. MW and MH receive the size with equal
   padding on all sides, even when the mask is too large. */
unsigned char *ui_mask_shadow(const UiMaskBox *box, const BoxShadow *shadow,
                              float scale, int *mw, int *mh);

#endif
