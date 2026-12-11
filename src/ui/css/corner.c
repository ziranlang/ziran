#include "corner.h"
#include "border.h"
#include "syntax.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

/* Convex outer contours are supported. Unsupported concave values reject the
 * complete declaration; the existing value is retained by the cascade. */
static int shape_value(const char *text, const CssNumericContext *context, float *out) {
  const char *keywords[] = {"bevel", "round", "squircle", "square"};
  const float values[] = {0, 1, 2, 1000000};
  for (unsigned i = 0; i < sizeof values / sizeof *values; i++) {
    if (!strcasecmp(text, keywords[i])) {
      *out = values[i];
      return 1;
    }
  }
  const char *p = text;
  CssLexeme function;
  css_token_next(&p, &function);
  if (function.kind != CSS_TOKEN_FUNCTION ||
      strcasecmp(function.text, "superellipse")) {
    return 0;
  }
  size_t size = strlen(p);
  if (!size || p[size - 1] != ')' || size >= 512) {
    return 0;
  }
  char argument[512];
  memcpy(argument, p, size - 1);
  argument[size - 1] = 0;
  CssLexeme token, end;
  const char *cursor = argument;
  do {
    css_token_next(&cursor, &token);
  } while (token.kind == CSS_TOKEN_WHITESPACE);
  do {
    css_token_next(&cursor, &end);
  } while (end.kind == CSS_TOKEN_WHITESPACE);
  if (token.kind == CSS_TOKEN_IDENT && !strcasecmp(token.text, "infinity") &&
      !end.kind) {
    *out = 1000000;
    return 1;
  }
  CssNumeric number;
  if (!css_numeric_read(argument, context, &number) || number.unit != CSS_NUM_NUMBER ||
      number.value < 0 || !isfinite((float)number.value)) {
    return 0;
  }
  *out = (float)number.value;
  return 1;
}

int css_corner_declaration(const char *property, const char *text, Style *out,
                           const Style *parent, const CssNumericContext *context) {
  if (strncasecmp(property, "corner", 6) || (property[6] && property[6] != '-')) {
    return 0;
  }
  char suffix[96], radius[128];
  size_t size = strlen(property);
  if (size >= sizeof suffix) {
    return 0;
  }
  int shape_only = size >= 6 && !strcasecmp(property + size - 6, "-shape");
  size_t suffix_size = size - 6 - (shape_only ? 6 : 0);
  if (suffix_size) {
    memcpy(suffix, property + 6, suffix_size);
  }
  suffix[suffix_size] = 0;
  snprintf(radius, sizeof radius, "border%s-radius", suffix);
  int sequence[4];
  int corners = css_border_corner_sequence(radius, out, sequence);
  if (!corners) {
    return 0;
  }
  Style next = *out;
  int inherit = !strcasecmp(text, "inherit");
  int wide = inherit || !strcasecmp(text, "initial") || !strcasecmp(text, "unset") ||
             !strcasecmp(text, "revert") || !strcasecmp(text, "revert-layer");
  float shapes[4] = {1, 1, 1, 1};
  int shape_count = 0;
  char radii[512] = "", tokens[16][512];
  if (wide) {
    if (!shape_only &&
        css_border_declaration(radius, text, &next, parent, context) <= 0) {
      return -1;
    }
    int source[4];
    if (parent) {
      css_border_corner_sequence(radius, parent, source);
    }
    for (int q = 0; q < corners; q++) {
      int from = parent ? source[q] : 0;
      shapes[q] = inherit && parent && (parent->border_css.shape_set & (1u << from))
                      ? parent->border_css.shape[from]
                      : 1;
    }
    shape_count = corners;
  } else {
    int count = css_value_parts(text, tokens, 16, 1), group = 0, changes = 0;
    if (!count) {
      return -1;
    }
    for (int i = 0; i < count; i++) {
      float value;
      int is_shape = shape_value(tokens[i], context, &value);
      int current_group = is_shape ? 1 : 2;
      if (group && group != current_group) {
        changes++;
      }
      group = current_group;
      if (changes > 1 || (shape_only && !is_shape)) {
        return -1;
      }
      if (is_shape) {
        if (shape_count == corners) {
          return -1;
        }
        shapes[shape_count++] = value;
      } else {
        size_t used = strlen(radii), length = strlen(tokens[i]);
        if (used + length + 2 > sizeof radii) {
          return -1;
        }
        if (used) {
          radii[used++] = ' ';
        }
        memcpy(radii + used, tokens[i], length + 1);
      }
    }
    if (!shape_only && css_border_declaration(radius, *radii ? radii : "0", &next,
                                              parent, context) <= 0) {
      return -1;
    }
  }
  for (int q = 0; q < corners; q++) {
    int index = !shape_count                 ? 0
                : q < shape_count            ? q
                : shape_count == 3 && q == 3 ? 1
                                             : q % shape_count;
    next.border_css.shape[sequence[q]] = shapes[index];
    next.border_css.shape_set |= 1u << sequence[q];
  }
  *out = next;
  return 1;
}
