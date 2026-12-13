#include "logical.h"
#include "syntax.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>

enum { LOGICAL_SIZE, LOGICAL_EDGE, LOGICAL_OVERFLOW };

static const struct {
  const char *name;
  unsigned kind, axis, side;
  const char *family, *suffix;
} properties[] = {{"inline-size", LOGICAL_SIZE, 0, 0, "", ""},
                  {"block-size", LOGICAL_SIZE, 1, 0, "", ""},
                  {"min-inline-size", LOGICAL_SIZE, 0, 0, "min-", ""},
                  {"min-block-size", LOGICAL_SIZE, 1, 0, "min-", ""},
                  {"max-inline-size", LOGICAL_SIZE, 0, 0, "max-", ""},
                  {"max-block-size", LOGICAL_SIZE, 1, 0, "max-", ""},
                  {"overflow-inline", LOGICAL_OVERFLOW, 0, 0, "", ""},
                  {"overflow-block", LOGICAL_OVERFLOW, 1, 0, "", ""},
                  {"margin-inline", LOGICAL_EDGE, 0, 2, "margin", ""},
                  {"margin-block", LOGICAL_EDGE, 1, 2, "margin", ""},
                  {"margin-inline-start", LOGICAL_EDGE, 0, 0, "margin", ""},
                  {"margin-inline-end", LOGICAL_EDGE, 0, 1, "margin", ""},
                  {"margin-block-start", LOGICAL_EDGE, 1, 0, "margin", ""},
                  {"margin-block-end", LOGICAL_EDGE, 1, 1, "margin", ""},
                  {"padding-inline", LOGICAL_EDGE, 0, 2, "padding", ""},
                  {"padding-block", LOGICAL_EDGE, 1, 2, "padding", ""},
                  {"padding-inline-start", LOGICAL_EDGE, 0, 0, "padding", ""},
                  {"padding-inline-end", LOGICAL_EDGE, 0, 1, "padding", ""},
                  {"padding-block-start", LOGICAL_EDGE, 1, 0, "padding", ""},
                  {"padding-block-end", LOGICAL_EDGE, 1, 1, "padding", ""},
                  {"border-inline", LOGICAL_EDGE, 0, 2, "border", ""},
                  {"border-block", LOGICAL_EDGE, 1, 2, "border", ""},
                  {"border-inline-start", LOGICAL_EDGE, 0, 0, "border", ""},
                  {"border-inline-end", LOGICAL_EDGE, 0, 1, "border", ""},
                  {"border-block-start", LOGICAL_EDGE, 1, 0, "border", ""},
                  {"border-block-end", LOGICAL_EDGE, 1, 1, "border", ""},
                  {"border-inline-width", LOGICAL_EDGE, 0, 2, "border", "-width"},
                  {"border-block-width", LOGICAL_EDGE, 1, 2, "border", "-width"},
                  {"border-inline-start-width", LOGICAL_EDGE, 0, 0, "border", "-width"},
                  {"border-inline-end-width", LOGICAL_EDGE, 0, 1, "border", "-width"},
                  {"border-block-start-width", LOGICAL_EDGE, 1, 0, "border", "-width"},
                  {"border-block-end-width", LOGICAL_EDGE, 1, 1, "border", "-width"},
                  {"border-inline-color", LOGICAL_EDGE, 0, 2, "border", "-color"},
                  {"border-block-color", LOGICAL_EDGE, 1, 2, "border", "-color"},
                  {"border-inline-start-color", LOGICAL_EDGE, 0, 0, "border", "-color"},
                  {"border-inline-end-color", LOGICAL_EDGE, 0, 1, "border", "-color"},
                  {"border-block-start-color", LOGICAL_EDGE, 1, 0, "border", "-color"},
                  {"border-block-end-color", LOGICAL_EDGE, 1, 1, "border", "-color"}};

int css_writing_value(const char *p, const char *value, const Style *parent,
                      Style *out) {
  int direction = !strcasecmp(p, "direction");
  if (!direction && strcasecmp(p, "writing-mode")) {
    return 0;
  }
  unsigned result;
  if (!strcasecmp(value, "inherit") || !strcasecmp(value, "unset") ||
      !strcasecmp(value, "revert")) {
    result = parent ? (direction ? parent->text_direction : parent->writing_mode) : 0;
  } else if (!strcasecmp(value, "initial")) {
    result = 0;
  } else if (direction) {
    if (!strcasecmp(value, "ltr")) {
      result = 0;
    } else if (!strcasecmp(value, "rtl")) {
      result = 1;
    } else {
      return -1;
    }
  } else {
    static const char *const names[] = {"horizontal-tb", "vertical-rl", "vertical-lr",
                                        "sideways-rl", "sideways-lr"};
    for (result = 0; result < sizeof names / sizeof *names; result++) {
      if (!strcasecmp(value, names[result])) {
        break;
      }
    }
    if (result == sizeof names / sizeof *names) {
      return -1;
    }
  }
  if (direction) {
    out->text_direction = (unsigned char)result;
  } else {
    out->writing_mode = (unsigned char)result;
  }
  return 1;
}

static unsigned edge(const Style *style, unsigned axis, unsigned end) {
  unsigned first;
  if (axis) {
    first = !style->writing_mode ? 0
            : style->writing_mode == CSS_WRITING_VERTICAL_RL ||
                    style->writing_mode == CSS_WRITING_SIDEWAYS_RL
                ? 1
                : 3;
  } else if (!style->writing_mode) {
    first = style->text_direction ? 1 : 3;
  } else {
    first = (style->text_direction != (style->writing_mode == CSS_WRITING_SIDEWAYS_LR))
                ? 2
                : 0;
  }
  return end ? (first + 2) % 4 : first;
}

static int wide_keyword(const char *text) {
  return !strcasecmp(text, "inherit") || !strcasecmp(text, "initial") ||
         !strcasecmp(text, "unset") || !strcasecmp(text, "revert") ||
         !strcasecmp(text, "revert-layer");
}

static int pair(const char *text, char values[2][512]) {
  const char *cursor = text, *start = NULL, *end = NULL;
  unsigned count = 0, depth = 0;
  for (;;) {
    CssLexeme token;
    css_token_next(&cursor, &token);
    if ((!depth && token.kind == CSS_TOKEN_WHITESPACE) || !token.kind) {
      if (start) {
        size_t length = (size_t)(end - start);
        if (count == 2 || length >= 512) {
          return 0;
        }
        memcpy(values[count], start, length);
        values[count++][length] = 0;
        start = NULL;
      }
      if (!token.kind) {
        break;
      }
      continue;
    }
    if (token.kind == CSS_TOKEN_BAD_STRING || token.kind == CSS_TOKEN_BAD_URL) {
      return 0;
    }
    if (!start) {
      start = token.start;
    }
    if (token.kind == CSS_TOKEN_FUNCTION || token.kind == '(' || token.kind == '[' ||
        token.kind == '{') {
      depth++;
    } else if (token.kind == ')' || token.kind == ']' || token.kind == '}') {
      if (!depth) {
        return 0;
      }
      depth--;
    }
    end = cursor;
  }
  if (!count || depth ||
      (count == 2 && (wide_keyword(values[0]) || wide_keyword(values[1])))) {
    return 0;
  }
  if (count == 1) {
    strcpy(values[1], values[0]);
  }
  return 1;
}

int css_logical_expand(const char *name, const char *value, const Style *style,
                       CssLogicalExpansion *out) {
  size_t index;
  for (index = 0; index < sizeof properties / sizeof *properties; index++) {
    if (!strcasecmp(name, properties[index].name)) {
      break;
    }
  }
  if (index == sizeof properties / sizeof *properties) {
    return 0;
  }
  unsigned axis = properties[index].axis;
  unsigned kind = properties[index].kind;
  *out = (CssLogicalExpansion){.count = properties[index].side == 2 ? 2 : 1};
  if (out->count == 2 &&
      (strcmp(properties[index].family, "border") || *properties[index].suffix)) {
    if (!pair(value, out->values)) {
      return -1;
    }
  } else {
    if (strlen(value) >= sizeof out->values[0]) {
      return -1;
    }
    strcpy(out->values[0], value);
    strcpy(out->values[1], value);
  }
  static const char *const edges[] = {"top", "right", "bottom", "left"};
  for (unsigned i = 0; i < out->count; i++) {
    if (kind == LOGICAL_SIZE) {
      snprintf(out->properties[i], sizeof out->properties[i], "%s%s",
               properties[index].family,
               axis == !style->writing_mode ? "height" : "width");
    } else if (kind == LOGICAL_OVERFLOW) {
      snprintf(out->properties[i], sizeof out->properties[i], "overflow-%s",
               axis == !style->writing_mode ? "y" : "x");
    } else {
      unsigned side = edge(style, axis, out->count == 2 ? i : properties[index].side);
      snprintf(out->properties[i], sizeof out->properties[i], "%s-%s%s",
               properties[index].family, edges[side], properties[index].suffix);
    }
  }
  return 1;
}

static unsigned swap_flags(unsigned flags, unsigned a, unsigned b) {
  return (flags & ~(a | b)) | (flags & a ? b : 0) | (flags & b ? a : 0);
}

void css_logical_parent(const Style *parent, const Style *child, Style *out) {
  *out = *parent;
  out->edge_width_set = out->edge_color_set = 0;
  for (unsigned axis = 0; axis < 2; axis++) {
    for (unsigned end = 0; end < 2; end++) {
      unsigned from = edge(parent, axis, end), to = edge(child, axis, end);
      out->margin[to] = parent->margin[from];
      out->margin_auto = (out->margin_auto & ~(1u << to)) |
                         (((parent->margin_auto >> from) & 1u) << to);
      out->padding[to] = parent->padding[from];
      out->edge_width[to] = parent->edge_width[from];
      out->edge_color[to] = parent->edge_color[from];
      if (parent->edge_width_set & (1u << from)) {
        out->edge_width_set |= 1u << to;
      }
      if (parent->edge_color_set & (1u << from)) {
        out->edge_color_set |= 1u << to;
      }
    }
  }
  if (!!parent->writing_mode != !!child->writing_mode) {
    out->width = parent->height;
    out->height = parent->width;
    out->width_mode = parent->height_mode;
    out->height_mode = parent->width_mode;
    out->min_width = parent->min_height;
    out->min_height = parent->min_width;
    out->min_width_mode = parent->flags & STYLE_MIN_HEIGHT ? STYLE_PX : STYLE_AUTO;
    out->max_width = parent->max_height;
    out->max_height = parent->max_width;
    out->max_width_mode = parent->flags & STYLE_MAX_HEIGHT ? STYLE_PX : STYLE_AUTO;
    out->overflow_x = parent->overflow_y;
    out->overflow_y = parent->overflow_x;
    out->flags = swap_flags(parent->flags, STYLE_WIDTH, STYLE_HEIGHT);
    out->flags = swap_flags(out->flags, STYLE_MIN_WIDTH, STYLE_MIN_HEIGHT);
    out->flags = swap_flags(out->flags, STYLE_MAX_WIDTH, STYLE_MAX_HEIGHT);
  }
}
