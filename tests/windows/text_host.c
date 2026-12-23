/* What the Windows text and image sources need from the rest of the runtime. The
 * fixtures draw no SVG text and measure no images for layout. */
#include "app.h"
#include "ui/layout/images.h"
#include "ui/layout/internal.h"

unsigned long (*app_theme_text)(AppAppearance, unsigned long);

void layout_image_measure_host(int (*measure)(const AppImage *, int *, int *)) {
  (void)measure;
}

void layout_label(Bundle *b, const Style *style, const char *text, TextFont font,
                  AppClip room, int inset, int y, unsigned long color) {
  (void)b;
  (void)style;
  (void)text;
  (void)font;
  (void)room;
  (void)inset;
  (void)y;
  (void)color;
}

void layout_paint(Bundle *b, int kind, int index) {
  (void)b;
  (void)kind;
  (void)index;
}
