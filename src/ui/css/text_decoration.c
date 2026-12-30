#include "text_decoration.h"
#include "border.h"
#include "color.h"
#include <strings.h>

/* The style that WORD names, or -1. */
static int decoration_style(const char *word) {
  static const char *const names[] = {"solid", "double", "dotted", "dashed", "wavy"};
  for (int i = 0; i < 5; i++) {
    if (!strcasecmp(word, names[i])) {
      return i << 2;
    }
  }
  return -1;
}

int css_text_decoration_declaration(const char *p, const char *text, Style *s,
                                    const Style *parent) {
  int whole = !strcasecmp(p, "text-decoration");
  int line = whole || !strcasecmp(p, "text-decoration-line");
  int color = whole || !strcasecmp(p, "text-decoration-color");
  int styled = whole || !strcasecmp(p, "text-decoration-style");
  if (!line && !color && !styled) {
    return 0;
  }
  Style next = *s;
  unsigned char lines = 0;
  unsigned rgb = 0, alpha;
  int colored = 0, style = 0;
  int inherit = !strcasecmp(text, "inherit");
  int reset = !strcasecmp(text, "initial") || !strcasecmp(text, "unset") ||
              !strcasecmp(text, "revert") || !strcasecmp(text, "revert-layer");
  if (inherit || reset) {
    if (inherit && parent) {
      lines = parent->decoration & DECORATION_LINES;
      style = parent->decoration & DECORATION_STYLES;
      rgb = parent->decoration_color_set || parent->decoration_color
                ? parent->decoration_color
                : parent->color;
      colored = 1;
    }
  } else {
    char parts[8][512];
    int n = css_value_parts(text, parts, 8, 0), none = 0, seen_style = 0,
        seen_color = 0;
    if (n < 1 || (!whole && !line && n != 1)) {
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
      } else if (styled && decoration_style(parts[i]) >= 0) {
        if (seen_style++) {
          return -1;
        }
        style = decoration_style(parts[i]);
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
    next.decoration = (unsigned char)(lines | (next.decoration & DECORATION_STYLES));
    next.decoration_set = 1;
  }
  if (styled) {
    next.decoration =
        (unsigned char)((next.decoration & DECORATION_LINES) | (unsigned)style);
  }
  if (color) {
    next.decoration_color = colored ? rgb : 0;
    next.decoration_color_set = colored;
  }
  *s = next;
  return 1;
}
