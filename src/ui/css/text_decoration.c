#include "text_decoration.h"
#include "border.h"
#include "color.h"
#include <strings.h>

int css_text_decoration_declaration(const char *p, const char *text, Style *s,
                                    const Style *parent) {
  int whole = !strcasecmp(p, "text-decoration");
  int line = whole || !strcasecmp(p, "text-decoration-line");
  int color = whole || !strcasecmp(p, "text-decoration-color");
  if (!line && !color) {
    return 0;
  }
  Style next = *s;
  unsigned char lines = 0;
  unsigned rgb = 0, alpha;
  int colored = 0;
  int inherit = !strcasecmp(text, "inherit");
  int reset = !strcasecmp(text, "initial") || !strcasecmp(text, "unset") ||
              !strcasecmp(text, "revert") || !strcasecmp(text, "revert-layer");
  if (inherit || reset) {
    if (inherit && parent) {
      lines = parent->decoration;
      rgb = parent->decoration_color_set || parent->decoration_color
                ? parent->decoration_color
                : parent->color;
      colored = 1;
    }
  } else {
    char parts[8][512];
    int n = css_value_parts(text, parts, 8, 0), none = 0, solid = 0, seen_color = 0;
    if (n < 1 || (!whole && color && n != 1)) {
      return -1;
    }
    for (int i = 0; i < n; i++) {
      int bit = !strcasecmp(parts[i], "underline")      ? DECORATION_UNDERLINE
                : !strcasecmp(parts[i], "line-through") ? DECORATION_LINE_THROUGH
                                                        : 0;
      if (line && bit) {
        if (none || (lines & bit)) {
          return -1;
        }
        lines |= bit;
      } else if (line && !strcasecmp(parts[i], "none")) {
        if (none || lines) {
          return -1;
        }
        none = 1;
      } else if (whole && !strcasecmp(parts[i], "solid")) {
        if (solid++) {
          return -1;
        }
      } else if (color && !seen_color) {
        seen_color = 1;
        if (strcasecmp(parts[i], "currentcolor")) {
          if (!css_color(parts[i], s, parent, &rgb, &alpha)) {
            return -1;
          }
          rgb = (unsigned)style_background_color(rgb, alpha);
          colored = 1;
        }
      } else {
        return -1;
      }
    }
  }
  if (line) {
    next.decoration = lines;
    next.decoration_set = 1;
  }
  if (color) {
    next.decoration_color = colored ? rgb : 0;
    next.decoration_color_set = colored;
  }
  *s = next;
  return 1;
}
