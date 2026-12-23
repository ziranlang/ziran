/* What the Windows text and image sources need from the rest of the runtime. The
 * fixtures draw no SVG text and measure no images for layout. */
#include "app.h"
#include "ui/layout/images.h"
#include "ui/layout/internal.h"

unsigned long (*app_theme_text)(AppAppearance, unsigned long);

void layout_image_measure_host(int (*measure)(const AppImage *, int *, int *)) {
  (void)measure;
}

void layout_add_text(Bundle *b, int x, int y, float size, int font, int weight,
                     int italic, unsigned long color, const char *s) {
  (void)b;
  (void)x;
  (void)y;
  (void)size;
  (void)font;
  (void)weight;
  (void)italic;
  (void)color;
  (void)s;
}
