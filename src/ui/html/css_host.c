#include "../css/font.h"
#include "zx/runtime.h"

/* The display-independent runner has no UI bundle. Intern its CSS font lists
 * with the same indices and family limits used by the graphical host. */
void css_font_family(Style *style, const char *value) {
  static int count, lengths[BUNDLE_MAX_FONTSTACKS];
  static char stacks[BUNDLE_MAX_FONTSTACKS][BUNDLE_MAX_FONTFAM][BUNDLE_FONTNAME];
  int index = css_font_stack_register(value, &count, lengths, stacks);
  if (!index) {
    zx_error("invalid font family or too many font stacks");
  }
  style->font = (unsigned char)index;
  style->flags |= STYLE_FONT;
}
