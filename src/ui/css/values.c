#include "grid_values.h"
#include "border.h"
#include "corner.h"
#include "background.h"
#include "font.h"
#include "outline.h"
#include "shadow_values.h"
#include "text_decoration.h"
#include "effect.h"
#include "gradient.h"
#include "internal.h"
#include "motion.h"
#include "numeric.h"
#include "logical.h"
#include "color.h"
#include "supports.h"
#include "syntax.h"
#include <strings.h>
#include <math.h>
#include <limits.h>

/* Length values resolve against the declaration list being applied. The list
 * pre-scan fixes the element font size first, so em lengths are order
 * independent the way a browser computes them. The engine is single threaded
 * per UI, so the two statics below do not need locking. */
static double em_base = 16;
static double settled_em;
static double lh_base;
static double root_font = 16;

void css_root_font_size(double px) {
  if (px >= 1 && px <= 255) {
    root_font = px;
  }
}

void css_em_settle(double size) {
  settled_em = size;
}

double css_font_reference(const Style *style, const Style *parent) {
  if ((style->flags & STYLE_SIZE) && style->size) {
    return style->size;
  }
  if (style->text_size) {
    return style->text_size;
  }
  if (parent && (parent->flags & STYLE_SIZE) && parent->size) {
    return parent->size;
  }
  return 16;
}

/* A resolved length: absolute pixels, or a bare percentage kept symbolic so
 * layout can size it against the containing block. Mixed widths are
 * evaluated later, when the containing block is known. */
typedef struct {
  int mode;
  double value;
} CssLength;

static int numeric_length(const char *text, CssLength *out) {
  const CssNumericContext context = {em_base, root_font, css_viewport_extent(0),
                                     css_viewport_extent(1), lh_base};
  CssNumeric numeric;
  if (!css_numeric_read(text, &context, &numeric)) {
    return 0;
  }
  if (numeric.unit == CSS_NUM_PX ||
      (numeric.unit == CSS_NUM_NUMBER && numeric.value == 0)) {
    out->mode = STYLE_PX;
  } else if (numeric.unit == CSS_NUM_PERCENT) {
    out->mode = STYLE_PERCENT;
  } else {
    return 0;
  }
  out->value = numeric.value;
  return 1;
}

static int parse_math(const char **cursor, CssLength *out);
static int skip_comma(const char **cursor);
static int parse_math_function(const char *value, CssLength *out);

typedef struct {
  const char *start;
  size_t length;
} CssToken;

static int split_value_tokens(char *buffer, CssToken *tokens, int max);
static int token_text(const CssToken *token, char *out, int cap);
static int token_is(const CssToken *token, const char *text);

static int grid_alignment(unsigned char *out, const char *value);

static int read_number_token(const char **cursor, double *out) {
  const char *s = *cursor;
  char *end;
  double value = ascii_strtod(s, &end);
  if (end == s || !isfinite(value)) {
    return 0;
  }
  *cursor = end;
  *out = value;
  return 1;
}

static int length_unit(const char *name, double amount, CssLength *out) {
  if (!strcasecmp(name, "px")) {
    out->mode = STYLE_PX;
    out->value = amount;
  } else if (!strcasecmp(name, "em")) {
    out->mode = STYLE_PX;
    out->value = amount * em_base;
  } else if (!strcasecmp(name, "rem")) {
    out->mode = STYLE_PX;
    out->value = amount * root_font;
  } else if (!strcasecmp(name, "lh")) {
    out->mode = STYLE_PX;
    out->value = amount * (lh_base > 0 ? lh_base : 1.2 * em_base);
  } else if (!strcasecmp(name, "vw") || !strcasecmp(name, "vh") ||
             !strcasecmp(name, "vmin") || !strcasecmp(name, "vmax")) {
    int vertical = strcasecmp(name, "vw") != 0;
    int extent = css_viewport_extent(vertical);
    if (!strcasecmp(name, "vmin")) {
      extent = css_viewport_extent(0) < css_viewport_extent(1) ? css_viewport_extent(0)
                                                               : css_viewport_extent(1);
    } else if (!strcasecmp(name, "vmax")) {
      extent = css_viewport_extent(0) > css_viewport_extent(1) ? css_viewport_extent(0)
                                                               : css_viewport_extent(1);
    }
    out->mode = STYLE_PX;
    out->value = amount * extent / 100.0;
  } else if (!strcasecmp(name, "cm")) {
    out->mode = STYLE_PX;
    out->value = amount * 96 / 2.54;
  } else if (!strcasecmp(name, "mm")) {
    out->mode = STYLE_PX;
    out->value = amount * 96 / 25.4;
  } else if (!strcasecmp(name, "q")) {
    out->mode = STYLE_PX;
    out->value = amount * 96 / 101.6;
  } else if (!strcasecmp(name, "in")) {
    out->mode = STYLE_PX;
    out->value = amount * 96;
  } else if (!strcasecmp(name, "pt")) {
    out->mode = STYLE_PX;
    out->value = amount * 96 / 72.0;
  } else if (!strcasecmp(name, "pc")) {
    out->mode = STYLE_PX;
    out->value = amount * 16;
  } else if (!strcasecmp(name, "%")) {
    out->mode = STYLE_PERCENT;
    out->value = amount;
  } else {
    return 0;
  }
  return 1;
}

static void skip_spaces(const char **cursor) {
  while (isspace((unsigned char)**cursor)) {
    (*cursor)++;
  }
}

static int read_term(const char **cursor, CssLength *out) {
  CssLength left;
  double number;
  skip_spaces(cursor);
  /* Math functions nest: calc(min(10px, 1em) + 2px) is a single term. */
  if (!strncasecmp(*cursor, "calc(", 5) || !strncasecmp(*cursor, "min(", 4) ||
      !strncasecmp(*cursor, "max(", 4) || !strncasecmp(*cursor, "clamp(", 6)) {
    const char *start = *cursor;
    const char *stop = strchr(start, '(');
    const char *scan = stop;
    int depth = 1;
    while (*scan && depth) {
      scan++;
      if (*scan == '(') {
        depth++;
      } else if (*scan == ')') {
        depth--;
      }
    }
    if (depth || !*scan) {
      return 0;
    }
    char inner[512];
    size_t n = (size_t)(scan - start + 1);
    if (n >= sizeof inner) {
      return 0;
    }
    memcpy(inner, start, n);
    inner[n] = 0;
    if (!parse_math_function(inner, out)) {
      return 0;
    }
    *cursor = scan + 1;
    return 1;
  }
  if (**cursor == '(') {
    (*cursor)++;
    if (!parse_math(cursor, &left)) {
      return 0;
    }
    skip_spaces(cursor);
    if (**cursor != ')') {
      return 0;
    }
    (*cursor)++;
    *out = left;
    return 1;
  }
  if (!read_number_token(cursor, &number)) {
    return 0;
  }
  skip_spaces(cursor);
  const char *start = *cursor;
  while (isalnum((unsigned char)**cursor) || **cursor == '%') {
    (*cursor)++;
  }
  size_t n = (size_t)(*cursor - start);
  if (!n) {
    /* Unitless numbers keep working as pixels: JSX inline styles feed plain
     * numbers such as width={320} into the same parser. */
    out->mode = STYLE_PX;
    out->value = number;
    return 1;
  }
  char unit[8];
  if (n >= sizeof unit) {
    return 0;
  }
  memcpy(unit, start, n);
  unit[n] = 0;
  return length_unit(unit, number, out);
}

static int combine_terms(CssLength *left, const CssLength *right, char op) {
  if (left->mode != right->mode) {
    return 0;
  }
  if (op == '+') {
    left->value += right->value;
  } else if (op == '-') {
    left->value -= right->value;
  } else {
    return 0;
  }
  return 1;
}

static int read_factor(const char **cursor, CssLength *out) {
  CssLength left;
  if (!read_term(cursor, &left)) {
    return 0;
  }
  for (;;) {
    const char *look = *cursor;
    skip_spaces(&look);
    if (*look != '*' && *look != '/') {
      break;
    }
    const char *next = look + 1;
    CssLength right;
    if (!read_term(&next, &right) || right.mode != STYLE_PX ||
        (look[0] == '/' && right.value == 0)) {
      return 0;
    }
    if (left.mode == STYLE_PX) {
      left.value = look[0] == '*' ? left.value * right.value : left.value / right.value;
    } else {
      double factor = look[0] == '*' ? right.value : 1 / right.value;
      left.value *= factor;
    }
    *cursor = next;
  }
  *out = left;
  return 1;
}

/* calc() argument: a CSS sum of terms. Percentages and pixels never mix, so
 * mixed sums are rejected and the whole declaration is dropped. */
static int parse_math(const char **cursor, CssLength *out) {
  CssLength left;
  if (!read_factor(cursor, &left)) {
    return 0;
  }
  for (;;) {
    const char *look = *cursor;
    skip_spaces(&look);
    if (*look != '+' && *look != '-') {
      break;
    }
    const char *next = look + 1;
    CssLength right;
    if (!read_factor(&next, &right) || !combine_terms(&left, &right, *look)) {
      return 0;
    }
    *cursor = next;
  }
  *out = left;
  return 1;
}

/* min(), max() and clamp(): every argument must resolve to the same mode. */
static int parse_extremum(const char **cursor, CssLength *out, char kind) {
  CssLength result;
  int count = 0;
  for (;;) {
    CssLength part;
    if (!parse_math(cursor, &part)) {
      return 0;
    }
    if (!count) {
      result = part;
    } else if (part.mode != result.mode) {
      return 0;
    } else if (kind == 'n'   ? part.value < result.value
               : kind == 'x' ? part.value > result.value
                             : 0) {
      result = part;
    }
    count++;
    skip_spaces(cursor);
    if (**cursor == ',') {
      (*cursor)++;
      continue;
    }
    break;
  }
  *out = result;
  return 1;
}

/* clamp(min, preferred, max) evaluates as max(min, min(preferred, max)). */
static int parse_clamp(const char **cursor, CssLength *out) {
  CssLength parts[3];
  for (int i = 0; i < 3; i++) {
    if (i && !skip_comma(cursor)) {
      return 0;
    }
    if (!parse_math(cursor, &parts[i]) || (i && parts[i].mode != parts[0].mode)) {
      return 0;
    }
  }
  CssLength middle = parts[1];
  if (middle.value > parts[2].value) {
    middle = parts[2];
  }
  if (parts[0].value > middle.value) {
    middle = parts[0];
  }
  *out = middle;
  return 1;
}

static int skip_comma(const char **cursor) {
  skip_spaces(cursor);
  if (**cursor != ',') {
    return 0;
  }
  (*cursor)++;
  return 1;
}

static int parse_math_function(const char *value, CssLength *out) {
  const char *cursor = value;
  if (!strncasecmp(cursor, "calc(", 5)) {
    cursor += 5;
    if (!parse_math(&cursor, out)) {
      return 0;
    }
  } else if (!strncasecmp(cursor, "min(", 4)) {
    cursor += 4;
    if (!parse_extremum(&cursor, out, 'n')) {
      return 0;
    }
  } else if (!strncasecmp(cursor, "max(", 4)) {
    cursor += 4;
    if (!parse_extremum(&cursor, out, 'x')) {
      return 0;
    }
  } else if (!strncasecmp(cursor, "clamp(", 6)) {
    cursor += 6;
    if (!parse_clamp(&cursor, out)) {
      return 0;
    }
  } else {
    return 0;
  }
  skip_spaces(&cursor);
  return *cursor == ')' && !cursor[1];
}

static int overflow_mode(const char *value) {
  if (!strcasecmp(value, "visible") || !strcasecmp(value, "initial") ||
      !strcasecmp(value, "unset")) {
    return OVERFLOW_VISIBLE;
  }
  if (!strcasecmp(value, "clip")) {
    return OVERFLOW_CLIP;
  }
  if (!strcasecmp(value, "inherit")) {
    return OVERFLOW_INHERIT;
  }
  if (!strcasecmp(value, "hidden")) {
    return OVERFLOW_HIDDEN;
  }
  if (!strcasecmp(value, "auto")) {
    return OVERFLOW_AUTO;
  }
  if (!strcasecmp(value, "scroll")) {
    return OVERFLOW_SCROLL;
  }
  return -1;
}

static int overflow_parse(Style *style, const char *property, const char *value) {
  char *text = strdup(value), *save = NULL;
  if (!text) {
    fputs("css: cannot allocate overflow value\n", stderr);
    exit(1);
  }
  char *first = strtok_r(text, " \t\r\n", &save),
       *second = strtok_r(NULL, " \t\r\n", &save);
  int x = first ? overflow_mode(first) : -1, y = second ? overflow_mode(second) : x;
  int valid = x >= 0 && y >= 0 && !strtok_r(NULL, " \t\r\n", &save);
  if (second && (strcasecmp(property, "overflow") || x == OVERFLOW_INHERIT ||
                 y == OVERFLOW_INHERIT || !strcasecmp(first, "initial") ||
                 !strcasecmp(first, "unset") || !strcasecmp(second, "initial") ||
                 !strcasecmp(second, "unset"))) {
    valid = 0;
  }
  if (valid) {
    if (strcasecmp(property, "overflow-y")) {
      style->overflow_x = x;
    }
    if (strcasecmp(property, "overflow-x")) {
      style->overflow_y = y;
    }
  }
  free(text);
  return valid;
}

#define TRANSFORM_PI 3.14159265358979323846

static int transform_read(const char **cursor, CssLexeme *token) {
  do {
    css_token_next(cursor, token);
    if (token->truncated) {
      return 0;
    }
  } while (token->kind == CSS_TOKEN_WHITESPACE);
  return 1;
}

/* Preserve units after conversion. A scale factor can be a number or a
 * percentage, while translations accept lengths and percentages. */
enum { TRANSFORM_NUMBER, TRANSFORM_PERCENT, TRANSFORM_ANGLE, TRANSFORM_LENGTH };

static int transform_number(const char **cursor, double *value, int *kind) {
  CssLexeme token;
  if (!transform_read(cursor, &token)) {
    return 0;
  }
  *kind = TRANSFORM_NUMBER;
  if (token.kind == CSS_TOKEN_NUMBER) {
    *value = token.number;
  } else if (token.kind == CSS_TOKEN_PERCENTAGE) {
    *value = token.number;
    *kind = TRANSFORM_PERCENT;
  } else if (token.kind == CSS_TOKEN_DIMENSION) {
    *kind = TRANSFORM_LENGTH;
    *value = token.number;
    if (!strcasecmp(token.text, "px")) {
    } else if (!strcasecmp(token.text, "em")) {
      *value *= em_base;
    } else if (!strcasecmp(token.text, "rem")) {
      *value *= root_font;
    } else if (!strcasecmp(token.text, "deg")) {
      *kind = TRANSFORM_ANGLE;
    } else if (!strcasecmp(token.text, "grad")) {
      *value *= 0.9;
      *kind = TRANSFORM_ANGLE;
    } else if (!strcasecmp(token.text, "rad")) {
      *value *= 180 / TRANSFORM_PI;
      *kind = TRANSFORM_ANGLE;
    } else if (!strcasecmp(token.text, "turn")) {
      *value *= 360;
      *kind = TRANSFORM_ANGLE;
    } else if (!strcasecmp(token.text, "pt")) {
      *value *= 96.0 / 72.0;
    } else if (!strcasecmp(token.text, "pc")) {
      *value *= 16;
    } else if (!strcasecmp(token.text, "in")) {
      *value *= 96;
    } else if (!strcasecmp(token.text, "cm")) {
      *value *= 96 / 2.54;
    } else if (!strcasecmp(token.text, "mm")) {
      *value *= 96 / 25.4;
    } else if (!strcasecmp(token.text, "q")) {
      *value *= 96 / 101.6;
    } else {
      return 0;
    }
  } else {
    return 0;
  }
  return isfinite(*value) && fabs(*value) <= 1e9;
}

/* Transform lists post-multiply: each function maps the space the earlier
 * functions produced, so points see the list from right to left. */
static void transform_compose(float *m, float a, float b, float c, float d, float e,
                              float f) {
  float result[6] = {m[0] * a + m[2] * b,        m[1] * a + m[3] * b,
                     m[0] * c + m[2] * d,        m[1] * c + m[3] * d,
                     m[0] * e + m[2] * f + m[4], m[1] * e + m[3] * f + m[5]};
  memcpy(m, result, sizeof result);
}

static int transform_parse(Style *style, const char *v) {
  const char *cursor = v;
  CssLexeme token;
  float matrix[6] = {1, 0, 0, 1, 0, 0};
  float percent[4] = {0};
  int functions = 0;
  for (;;) {
    if (!transform_read(&cursor, &token)) {
      return 0;
    }
    if (token.kind == CSS_TOKEN_EOF) {
      break;
    }
    if (token.kind == CSS_TOKEN_IDENT) {
      if (strcasecmp(token.text, "none") || functions ||
          !transform_read(&cursor, &token) || token.kind != CSS_TOKEN_EOF) {
        return 0;
      }
      style->transform_set = 0;
      return 1;
    }
    if (token.kind != CSS_TOKEN_FUNCTION || strlen(token.text) > 15) {
      return 0;
    }
    char name[16];
    strcpy(name, token.text);
    double arg[6];
    int unit[6] = {0};
    int count = 0;
    for (;;) {
      if (!transform_number(&cursor, &arg[count], &unit[count])) {
        return 0;
      }
      count++;
      if (!transform_read(&cursor, &token)) {
        return 0;
      }
      if (token.kind == ')') {
        break;
      }
      if (token.kind != ',' || count == 6) {
        return 0;
      }
    }
    /* CSS Transforms accepts unitless zero for angles and lengths. */
    int angle = unit[0] == TRANSFORM_ANGLE || (unit[0] == TRANSFORM_NUMBER && !arg[0]);
    int rotate = !strcasecmp(name, "rotate") && count == 1 && angle;
    int skew = !strcasecmp(name, "skew") && count <= 2 && angle &&
               (count == 1 || unit[1] == TRANSFORM_ANGLE ||
                (unit[1] == TRANSFORM_NUMBER && !arg[1]));
    int skew_axis = (!strcasecmp(name, "skewx") || !strcasecmp(name, "skewy")) &&
                    count == 1 && angle;
    int scale = !strcasecmp(name, "scale") && count >= 1 && count <= 2;
    int scale_axis =
        (!strcasecmp(name, "scalex") || !strcasecmp(name, "scaley")) && count == 1;
    if (scale || scale_axis) {
      for (int k = 0; k < count; k++) {
        if (unit[k] == TRANSFORM_PERCENT) {
          arg[k] /= 100;
        } else if (unit[k] != TRANSFORM_NUMBER) {
          return 0;
        }
      }
    }
    int translate = !strcasecmp(name, "translate") && count >= 1 && count <= 2 &&
                    unit[0] != TRANSFORM_ANGLE &&
                    (count < 2 || unit[1] != TRANSFORM_ANGLE);
    int translate_axis =
        (!strcasecmp(name, "translatex") || !strcasecmp(name, "translatey")) &&
        count == 1 && unit[0] != TRANSFORM_ANGLE;
    int full = !strcasecmp(name, "matrix") && count == 6 && !unit[0] && !unit[1] &&
               !unit[2] && !unit[3] && !unit[4] && !unit[5];
    if (rotate) {
      double radians = arg[0] * TRANSFORM_PI / 180;
      transform_compose(matrix, (float)cos(radians), (float)sin(radians),
                        (float)-sin(radians), (float)cos(radians), 0, 0);
    } else if (skew_axis) {
      int vertical = name[4] == 'y' || name[4] == 'Y';
      float slope = (float)tan(arg[0] * TRANSFORM_PI / 180);
      transform_compose(matrix, 1, vertical ? slope : 0, vertical ? 0 : slope, 1, 0, 0);
    } else if (skew) {
      transform_compose(matrix, 1,
                        (float)(count > 1 ? tan(arg[1] * TRANSFORM_PI / 180) : 0),
                        (float)tan(arg[0] * TRANSFORM_PI / 180), 1, 0, 0);
    } else if (scale) {
      transform_compose(matrix, (float)arg[0], 0, 0,
                        (float)(count > 1 ? arg[1] : arg[0]), 0, 0);
    } else if (scale_axis) {
      if (name[5] == 'x' || name[5] == 'X') {
        transform_compose(matrix, (float)arg[0], 0, 0, 1, 0, 0);
      } else {
        transform_compose(matrix, 1, 0, 0, (float)arg[0], 0, 0);
      }
    } else if (translate || translate_axis) {
      /* A translation acts along the axes established by earlier functions.
       * Keep percentage contributions separate until layout knows both sizes. */
      int vertical = translate_axis && (name[9] == 'y' || name[9] == 'Y');
      for (int k = 0; k < count; k++) {
        if (unit[k] == TRANSFORM_NUMBER && arg[k] != 0) {
          return 0;
        }
        int column = 2 * (vertical ? 1 : k);
        float *offset = unit[k] == TRANSFORM_PERCENT ? percent + column : matrix + 4;
        offset[0] += matrix[column] * (float)arg[k];
        offset[1] += matrix[column + 1] * (float)arg[k];
      }
    } else if (full) {
      transform_compose(matrix, (float)arg[0], (float)arg[1], (float)arg[2],
                        (float)arg[3], (float)arg[4], (float)arg[5]);
    } else {
      return 0;
    }
    functions++;
  }
  if (!functions) {
    return 0;
  }
  style->transform_set = 1;
  memcpy(style->transform, matrix, sizeof matrix);
  memcpy(style->translate_percent, percent, sizeof percent);
  return 1;
}

int css_transform_read(Style *style, const char *text) {
  return transform_parse(style, text);
}

/* One position component for transform-origin and circle centers. */
static int position_component(CssLexeme *token, float *value, unsigned char *mode,
                              int vertical) {
  if (token->kind == CSS_TOKEN_IDENT) {
    if (!strcasecmp(token->text, "center")) {
      *value = 50;
      *mode = 0;
      return 1;
    }
    int start = !strcasecmp(token->text, vertical ? "top" : "left");
    int end = !strcasecmp(token->text, vertical ? "bottom" : "right");
    if (!start && !end) {
      return 0;
    }
    *value = end ? 100 : 0;
    *mode = 2;
    return 1;
  }
  const char *cursor_at = token->start;
  double number;
  int unit;
  if (!transform_number(&cursor_at, &number, &unit) || unit == TRANSFORM_ANGLE ||
      (unit == TRANSFORM_NUMBER && number != 0) || number < -1e6 || number > 1e6) {
    return 0;
  }
  *value = (float)number;
  *mode = unit == TRANSFORM_PERCENT ? 2 : 1;
  return 1;
}

/* A one or two component position. Mode zero keeps the 50% default, one
 * stores pixels and two a percentage of the box. */
static int position_pair(const char **cursor, float *x, unsigned char *x_mode, float *y,
                         unsigned char *y_mode, int *count, int paren) {
  CssLexeme token;
  int assigned[2] = {0, 0}, centers = 0;
  float values[2] = {50, 50};
  unsigned char modes[2] = {0, 0};
  *count = 0;
  for (;;) {
    if (!transform_read(cursor, &token)) {
      return 0;
    }
    if (token.kind == CSS_TOKEN_EOF) {
      break;
    }
    if (token.kind == ')') {
      /* A basic-shape position ends at its function's closing paren. */
      if (!paren || !*count) {
        return 0;
      }
      break;
    }
    if (*count == 2) {
      return 0;
    }
    int vertical = token.kind == CSS_TOKEN_IDENT && (!strcasecmp(token.text, "top") ||
                                                     !strcasecmp(token.text, "bottom"));
    int horizontal =
        token.kind == CSS_TOKEN_IDENT &&
        (!strcasecmp(token.text, "left") || !strcasecmp(token.text, "right"));
    if (token.kind == CSS_TOKEN_IDENT && !strcasecmp(token.text, "center")) {
      centers++;
      (*count)++;
      continue;
    }
    /* Only keyword pairs can reverse the axes. With a numeric second
     * component, even a leading center occupies the horizontal axis. */
    int axis = vertical ? 1 : horizontal ? 0 : *count;
    if (assigned[axis]) {
      return 0;
    }
    if (!position_component(&token, &values[axis], &modes[axis], axis == 1)) {
      return 0;
    }
    assigned[axis] = 1;
    (*count)++;
  }
  while (centers-- > 0) {
    if (assigned[0]) {
      if (assigned[1]) {
        return 0;
      }
      assigned[1] = 1;
    } else {
      assigned[0] = 1;
    }
  }
  *x = values[0];
  *x_mode = modes[0];
  *y = values[1];
  *y_mode = modes[1];
  return assigned[0] || assigned[1];
}

static int transform_origin_parse(Style *style, const char *v) {
  const char *cursor = v;
  int count;
  if (!position_pair(&cursor, &style->origin_x, &style->origin_x_mode, &style->origin_y,
                     &style->origin_y_mode, &count, 0)) {
    return 0;
  }
  return 1;
}

static int clip_rect_parse(Style *style, const char *value) {
  short edges[4] = {0};
  unsigned mask = 0;
  if (strcasecmp(value, "auto")) {
    if (strncasecmp(value, "rect(", 5) ||
        !css_value_matches(value, "rect(<clip-rect>)")) {
      return 0;
    }
    char body[512], parts[4][512];
    const char *end = css_component_end(value + 5, ")");
    if (*end != ')' || end[1] || end - (value + 5) >= (int)sizeof body) {
      return 0;
    }
    size_t size = (size_t)(end - (value + 5));
    memcpy(body, value + 5, size);
    body[size] = 0;
    /* Preserve commas inside length functions such as min(). */
    for (const char *p = css_component_end(body, ","); *p;
         p = css_component_end(p + 1, ",")) {
      body[p - body] = ' ';
    }
    if (css_value_parts(body, parts, 4, 0) != 4) {
      return 0;
    }
    mask = 16;
    for (int i = 0; i < 4; i++) {
      int mode, px;
      if (!css_parse_length(parts[i], &mode, &px, 1, 0)) {
        return 0;
      }
      if (mode != STYLE_AUTO) {
        mask |= 1u << i;
        edges[i] = (short)px;
      }
    }
  }
  style->clip_rect = (unsigned char)mask;
  memcpy(style->clip_edge, edges, sizeof edges);
  return 1;
}

/* Keep percentages until the final reference box is known. For rect(), auto
 * means the start edge on top/left and the end edge on right/bottom. */
static int rectangular_path(Style *style, const char *v, int kind,
                            const CssNumericContext *ctx) {
  const char *start = strchr(v, '(') + 1;
  const char *end = css_component_end(start, ")");
  char body[512], parts[4][512];
  if (*end != ')' || end[1] || end - start >= (int)sizeof body) {
    return 0;
  }
  memcpy(body, start, (size_t)(end - start));
  body[end - start] = 0;
  CssClipPath path = {.kind = kind};
  /* Split only at the top-level round keyword. The radius shorthand
   * uses the same slash, expansion and unit rules as border-radius. */
  const char *cursor = body;
  int depth = 0;
  for (;;) {
    CssLexeme t;
    css_token_next(&cursor, &t);
    if (!t.kind) {
      break;
    }
    if (t.kind == CSS_TOKEN_FUNCTION || t.kind == '(') {
      depth++;
    } else if (t.kind == ')') {
      depth--;
    } else if (!depth && t.kind == CSS_TOKEN_IDENT && !strcasecmp(t.text, "round")) {
      Style radii = {0};
      if (!css_value_matches(t.start, "<round>") ||
          css_border_declaration("border-radius", cursor, &radii, NULL, ctx) != 1) {
        return 0;
      }
      memcpy(path.round_radius, radii.border_css.radius, sizeof path.round_radius);
      path.round_percent = radii.border_css.percent;
      body[t.start - body] = 0;
      break;
    }
  }
  int count = css_value_parts(body, parts, 4, 0);
  if (!count || count > 4 || (kind != CSS_CLIP_INSET && count != 4)) {
    return 0;
  }
  for (int i = 0; i < 4; i++) {
    const char *part = parts[i < count ? i : count == 1 ? 0 : i - 2];
    if (kind == CSS_CLIP_RECT && !strcasecmp(part, "auto")) {
      part = (i == 1 || i == 2) ? "100%" : "0";
    }
    int mode;
    double value;
    if (strlen(part) >= 256 || !css_value_matches(part, "<length-percentage>") ||
        !css_parse_length_float(part, &mode, &value, 0, 1) ||
        (mode != STYLE_PX && mode != STYLE_PERCENT) ||
        (kind == CSS_CLIP_XYWH && i >= 2 && value < 0)) {
      return 0;
    }
    path.data.value[i] = (float)value;
    if (mode == STYLE_PERCENT) {
      path.percent |= 1u << i;
    }
  }
  style->clip_path = path;
  return 1;
}

static int basic_shape_parse(Style *style, const char *v,
                             const CssNumericContext *ctx) {
  if (!strncasecmp(v, "inset(", 6)) {
    return rectangular_path(style, v, CSS_CLIP_INSET, ctx);
  }
  if (!strncasecmp(v, "rect(", 5)) {
    return rectangular_path(style, v, CSS_CLIP_RECT, ctx);
  }
  if (!strncasecmp(v, "xywh(", 5)) {
    return rectangular_path(style, v, CSS_CLIP_XYWH, ctx);
  }
  const char *cursor = v;
  CssLexeme token;
  if (!transform_read(&cursor, &token)) {
    return 0;
  }
  if (token.kind != CSS_TOKEN_FUNCTION || strcasecmp(token.text, "circle")) {
    return 0;
  }
  double number;
  int unit;
  if (!transform_number(&cursor, &number, &unit) || unit == TRANSFORM_ANGLE ||
      number < 0) {
    return 0;
  }
  CssClipPath path = {.kind = CSS_CLIP_CIRCLE};
  path.data.circle.radius = (float)number;
  path.data.circle.radius_mode = unit == TRANSFORM_PERCENT ? 2 : 1;
  if (!transform_read(&cursor, &token)) {
    return 0;
  }
  if (token.kind == CSS_TOKEN_IDENT && !strcasecmp(token.text, "at")) {
    int count;
    if (!position_pair(&cursor, &path.data.circle.center_x,
                       &path.data.circle.center_x_mode, &path.data.circle.center_y,
                       &path.data.circle.center_y_mode, &count, 1)) {
      return 0;
    }
  } else if (token.kind != ')' && token.kind != CSS_TOKEN_EOF) {
    return 0;
  }
  if (*cursor) {
    return 0;
  }
  style->clip_path = path;
  return 1;
}

static int geometry_box(const char *value) {
  static const char *const names[] = {
      [CSS_BOX_BORDER] = "border-box",   [CSS_BOX_VIEW] = "view-box",
      [CSS_BOX_CONTENT] = "content-box", [CSS_BOX_FILL] = "fill-box",
      [CSS_BOX_STROKE] = "stroke-box",   [CSS_BOX_PADDING] = "padding-box",
      [CSS_BOX_MARGIN] = "margin-box"};
  for (unsigned i = 0; i < sizeof names / sizeof *names; i++) {
    if (!strcasecmp(value, names[i])) {
      return (int)i;
    }
  }
  return -1;
}

static int clip_path_parse(Style *style, const char *v, const CssNumericContext *ctx) {
  if (!strcasecmp(v, "none")) {
    style->clip_path = (CssClipPath){0};
    return 1;
  }
  char parts[2][512];
  int count = css_value_parts(v, parts, 2, 0);
  if (!count) {
    return 0;
  }
  int box = geometry_box(parts[0]);
  if (count == 1 && box >= 0) {
    style->clip_path = (CssClipPath){.kind = CSS_CLIP_BOX, .box = box};
    return 1;
  }
  const char *shape = parts[0];
  if (count == 1) {
    box = CSS_BOX_BORDER;
  } else if (box >= 0) {
    shape = parts[1];
  } else {
    box = geometry_box(parts[1]);
  }
  if (box < 0 || !basic_shape_parse(style, shape, ctx)) {
    return 0;
  }
  style->clip_path.box = box;
  return 1;
}

typedef struct {
  char name[64];
  char value[512];
  unsigned hash;
} Var;

typedef struct {
  int index;
  int added;
  char value[512];
} VarChange;

static Var vars[CSS_MAX_VARS];
static int nvars;
static VarChange *changes;
static int nchanges, change_capacity;

void css_variables_reset(void) {
  nvars = 0;
  nchanges = 0;
}

int css_variables_mark(void) {
  return nchanges;
}

void css_variables_rewind(int mark) {
  while (nchanges > mark) {
    const VarChange *change = &changes[--nchanges];
    if (change->added) {
      nvars = change->index;
    } else {
      memcpy(vars[change->index].value, change->value, sizeof change->value);
    }
  }
}

static void record_change(int index, int added) {
  if (nchanges == change_capacity) {
    int capacity = change_capacity ? change_capacity * 2 : 64;
    VarChange *grown = realloc(changes, (size_t)capacity * sizeof *grown);
    if (!grown) {
      fputs("css: cannot allocate variable scopes\n", stderr);
      exit(1);
    }
    changes = grown;
    change_capacity = capacity;
  }
  VarChange *change = &changes[nchanges++];
  change->index = index;
  change->added = added;
  if (!added) {
    memcpy(change->value, vars[index].value, sizeof change->value);
  }
}

/* A name hash turns the per-set linear scans into one comparison. strcmp
 * still confirms equality, so hashes only affect speed. */
static unsigned var_hash(const char *name) {
  unsigned hash = 2166136261u;
  for (; *name; name++) {
    hash = (hash ^ (unsigned char)*name) * 16777619u;
  }
  return hash;
}

static void var_copy(char *dst, size_t cap, const char *src) {
  size_t n = strlen(src);
  if (n >= cap) {
    n = cap - 1;
  }
  memcpy(dst, src, n);
  dst[n] = 0;
}

void css_variable(const char *name, const char *value) {
  unsigned hash = var_hash(name);
  int at = -1;
  for (int i = 0; i < nvars; i++) {
    if (vars[i].hash == hash && !strcmp(vars[i].name, name)) {
      at = i;
      break;
    }
  }
  if (at < 0) {
    if (nvars == CSS_MAX_VARS) {
      fputs("css: too many variables\n", stderr);
      exit(1);
    }
    at = nvars;
    record_change(at, 1);
    nvars++;
  } else {
    record_change(at, 0);
  }
  var_copy(vars[at].name, sizeof vars[at].name, name);
  var_copy(vars[at].value, sizeof vars[at].value, value);
  vars[at].hash = hash;
}

static int find_var(const char *name) {
  unsigned hash = var_hash(name);
  for (int i = nvars - 1; i >= 0; i--) {
    if (vars[i].hash == hash && strcmp(vars[i].name, name) == 0) {
      return i;
    }
  }
  return -1;
}

static int resolve_vars(const char *value, char *out, size_t cap, int depth);

typedef struct CustomDefinition {
  struct CustomDefinition *next;
  char name[64], type[48], value[512];
  int inherits, function;
  char parameters[512];
} CustomDefinition;

static CustomDefinition *definitions;

/* Keep the computed font and viewport units with a mixed width, but defer
 * percentages until layout. Styles share expressions through css_reset. */
typedef struct CssWidth {
  struct CssWidth *next;
  CssNumericContext context;
  char value[];
} CssWidth;

static CssWidth *widths;

static const CssWidth *width_expression(const char *value,
                                        const CssNumericContext *context) {
  for (CssWidth *it = widths; it; it = it->next) {
    if (!memcmp(&it->context, context, sizeof *context) && !strcmp(it->value, value)) {
      return it;
    }
  }
  CssWidth *width = malloc(sizeof *width + strlen(value) + 1);
  if (!width) {
    fputs("css: cannot allocate width\n", stderr);
    exit(1);
  }
  width->next = widths;
  width->context = *context;
  strcpy(width->value, value);
  widths = width;
  return width;
}

int css_width_pixels(const struct CssWidth *width, int available) {
  int pixels = 0;
  css_numeric_length(width->value, &width->context, available, &pixels);
  return pixels;
}

void css_definitions_reset(void) {
  while (widths) {
    CssWidth *next = widths->next;
    free(widths);
    widths = next;
  }
  while (definitions) {
    CustomDefinition *next = definitions->next;
    free(definitions);
    definitions = next;
  }
}

static CustomDefinition *definition(const char *name, int function) {
  for (CustomDefinition *d = definitions; d; d = d->next) {
    if (d->function == function && !strcmp(d->name, name)) {
      return d;
    }
  }
  return NULL;
}

/* Never interpret an author-provided type as an internal grammar program. */
static int supported_type(const char *type) {
  static const char *const types[] = {"*",
                                      "<number>",
                                      "<integer>",
                                      "<angle>",
                                      "<length>",
                                      "<length-percentage>",
                                      "<percentage>",
                                      "<time>",
                                      "<color>",
                                      "<image>",
                                      "<resolution>",
                                      "<custom-ident>",
                                      "<string>"};
  for (size_t i = 0; i < sizeof types / sizeof *types; i++) {
    if (!strcmp(type, types[i])) {
      return 1;
    }
  }
  return 0;
}

static int conforms(const char *value, const char *type) {
  return !strcmp(type, "*") || (supported_type(type) && css_value_matches(value, type));
}

/* Whether VALUE has the syntax TYPE of a registered property, or -1 for a syntax that
 * is not known. */
int css_syntax_accepts(const char *value, const char *type) {
  return supported_type(type) ? conforms(value, type) : -1;
}

void css_define(char *header, const char *descriptors, int function) {
  CustomDefinition d = {.function = function, .inherits = -1};
  const char *rest = header;
  if (!css_ident_read(&rest, d.name, sizeof d.name) || strncmp(d.name, "--", 2) ||
      !d.name[2]) {
    return;
  }
  if (function) {
    if (*rest != '(') {
      return;
    }
    const char *end = css_component_end(++rest, ")");
    if (!*end || end - rest >= (int)sizeof d.parameters) {
      return;
    }
    memcpy(d.parameters, rest, (size_t)(end - rest));
    rest = end + 1;
    while (isspace((unsigned char)*rest)) {
      rest++;
    }
    if (*rest) {
      if (strncasecmp(rest, "returns", 7) || !isspace((unsigned char)rest[7])) {
        return;
      }
      rest += 7;
      while (isspace((unsigned char)*rest)) {
        rest++;
      }
      if (!supported_type(rest)) {
        return;
      }
      strcpy(d.type, rest);
    } else {
      strcpy(d.type, "*");
    }
  } else if (*rest) {
    return;
  }
  CssDeclaration desc;
  while (css_declaration(&descriptors, &desc)) {
    if (desc.important) {
      continue;
    }
    if (!strcasecmp(desc.name, function ? "result" : "initial-value")) {
      strcpy(d.value, desc.value);
    } else if (!function && !strcasecmp(desc.name, "inherits")) {
      if (!strcasecmp(desc.value, "true")) {
        d.inherits = 1;
      }
      if (!strcasecmp(desc.value, "false")) {
        d.inherits = 0;
      }
    } else if (!function && !strcasecmp(desc.name, "syntax")) {
      const char *p = desc.value;
      CssLexeme t;
      css_token_next(&p, &t);
      if (t.kind == CSS_TOKEN_STRING && !*p && supported_type(t.text)) {
        strcpy(d.type, t.text);
      }
    }
  }
  if (!*d.value || (!function && (d.inherits < 0 || !conforms(d.value, d.type)))) {
    return;
  }
  CustomDefinition *entry = definition(d.name, function);
  if (!entry) {
    entry = malloc(sizeof *entry);
    if (!entry) {
      return;
    }
    d.next = definitions;
    definitions = entry;
  } else {
    d.next = entry->next;
  }
  *entry = d;
}

void css_registered_initials(int root) {
  for (CustomDefinition *d = definitions; d; d = d->next) {
    if (!d->function && (root || !d->inherits)) {
      css_variable(d->name, d->value);
    }
  }
}

void css_cascade_variable(const char *name, const char *value) {
  CustomDefinition *d = definition(name, 0);
  if (d && !strstr(value, "var(") && !conforms(value, d->type)) {
    if (!d->inherits || !strcasecmp(value, "initial")) {
      css_variable(name, d->value);
    }
    return;
  }
  css_variable(name, value);
}

const char *css_variable_at(const char *name, int mark) {
  int index = find_var(name);
  if (index < 0) {
    return NULL;
  }
  const char *value = vars[index].value;
  for (int i = nchanges - 1; i >= mark; i--) {
    if (changes[i].index == index) {
      value = changes[i].added ? NULL : changes[i].value;
    }
  }
  return value;
}

static char *split_argument(char **list, const char *delimiter) {
  if (!*list) {
    return NULL;
  }
  char *part = *list;
  char *end = (char *)css_component_end(part, delimiter);
  *list = *end ? end + 1 : NULL;
  *end = 0;
  return trim(part);
}

static int evaluate_function(const CustomDefinition *d, char *arguments,
                             char result[512], int depth) {
  char parameters[512];
  strcpy(parameters, d->parameters);
  char *params = trim(parameters), *args = trim(arguments);
  if (!*args) {
    args = NULL;
  }
  if (!*params) {
    params = NULL;
  }
  while (params) {
    char *parameter = split_argument(&params, ",");
    const char *tail = parameter;
    char name[64];
    if (!css_ident_read(&tail, name, sizeof name) || strncmp(name, "--", 2) ||
        !name[2]) {
      return 0;
    }
    char *initial = (char *)tail;
    char *type = split_argument(&initial, ":");
    char *arg = args ? split_argument(&args, ",") : initial;
    if (!arg || !*arg) {
      return 0;
    }
    char expanded[512];
    if (!resolve_vars(arg, expanded, sizeof expanded, depth + 1) ||
        (*type && !conforms(expanded, type))) {
      return 0;
    }
    css_variable(name, expanded);
  }
  if (args) {
    return 0;
  }
  return resolve_vars(d->value, result, 512, depth + 1) && conforms(result, d->type);
}

/* Substitute functions at token boundaries. Quoted text, URLs and nested
 * commas remain opaque. Failure invalidates only the consuming declaration. */
static int resolve_vars(const char *value, char *out, size_t cap, int depth) {
  if (depth > 16) {
    return 0;
  }
  if (!strchr(value, '(')) {
    if (strlen(value) >= cap) {
      return 0;
    }
    strcpy(out, value);
    return 1;
  }
  size_t used = 0;
  const char *cursor = value;
  while (*cursor) {
    CssLexeme token;
    css_token_next(&cursor, &token);
    if (token.kind != CSS_TOKEN_FUNCTION) {
      continue;
    }
    int variable = !strcasecmp(token.text, "var");
    if (!variable && strncmp(token.text, "--", 2)) {
      continue;
    }
    const char *end = css_component_end(cursor, ")");
    if (!*end || end - cursor >= 512 || token.truncated) {
      return 0;
    }
    size_t prefix = (size_t)(token.start - value);
    if (prefix >= cap - used) {
      return 0;
    }
    memcpy(out + used, value, prefix);
    used += prefix;
    char args[512], result[512];
    memcpy(args, cursor, (size_t)(end - cursor));
    args[end - cursor] = 0;
    if (variable) {
      char *rest = args;
      char *name = split_argument(&rest, ",");
      if (strncmp(name, "--", 2) || !name[2]) {
        return 0;
      }
      int index = find_var(name);
      const char *source = index < 0 ? (rest ? trim(rest) : NULL) : vars[index].value;
      if (!source || !resolve_vars(source, result, sizeof result, depth + 1)) {
        return 0;
      }
    } else {
      const CustomDefinition *d = definition(token.text, 1);
      if (!d) {
        return 0;
      }
      int mark = css_variables_mark();
      int ok = evaluate_function(d, args, result, depth);
      css_variables_rewind(mark);
      if (!ok) {
        return 0;
      }
    }
    size_t n = strlen(result);
    if (n >= cap - used) {
      return 0;
    }
    memcpy(out + used, result, n);
    used += n;
    value = cursor = end + 1;
  }
  if (strlen(value) >= cap - used) {
    return 0;
  }
  strcpy(out + used, value);
  return 1;
}

static int parse_size(const char *s, int *mode, int *value, int allow_auto,
                      int allow_percent, int limit) {
  char buf[256];
  char *q;

  snprintf(buf, sizeof buf, "%s", s);
  q = trim(buf);
  if (strcasecmp(q, "auto") == 0) {
    if (!allow_auto) {
      return 0;
    }
    *mode = STYLE_AUTO;
    *value = 0;
    return 1;
  }
  CssLength length;
  const char *cursor = q;
  /* A bare sum like "10px + 5px" is invalid CSS; math functions only. */
  if (strchr(cursor, '(')) {
    if (!numeric_length(cursor, &length)) {
      return 0;
    }
  } else {
    if (!read_term(&cursor, &length)) {
      return 0;
    }
    skip_spaces(&cursor);
    if (*cursor) {
      return 0;
    }
  }
  if (!isfinite(length.value) || length.value <= -limit - 1.5 ||
      length.value >= limit + 0.5) {
    return 0;
  }
  if (length.mode == STYLE_PERCENT) {
    if (!allow_percent) {
      return 0;
    }
    *mode = STYLE_PERCENT;
    *value = (int)(length.value < 0 ? length.value - 0.5 : length.value + 0.5);
    return *value >= -32768 && *value <= 32767;
  }
  *mode = STYLE_PX;
  *value = (int)(length.value < 0 ? length.value - 0.5 : length.value + 0.5);
  return *value >= -limit - 1 && *value <= limit;
}

static int parse_length(const char *s, int *mode, int *value, int allow_auto,
                        int allow_percent) {
  return parse_size(s, mode, value, allow_auto, allow_percent, 32767);
}

int css_parse_length(const char *s, int *mode, int *value, int allow_auto,
                     int allow_percent) {
  return parse_length(s, mode, value, allow_auto, allow_percent);
}

/* Fractional lengths for line-height and letter-spacing: absolute units give
 * pixels, a percentage keeps its number for the caller to interpret. */
int css_parse_length_float(const char *s, int *mode, double *value, int allow_auto,
                           int allow_percent) {
  char buf[256];
  snprintf(buf, sizeof buf, "%s", s);
  char *q = trim(buf);
  if (strcasecmp(q, "auto") == 0) {
    if (!allow_auto) {
      return 0;
    }
    *mode = STYLE_AUTO;
    *value = 0;
    return 1;
  }
  CssLength length;
  const char *cursor = q;
  if (strchr(cursor, '(')) {
    if (!numeric_length(cursor, &length)) {
      return 0;
    }
  } else {
    if (!read_term(&cursor, &length)) {
      return 0;
    }
    skip_spaces(&cursor);
    if (*cursor) {
      return 0;
    }
  }
  if (!isfinite(length.value)) {
    return 0;
  }
  if (length.mode == STYLE_PERCENT && !allow_percent) {
    return 0;
  }
  if (length.value < -32768 || length.value > 32767) {
    return 0;
  }
  *mode = length.mode;
  *value = length.value;
  return 1;
}

static int flex_factor(const char *token, float *out) {
  char *end;
  float n = ascii_strtof(token, &end);
  if (end == token || *end || !isfinite(n) || n < 0) {
    return 0;
  }
  *out = n;
  return 1;
}

static int flex_basis(const char *token, int *mode, int *basis) {
  if (!strcasecmp(token, "content")) {
    *mode = STYLE_CONTENT;
    *basis = 0;
    return 1;
  }
  return parse_length(token, mode, basis, 1, 1) && *basis >= 0;
}

static int parse_flex(Style *style, const char *value) {
  char buf[512];
  CssToken tokens[4];
  char text[4][128];
  if (strlen(value) >= sizeof buf) {
    return 0;
  }
  strcpy(buf, value);
  int count = split_value_tokens(buf, tokens, 4);
  if (count < 1 || count > 3) {
    return 0;
  }
  for (int i = 0; i < count; i++) {
    if (!token_text(&tokens[i], text[i], sizeof text[i])) {
      return 0;
    }
  }
  float grow = 1, shrink = 1;
  int mode = STYLE_PX, basis = 0;
  if (count == 1 && strcasecmp(text[0], "none") == 0) {
    grow = 0;
    shrink = 0;
    mode = STYLE_AUTO;
  } else if (count == 1 && strcasecmp(text[0], "auto") == 0) {
    mode = STYLE_AUTO;
  } else if (count == 1 && strcasecmp(text[0], "initial") == 0) {
    grow = 0;
    mode = STYLE_AUTO;
  } else if (count == 1) {
    if (!flex_factor(text[0], &grow) && !flex_basis(text[0], &mode, &basis)) {
      return 0;
    }
  } else if (count == 2) {
    if (flex_factor(text[0], &grow)) {
      if (!flex_factor(text[1], &shrink) && !flex_basis(text[1], &mode, &basis)) {
        return 0;
      }
    } else if (!flex_basis(text[0], &mode, &basis) || !flex_factor(text[1], &grow)) {
      return 0;
    }
  } else {
    if (flex_factor(text[0], &grow)) {
      if (!flex_factor(text[1], &shrink) || !flex_basis(text[2], &mode, &basis)) {
        return 0;
      }
    } else if (!flex_basis(text[0], &mode, &basis) || !flex_factor(text[1], &grow) ||
               !flex_factor(text[2], &shrink)) {
      return 0;
    }
  }
  style->grow = grow;
  style->shrink = shrink;
  style->basis_mode = (unsigned char)mode;
  style->basis = (short)basis;
  style->flags |= STYLE_GROW | STYLE_SHRINK;
  return 1;
}

/* Split on whitespace outside parentheses and quotes so rgb(10 20 30) or
 * calc(2px + 1px) stays a single token. */
static int split_value_tokens(char *buffer, CssToken *tokens, int max) {
  int count = 0;
  int depth = 0;
  char quote = 0;
  const char *start = NULL;
  for (const char *s = buffer;; s++) {
    int boundary = !*s || (!quote && !depth && isspace((unsigned char)*s));
    if (!boundary) {
      if (!start) {
        start = s;
      }
      if (!quote && *s == '(') {
        depth++;
      } else if (!quote && *s == ')') {
        depth--;
      } else if (!quote && (*s == '\'' || *s == '"')) {
        quote = *s;
      } else if (quote && *s == quote) {
        quote = 0;
      }
      continue;
    }
    if (start) {
      if (count == max) {
        return 0;
      }
      tokens[count].start = start;
      tokens[count].length = (size_t)(s - start);
      count++;
      start = NULL;
    }
    if (!*s) {
      break;
    }
  }
  return count;
}

static int token_text(const CssToken *token, char *out, int cap) {
  if ((int)token->length >= cap) {
    return 0;
  }
  memcpy(out, token->start, token->length);
  out[token->length] = 0;
  return 1;
}

static int token_is(const CssToken *token, const char *text) {
  return strlen(text) == token->length &&
         !strncasecmp(token->start, text, token->length);
}

static int split_box(const char *value, int out[4], int allow_auto) {
  char buf[512];
  CssToken tokens[5];
  int n;

  snprintf(buf, sizeof buf, "%s", value);
  n = split_value_tokens(buf, tokens, 5);
  if (n < 1 || n > 4) {
    return 0;
  }
  {
    int vals[4];
    for (int i = 0; i < n; i++) {
      char token[128];
      int mode, v;
      if (!token_text(&tokens[i], token, sizeof token) ||
          !parse_length(token, &mode, &v, allow_auto, 0)) {
        return 0;
      }
      vals[i] = mode == STYLE_AUTO ? INT_MAX : v;
    }
    if (n == 1) {
      out[0] = out[1] = out[2] = out[3] = vals[0];
    } else if (n == 2) {
      out[0] = out[2] = vals[0];
      out[1] = out[3] = vals[1];
    } else if (n == 3) {
      out[0] = vals[0];
      out[1] = out[3] = vals[1];
      out[2] = vals[2];
    } else {
      for (int i = 0; i < 4; i++) {
        out[i] = vals[i];
      }
    }
  }
  return 1;
}

static void inherit_fields(Style *style, const Style *from, unsigned flags) {
  style->flags = (style->flags & ~flags) | (from->flags & flags);
}

/* Properties a browser inherits. Only these respond to `unset` by taking the
 * parent value; everything else resets to its initial value. */
int css_property_inherits(const char *p) {
  if (*p == '-' && (!strcasecmp(p, "-webkit-text-fill-color") ||
                    !strcasecmp(p, "-webkit-text-stroke") ||
                    !strcasecmp(p, "-webkit-text-stroke-color") ||
                    !strcasecmp(p, "-webkit-text-stroke-width"))) {
    return 1;
  }
  return !strcasecmp(p, "font-width") || !strcasecmp(p, "text-size-adjust") ||
         !strcasecmp(p, "color") || !strcasecmp(p, "font-size") ||
         !strcasecmp(p, "font-size-adjust") || !strcasecmp(p, "font-family") ||
         !strcasecmp(p, "font-weight") || !strcasecmp(p, "font-style") ||
         !strcasecmp(p, "line-height") || !strcasecmp(p, "letter-spacing") ||
         !strcasecmp(p, "text-align") || !strcasecmp(p, "white-space") ||
         !strcasecmp(p, "overflow-wrap") || !strcasecmp(p, "word-wrap") ||
         !strcasecmp(p, "word-break") || !strcasecmp(p, "text-overflow") ||
         !strcasecmp(p, "text-wrap") || !strcasecmp(p, "text-wrap-style") ||
         !strcasecmp(p, "cursor") || !strcasecmp(p, "pointer-events") ||
         !strcasecmp(p, "visibility") || !strcasecmp(p, "color-scheme") ||
         !strcasecmp(p, "text-transform") || !strcasecmp(p, "list-style") ||
         !strcasecmp(p, "list-style-type") || !strcasecmp(p, "list-style-position");
}

static int inherit_property(const char *p, Style *style, const Style *parent) {
  static const Style initial;
  const Style *from = parent ? parent : &initial;
  if (!strcasecmp(p, "clip-path")) {
    style->clip_path = from->clip_path;
  } else if (!strcasecmp(p, "clip")) {
    style->clip_rect = from->clip_rect;
    memcpy(style->clip_edge, from->clip_edge, sizeof style->clip_edge);
  } else if (!strcasecmp(p, "flex-direction")) {
    style->direction = from->direction;
    inherit_fields(style, from, STYLE_DIRECTION);
  } else if (!strcasecmp(p, "flex-grow")) {
    style->grow = from->grow;
    inherit_fields(style, from, STYLE_GROW);
  } else if (!strcasecmp(p, "flex-shrink")) {
    style->shrink = from->shrink;
    inherit_fields(style, from, STYLE_SHRINK);
  } else if (!strcasecmp(p, "align-items")) {
    style->align = from->align;
    inherit_fields(style, from, STYLE_ALIGN);
  } else if (!strcasecmp(p, "justify-content")) {
    style->justify = from->justify;
    inherit_fields(style, from, STYLE_JUSTIFY);
  } else if (!strcasecmp(p, "order")) {
    style->order = from->order;
  } else if (!strcasecmp(p, "width") || !strcasecmp(p, "height")) {
    if (!strcasecmp(p, "width")) {
      style->width = from->width;
      style->width_mode = from->width_mode;
      style->width_expression = from->width_expression;
      inherit_fields(style, from, STYLE_WIDTH);
    } else {
      style->height = from->height;
      style->height_mode = from->height_mode;
      inherit_fields(style, from, STYLE_HEIGHT);
    }
  } else if (!strcasecmp(p, "min-width")) {
    style->min_width = from->min_width;
    style->min_width_mode = from->min_width_mode;
    inherit_fields(style, from, STYLE_MIN_WIDTH);
  } else if (!strcasecmp(p, "max-width")) {
    style->max_width = from->max_width;
    style->max_width_mode = from->max_width_mode;
    inherit_fields(style, from, STYLE_MAX_WIDTH);
  } else if (!strcasecmp(p, "min-height")) {
    style->min_height = from->min_height;
    inherit_fields(style, from, STYLE_MIN_HEIGHT);
  } else if (!strcasecmp(p, "max-height")) {
    style->max_height = from->max_height;
    inherit_fields(style, from, STYLE_MAX_HEIGHT);
  } else if (!strcasecmp(p, "margin") || !strcasecmp(p, "padding")) {
    if (!strcasecmp(p, "margin")) {
      memcpy(style->margin, from->margin, sizeof style->margin);
      style->margin_auto = from->margin_auto;
      style->flags |= STYLE_MARGIN;
    } else {
      memcpy(style->padding, from->padding, sizeof style->padding);
      style->flags |= STYLE_PADDING;
    }
  } else if (!strncasecmp(p, "margin-", 7) || !strncasecmp(p, "padding-", 8)) {
    int padding = !strncasecmp(p, "padding-", 8);
    const char *side = p + (padding ? 8 : 7);
    int index = !strcasecmp(side, "top")      ? 0
                : !strcasecmp(side, "right")  ? 1
                : !strcasecmp(side, "bottom") ? 2
                : !strcasecmp(side, "left")   ? 3
                                              : -1;
    if (index < 0) {
      return 0;
    }
    if (padding) {
      style->padding[index] = from->padding[index];
      style->flags |= STYLE_PADDING;
    } else {
      style->margin[index] = from->margin[index];
      style->margin_auto =
          (style->margin_auto & ~(1u << index)) | (from->margin_auto & (1u << index));
      style->flags |= STYLE_MARGIN;
    }
  } else if (!strcasecmp(p, "color")) {
    inherit_fields(style, from, STYLE_COLOR);
    style->color = from->color;
  } else if (!strcasecmp(p, "background") || !strcasecmp(p, "background-color")) {
    style->bg = (from->flags & STYLE_BG) ? from->bg : STYLE_TRANSPARENT;
    style->flags |= STYLE_BG;
  } else if (!strcasecmp(p, "border-color")) {
    inherit_fields(style, from, STYLE_BORDER_COLOR);
    style->border_color = from->border_color;
  } else if (!strcasecmp(p, "font-size")) {
    inherit_fields(style, from, STYLE_SIZE);
    style->size = from->size;
    style->size_fixed = from->size_fixed;
  } else if (!strcasecmp(p, "font-family")) {
    inherit_fields(style, from, STYLE_FONT);
    style->font = from->font;
    style->monospace = from->monospace;
  } else if (!strcasecmp(p, "font-weight")) {
    inherit_fields(style, from, STYLE_WEIGHT);
    style->weight = from->weight;
  } else if (!strcasecmp(p, "font-style")) {
    inherit_fields(style, from, STYLE_ITALIC);
    style->italic = from->italic;
  } else if (!strcasecmp(p, "line-height")) {
    inherit_fields(style, from, STYLE_LINE_HEIGHT);
    style->line_height = from->line_height;
    style->line_height_relative = from->line_height_relative;
  } else if (!strcasecmp(p, "letter-spacing")) {
    inherit_fields(style, from, STYLE_LETTER_SPACING);
    style->letter_spacing = from->letter_spacing;
  } else if (!strcasecmp(p, "word-spacing")) {
    style->word_spacing = from->word_spacing;
  } else if (!strcasecmp(p, "border-collapse")) {
    style->border_collapse = from->border_collapse;
  } else if (!strcasecmp(p, "transform")) {
    style->transform_set = from->transform_set;
    memcpy(style->transform, from->transform, sizeof style->transform);
    memcpy(style->translate_percent, from->translate_percent,
           sizeof style->translate_percent);
  } else if (!strcasecmp(p, "transform-box")) {
    style->transform_box = from->transform_box;
  } else if (!strcasecmp(p, "transform-origin")) {
    style->origin_x = from->origin_x;
    style->origin_y = from->origin_y;
    style->origin_x_mode = from->origin_x_mode;
    style->origin_y_mode = from->origin_y_mode;
  } else if (!strcasecmp(p, "box-sizing")) {
    style->box_sizing = from->box_sizing;
  } else if (!strcasecmp(p, "fill")) {
    style->fill = from->fill;
    style->fill_set = from->fill_set & 3;
  } else if (!strcasecmp(p, "text-align")) {
    inherit_fields(style, from, STYLE_TEXT_ALIGN);
    style->text_align = from->text_align;
  } else if (!strcasecmp(p, "unicode-bidi")) {
    style->unicode_bidi = from->unicode_bidi;
  } else if (!strcasecmp(p, "white-space")) {
    style->white_space = from->white_space;
  } else if (!strcasecmp(p, "overflow-wrap") || !strcasecmp(p, "word-wrap")) {
    style->overflow_wrap = from->overflow_wrap;
  } else if (!strcasecmp(p, "word-break")) {
    style->word_break = from->word_break;
  } else if (!strcasecmp(p, "text-wrap") || !strcasecmp(p, "text-wrap-style")) {
    style->balanced = from->balanced;
  } else if (!strcasecmp(p, "text-overflow")) {
    style->text_overflow = from->text_overflow;
  } else if (!strcasecmp(p, "cursor")) {
    inherit_fields(style, from, STYLE_CURSOR);
    style->cursor = from->cursor;
  } else if (!strcasecmp(p, "visibility")) {
    style->visibility = from->visibility;
  } else if (!strcasecmp(p, "color-scheme")) {
    style->color_scheme = from->color_scheme;
  } else if (!strcasecmp(p, "text-transform")) {
    style->text_transform = from->text_transform;
  } else if (!strcasecmp(p, "list-style-type")) {
    style->list_type = from->list_type;
  } else if (!strcasecmp(p, "list-style-position")) {
    style->list_position = from->list_position;
  } else if (!strcasecmp(p, "list-style")) {
    style->list_type = from->list_type;
    style->list_position = from->list_position;
  } else if (!strcasecmp(p, "pointer-events")) {
    style->pointer_events = from->pointer_events;
  } else if (!strcasecmp(p, "appearance")) {
    style->native_appearance = from->native_appearance;
  } else if (!strcasecmp(p, "user-select")) {
    style->user_select = from->user_select;
  } else if (!strcasecmp(p, "scrollbar-width")) {
    style->no_scrollbar = from->no_scrollbar;
  } else if (!strcasecmp(p, "opacity")) {
    style->opacity = from->opacity_set ? from->opacity : 1;
    style->opacity_set = 1;
  } else {
    return 0;
  }
  return 1;
}

/* `initial`, `unset` and `revert`: inherited properties take the parent
 * value, everything else resets to the initial style. Layout fields reset to
 * the zero style, which is how this engine expresses "auto" or "none". */
static int reset_property(const char *p, const char *v, Style *style,
                          const Style *parent) {
  static const Style initial;
  if (!strcasecmp(p, "user-select")) {
    /* The initial auto value follows the parent at used-value time. */
    style->user_select = USER_SELECT_INHERIT;
    return 1;
  }
  if (!strcasecmp(v, "unset") && css_property_inherits(p)) {
    return inherit_property(p, style, parent);
  }
  if (!strcasecmp(p, "width") || !strcasecmp(p, "height")) {
    unsigned flag = p[0] == 'w' ? STYLE_WIDTH : STYLE_HEIGHT;
    style->flags &= ~flag;
    if (p[0] == 'w') {
      style->width = 0;
      style->width_mode = STYLE_AUTO;
      style->width_expression = NULL;
    } else {
      style->height = 0;
      style->height_mode = STYLE_AUTO;
    }
    return 1;
  }
  if (!strcasecmp(p, "min-width") || !strcasecmp(p, "max-width") ||
      !strcasecmp(p, "min-height") || !strcasecmp(p, "max-height")) {
    unsigned flag = !strcasecmp(p, "min-width")    ? STYLE_MIN_WIDTH
                    : !strcasecmp(p, "max-width")  ? STYLE_MAX_WIDTH
                    : !strcasecmp(p, "min-height") ? STYLE_MIN_HEIGHT
                                                   : STYLE_MAX_HEIGHT;
    style->flags &= ~flag;
    return 1;
  }
  if (!strcasecmp(p, "margin") || !strcasecmp(p, "padding")) {
    if (!strcasecmp(p, "margin")) {
      style->margin_auto = 0;
    }
    style->flags &=
        ~(unsigned)(!strcasecmp(p, "margin") ? STYLE_MARGIN : STYLE_PADDING);
    return 1;
  }
  if (!strcasecmp(p, "margin-top") || !strcasecmp(p, "margin-right") ||
      !strcasecmp(p, "margin-bottom") || !strcasecmp(p, "margin-left")) {
    int idx = !strcasecmp(p, "margin-top")      ? 0
              : !strcasecmp(p, "margin-right")  ? 1
              : !strcasecmp(p, "margin-bottom") ? 2
                                                : 3;
    style->flags &= ~(unsigned)STYLE_MARGIN;
    style->margin[idx] = 0;
    style->margin_auto &= ~(1u << idx);
    return 1;
  }
  if (!strcasecmp(p, "padding-top") || !strcasecmp(p, "padding-right") ||
      !strcasecmp(p, "padding-bottom") || !strcasecmp(p, "padding-left")) {
    int idx = !strcasecmp(p, "padding-top")      ? 0
              : !strcasecmp(p, "padding-right")  ? 1
              : !strcasecmp(p, "padding-bottom") ? 2
                                                 : 3;
    style->flags &= ~(unsigned)STYLE_PADDING;
    style->padding[idx] = 0;
    return 1;
  }
  if (!strcasecmp(p, "gap") || !strcasecmp(p, "row-gap") ||
      !strcasecmp(p, "column-gap")) {
    style->gap = 0;
    style->row_gap = 0;
    style->column_gap = 0;
    style->flags &= ~(unsigned)STYLE_GAP;
    return 1;
  }
  if (!strcasecmp(p, "display")) {
    style->display = STYLE_DISPLAY_DEFAULT;
    style->inline_box = style->old_box = style->flow_root = 0;
    style->flags &= ~(unsigned)STYLE_DISPLAY;
    return 1;
  }
  if (!strcasecmp(p, "flex-basis") || !strcasecmp(p, "flex") ||
      !strcasecmp(p, "flex-wrap") || !strcasecmp(p, "flex-flow")) {
    style->wrap = FLEX_WRAP_NOWRAP;
  }
  if (!strcasecmp(p, "flex-basis") || !strcasecmp(p, "flex")) {
    style->basis = 0;
    style->basis_mode = STYLE_AUTO;
    style->grow = 0;
    style->shrink = 0;
    style->direction = FLEX_ROW;
    style->flags &= ~(unsigned)(STYLE_GROW | STYLE_SHRINK | STYLE_DIRECTION);
    return 1;
  }
  if (!strcasecmp(p, "border-radius") || !strcasecmp(p, "border-width")) {
    style->radius = 0;
    style->border = 0;
    style->flags &= ~(unsigned)(STYLE_RADIUS | STYLE_BORDER);
    style->edge_width_set = 0;
    return 1;
  }
  if (!strcasecmp(p, "border")) {
    style->border = 0;
    style->edge_width_set = style->edge_color_set = 0;
    style->flags |= STYLE_BORDER;
    return 1;
  }
  if (!strcasecmp(p, "outline")) {
    style->outline = 0;
    style->flags |= STYLE_OUTLINE;
    return 1;
  }
  if (!strcasecmp(p, "outline-offset")) {
    style->outline_offset = 0;
    style->flags &= ~(unsigned)STYLE_OUTLINE_OFFSET;
    return 1;
  }
  if (!strcasecmp(p, "box-shadow")) {
    memset(&style->shadows, 0, sizeof style->shadows);
    style->flags |= STYLE_SHADOW;
    return 1;
  }
  if (!strcasecmp(p, "text-transform")) {
    style->text_transform = TEXT_TRANSFORM_NONE;
    return 1;
  }
  if (!strcasecmp(p, "transform")) {
    style->transform_set = 0;
    return 1;
  }
  if (!strcasecmp(p, "transform-box")) {
    style->transform_box = CSS_BOX_VIEW;
    return 1;
  }
  if (!strcasecmp(p, "transform-origin")) {
    style->origin_x = style->origin_y = 50;
    style->origin_x_mode = style->origin_y_mode = 0;
    return 1;
  }
  if (!strcasecmp(p, "clip-path")) {
    style->clip_path = (CssClipPath){0};
    return 1;
  }
  if (!strcasecmp(p, "visibility")) {
    style->visibility = VISIBILITY_VISIBLE;
    return 1;
  }
  if (!strcasecmp(p, "text-decoration")) {
    style->decoration = 0;
    style->decoration_set = 1;
    style->decoration_color = 0;
    return 1;
  }
  if (!strcasecmp(p, "accent-color")) {
    style->accent = 0;
    style->flags &= ~(unsigned)STYLE_ACCENT;
    return 1;
  }
  return inherit_property(p, style, &initial);
}

/* Grid alignment shares the flex align scale; grid defaults to stretch. */
static int grid_alignment(unsigned char *out, const char *value) {
  if (!strcasecmp(value, "stretch") || !strcasecmp(value, "normal")) {
    *out = ALIGN_STRETCH;
  } else if (!strcasecmp(value, "start") || !strcasecmp(value, "flex-start")) {
    *out = ALIGN_START;
  } else if (!strcasecmp(value, "center")) {
    *out = ALIGN_CENTER;
  } else if (!strcasecmp(value, "end") || !strcasecmp(value, "flex-end")) {
    *out = ALIGN_END;
  } else {
    return 0;
  }
  return 1;
}

/* Select the computed-value parser and any additional specified-value grammar
 * together. Dispatch by initial before comparing full, case-insensitive names.
 * Properties with no additional grammar are checked by their native parser. */
typedef enum {
  PROP_GENERAL,
  PROP_ALL,
  PROP_DECORATION,
  PROP_OUTLINE,
  PROP_SHADOW,
  PROP_FONT,
  PROP_BACKGROUND,
  PROP_GRID,
  PROP_CORNER,
  PROP_BORDER,
  PROP_EDGE_TOP,
  PROP_EDGE_RIGHT,
  PROP_EDGE_BOTTOM,
  PROP_EDGE_LEFT
} PropertyParser;

typedef struct {
  PropertyParser parser;
  const char *grammar;
} Property;

static Property property_parser(const char *p) {
  switch (tolower((unsigned char)*p)) {
  case 'a':
    if (!strcasecmp(p, "align-items")) {
      return (Property){PROP_GENERAL,
                        "<baseline>;safe|unsafe "
                        "start|end|center|self-start|self-end|flex-start|flex-end"};
    }
    if (!strcasecmp(p, "align-self")) {
      return (Property){PROP_GRID,
                        "<baseline>;safe|unsafe "
                        "start|end|center|self-start|self-end|flex-start|flex-end"};
    }
    if (!strcasecmp(p, "alignment-baseline")) {
      return (Property){PROP_GENERAL,
                        "baseline|text-bottom|alphabetic|ideographic|middle|central|"
                        "mathematical|text-top|bottom|center|top"};
    }
    if (!strcasecmp(p, "all")) {
      return (Property){PROP_ALL, ""};
    }
    if (!strcasecmp(p, "anchor-name")) {
      return (Property){PROP_GENERAL, "none;<dashed-ident>#"};
    }
    if (!strcasecmp(p, "anchor-scope")) {
      return (Property){PROP_GENERAL, "none|all;<dashed-ident>#"};
    }
    if (!strcasecmp(p, "animation-composition")) {
      return (Property){PROP_GENERAL, "replace|add|accumulate#"};
    }
    if (!strcasecmp(p, "animation-delay-end") ||
        !strcasecmp(p, "animation-delay-start")) {
      return (Property){PROP_GENERAL, "<time>#"};
    }
    if (!strcasecmp(p, "animation-name")) {
      return (Property){PROP_GENERAL, "ident(<ident-args>)#"};
    }
    if (!strcasecmp(p, "animation-range")) {
      return (Property){PROP_GENERAL, "<range>#"};
    }
    if (!strcasecmp(p, "animation-range-center") ||
        !strcasecmp(p, "animation-range-end") ||
        !strcasecmp(p, "animation-range-start")) {
      return (Property){PROP_GENERAL, "<range-end>#"};
    }
    if (!strcasecmp(p, "animation-timeline")) {
      return (Property){PROP_GENERAL, "auto|none|<dashed-ident>|scroll(<scroll>?)|view("
                                      "<view>?)|pointer(<scroll>?)#"};
    }
    if (!strcasecmp(p, "animation-trigger")) {
      return (Property){PROP_GENERAL,
                        "none;<dashed-ident> <animation-action>|reverse*"};
    }
    if (!strcasecmp(p, "appearance")) {
      return (Property){PROP_GENERAL,
                        "none|auto|base|base-select|textfield|menulist-button|checkbox|"
                        "radio|push-button|square-button|button|listbox|menulist|meter|"
                        "progress-bar|searchfield|textarea"};
    }
    if (!strcasecmp(p, "aspect-ratio")) {
      return (Property){PROP_GENERAL, "auto <ratio>?;<ratio> auto?"};
    }
    break;
  case 'b':
    if (!strcasecmp(p, "backdrop-filter")) {
      return (Property){PROP_GENERAL, "none;<filter>+"};
    }
    if (!strcasecmp(p, "backface-visibility")) {
      return (Property){PROP_GENERAL, "visible|hidden"};
    }
    if (!strcasecmp(p, "background") || !strcasecmp(p, "background-attachment") ||
        !strcasecmp(p, "background-clip") || !strcasecmp(p, "background-origin") ||
        !strcasecmp(p, "background-position") ||
        !strcasecmp(p, "background-position-block") ||
        !strcasecmp(p, "background-position-inline") ||
        !strcasecmp(p, "background-position-x") ||
        !strcasecmp(p, "background-position-y") ||
        !strcasecmp(p, "background-repeat") ||
        !strcasecmp(p, "background-repeat-block") ||
        !strcasecmp(p, "background-repeat-inline") ||
        !strcasecmp(p, "background-repeat-x") ||
        !strcasecmp(p, "background-repeat-y") || !strcasecmp(p, "background-size")) {
      return (Property){PROP_BACKGROUND, NULL};
    }
    if (!strcasecmp(p, "background-blend-mode")) {
      return (Property){PROP_GENERAL, "<blend>#"};
    }
    if (!strcasecmp(p, "background-color")) {
      return (Property){PROP_GENERAL, "<color>"};
    }
    if (!strcasecmp(p, "background-image")) {
      return (Property){PROP_BACKGROUND, "none|<image>#"};
    }
    if (!strcasecmp(p, "background-tbd")) {
      return (Property){PROP_GENERAL,
                        "& none|<image> <repeat> <position-size> <color>"};
    }
    if (!strcasecmp(p, "baseline-shift")) {
      return (Property){PROP_GENERAL,
                        "baseline|sub|super|top|center|bottom|<length-percentage>"};
    }
    if (!strcasecmp(p, "baseline-source")) {
      return (Property){PROP_GENERAL, "auto|first|last"};
    }
    if (!strcasecmp(p, "block-ellipsis")) {
      return (Property){PROP_GENERAL, "none|no-ellipsis|auto|<string>"};
    }
    if (!strcasecmp(p, "block-size")) {
      return (Property){PROP_GENERAL, "<length-fn>"};
    }
    if (!strcasecmp(p, "block-step")) {
      return (Property){PROP_GENERAL,
                        "& none|<nonnegative-length> auto|center|start|end "
                        "margin-box|padding-box|content-box up|down|nearest"};
    }
    if (!strcasecmp(p, "block-step-align")) {
      return (Property){PROP_GENERAL, "auto|center|start|end"};
    }
    if (!strcasecmp(p, "block-step-insert")) {
      return (Property){PROP_GENERAL, "margin-box|padding-box|content-box"};
    }
    if (!strcasecmp(p, "block-step-round")) {
      return (Property){PROP_GENERAL, "up|down|nearest"};
    }
    if (!strcasecmp(p, "block-step-size")) {
      return (Property){PROP_GENERAL, "none|<nonnegative-length>"};
    }
    if (!strcasecmp(p, "bookmark-label")) {
      return (Property){PROP_GENERAL, "<content-item>+"};
    }
    if (!strcasecmp(p, "bookmark-level")) {
      return (Property){PROP_GENERAL, "none|<positive>"};
    }
    if (!strcasecmp(p, "bookmark-state")) {
      return (Property){PROP_GENERAL, "open|closed"};
    }
    if (!strcasecmp(p, "border") || !strcasecmp(p, "border-block-end-radius") ||
        !strcasecmp(p, "border-block-end-style") ||
        !strcasecmp(p, "border-block-start-radius") ||
        !strcasecmp(p, "border-block-start-style") ||
        !strcasecmp(p, "border-block-style") || !strcasecmp(p, "border-bottom") ||
        !strcasecmp(p, "border-bottom-left-radius") ||
        !strcasecmp(p, "border-bottom-radius") ||
        !strcasecmp(p, "border-bottom-right-radius") ||
        !strcasecmp(p, "border-bottom-style") ||
        !strcasecmp(p, "border-end-end-radius") ||
        !strcasecmp(p, "border-end-start-radius") ||
        !strcasecmp(p, "border-inline-end-radius") ||
        !strcasecmp(p, "border-inline-end-style") ||
        !strcasecmp(p, "border-inline-start-radius") ||
        !strcasecmp(p, "border-inline-start-style") ||
        !strcasecmp(p, "border-inline-style") || !strcasecmp(p, "border-left") ||
        !strcasecmp(p, "border-left-radius") || !strcasecmp(p, "border-left-style") ||
        !strcasecmp(p, "border-radius") || !strcasecmp(p, "border-right") ||
        !strcasecmp(p, "border-right-radius") || !strcasecmp(p, "border-right-style") ||
        !strcasecmp(p, "border-start-end-radius") ||
        !strcasecmp(p, "border-start-start-radius") || !strcasecmp(p, "border-style") ||
        !strcasecmp(p, "border-top") || !strcasecmp(p, "border-top-left-radius") ||
        !strcasecmp(p, "border-top-radius") ||
        !strcasecmp(p, "border-top-right-radius") ||
        !strcasecmp(p, "border-top-style") || !strcasecmp(p, "border-width")) {
      return (Property){PROP_BORDER, NULL};
    }
    if (!strcasecmp(p, "border-block-clip") ||
        !strcasecmp(p, "border-block-end-clip") ||
        !strcasecmp(p, "border-block-start-clip") ||
        !strcasecmp(p, "border-bottom-clip") || !strcasecmp(p, "border-clip") ||
        !strcasecmp(p, "border-inline-clip") ||
        !strcasecmp(p, "border-inline-end-clip") ||
        !strcasecmp(p, "border-inline-start-clip") ||
        !strcasecmp(p, "border-left-clip") || !strcasecmp(p, "border-right-clip") ||
        !strcasecmp(p, "border-top-clip")) {
      return (Property){PROP_GENERAL, "none;<nonnegative-lp>+"};
    }
    if (!strcasecmp(p, "border-bottom-color") || !strcasecmp(p, "border-left-color") ||
        !strcasecmp(p, "border-right-color") || !strcasecmp(p, "border-top-color")) {
      return (Property){PROP_BORDER, "<line-color>"};
    }
    if (!strcasecmp(p, "border-bottom-width")) {
      return (Property){PROP_EDGE_BOTTOM, NULL};
    }
    if (!strcasecmp(p, "border-boundary")) {
      return (Property){PROP_GENERAL, "none|parent|display"};
    }
    if (!strcasecmp(p, "border-collapse")) {
      return (Property){PROP_GENERAL, "separate|collapse"};
    }
    if (!strcasecmp(p, "border-color")) {
      return (Property){PROP_BORDER, "<line-color>{1,4}"};
    }
    if (!strcasecmp(p, "border-image")) {
      return (Property){PROP_GENERAL, "none|<image> <slice>? <repeat-edge>?"};
    }
    if (!strcasecmp(p, "border-image-outset")) {
      return (Property){PROP_GENERAL, "<nonnegative>|<nonnegative-length>{1,4}"};
    }
    if (!strcasecmp(p, "border-image-repeat")) {
      return (Property){PROP_GENERAL, "<repeat-edge>"};
    }
    if (!strcasecmp(p, "border-image-slice")) {
      return (Property){PROP_GENERAL, "<slice>"};
    }
    if (!strcasecmp(p, "border-image-source")) {
      return (Property){PROP_GENERAL, "none|<image>"};
    }
    if (!strcasecmp(p, "border-image-width")) {
      return (Property){PROP_GENERAL, "auto|<nonnegative>|<nonnegative-lp>{1,4}"};
    }
    if (!strcasecmp(p, "border-left-width")) {
      return (Property){PROP_EDGE_LEFT, NULL};
    }
    if (!strcasecmp(p, "border-limit")) {
      return (Property){PROP_GENERAL, "all|sides|corners"};
    }
    if (!strcasecmp(p, "border-right-width")) {
      return (Property){PROP_EDGE_RIGHT, NULL};
    }
    if (!strcasecmp(p, "border-shape")) {
      return (Property){PROP_GENERAL, "none;<basic-shape> <geometry-box>?"};
    }
    if (!strcasecmp(p, "border-spacing")) {
      return (Property){PROP_GENERAL, "<nonnegative-length>{1,2}"};
    }
    if (!strcasecmp(p, "border-top-width")) {
      return (Property){PROP_EDGE_TOP, NULL};
    }
    if (!strcasecmp(p, "bottom")) {
      return (Property){PROP_GENERAL, "<inset-value>"};
    }
    if (!strcasecmp(p, "box-decoration-break")) {
      return (Property){PROP_GENERAL, "slice|clone"};
    }
    if (!strcasecmp(p, "box-shadow") || !strcasecmp(p, "box-shadow-blur") ||
        !strcasecmp(p, "box-shadow-color") || !strcasecmp(p, "box-shadow-offset") ||
        !strcasecmp(p, "box-shadow-spread")) {
      return (Property){PROP_SHADOW, NULL};
    }
    if (!strcasecmp(p, "box-shadow-position")) {
      return (Property){PROP_SHADOW, "inset|outset#"};
    }
    if (!strcasecmp(p, "box-sizing")) {
      return (Property){PROP_GENERAL, "content-box|border-box"};
    }
    if (!strcasecmp(p, "box-snap")) {
      return (Property){PROP_GENERAL,
                        "none|block-start|block-end|center|baseline|last-baseline"};
    }
    if (!strcasecmp(p, "break-after") || !strcasecmp(p, "break-before")) {
      return (Property){PROP_GENERAL, "<break>"};
    }
    if (!strcasecmp(p, "break-inside")) {
      return (Property){PROP_GENERAL,
                        "auto|avoid|avoid-page|avoid-column|avoid-region"};
    }
    break;
  case 'c':
    if (!strcasecmp(p, "caption-side")) {
      return (Property){PROP_GENERAL,
                        "top|bottom|block-start|block-end|inline-start|inline-end"};
    }
    if (!strcasecmp(p, "caret")) {
      return (Property){PROP_GENERAL, "& auto|<color> bar|block|underscore manual"};
    }
    if (!strcasecmp(p, "caret-animation")) {
      return (Property){PROP_GENERAL, "auto|manual"};
    }
    if (!strcasecmp(p, "caret-color")) {
      return (Property){PROP_GENERAL, "auto|<color>"};
    }
    if (!strcasecmp(p, "caret-shape")) {
      return (Property){PROP_GENERAL, "auto|bar|block|underscore"};
    }
    if (!strcasecmp(p, "clear")) {
      return (Property){
          PROP_GENERAL,
          "none|left|right|both|inline-start|inline-end|block-start|block-end"};
    }
    if (!strcasecmp(p, "clip")) {
      return (Property){PROP_GENERAL, "auto|rect(<clip-rect>)"};
    }
    if (!strcasecmp(p, "clip-path")) {
      return (Property){PROP_GENERAL, "none|<url>;& <basic-shape> <geometry-box>"};
    }
    if (!strcasecmp(p, "clip-rule")) {
      return (Property){PROP_GENERAL, "<fill-rule>"};
    }
    if (!strcasecmp(p, "color")) {
      return (Property){PROP_GENERAL, "<color>"};
    }
    if (!strcasecmp(p, "color-adjust")) {
      return (Property){PROP_GENERAL, "economy|exact"};
    }
    if (!strcasecmp(p, "color-interpolation") ||
        !strcasecmp(p, "color-interpolation-filters")) {
      return (Property){PROP_GENERAL, "auto|srgb|linearrgb"};
    }
    if (!strcasecmp(p, "color-scheme")) {
      return (Property){PROP_GENERAL, "normal;only? light|dark+;light|dark+ only"};
    }
    if (!strcasecmp(p, "column-count")) {
      return (Property){PROP_GENERAL, "auto|<positive>"};
    }
    if (!strcasecmp(p, "column-fill")) {
      return (Property){PROP_GENERAL, "auto|balance|balance-all"};
    }
    if (!strcasecmp(p, "column-gap")) {
      return (Property){PROP_GRID, NULL};
    }
    if (!strcasecmp(p, "column-height") || !strcasecmp(p, "column-width")) {
      return (Property){PROP_GENERAL, "auto|<nonnegative-length>"};
    }
    if (!strcasecmp(p, "column-rule")) {
      return (Property){PROP_GENERAL, "<gap-list>"};
    }
    if (!strcasecmp(p, "column-rule-break")) {
      return (Property){PROP_GENERAL, "none|spanning-item|intersection"};
    }
    if (!strcasecmp(p, "column-rule-color")) {
      return (Property){PROP_GENERAL, "<color-list>"};
    }
    if (!strcasecmp(p, "column-rule-inset")) {
      return (Property){PROP_GENERAL,
                        "<rule-inset>{1,2};<rule-inset>{1,2} / <rule-inset>{1,2}"};
    }
    if (!strcasecmp(p, "column-rule-inset-cap") ||
        !strcasecmp(p, "column-rule-inset-junction")) {
      return (Property){PROP_GENERAL, "<rule-inset>{1,2}"};
    }
    if (!strcasecmp(p, "column-rule-inset-cap-end") ||
        !strcasecmp(p, "column-rule-inset-cap-start") ||
        !strcasecmp(p, "column-rule-inset-end") ||
        !strcasecmp(p, "column-rule-inset-junction-end") ||
        !strcasecmp(p, "column-rule-inset-junction-start") ||
        !strcasecmp(p, "column-rule-inset-start")) {
      return (Property){PROP_GENERAL, "<rule-inset>"};
    }
    if (!strcasecmp(p, "column-rule-style")) {
      return (Property){PROP_GENERAL, "<style-list>"};
    }
    if (!strcasecmp(p, "column-rule-visibility-items")) {
      return (Property){PROP_GENERAL, "all|around|between"};
    }
    if (!strcasecmp(p, "column-rule-width")) {
      return (Property){PROP_GENERAL, "<width-list>"};
    }
    if (!strcasecmp(p, "column-span")) {
      return (Property){PROP_GENERAL, "none|all|<positive>"};
    }
    if (!strcasecmp(p, "column-wrap")) {
      return (Property){PROP_GENERAL, "auto|wrap|nowrap"};
    }
    if (!strcasecmp(p, "columns")) {
      return (Property){PROP_GENERAL, "& auto|<positive> auto|<nonnegative-length>"};
    }
    if (!strcasecmp(p, "contain")) {
      return (Property){PROP_GENERAL,
                        "none|strict|content;& size|inline-size layout style paint"};
    }
    if (!strcasecmp(p, "contain-intrinsic-block-size") ||
        !strcasecmp(p, "contain-intrinsic-height") ||
        !strcasecmp(p, "contain-intrinsic-inline-size") ||
        !strcasecmp(p, "contain-intrinsic-width")) {
      return (Property){PROP_GENERAL, "<intrinsic>"};
    }
    if (!strcasecmp(p, "contain-intrinsic-size")) {
      return (Property){PROP_GENERAL, "<intrinsic>{1,2}"};
    }
    if (!strcasecmp(p, "container")) {
      return (Property){PROP_GENERAL,
                        "<container-names>;<container-names> / <container-type>"};
    }
    if (!strcasecmp(p, "container-name")) {
      return (Property){PROP_GENERAL, "<container-names>"};
    }
    if (!strcasecmp(p, "container-type")) {
      return (Property){PROP_GENERAL, "<container-type>"};
    }
    if (!strcasecmp(p, "content")) {
      return (Property){PROP_GENERAL, "normal|none;<content-item>+ <alt>?"};
    }
    if (!strcasecmp(p, "content-visibility")) {
      return (Property){PROP_GENERAL, "visible|auto|hidden"};
    }
    if (!strcasecmp(p, "continue")) {
      return (Property){PROP_GENERAL, "normal|discard|collapse"};
    }
    if (!strcasecmp(p, "copy-into")) {
      return (Property){PROP_GENERAL, "none|<custom-ident>"};
    }
    if (!strcasecmp(p, "corner") || !strcasecmp(p, "corner-block-end") ||
        !strcasecmp(p, "corner-block-end-shape") ||
        !strcasecmp(p, "corner-block-start") ||
        !strcasecmp(p, "corner-block-start-shape") || !strcasecmp(p, "corner-bottom") ||
        !strcasecmp(p, "corner-bottom-left") ||
        !strcasecmp(p, "corner-bottom-left-shape") ||
        !strcasecmp(p, "corner-bottom-right") ||
        !strcasecmp(p, "corner-bottom-right-shape") ||
        !strcasecmp(p, "corner-bottom-shape") || !strcasecmp(p, "corner-end-end") ||
        !strcasecmp(p, "corner-end-end-shape") || !strcasecmp(p, "corner-end-start") ||
        !strcasecmp(p, "corner-end-start-shape") ||
        !strcasecmp(p, "corner-inline-end") ||
        !strcasecmp(p, "corner-inline-end-shape") ||
        !strcasecmp(p, "corner-inline-start") ||
        !strcasecmp(p, "corner-inline-start-shape") || !strcasecmp(p, "corner-left") ||
        !strcasecmp(p, "corner-left-shape") || !strcasecmp(p, "corner-right") ||
        !strcasecmp(p, "corner-right-shape") || !strcasecmp(p, "corner-shape") ||
        !strcasecmp(p, "corner-start-end") ||
        !strcasecmp(p, "corner-start-end-shape") ||
        !strcasecmp(p, "corner-start-start") ||
        !strcasecmp(p, "corner-start-start-shape") || !strcasecmp(p, "corner-top") ||
        !strcasecmp(p, "corner-top-left") || !strcasecmp(p, "corner-top-left-shape") ||
        !strcasecmp(p, "corner-top-right") ||
        !strcasecmp(p, "corner-top-right-shape") ||
        !strcasecmp(p, "corner-top-shape")) {
      return (Property){PROP_CORNER, NULL};
    }
    if (!strcasecmp(p, "counter-increment") || !strcasecmp(p, "counter-set")) {
      return (Property){PROP_GENERAL, "none;<increment>+"};
    }
    if (!strcasecmp(p, "counter-reset")) {
      return (Property){PROP_GENERAL, "none;<reset>+"};
    }
    if (!strcasecmp(p, "cue")) {
      return (Property){PROP_GENERAL, "none|<url>{1,2}"};
    }
    if (!strcasecmp(p, "cue-after") || !strcasecmp(p, "cue-before")) {
      return (Property){PROP_GENERAL, "none|<url>"};
    }
    if (!strcasecmp(p, "cursor")) {
      return (Property){PROP_GENERAL, "<cursor-image>* <cursor>"};
    }
    if (!strcasecmp(p, "cx") || !strcasecmp(p, "cy")) {
      return (Property){PROP_GENERAL, "<length-percentage>"};
    }
    break;
  case 'd':
    if (!strcasecmp(p, "d")) {
      return (Property){PROP_GENERAL, "none|path(<string>)"};
    }
    if (!strcasecmp(p, "display")) {
      return (Property){
          PROP_GRID, "inline-grid|inline-table|inline-flex|inline-block|table-cell|"
                     "table-row|table-row-group|table-header-group|table-footer-group|"
                     "table-column|table-column-group|table-caption|ruby-base|ruby-"
                     "text|ruby-base-container|ruby-text-container|contents|<display-"
                     "list>;block|inline|run-in? flow|flow-root|flex|grid|table|ruby"};
    }
    if (!strcasecmp(p, "dominant-baseline")) {
      return (Property){PROP_GENERAL, "auto|text-bottom|alphabetic|ideographic|middle|"
                                      "central|mathematical|hanging|text-top"};
    }
    if (!strcasecmp(p, "dynamic-range-limit")) {
      return (Property){PROP_GENERAL, "<dynamic-range>"};
    }
    break;
  case 'e':
    if (!strcasecmp(p, "empty-cells")) {
      return (Property){PROP_GENERAL, "show|hide"};
    }
    if (!strcasecmp(p, "environment") || !strcasecmp(p, "environment-map")) {
      return (Property){PROP_GENERAL, "auto|none|<image>"};
    }
    if (!strcasecmp(p, "environment-intensity")) {
      return (Property){PROP_GENERAL, "<factor>"};
    }
    if (!strcasecmp(p, "environment-rotate")) {
      return (Property){PROP_GENERAL, "<angle>{1,3}"};
    }
    if (!strcasecmp(p, "event-trigger")) {
      return (Property){PROP_GENERAL, "none;<dashed-ident> <event-source>"};
    }
    if (!strcasecmp(p, "event-trigger-name")) {
      return (Property){PROP_GENERAL, "none|<dashed-ident>#"};
    }
    if (!strcasecmp(p, "event-trigger-source")) {
      return (Property){PROP_GENERAL, "none|<event-source>#"};
    }
    break;
  case 'f':
    if (!strcasecmp(p, "field-sizing") || !strcasecmp(p, "frame-sizing")) {
      return (Property){PROP_GENERAL, "fixed|content|auto"};
    }
    if (!strcasecmp(p, "fill")) {
      return (Property){PROP_GENERAL, "<paint>#"};
    }
    if (!strcasecmp(p, "fill-break")) {
      return (Property){PROP_GENERAL, "bounding-box|normal"};
    }
    if (!strcasecmp(p, "fill-color")) {
      return (Property){PROP_GENERAL, "none|<color>#"};
    }
    if (!strcasecmp(p, "fill-image")) {
      return (Property){PROP_GENERAL, "none|<image>#"};
    }
    if (!strcasecmp(p, "fill-opacity") || !strcasecmp(p, "flood-opacity")) {
      return (Property){PROP_GENERAL, "<alpha>"};
    }
    if (!strcasecmp(p, "fill-origin")) {
      return (Property){PROP_GENERAL, "match-parent|<paint-box>#"};
    }
    if (!strcasecmp(p, "fill-position")) {
      return (Property){PROP_GENERAL, "<position>#"};
    }
    if (!strcasecmp(p, "fill-repeat")) {
      return (Property){PROP_GENERAL, "<repeat>#"};
    }
    if (!strcasecmp(p, "fill-rule")) {
      return (Property){PROP_GENERAL, "<fill-rule>"};
    }
    if (!strcasecmp(p, "fill-size")) {
      return (Property){PROP_GENERAL, "<bg-size>#"};
    }
    if (!strcasecmp(p, "filter")) {
      return (Property){PROP_GENERAL, "none;<filter>+"};
    }
    if (!strcasecmp(p, "fit-tolerance")) {
      return (Property){PROP_GENERAL, "normal|<nonnegative-lp>"};
    }
    if (!strcasecmp(p, "flex-line-count")) {
      return (Property){PROP_GENERAL, "none|<positive>"};
    }
    if (!strcasecmp(p, "float")) {
      return (Property){PROP_GENERAL,
                        "none|left|right|inline-start|inline-end|block-start|block-end|"
                        "footnote|snap-block(<snap-block>)|snap-inline(<snap-inline>)"};
    }
    if (!strcasecmp(p, "float-defer")) {
      return (Property){PROP_GENERAL, "none|last|<natural>"};
    }
    if (!strcasecmp(p, "float-offset")) {
      return (Property){PROP_GENERAL, "<length-percentage>"};
    }
    if (!strcasecmp(p, "float-reference")) {
      return (Property){PROP_GENERAL, "inline|column|region|page"};
    }
    if (!strcasecmp(p, "flood-color")) {
      return (Property){PROP_GENERAL, "<color>"};
    }
    if (!strcasecmp(p, "flow-from") || !strcasecmp(p, "flow-into")) {
      return (Property){PROP_GENERAL, "none|<custom-ident>"};
    }
    if (!strcasecmp(p, "font")) {
      return (Property){PROP_FONT, "caption|icon|menu|message-box|small-caption|status-"
                                   "bar;<font-variant> <nonnegative-lp> <font-name>#"};
    }
    if (!strcasecmp(p, "font-family")) {
      return (Property){PROP_GENERAL, "generic(<generic>)#"};
    }
    if (!strcasecmp(p, "font-feature-settings")) {
      return (Property){PROP_GENERAL, "normal;<feature>#"};
    }
    if (!strcasecmp(p, "font-kerning")) {
      return (Property){PROP_GENERAL, "auto|normal|none"};
    }
    if (!strcasecmp(p, "font-language-override")) {
      return (Property){PROP_GENERAL, "normal|<string>"};
    }
    if (!strcasecmp(p, "font-optical-sizing") ||
        !strcasecmp(p, "font-synthesis-position") ||
        !strcasecmp(p, "font-synthesis-small-caps") ||
        !strcasecmp(p, "font-synthesis-weight")) {
      return (Property){PROP_GENERAL, "auto|none"};
    }
    if (!strcasecmp(p, "font-palette")) {
      return (Property){PROP_GENERAL, "<palette>"};
    }
    if (!strcasecmp(p, "font-size")) {
      return (Property){PROP_FONT, NULL};
    }
    if (!strcasecmp(p, "font-size-adjust")) {
      return (Property){PROP_GENERAL, "none;ex-height|cap-height|ch-width|ic-width|ic-"
                                      "height? from-font|<nonnegative>"};
    }
    if (!strcasecmp(p, "font-synthesis")) {
      return (Property){PROP_GENERAL, "none;& weight style small-caps position"};
    }
    if (!strcasecmp(p, "font-synthesis-style")) {
      return (Property){PROP_GENERAL, "auto|none|oblique-only"};
    }
    if (!strcasecmp(p, "font-variant")) {
      return (Property){PROP_GENERAL,
                        "normal|none;& <ligatures> <east-asian> <numeric> <alternate> "
                        "small-caps|all-small-caps|petite-caps|all-petite-caps|unicase|"
                        "titling-caps sub|super"};
    }
    if (!strcasecmp(p, "font-variant-alternates")) {
      return (Property){PROP_GENERAL, "normal|<alternate>"};
    }
    if (!strcasecmp(p, "font-variant-caps")) {
      return (Property){PROP_GENERAL, "normal|small-caps|all-small-caps|petite-caps|"
                                      "all-petite-caps|unicase|titling-caps"};
    }
    if (!strcasecmp(p, "font-variant-east-asian")) {
      return (Property){PROP_GENERAL, "normal|<east-asian>"};
    }
    if (!strcasecmp(p, "font-variant-emoji")) {
      return (Property){PROP_GENERAL, "normal|text|emoji|unicode"};
    }
    if (!strcasecmp(p, "font-variant-ligatures")) {
      return (Property){PROP_GENERAL, "normal|none|<ligatures>"};
    }
    if (!strcasecmp(p, "font-variant-numeric")) {
      return (Property){PROP_GENERAL, "normal|<numeric>"};
    }
    if (!strcasecmp(p, "font-variant-position")) {
      return (Property){PROP_GENERAL, "normal|sub|super"};
    }
    if (!strcasecmp(p, "font-variation-settings")) {
      return (Property){PROP_GENERAL, "normal;<variation>#"};
    }
    if (!strcasecmp(p, "font-width")) {
      return (Property){PROP_GENERAL, "<font-width>|<nonnegative-percent>"};
    }
    if (!strcasecmp(p, "footnote-display")) {
      return (Property){PROP_GENERAL, "block|inline|compact"};
    }
    if (!strcasecmp(p, "footnote-policy")) {
      return (Property){PROP_GENERAL, "auto|line|block"};
    }
    if (!strcasecmp(p, "forced-color-adjust")) {
      return (Property){PROP_GENERAL, "auto|none|preserve-parent-color"};
    }
    if (!strcasecmp(p, "front-limit")) {
      return (Property){PROP_GENERAL, "none|<length>"};
    }
    break;
  case 'g':
    if (!strcasecmp(p, "gap") || !strcasecmp(p, "grid") ||
        !strcasecmp(p, "grid-area") || !strcasecmp(p, "grid-auto-columns") ||
        !strcasecmp(p, "grid-auto-flow") || !strcasecmp(p, "grid-auto-rows") ||
        !strcasecmp(p, "grid-column") || !strcasecmp(p, "grid-column-end") ||
        !strcasecmp(p, "grid-column-start") || !strcasecmp(p, "grid-row") ||
        !strcasecmp(p, "grid-row-end") || !strcasecmp(p, "grid-row-start") ||
        !strcasecmp(p, "grid-template")) {
      return (Property){PROP_GRID, NULL};
    }
    if (!strcasecmp(p, "glyph-orientation-vertical")) {
      return (Property){PROP_GENERAL, "auto|<angle>"};
    }
    if (!strcasecmp(p, "grid-template-areas")) {
      return (Property){PROP_GENERAL, "none;<string>+"};
    }
    if (!strcasecmp(p, "grid-template-columns") ||
        !strcasecmp(p, "grid-template-rows")) {
      return (Property){PROP_GRID, "<tracks>"};
    }
    break;
  case 'h':
    if (!strcasecmp(p, "hanging-punctuation")) {
      return (Property){PROP_GENERAL, "none;& first force-end|allow-end last"};
    }
    if (!strcasecmp(p, "height")) {
      return (Property){PROP_GENERAL, "<length-fn>"};
    }
    if (!strcasecmp(p, "hyphenate-character")) {
      return (Property){PROP_GENERAL, "auto|<string>"};
    }
    if (!strcasecmp(p, "hyphenate-limit-chars")) {
      return (Property){PROP_GENERAL, "auto|<natural>{1,3}"};
    }
    if (!strcasecmp(p, "hyphenate-limit-last")) {
      return (Property){PROP_GENERAL, "none|always|column|page|spread"};
    }
    if (!strcasecmp(p, "hyphenate-limit-lines")) {
      return (Property){PROP_GENERAL, "no-limit|<natural>"};
    }
    if (!strcasecmp(p, "hyphenate-limit-zone")) {
      return (Property){PROP_GENERAL, "<nonnegative-lp>"};
    }
    if (!strcasecmp(p, "hyphens")) {
      return (Property){PROP_GENERAL, "none|auto|manual"};
    }
    break;
  case 'i':
    if (!strcasecmp(p, "image-animation")) {
      return (Property){PROP_GENERAL, "normal|running|paused|stopped"};
    }
    if (!strcasecmp(p, "image-orientation")) {
      return (Property){PROP_GENERAL, "from-image|none;<angle> flip?;flip"};
    }
    if (!strcasecmp(p, "image-rendering")) {
      return (Property){PROP_GENERAL, "auto|smooth|high-quality|crisp-edges|pixelated|"
                                      "optimizeSpeed|optimizeQuality"};
    }
    if (!strcasecmp(p, "image-resolution")) {
      return (Property){PROP_GENERAL, "& from-image <resolution> snap"};
    }
    if (!strcasecmp(p, "initial-letter")) {
      return (Property){PROP_GENERAL, "normal;<nonnegative> <positive>|drop|raise?"};
    }
    if (!strcasecmp(p, "initial-letter-align")) {
      return (Property){PROP_GENERAL,
                        "auto|alphabetic|hanging|ideographic|leading;border-box "
                        "alphabetic|hanging|ideographic|leading?"};
    }
    if (!strcasecmp(p, "initial-letter-wrap")) {
      return (Property){PROP_GENERAL, "none|first|all|grid|<length-percentage>"};
    }
    if (!strcasecmp(p, "inline-size")) {
      return (Property){PROP_GENERAL, "<length-fn>"};
    }
    if (!strcasecmp(p, "inline-sizing")) {
      return (Property){PROP_GENERAL, "normal|stretch"};
    }
    if (!strcasecmp(p, "input-security")) {
      return (Property){PROP_GENERAL, "auto|none"};
    }
    if (!strcasecmp(p, "inset")) {
      return (Property){PROP_GENERAL, "<inset-value>{1,4}"};
    }
    if (!strcasecmp(p, "inset-back") || !strcasecmp(p, "inset-block-end") ||
        !strcasecmp(p, "inset-block-start") || !strcasecmp(p, "inset-bottom") ||
        !strcasecmp(p, "inset-front") || !strcasecmp(p, "inset-inline-end") ||
        !strcasecmp(p, "inset-inline-start") || !strcasecmp(p, "inset-left") ||
        !strcasecmp(p, "inset-right") || !strcasecmp(p, "inset-top")) {
      return (Property){PROP_GENERAL, "<inset-value>"};
    }
    if (!strcasecmp(p, "inset-block") || !strcasecmp(p, "inset-inline")) {
      return (Property){PROP_GENERAL, "<inset-value>{1,2}"};
    }
    if (!strcasecmp(p, "interactivity")) {
      return (Property){PROP_GENERAL, "auto|inert"};
    }
    if (!strcasecmp(p, "interest-delay")) {
      return (Property){PROP_GENERAL, "auto|normal|<duration>{1,2}"};
    }
    if (!strcasecmp(p, "interest-delay-end") ||
        !strcasecmp(p, "interest-delay-start")) {
      return (Property){PROP_GENERAL, "normal|<duration>"};
    }
    if (!strcasecmp(p, "interpolate-size")) {
      return (Property){PROP_GENERAL, "numeric-only|allow-keywords"};
    }
    if (!strcasecmp(p, "isolation")) {
      return (Property){PROP_GENERAL, "auto|isolate"};
    }
    break;
  case 'j':
    if (!strcasecmp(p, "justify-content")) {
      return (Property){PROP_GENERAL, "<justify>"};
    }
    if (!strcasecmp(p, "justify-items") || !strcasecmp(p, "justify-self")) {
      return (Property){PROP_GRID, NULL};
    }
    break;
  case 'l':
    if (!strcasecmp(p, "left")) {
      return (Property){PROP_GENERAL, "<inset-value>"};
    }
    if (!strcasecmp(p, "lighting-color")) {
      return (Property){PROP_GENERAL, "<color>"};
    }
    if (!strcasecmp(p, "line-break")) {
      return (Property){PROP_GENERAL, "auto|loose|normal|strict|anywhere"};
    }
    if (!strcasecmp(p, "line-clamp")) {
      return (Property){PROP_GENERAL, "none;<positive> no-ellipsis|auto|<string>?"};
    }
    if (!strcasecmp(p, "line-fit-edge")) {
      return (Property){PROP_GENERAL, "leading;text|ideographic|ideographic-ink|cap|ex "
                                      "text|ideographic|ideographic-ink|alphabetic?"};
    }
    if (!strcasecmp(p, "line-grid")) {
      return (Property){PROP_GENERAL, "none|match-parent|<custom-ident>"};
    }
    if (!strcasecmp(p, "line-height-step") || !strcasecmp(p, "line-padding")) {
      return (Property){PROP_GENERAL, "<nonnegative-length>"};
    }
    if (!strcasecmp(p, "line-snap")) {
      return (Property){PROP_GENERAL, "none|baseline|contain"};
    }
    if (!strcasecmp(p, "link-parameters")) {
      return (Property){PROP_GENERAL, "none;<dashed-ident> <string>"};
    }
    if (!strcasecmp(p, "list-style")) {
      return (Property){PROP_GENERAL,
                        "& inside|outside none|<image> <counter-style>|<string>"};
    }
    if (!strcasecmp(p, "list-style-image")) {
      return (Property){PROP_GENERAL, "none|<image>"};
    }
    if (!strcasecmp(p, "list-style-position")) {
      return (Property){PROP_GENERAL, "inside|outside"};
    }
    if (!strcasecmp(p, "list-style-type")) {
      return (Property){PROP_GENERAL, "none|<counter-style>|<string>"};
    }
    break;
  case 'm':
    if (!strcasecmp(p, "margin-break")) {
      return (Property){PROP_GENERAL, "auto|keep|discard"};
    }
    if (!strcasecmp(p, "margin-trim")) {
      return (Property){
          PROP_GENERAL,
          "none|block|inline;& block-start block-end inline-start inline-end"};
    }
    if (!strcasecmp(p, "marker") || !strcasecmp(p, "marker-end") ||
        !strcasecmp(p, "marker-mid") || !strcasecmp(p, "marker-start")) {
      return (Property){PROP_GENERAL, "none|<url>"};
    }
    if (!strcasecmp(p, "marker-side")) {
      return (Property){PROP_GENERAL, "match-self|match-parent"};
    }
    if (!strcasecmp(p, "mask")) {
      return (Property){PROP_GENERAL, "<mask-layer>#"};
    }
    if (!strcasecmp(p, "mask-border")) {
      return (Property){PROP_GENERAL, "none|<image> <slice>? <repeat-edge>?"};
    }
    if (!strcasecmp(p, "mask-border-mode") || !strcasecmp(p, "mask-type")) {
      return (Property){PROP_GENERAL, "luminance|alpha"};
    }
    if (!strcasecmp(p, "mask-border-outset")) {
      return (Property){PROP_GENERAL, "<nonnegative>|<nonnegative-length>{1,4}"};
    }
    if (!strcasecmp(p, "mask-border-repeat")) {
      return (Property){PROP_GENERAL, "<repeat-edge>"};
    }
    if (!strcasecmp(p, "mask-border-slice")) {
      return (Property){PROP_GENERAL, "<slice>"};
    }
    if (!strcasecmp(p, "mask-border-source")) {
      return (Property){PROP_GENERAL, "none|<image>"};
    }
    if (!strcasecmp(p, "mask-border-width")) {
      return (Property){PROP_GENERAL, "auto|<nonnegative>|<nonnegative-lp>{1,4}"};
    }
    if (!strcasecmp(p, "mask-clip")) {
      return (Property){PROP_GENERAL, "<paint-box>|no-clip#"};
    }
    if (!strcasecmp(p, "mask-composite")) {
      return (Property){PROP_GENERAL, "<composite>#"};
    }
    if (!strcasecmp(p, "mask-image")) {
      return (Property){PROP_GENERAL, "none|<image>#"};
    }
    if (!strcasecmp(p, "mask-mode")) {
      return (Property){PROP_GENERAL, "<mask-mode>#"};
    }
    if (!strcasecmp(p, "mask-origin")) {
      return (Property){PROP_GENERAL, "<paint-box>#"};
    }
    if (!strcasecmp(p, "mask-position")) {
      return (Property){PROP_GENERAL, "<position>#"};
    }
    if (!strcasecmp(p, "mask-repeat")) {
      return (Property){PROP_GENERAL, "<repeat>#"};
    }
    if (!strcasecmp(p, "mask-size")) {
      return (Property){PROP_GENERAL, "<bg-size>#"};
    }
    if (!strcasecmp(p, "math-depth")) {
      return (Property){PROP_GENERAL, "auto-add|<integer>|add(<integer>)"};
    }
    if (!strcasecmp(p, "math-shift") || !strcasecmp(p, "math-style")) {
      return (Property){PROP_GENERAL, "normal|compact"};
    }
    if (!strcasecmp(p, "max-height") || !strcasecmp(p, "max-width") ||
        !strcasecmp(p, "min-height") || !strcasecmp(p, "min-width")) {
      return (Property){PROP_GENERAL, "<length-fn>"};
    }
    if (!strcasecmp(p, "max-lines")) {
      return (Property){PROP_GENERAL, "none|<positive>"};
    }
    if (!strcasecmp(p, "max-size") || !strcasecmp(p, "min-size")) {
      return (Property){PROP_GENERAL, "auto|<nonnegative-lp>{1,2}"};
    }
    if (!strcasecmp(p, "min-intrinsic-sizing")) {
      return (Property){PROP_GENERAL, "legacy|zero-if-scroll|zero-if-extrinsic"};
    }
    if (!strcasecmp(p, "mix-blend-mode")) {
      return (Property){PROP_GENERAL, "<blend>|plus-lighter|plus-darker"};
    }
    break;
  case 'n':
    if (!strcasecmp(p, "nav-down") || !strcasecmp(p, "nav-left") ||
        !strcasecmp(p, "nav-right") || !strcasecmp(p, "nav-up")) {
      return (Property){PROP_GENERAL, "auto;<hash-id> current|root|<ident>?"};
    }
    break;
  case 'o':
    if (!strcasecmp(p, "object-fit")) {
      return (Property){PROP_GENERAL, "fill|contain|cover|none|scale-down"};
    }
    if (!strcasecmp(p, "object-position")) {
      return (Property){PROP_GENERAL, "<position>"};
    }
    if (!strcasecmp(p, "object-view-box")) {
      return (Property){PROP_GENERAL, "none|inset(<inset>)|rect(<rect>)|xywh(<xywh>)"};
    }
    if (!strcasecmp(p, "offset")) {
      return (Property){
          PROP_GENERAL,
          "normal|auto|<position>? none|<offset-path> <length-percentage>?"};
    }
    if (!strcasecmp(p, "offset-anchor")) {
      return (Property){PROP_GENERAL, "auto|<position>"};
    }
    if (!strcasecmp(p, "offset-distance")) {
      return (Property){PROP_GENERAL, "<length-percentage>"};
    }
    if (!strcasecmp(p, "offset-path")) {
      return (Property){PROP_GENERAL, "none;& <offset-path> <paint-box>"};
    }
    if (!strcasecmp(p, "offset-position")) {
      return (Property){PROP_GENERAL, "auto|normal|<position>"};
    }
    if (!strcasecmp(p, "offset-rotate")) {
      return (Property){PROP_GENERAL, "& auto|reverse <angle>"};
    }
    if (!strcasecmp(p, "opacity")) {
      return (Property){PROP_GENERAL, "<sibling>|calc(<sibling-expression>)"};
    }
    if (!strcasecmp(p, "order")) {
      return (Property){PROP_GRID, "<sibling>|calc(<sibling-expression>)"};
    }
    if (!strcasecmp(p, "orphans")) {
      return (Property){PROP_GENERAL, "<positive>"};
    }
    if (!strcasecmp(p, "outline") || !strcasecmp(p, "outline-style") ||
        !strcasecmp(p, "outline-width")) {
      return (Property){PROP_OUTLINE, NULL};
    }
    if (!strcasecmp(p, "outline-color")) {
      return (Property){PROP_OUTLINE, "<line-color>"};
    }
    if (!strcasecmp(p, "overflow-anchor") ||
        !strcasecmp(p, "overscroll-container-type")) {
      return (Property){PROP_GENERAL, "auto|none"};
    }
    if (!strcasecmp(p, "overflow-clip-margin") ||
        !strcasecmp(p, "overflow-clip-margin-block") ||
        !strcasecmp(p, "overflow-clip-margin-block-end") ||
        !strcasecmp(p, "overflow-clip-margin-block-start") ||
        !strcasecmp(p, "overflow-clip-margin-bottom") ||
        !strcasecmp(p, "overflow-clip-margin-inline") ||
        !strcasecmp(p, "overflow-clip-margin-inline-end") ||
        !strcasecmp(p, "overflow-clip-margin-inline-start") ||
        !strcasecmp(p, "overflow-clip-margin-left") ||
        !strcasecmp(p, "overflow-clip-margin-right") ||
        !strcasecmp(p, "overflow-clip-margin-top")) {
      return (Property){PROP_GENERAL, "<clip-margin>"};
    }
    if (!strcasecmp(p, "overflow-wrap")) {
      return (Property){PROP_GENERAL, "normal|break-word|anywhere"};
    }
    if (!strcasecmp(p, "overlay")) {
      return (Property){PROP_GENERAL, "none|auto"};
    }
    if (!strcasecmp(p, "overscroll-behavior")) {
      return (Property){PROP_GENERAL, "auto|contain|none{1,2}"};
    }
    if (!strcasecmp(p, "overscroll-behavior-block") ||
        !strcasecmp(p, "overscroll-behavior-inline") ||
        !strcasecmp(p, "overscroll-behavior-x") ||
        !strcasecmp(p, "overscroll-behavior-y")) {
      return (Property){PROP_GENERAL, "auto|contain|none"};
    }
    break;
  case 'p':
    if (!strcasecmp(p, "padding-bottom") || !strcasecmp(p, "padding-left") ||
        !strcasecmp(p, "padding-right") || !strcasecmp(p, "padding-top")) {
      return (Property){PROP_GENERAL, "env(<env>)|attr(<attr>)"};
    }
    if (!strcasecmp(p, "page")) {
      return (Property){PROP_GENERAL, "auto|<custom-ident>"};
    }
    if (!strcasecmp(p, "paint-order")) {
      return (Property){PROP_GENERAL, "normal;& fill stroke markers"};
    }
    if (!strcasecmp(p, "path-length")) {
      return (Property){PROP_GENERAL, "none|<nonnegative>"};
    }
    if (!strcasecmp(p, "pause")) {
      return (Property){PROP_GENERAL, "<pause>{1,2}"};
    }
    if (!strcasecmp(p, "pause-after") || !strcasecmp(p, "pause-before")) {
      return (Property){PROP_GENERAL, "<pause>"};
    }
    if (!strcasecmp(p, "page-break-before") || !strcasecmp(p, "page-break-after")) {
      return (Property){PROP_GENERAL, "auto|always|avoid|left|right"};
    }
    if (!strcasecmp(p, "page-break-inside")) {
      return (Property){PROP_GENERAL, "auto|avoid"};
    }
    if (!strcasecmp(p, "perspective")) {
      return (Property){PROP_GENERAL, "<perspective>"};
    }
    if (!strcasecmp(p, "perspective-origin")) {
      return (Property){PROP_GENERAL, "<position>"};
    }
    if (!strcasecmp(p, "place-content")) {
      return (Property){PROP_GENERAL, "<align> <justify>?"};
    }
    if (!strcasecmp(p, "place-items") || !strcasecmp(p, "place-self")) {
      return (Property){PROP_GRID, NULL};
    }
    if (!strcasecmp(p, "pointer-timeline")) {
      return (Property){PROP_GENERAL, "none|<timeline>#"};
    }
    if (!strcasecmp(p, "pointer-timeline-axis")) {
      return (Property){PROP_GENERAL, "<axis>#"};
    }
    if (!strcasecmp(p, "pointer-timeline-name")) {
      return (Property){PROP_GENERAL, "none|<dashed-ident>#"};
    }
    if (!strcasecmp(p, "portal-action")) {
      return (Property){PROP_GENERAL, "none|activate"};
    }
    if (!strcasecmp(p, "portal-stage")) {
      return (Property){PROP_GENERAL, "auto|<dashed-ident>"};
    }
    if (!strcasecmp(p, "portal-transform")) {
      return (Property){PROP_GENERAL, "none;<transform>+"};
    }
    if (!strcasecmp(p, "position")) {
      return (Property){PROP_GENERAL, "running(<custom-ident>)"};
    }
    if (!strcasecmp(p, "position-anchor")) {
      return (Property){PROP_GENERAL, "auto|normal|<dashed-ident>"};
    }
    if (!strcasecmp(p, "position-area")) {
      return (Property){PROP_GENERAL, "none|<area>"};
    }
    if (!strcasecmp(p, "position-context")) {
      return (Property){PROP_GENERAL, "normal|container"};
    }
    if (!strcasecmp(p, "position-try")) {
      return (Property){PROP_GENERAL, "<try-order>? <try-list>"};
    }
    if (!strcasecmp(p, "position-try-fallbacks")) {
      return (Property){PROP_GENERAL, "<try-list>"};
    }
    if (!strcasecmp(p, "position-try-order")) {
      return (Property){PROP_GENERAL, "<try-order>"};
    }
    if (!strcasecmp(p, "position-visibility")) {
      return (Property){PROP_GENERAL,
                        "always;& anchors-visible anchors-valid no-overflow"};
    }
    if (!strcasecmp(p, "print-color-adjust")) {
      return (Property){PROP_GENERAL, "economy|exact"};
    }
    break;
  case 'q':
    if (!strcasecmp(p, "quotes")) {
      return (Property){PROP_GENERAL, "auto|none;<quote-pair>+"};
    }
    break;
  case 'r':
    if (!strcasecmp(p, "r")) {
      return (Property){PROP_GENERAL, "<nonnegative-lp>"};
    }
    if (!strcasecmp(p, "reading-flow")) {
      return (Property){PROP_GENERAL, "normal|flex-visual|flex-flow|grid-rows|grid-"
                                      "columns|grid-order|source-order"};
    }
    if (!strcasecmp(p, "reading-order")) {
      return (Property){PROP_GENERAL, "<integer>"};
    }
    if (!strcasecmp(p, "region-fragment")) {
      return (Property){PROP_GENERAL, "auto|break"};
    }
    if (!strcasecmp(p, "resize")) {
      return (Property){PROP_GENERAL, "none|both|horizontal|vertical|block|inline"};
    }
    if (!strcasecmp(p, "rest")) {
      return (Property){PROP_GENERAL, "<pause>{1,2}"};
    }
    if (!strcasecmp(p, "rest-after") || !strcasecmp(p, "rest-before")) {
      return (Property){PROP_GENERAL, "<pause>"};
    }
    if (!strcasecmp(p, "right")) {
      return (Property){PROP_GENERAL, "<inset-value>"};
    }
    if (!strcasecmp(p, "rotate")) {
      return (Property){PROP_GENERAL, "none;x|y|z? <angle>;<number>{3,3} <angle>"};
    }
    if (!strcasecmp(p, "row-gap")) {
      return (Property){PROP_GRID, NULL};
    }
    if (!strcasecmp(p, "row-rule") || !strcasecmp(p, "rule")) {
      return (Property){PROP_GENERAL, "<gap-list>"};
    }
    if (!strcasecmp(p, "row-rule-break") || !strcasecmp(p, "rule-break")) {
      return (Property){PROP_GENERAL, "none|spanning-item|intersection"};
    }
    if (!strcasecmp(p, "row-rule-color") || !strcasecmp(p, "rule-color")) {
      return (Property){PROP_GENERAL, "<color-list>"};
    }
    if (!strcasecmp(p, "row-rule-inset") || !strcasecmp(p, "rule-inset")) {
      return (Property){PROP_GENERAL,
                        "<rule-inset>{1,2};<rule-inset>{1,2} / <rule-inset>{1,2}"};
    }
    if (!strcasecmp(p, "row-rule-inset-cap") ||
        !strcasecmp(p, "row-rule-inset-junction") || !strcasecmp(p, "rule-inset-cap") ||
        !strcasecmp(p, "rule-inset-junction")) {
      return (Property){PROP_GENERAL, "<rule-inset>{1,2}"};
    }
    if (!strcasecmp(p, "row-rule-inset-cap-end") ||
        !strcasecmp(p, "row-rule-inset-cap-start") ||
        !strcasecmp(p, "row-rule-inset-end") ||
        !strcasecmp(p, "row-rule-inset-junction-end") ||
        !strcasecmp(p, "row-rule-inset-junction-start") ||
        !strcasecmp(p, "row-rule-inset-start") || !strcasecmp(p, "rule-inset-end") ||
        !strcasecmp(p, "rule-inset-start")) {
      return (Property){PROP_GENERAL, "<rule-inset>"};
    }
    if (!strcasecmp(p, "row-rule-style") || !strcasecmp(p, "rule-style")) {
      return (Property){PROP_GENERAL, "<style-list>"};
    }
    if (!strcasecmp(p, "row-rule-visibility-items") ||
        !strcasecmp(p, "rule-visibility-items")) {
      return (Property){PROP_GENERAL, "all|around|between"};
    }
    if (!strcasecmp(p, "row-rule-width") || !strcasecmp(p, "rule-width")) {
      return (Property){PROP_GENERAL, "<width-list>"};
    }
    if (!strcasecmp(p, "ruby-align")) {
      return (Property){PROP_GENERAL, "start|center|space-between|space-around"};
    }
    if (!strcasecmp(p, "ruby-merge")) {
      return (Property){PROP_GENERAL, "separate|collapse|auto"};
    }
    if (!strcasecmp(p, "ruby-overhang")) {
      return (Property){PROP_GENERAL, "auto|none"};
    }
    if (!strcasecmp(p, "ruby-position")) {
      return (Property){PROP_GENERAL,
                        "inter-character;alternate over|under?;over|under alternate?"};
    }
    if (!strcasecmp(p, "rule-overlap")) {
      return (Property){PROP_GENERAL, "row-over-column|column-over-row"};
    }
    if (!strcasecmp(p, "rx") || !strcasecmp(p, "ry")) {
      return (Property){PROP_GENERAL, "auto|<nonnegative-lp>"};
    }
    break;
  case 's':
    if (!strcasecmp(p, "scale")) {
      return (Property){PROP_GENERAL, "none;<alpha>{1,3}"};
    }
    if (!strcasecmp(p, "scroll-axis-lock")) {
      return (Property){PROP_GENERAL, "auto|none|x|y|block|inline"};
    }
    if (!strcasecmp(p, "scroll-behavior")) {
      return (Property){PROP_GENERAL, "auto|smooth"};
    }
    if (!strcasecmp(p, "scroll-initial-target")) {
      return (Property){PROP_GENERAL, "none|nearest"};
    }
    if (!strcasecmp(p, "scroll-margin")) {
      return (Property){PROP_GENERAL, "<length>{1,4}"};
    }
    if (!strcasecmp(p, "scroll-margin-block") ||
        !strcasecmp(p, "scroll-margin-inline")) {
      return (Property){PROP_GENERAL, "<length>{1,2}"};
    }
    if (!strcasecmp(p, "scroll-margin-block-end") ||
        !strcasecmp(p, "scroll-margin-block-start") ||
        !strcasecmp(p, "scroll-margin-bottom") ||
        !strcasecmp(p, "scroll-margin-inline-end") ||
        !strcasecmp(p, "scroll-margin-inline-start") ||
        !strcasecmp(p, "scroll-margin-left") || !strcasecmp(p, "scroll-margin-right") ||
        !strcasecmp(p, "scroll-margin-top")) {
      return (Property){PROP_GENERAL, "<length>"};
    }
    if (!strcasecmp(p, "scroll-marker-group")) {
      return (Property){PROP_GENERAL, "none;before|after links|tabs?"};
    }
    if (!strcasecmp(p, "scroll-padding")) {
      return (Property){PROP_GENERAL, "auto|<nonnegative-lp>{1,4}"};
    }
    if (!strcasecmp(p, "scroll-padding-block") ||
        !strcasecmp(p, "scroll-padding-inline") || !strcasecmp(p, "size")) {
      return (Property){PROP_GENERAL, "auto|<nonnegative-lp>{1,2}"};
    }
    if (!strcasecmp(p, "scroll-padding-block-end") ||
        !strcasecmp(p, "scroll-padding-block-start") ||
        !strcasecmp(p, "scroll-padding-bottom") ||
        !strcasecmp(p, "scroll-padding-inline-end") ||
        !strcasecmp(p, "scroll-padding-inline-start") ||
        !strcasecmp(p, "scroll-padding-left") ||
        !strcasecmp(p, "scroll-padding-right") ||
        !strcasecmp(p, "scroll-padding-top")) {
      return (Property){PROP_GENERAL, "auto|<nonnegative-lp>"};
    }
    if (!strcasecmp(p, "scroll-snap-align")) {
      return (Property){PROP_GENERAL, "none|start|end|center{1,2}"};
    }
    if (!strcasecmp(p, "scroll-snap-stop")) {
      return (Property){PROP_GENERAL, "normal|always"};
    }
    if (!strcasecmp(p, "scroll-snap-type")) {
      return (Property){PROP_GENERAL,
                        "none;x|y|block|inline|both mandatory|proximity?"};
    }
    if (!strcasecmp(p, "scroll-target-group") || !strcasecmp(p, "spatial")) {
      return (Property){PROP_GENERAL, "none|auto"};
    }
    if (!strcasecmp(p, "scroll-timeline")) {
      return (Property){PROP_GENERAL, "none|<timeline>#"};
    }
    if (!strcasecmp(p, "scroll-timeline-axis")) {
      return (Property){PROP_GENERAL, "<axis>#"};
    }
    if (!strcasecmp(p, "scroll-timeline-name")) {
      return (Property){PROP_GENERAL, "none|<dashed-ident>#"};
    }
    if (!strcasecmp(p, "scrollbar-color")) {
      return (Property){PROP_GENERAL, "auto;<color>{2,2}"};
    }
    if (!strcasecmp(p, "scrollbar-gutter")) {
      return (Property){PROP_GENERAL, "auto;stable both-edges?"};
    }
    if (!strcasecmp(p, "scrollbar-width")) {
      return (Property){PROP_GENERAL, "auto|thin|none"};
    }
    if (!strcasecmp(p, "shape-image-threshold") || !strcasecmp(p, "stop-opacity") ||
        !strcasecmp(p, "stroke-opacity")) {
      return (Property){PROP_GENERAL, "<alpha>"};
    }
    if (!strcasecmp(p, "shape-inside")) {
      return (Property){PROP_GENERAL, "auto|outside-shape|<basic-shape>|<image>"};
    }
    if (!strcasecmp(p, "shape-margin") || !strcasecmp(p, "shape-padding")) {
      return (Property){PROP_GENERAL, "<nonnegative-lp>"};
    }
    if (!strcasecmp(p, "shape-outside")) {
      return (Property){PROP_GENERAL, "none|<image>;& <basic-shape> <shape-box>"};
    }
    if (!strcasecmp(p, "shape-rendering")) {
      return (Property){PROP_GENERAL,
                        "auto|optimizeSpeed|crispEdges|geometricPrecision"};
    }
    if (!strcasecmp(p, "slider-orientation")) {
      return (Property){PROP_GENERAL, "auto|horizontal|vertical|block|inline"};
    }
    if (!strcasecmp(p, "spatial-navigation-action")) {
      return (Property){PROP_GENERAL, "auto|focus|scroll"};
    }
    if (!strcasecmp(p, "spatial-navigation-contain")) {
      return (Property){PROP_GENERAL, "auto|contain"};
    }
    if (!strcasecmp(p, "spatial-navigation-function")) {
      return (Property){PROP_GENERAL, "normal|grid"};
    }
    if (!strcasecmp(p, "speak")) {
      return (Property){PROP_GENERAL, "auto|never|always"};
    }
    if (!strcasecmp(p, "speak-as")) {
      return (Property){PROP_GENERAL,
                        "normal;& spell-out digits literal-punctuation|no-punctuation"};
    }
    if (!strcasecmp(p, "stop-color")) {
      return (Property){PROP_GENERAL, "<color>"};
    }
    if (!strcasecmp(p, "string-set")) {
      return (Property){PROP_GENERAL, "none;<custom-ident> <content-item>+"};
    }
    if (!strcasecmp(p, "stroke")) {
      return (Property){PROP_GENERAL, "<paint>#"};
    }
    if (!strcasecmp(p, "stroke-align") || !strcasecmp(p, "stroke-alignment")) {
      return (Property){PROP_GENERAL, "center|inner|outer"};
    }
    if (!strcasecmp(p, "stroke-break")) {
      return (Property){PROP_GENERAL, "bounding-box|normal"};
    }
    if (!strcasecmp(p, "stroke-color")) {
      return (Property){PROP_GENERAL, "none|<color>#"};
    }
    if (!strcasecmp(p, "stroke-dash-corner") || !strcasecmp(p, "stroke-dashcorner")) {
      return (Property){PROP_GENERAL, "none|<dash>"};
    }
    if (!strcasecmp(p, "stroke-dash-justify") || !strcasecmp(p, "stroke-dashadjust")) {
      return (Property){PROP_GENERAL, "none;stretch|compress dashes|gaps?"};
    }
    if (!strcasecmp(p, "stroke-dasharray")) {
      return (Property){PROP_GENERAL, "none;<dash>+;<dash>#"};
    }
    if (!strcasecmp(p, "stroke-dashoffset")) {
      return (Property){PROP_GENERAL, "<number>|<length-percentage>"};
    }
    if (!strcasecmp(p, "stroke-image")) {
      return (Property){PROP_GENERAL, "none|<image>#"};
    }
    if (!strcasecmp(p, "stroke-linecap")) {
      return (Property){PROP_GENERAL, "butt|round|square"};
    }
    if (!strcasecmp(p, "stroke-linejoin")) {
      return (Property){PROP_GENERAL, "crop|arcs|miter|miter-clip|round|bevel"};
    }
    if (!strcasecmp(p, "stroke-miterlimit")) {
      return (Property){PROP_GENERAL, "<miter-limit>"};
    }
    if (!strcasecmp(p, "stroke-origin")) {
      return (Property){PROP_GENERAL, "match-parent|<paint-box>#"};
    }
    if (!strcasecmp(p, "stroke-position")) {
      return (Property){PROP_GENERAL, "<position>#"};
    }
    if (!strcasecmp(p, "stroke-repeat")) {
      return (Property){PROP_GENERAL, "<repeat>#"};
    }
    if (!strcasecmp(p, "stroke-size")) {
      return (Property){PROP_GENERAL, "<bg-size>#"};
    }
    if (!strcasecmp(p, "stroke-width")) {
      return (Property){PROP_GENERAL, "<dash>"};
    }
    break;
  case 't':
    if (!strcasecmp(p, "tab-size")) {
      return (Property){PROP_GENERAL, "<nonnegative>|<nonnegative-length>"};
    }
    if (!strcasecmp(p, "table-layout")) {
      return (Property){PROP_GENERAL, "auto|fixed"};
    }
    if (!strcasecmp(p, "text-align-all") || !strcasecmp(p, "text-align-last")) {
      return (Property){PROP_GENERAL,
                        "auto|start|end|left|right|center|justify|match-parent"};
    }
    if (!strcasecmp(p, "text-anchor")) {
      return (Property){PROP_GENERAL, "start|middle|end"};
    }
    if (!strcasecmp(p, "text-autospace")) {
      return (Property){PROP_GENERAL, "normal|no-autospace|auto|<autospace>"};
    }
    if (!strcasecmp(p, "text-autospace-size")) {
      return (Property){PROP_GENERAL, "normal|<nonnegative>|<nonnegative-lp>"};
    }
    if (!strcasecmp(p, "text-box")) {
      return (Property){
          PROP_GENERAL,
          "normal;trim-start|trim-end|trim-both auto|text|cap|ex|ideographic?"};
    }
    if (!strcasecmp(p, "text-box-edge")) {
      return (Property){PROP_GENERAL, "auto;text|ideographic|ideographic-ink|cap|ex "
                                      "text|ideographic|ideographic-ink|alphabetic?"};
    }
    if (!strcasecmp(p, "text-box-trim")) {
      return (Property){PROP_GENERAL, "none|trim-start|trim-end|trim-both"};
    }
    if (!strcasecmp(p, "text-combine-upright")) {
      return (Property){PROP_GENERAL, "none|all;digits <positive>?"};
    }
    if (!strcasecmp(p, "text-decoration") || !strcasecmp(p, "text-decoration-color") ||
        !strcasecmp(p, "text-decoration-line") ||
        !strcasecmp(p, "text-decoration-style")) {
      return (Property){PROP_DECORATION, NULL};
    }
    if (!strcasecmp(p, "text-decoration-inset")) {
      return (Property){PROP_GENERAL, "auto;<length-percentage>{1,2}"};
    }
    if (!strcasecmp(p, "text-decoration-skip")) {
      return (Property){PROP_GENERAL, "none|auto|objects|spaces"};
    }
    if (!strcasecmp(p, "text-decoration-skip-box")) {
      return (Property){PROP_GENERAL, "none|all"};
    }
    if (!strcasecmp(p, "text-decoration-skip-ink")) {
      return (Property){PROP_GENERAL, "auto|none|all"};
    }
    if (!strcasecmp(p, "text-decoration-skip-self")) {
      return (Property){PROP_GENERAL, "auto|skip-all"};
    }
    if (!strcasecmp(p, "text-decoration-skip-spaces")) {
      return (Property){PROP_GENERAL, "none|all|start|end"};
    }
    if (!strcasecmp(p, "text-decoration-thickness")) {
      return (Property){PROP_GENERAL, "auto|from-font|<length-percentage>"};
    }
    if (!strcasecmp(p, "text-emphasis")) {
      return (Property){PROP_GENERAL, "& none|<emphasis>|<string> <color>"};
    }
    if (!strcasecmp(p, "text-emphasis-color")) {
      return (Property){PROP_GENERAL, "<color>"};
    }
    if (!strcasecmp(p, "text-emphasis-position")) {
      return (Property){PROP_GENERAL, "over|under left|right?;left|right over|under"};
    }
    if (!strcasecmp(p, "text-emphasis-skip")) {
      return (Property){PROP_GENERAL, "none;& spaces punctuation symbols narrow"};
    }
    if (!strcasecmp(p, "text-emphasis-style")) {
      return (Property){PROP_GENERAL, "none|<emphasis>|<string>"};
    }
    if (!strcasecmp(p, "text-fit")) {
      return (Property){PROP_GENERAL, "none;grow|shrink fit|consistent?"};
    }
    if (!strcasecmp(p, "text-group-align")) {
      return (Property){PROP_GENERAL, "none|start|end|left|right|center"};
    }
    if (!strcasecmp(p, "text-indent")) {
      return (Property){PROP_GENERAL,
                        "<length-percentage> <indent-flags>?;<indent-flags> "
                        "<length-percentage>;hanging <length-percentage> "
                        "each-line;each-line <length-percentage> hanging"};
    }
    if (!strcasecmp(p, "text-justify")) {
      return (Property){PROP_GENERAL, "auto|none|inter-word|inter-character"};
    }
    if (!strcasecmp(p, "text-orientation")) {
      return (Property){PROP_GENERAL, "mixed|upright|sideways|sideways-right"};
    }
    if (!strcasecmp(p, "text-overflow")) {
      return (Property){PROP_GENERAL,
                        "clip|ellipsis|<string>|fade|fade(<length-percentage>){1,2}"};
    }
    if (!strcasecmp(p, "text-rendering")) {
      return (Property){PROP_GENERAL,
                        "auto|optimizeSpeed|optimizeLegibility|geometricPrecision"};
    }
    if (!strcasecmp(p, "text-shadow")) {
      return (Property){PROP_GENERAL, "none;<drop-shadow>#"};
    }
    if (!strcasecmp(p, "text-size-adjust")) {
      return (Property){PROP_GENERAL, "auto|none|<nonnegative-percent>"};
    }
    if (!strcasecmp(p, "text-spacing")) {
      return (Property){PROP_GENERAL, "none|normal|auto;& <spacing> <autospace>"};
    }
    if (!strcasecmp(p, "text-spacing-trim")) {
      return (Property){PROP_GENERAL, "normal|space-all|trim-all|trim-both|<spacing>"};
    }
    if (!strcasecmp(p, "text-underline-offset")) {
      return (Property){PROP_GENERAL, "auto|<length-percentage>"};
    }
    if (!strcasecmp(p, "text-underline-position")) {
      return (Property){PROP_GENERAL, "auto;& from-font|under left|right"};
    }
    if (!strcasecmp(p, "text-wrap")) {
      return (Property){PROP_GENERAL, "& wrap|nowrap <wrap-style>"};
    }
    if (!strcasecmp(p, "text-wrap-mode")) {
      return (Property){PROP_GENERAL, "wrap|nowrap"};
    }
    if (!strcasecmp(p, "text-wrap-style")) {
      return (Property){PROP_GENERAL, "<wrap-style>"};
    }
    if (!strcasecmp(p, "timeline-scope") || !strcasecmp(p, "trigger-scope")) {
      return (Property){PROP_GENERAL, "none|all;<dashed-ident>#"};
    }
    if (!strcasecmp(p, "timeline-trigger")) {
      return (Property){PROP_GENERAL, "none;<dashed-ident> <trigger-range>?"};
    }
    if (!strcasecmp(p, "timeline-trigger-activation-range")) {
      return (Property){PROP_GENERAL, "<range>#"};
    }
    if (!strcasecmp(p, "timeline-trigger-activation-range-end") ||
        !strcasecmp(p, "timeline-trigger-activation-range-start")) {
      return (Property){PROP_GENERAL, "<range-end>#"};
    }
    if (!strcasecmp(p, "timeline-trigger-active-range")) {
      return (Property){PROP_GENERAL, "<active-range>#"};
    }
    if (!strcasecmp(p, "timeline-trigger-active-range-end") ||
        !strcasecmp(p, "timeline-trigger-active-range-start")) {
      return (Property){PROP_GENERAL, "<active-end>#"};
    }
    if (!strcasecmp(p, "timeline-trigger-name")) {
      return (Property){PROP_GENERAL, "none|<dashed-ident>#"};
    }
    if (!strcasecmp(p, "timeline-trigger-range")) {
      return (Property){PROP_GENERAL, "<trigger-range>#"};
    }
    if (!strcasecmp(p, "timeline-trigger-source")) {
      return (Property){PROP_GENERAL,
                        "none|auto|<dashed-ident>|scroll(<scroll>?)|view(<view>?)#"};
    }
    if (!strcasecmp(p, "top")) {
      return (Property){PROP_GENERAL, "<inset-value>"};
    }
    if (!strcasecmp(p, "transform")) {
      return (Property){PROP_GENERAL, "none;<transform>+"};
    }
    if (!strcasecmp(p, "transform-box")) {
      return (Property){PROP_GENERAL,
                        "content-box|border-box|fill-box|stroke-box|view-box"};
    }
    if (!strcasecmp(p, "transform-origin")) {
      return (Property){PROP_GENERAL,
                        "<horizontal>|<vertical>;<horizontal> <vertical> "
                        "<length>?;top|bottom|center left|right|center <length>?"};
    }
    if (!strcasecmp(p, "touch-action")) {
      return (Property){PROP_GENERAL,
                        "auto|none|manipulation;& pan-x|pan-left|pan-right "
                        "pan-y|pan-up|pan-down pinch-zoom"};
    }
    if (!strcasecmp(p, "transform-style")) {
      return (Property){PROP_GENERAL, "flat|preserve-3d"};
    }
    if (!strcasecmp(p, "transition")) {
      return (Property){PROP_GENERAL, "<transition>#"};
    }
    if (!strcasecmp(p, "transition-behavior")) {
      return (Property){PROP_GENERAL, "normal|allow-discrete#"};
    }
    if (!strcasecmp(p, "translate")) {
      return (Property){PROP_GENERAL, "none;<length-percentage>{1,2} <length>?"};
    }
    break;
  case 'u':
    if (!strcasecmp(p, "unicode-bidi")) {
      return (Property){
          PROP_GENERAL,
          "normal|embed|isolate|bidi-override|isolate-override|plaintext"};
    }
    if (!strcasecmp(p, "user-select")) {
      return (Property){PROP_GENERAL, "auto|none|text|all|contain"};
    }
    break;
  case 'v':
    if (!strcasecmp(p, "vector-effect")) {
      return (Property){
          PROP_GENERAL,
          "none|non-scaling-stroke|non-scaling-size|non-rotation|fixed-position"};
    }
    if (!strcasecmp(p, "vertical-align")) {
      return (Property){PROP_GENERAL, "& first|last "
                                      "baseline|sub|super|text-top|text-bottom|middle|"
                                      "top|bottom|<length-percentage>"};
    }
    if (!strcasecmp(p, "view-timeline")) {
      return (Property){PROP_GENERAL, "none|<timeline>#"};
    }
    if (!strcasecmp(p, "view-timeline-axis")) {
      return (Property){PROP_GENERAL, "<axis>#"};
    }
    if (!strcasecmp(p, "view-timeline-inset")) {
      return (Property){PROP_GENERAL, "<view-inset>#"};
    }
    if (!strcasecmp(p, "view-timeline-name")) {
      return (Property){PROP_GENERAL, "none|<dashed-ident>#"};
    }
    if (!strcasecmp(p, "view-transition-class")) {
      return (Property){PROP_GENERAL, "none;<custom-ident>+"};
    }
    if (!strcasecmp(p, "view-transition-group")) {
      return (Property){PROP_GENERAL, "normal|contain|nearest|<custom-ident>"};
    }
    if (!strcasecmp(p, "view-transition-name")) {
      return (Property){PROP_GENERAL, "none|match-element|<custom-ident>"};
    }
    if (!strcasecmp(p, "view-transition-scope")) {
      return (Property){PROP_GENERAL, "none|all|<custom-ident>"};
    }
    if (!strcasecmp(p, "voice-balance")) {
      return (Property){PROP_GENERAL,
                        "left|center|right|leftwards|rightwards|<number>"};
    }
    if (!strcasecmp(p, "voice-duration")) {
      return (Property){PROP_GENERAL, "auto|<duration>"};
    }
    if (!strcasecmp(p, "voice-family")) {
      return (Property){PROP_GENERAL, "<voice>#"};
    }
    if (!strcasecmp(p, "voice-pitch") || !strcasecmp(p, "voice-range")) {
      return (Property){PROP_GENERAL, "<pitch>"};
    }
    if (!strcasecmp(p, "voice-rate")) {
      return (Property){PROP_GENERAL,
                        "normal|x-slow|slow|medium|fast|x-fast|<nonnegative-percent>"};
    }
    if (!strcasecmp(p, "voice-stress")) {
      return (Property){PROP_GENERAL, "normal|strong|moderate|none|reduced"};
    }
    if (!strcasecmp(p, "voice-volume")) {
      return (Property){PROP_GENERAL,
                        "silent;x-soft|soft|medium|loud|x-loud <decibel>?;<decibel>"};
    }
    break;
  case 'w':
    if (!strcasecmp(p, "white-space-collapse")) {
      return (Property){
          PROP_GENERAL,
          "collapse|preserve|preserve-breaks|preserve-spaces|break-spaces|discard"};
    }
    if (!strcasecmp(p, "white-space-trim")) {
      return (Property){PROP_GENERAL,
                        "none;& discard-before discard-after discard-inner"};
    }
    if (!strcasecmp(p, "widows")) {
      return (Property){PROP_GENERAL, "<positive>"};
    }
    if (!strcasecmp(p, "width")) {
      return (Property){PROP_GENERAL, "<length-fn>"};
    }
    if (!strcasecmp(p, "will-change")) {
      return (Property){PROP_GENERAL, "auto;<change-name>#"};
    }
    if (!strcasecmp(p, "window-drag")) {
      return (Property){PROP_GENERAL, "none|drag|no-drag"};
    }
    if (!strcasecmp(p, "word-break")) {
      return (Property){PROP_GENERAL,
                        "normal|break-all|keep-all|auto-phrase|break-word"};
    }
    if (!strcasecmp(p, "word-space-transform")) {
      return (Property){PROP_GENERAL, "none;& space ideographic-space auto-phrase"};
    }
    if (!strcasecmp(p, "word-spacing")) {
      return (Property){PROP_GENERAL, "normal|<length-percentage>"};
    }
    if (!strcasecmp(p, "wrap-after") || !strcasecmp(p, "wrap-before") ||
        !strcasecmp(p, "wrap-inside")) {
      return (Property){PROP_GENERAL, "auto|avoid|avoid-line|avoid-flex|line|flex"};
    }
    if (!strcasecmp(p, "wrap-flow")) {
      return (Property){PROP_GENERAL, "auto|both|start|end|minimum|maximum|clear"};
    }
    if (!strcasecmp(p, "wrap-through")) {
      return (Property){PROP_GENERAL, "wrap|none"};
    }
    break;
  case 'x':
    if (!strcasecmp(p, "x")) {
      return (Property){PROP_GENERAL, "<length-percentage>"};
    }
    break;
  case 'y':
    if (!strcasecmp(p, "y")) {
      return (Property){PROP_GENERAL, "<length-percentage>"};
    }
    break;
  case 'z':
    if (!strcasecmp(p, "z-align-items")) {
      return (Property){PROP_GENERAL, "normal;safe|unsafe? front|center|back"};
    }
    if (!strcasecmp(p, "z-align-self")) {
      return (Property){PROP_GENERAL, "auto|normal;safe|unsafe? front|center|back"};
    }
    if (!strcasecmp(p, "zoom")) {
      return (Property){PROP_GENERAL, "normal|reset|<factor>"};
    }
    break;
  }
  return (Property){PROP_GENERAL, NULL};
}

static int wide_keyword(const char *value) {
  return !strcasecmp(value, "initial") || !strcasecmp(value, "inherit") ||
         !strcasecmp(value, "unset") || !strcasecmp(value, "revert") ||
         !strcasecmp(value, "revert-layer");
}

/* Compat §3.4.6. Parse both components before committing either longhand. */
static int text_paint(const char *name, const char *v, Style *s, const Style *parent) {
  int fill = !strcasecmp(name, "fill-color"), both = !strcasecmp(name, "stroke");
  int width = both || !strcasecmp(name, "stroke-width");
  int color = both || fill || !strcasecmp(name, "stroke-color");
  if (!width && !color) {
    return 0;
  }
  CssTextPaint next = {0};
  if (wide_keyword(v)) {
    if (parent && strcasecmp(v, "initial")) {
      next = parent->text_paint;
    }
  } else {
    char parts[2][512];
    int count = css_value_parts(v, parts, 2, 0), got_width = 0, got_color = 0;
    if (count < 1 || count > 1 + both) {
      return 0;
    }
    for (int i = 0; i < count; i++) {
      const char *part = parts[i];
      if (width && !got_width && css_value_matches(part, "<line-width>")) {
        int mode;
        double n;
        if (!strcasecmp(part, "thin")) {
          n = 1;
        } else if (!strcasecmp(part, "medium")) {
          n = 3;
        } else if (!strcasecmp(part, "thick")) {
          n = 5;
        } else if (strlen(part) >= 256 ||
                   !css_parse_length_float(part, &mode, &n, 0, 0) || mode != STYLE_PX ||
                   !isfinite(n) || n < 0 || n > STYLE_SIZE_MAX) {
          return 0;
        }
        next.width = (float)n;
        got_width = 1;
      } else if (color && !got_color) {
        unsigned rgb, alpha;
        if (strcasecmp(part, "currentcolor")) {
          if (!css_color(part, s, parent, &rgb, &alpha)) {
            return 0;
          }
          if (fill) {
            next.fill = style_background_color(rgb, alpha);
            next.fill_set = 1;
          } else {
            next.stroke = style_background_color(rgb, alpha);
            next.stroke_set = 1;
          }
        }
        got_color = 1;
      } else {
        return 0;
      }
    }
  }
  if (width) {
    s->text_paint.width = next.width;
  }
  if (fill) {
    s->text_paint.fill = next.fill;
    s->text_paint.fill_set = next.fill_set;
  } else if (color) {
    s->text_paint.stroke = next.stroke;
    s->text_paint.stroke_set = next.stroke_set;
  }
  return 1;
}

/* Up to three shadows, each with two lengths, a blur and a color. */
static int text_shadow(const char *v, Style *s, const Style *parent) {
  CssTextPaint *paint = &s->text_paint;
  BoxShadows shadows = {0};
  if (wide_keyword(v)) {
    const int kept = parent && strcasecmp(v, "initial");
    paint->shadow_count = kept ? parent->text_paint.shadow_count : 0;
    if (kept) {
      memcpy(paint->shadow, parent->text_paint.shadow, sizeof paint->shadow);
    }
    return 1;
  }
  if (!css_shadows(v, &shadows, s, parent)) {
    return 0;
  }
  for (int i = 0; i < shadows.count; i++) {
    if (shadows.layers[i].inset || shadows.layers[i].spread) {
      return 0;
    }
  }
  paint->shadow_count = (unsigned short)shadows.count;
  for (int i = 0; i < shadows.count; i++) {
    const BoxShadow *from = &shadows.layers[i];
    paint->shadow[i].x = from->x;
    paint->shadow[i].y = from->y;
    paint->shadow[i].blur = from->blur;
    paint->shadow[i].alpha = (unsigned short)(from->color >> 24);
    paint->shadow[i].color = from->color & 0xffffff;
  }
  return 1;
}

int css_property_grammar(const char *p, const char *value) {
  const char *rule = property_parser(p).grammar;
  return rule && (wide_keyword(value) || (*rule && css_value_matches(value, rule)));
}

/* A page that names both schemes follows prefers-color-scheme. */
static int color_scheme(const char *value, unsigned char *scheme) {
  int light = 0, dark = 0;
  if (!css_property_grammar("color-scheme", value)) {
    return 0;
  }
  while (*value) {
    CssLexeme token;
    css_token_next(&value, &token);
    light |= token.kind == CSS_TOKEN_IDENT && !strcasecmp(token.text, "light");
    dark |= token.kind == CSS_TOKEN_IDENT && !strcasecmp(token.text, "dark");
  }
  *scheme = dark && (!light || css_media_matches("(prefers-color-scheme: dark)", 0, 0))
                ? COLOR_SCHEME_DARK
            : light ? COLOR_SCHEME_LIGHT
                    : COLOR_SCHEME_NORMAL;
  return 1;
}

/* first-valid() uses the grammar of its destination property. Split only
 * top-level commas, so functions such as rgb() remain one candidate. */
static char *first_valid(const char *property, char *value) {
  if (strncasecmp(value, "first-valid(", 12)) {
    return value;
  }
  if (!css_value_matches(value, "<css-function>")) {
    return NULL;
  }
  char *candidate = value + 12;
  while (*candidate) {
    char *split = (char *)css_component_end(candidate, ",)");
    char separator = *split;
    *split = 0;
    char *text = trim(candidate);
    if (!strncasecmp(text, "first-valid(", 12)) {
      char *nested = first_valid(property, text);
      if (nested) {
        return nested;
      }
    } else if (css_supports_declaration(property, text)) {
      return text;
    }
    if (separator != ',') {
      break;
    }
    candidate = split + 1;
  }
  return NULL;
}

static int apply_prop(const char *prop, const char *value, Style *style,
                      const Style *parent, const char *source, const char *scope) {
  char pbuf[64];
  char vbuf[512];
  char *p;
  char *v;

  snprintf(pbuf, sizeof pbuf, "%s", prop);
  p = trim(pbuf);
  if (p[0] == '-' && p[1] == '-') {
    return 1;
  }
  if (!resolve_vars(value, vbuf, sizeof vbuf, 0)) {
    return 0;
  }
  v = first_valid(p, trim(vbuf));
  if (!v) {
    return 0;
  }

  CssNumericContext image_context = {settled_em                   ? settled_em
                                     : style->size > 0            ? style->size
                                     : parent && parent->size > 0 ? parent->size
                                                                  : 16,
                                     root_font, css_viewport_extent(0),
                                     css_viewport_extent(1), lh_base};
  int dry = source && !strcmp(source, "supports");
  Property property = property_parser(p);
  int result = 0;
  switch (property.parser) {
  case PROP_DECORATION:
    result = css_text_decoration_declaration(p, v, style, parent);
    break;
  case PROP_OUTLINE:
    result = css_outline_declaration(p, v, style, parent, &image_context);
    break;
  case PROP_SHADOW:
    result = css_shadow_declaration(p, v, style, parent, &image_context);
    break;
  case PROP_FONT:
    result = css_font_declaration(p, v, style, parent, &image_context, dry);
    break;
  case PROP_BACKGROUND:
    result = css_background_declaration(p, v, style, parent, &image_context, dry);
    if (!result) {
      result = css_gradient_declaration(p, v, style, parent, &image_context, dry);
    }
    break;
  case PROP_GRID:
    result = css_grid_declaration(p, v, style, parent, &image_context, dry);
    break;
  case PROP_CORNER:
    result = css_corner_declaration(p, v, style, parent, &image_context);
    break;
  case PROP_BORDER:
    result = css_border_declaration(p, v, style, parent, &image_context);
    break;
  case PROP_EDGE_TOP:
  case PROP_EDGE_RIGHT:
  case PROP_EDGE_BOTTOM:
  case PROP_EDGE_LEFT: {
    unsigned side = property.parser - PROP_EDGE_TOP;
    /* An unset physical edge has no width in the layout style. */
    if (wide_keyword(v) && strcasecmp(v, "inherit")) {
      style->edge_width[side] = 0;
      style->edge_width_set |= 1u << side;
      return 1;
    }
    Style edges = {0};
    if (css_border_declaration("border-width", v, &edges, parent, &image_context) <=
        0) {
      return 0;
    }
    if (!wide_keyword(v)) {
      char parts[2][512];
      if (css_value_parts(v, parts, 2, 0) != 1) {
        return 0;
      }
    }
    style->edge_width[side] = edges.edge_width[side];
    style->edge_width_set |= 1u << side;
    return 1;
  }
  case PROP_ALL: {
    if (!wide_keyword(v)) {
      return 0;
    }
    /* direction and custom properties are excluded from the all shorthand.
     * The pre-pass has already computed the final writing mode and color. */
    Style reset = {0};
    if (parent && !strcasecmp(v, "inherit")) {
      reset = *parent;
    } else if (parent && strcasecmp(v, "initial")) {
      reset.text_paint = parent->text_paint;
      static const char *const inherited[] = {
          "font-size",      "font-family",    "font-weight",  "font-style",
          "line-height",    "letter-spacing", "word-spacing", "border-collapse",
          "fill",           "text-align",     "white-space",  "cursor",
          "pointer-events", "visibility",     "color-scheme", "text-transform",
          "overflow-wrap",  "word-break"};
      for (size_t i = 0; i < sizeof inherited / sizeof *inherited; i++) {
        inherit_property(inherited[i], &reset, parent);
      }
    }
    reset.text_direction = style->text_direction;
    reset.unicode_bidi = style->unicode_bidi;
    reset.writing_mode = style->writing_mode;
    reset.color = style->color;
    inherit_fields(&reset, style, STYLE_COLOR);
    *style = reset;
    return 1;
  }
  case PROP_GENERAL:
    result = css_effect_declaration(p, v, style, parent, &image_context);
    if (!result) {
      result = css_text_wrap(p, v, style, parent);
    }
    break;
  }
  if (result) {
    return result > 0;
  }

  Style writing = *style;
  int writing_result = css_writing_value(p, v, parent, &writing);
  if (writing_result) {
    /* The pre-pass resolves the final axes before mapping any declaration. */
    return writing_result > 0;
  }
  CssLogicalExpansion logical;
  int logical_result = css_logical_expand(p, v, style, &logical);
  if (logical_result) {
    if (logical_result < 0) {
      return 0;
    }
    Style mapped_parent;
    if (parent && !strcasecmp(v, "inherit")) {
      /* The physical height constraints currently accept absolute lengths. */
      if (!!parent->writing_mode != !!style->writing_mode &&
          ((!strcmp(logical.properties[0], "min-height") &&
            parent->min_width_mode == STYLE_PERCENT) ||
           (!strcmp(logical.properties[0], "max-height") &&
            parent->max_width_mode == STYLE_PERCENT))) {
        return 0;
      }
      css_logical_parent(parent, style, &mapped_parent);
      parent = &mapped_parent;
    }
    Style before = *style;
    for (unsigned i = 0; i < logical.count; i++) {
      if (!apply_prop(logical.properties[i], logical.values[i], style, parent, source,
                      scope)) {
        *style = before;
        return 0;
      }
    }
    return 1;
  }

  if ((p[0] == 'a' || p[0] == 'A' || p[0] == 't' || p[0] == 'T') &&
      css_motion_declaration(p, v, scope, &style->motion)) {
    return 1;
  }

  if (*p == '-' && !strncasecmp(p, "-webkit-text-", 13)) {
    return text_paint(p + 13, v, style, parent);
  }
  if (!strcasecmp(p, "text-shadow")) {
    return text_shadow(v, style, parent);
  }
  /* Compat 3.4.4 maps properties, but the old grammar still applies after
   * variable substitution. Keep the orientation bit for legacy line clamping. */
  if (*p == '-' && !strncasecmp(p, "-webkit-box-", 12)) {
    const char *key = p + 12;
    int wide = wide_keyword(v);
    if (!strcasecmp(key, "orient")) {
      if (wide) {
        style->old_vertical =
            !strcasecmp(v, "inherit") && parent && parent->old_vertical;
      } else if (!strcasecmp(v, "vertical") || !strcasecmp(v, "block-axis")) {
        style->old_vertical = 1;
        v = "column";
      } else if (!strcasecmp(v, "horizontal") || !strcasecmp(v, "inline-axis")) {
        style->old_vertical = 0;
        v = "row";
      } else {
        goto bad;
      }
      p = "flex-direction";
    } else if (!strcasecmp(key, "flex")) {
      p = "flex-grow";
    } else if (!strcasecmp(key, "ordinal-group")) {
      if (!wide && strtol(v, NULL, 10) < 1) {
        goto bad;
      }
      p = "order";
    } else if (!strcasecmp(key, "align") || !strcasecmp(key, "pack")) {
      int pack = !strcasecmp(key, "pack");
      if (!wide && strcasecmp(v, "start") && strcasecmp(v, "end") &&
          strcasecmp(v, "center")) {
        if (pack && !strcasecmp(v, "justify")) {
          v = "space-between";
        } else if (pack || strcasecmp(v, "stretch")) {
          goto bad;
        }
      }
      p = pack ? "justify-content" : "align-items";
    }
  }

  if ((!strcasecmp(v, "inherit") && inherit_property(p, style, parent)) ||
      ((!strcasecmp(v, "initial") || !strcasecmp(v, "unset") ||
        !strcasecmp(v, "revert")) &&
       reset_property(p, v, style, parent))) {
    return 1;
  }
  if (!strcasecmp(p, "contain")) {
    char parts[8][512];
    int count = css_value_parts(v, parts, 8, 0), size = 0;
    if (count < 1) {
      goto bad;
    }
    for (int i = 0; i < count; i++) {
      size |= !strcasecmp(parts[i], "size") || !strcasecmp(parts[i], "strict");
    }
    style->contain_size =
        !strcasecmp(v, "inherit") && parent ? parent->contain_size : size;
  } else if (!strcasecmp(p, "line-clamp") || !strcasecmp(p, "-webkit-line-clamp")) {
    return css_clamp_property(p, v, style, parent);
  } else if (!strcasecmp(p, "object-fit")) {
    if (!strcasecmp(v, "contain")) {
      style->object_fit = OBJECT_CONTAIN;
    } else if (!strcasecmp(v, "cover")) {
      style->object_fit = OBJECT_COVER;
    } else if (!strcasecmp(v, "fill") || wide_keyword(v)) {
      style->object_fit =
          !strcasecmp(v, "inherit") && parent ? parent->object_fit : OBJECT_FILL;
    } else {
      goto bad;
    }
  } else if (!strcasecmp(p, "object-position")) {
    if (wide_keyword(v)) {
      int inherit = !strcasecmp(v, "inherit") && parent;
      style->object_x = inherit ? parent->object_x : 0;
      style->object_y = inherit ? parent->object_y : 0;
      return 1;
    }
    char parts[3][512];
    int count = css_value_parts(v, parts, 3, 0);
    if (count < 1 || count > 2) {
      goto bad;
    }
    int axes[2] = {0};
    int reversed = !strcasecmp(parts[0], "top") || !strcasecmp(parts[0], "bottom") ||
                   (count == 2 &&
                    (!strcasecmp(parts[1], "left") || !strcasecmp(parts[1], "right")));
    for (int i = 0; i < count; i++) {
      int axis = reversed ? 1 - i : i;
      const char *part = parts[i];
      int n, mode;
      if (!strcasecmp(part, "center")) {
        n = 50;
      } else if (!strcasecmp(part, axis ? "top" : "left")) {
        n = 0;
      } else if (!strcasecmp(part, axis ? "bottom" : "right")) {
        n = 100;
      } else if (!parse_length(part, &mode, &n, 0, 1) || mode != STYLE_PERCENT ||
                 n < 0 || n > 100) {
        goto bad;
      }
      axes[axis] = n - 50;
    }
    style->object_x = axes[0];
    style->object_y = axes[1];
  } else if (!strcasecmp(p, "aspect-ratio")) {
    if (wide_keyword(v) || !strcasecmp(v, "auto")) {
      style->aspect_ratio =
          !strcasecmp(v, "inherit") && parent ? parent->aspect_ratio : 0;
      return 1;
    }
    char parts[4][512];
    int count = css_value_parts(v, parts, 4, 1);
    CssNumeric a, b = {1, CSS_NUM_NUMBER};
    if ((count != 1 && (count != 3 || strcmp(parts[1], "/"))) ||
        !css_numeric_read(parts[0], &image_context, &a) || a.unit != CSS_NUM_NUMBER ||
        (count == 3 && (!css_numeric_read(parts[2], &image_context, &b) ||
                        b.unit != CSS_NUM_NUMBER)) ||
        a.value < 0 || b.value < 0) {
      goto bad;
    }
    style->aspect_ratio = b.value ? (float)(a.value / b.value) : 0;
  } else if (strcasecmp(p, "opacity") == 0) {
    double opacity;
    if (!strcasecmp(v, "inherit")) {
      opacity = parent && parent->opacity_set ? parent->opacity : 1;
    } else if (!strcasecmp(v, "initial") || !strcasecmp(v, "unset")) {
      opacity = 1;
    } else {
      char *end;
      opacity = ascii_strtod(v, &end);
      if (end == v || !isfinite(opacity)) {
        goto bad;
      }
      if (*end == '%') {
        opacity /= 100;
        end++;
      }
      if (*end) {
        goto bad;
      }
    }
    style->opacity = opacity < 0 ? 0 : opacity > 1 ? 1 : (float)opacity;
    style->opacity_set = 1;
  } else if (strcasecmp(p, "margin") == 0) {
    int vals[4];
    if (!split_box(v, vals, 1)) {
      goto bad;
    }
    for (int i = 0; i < 4; i++) {
      style->margin[i] = vals[i] == INT_MAX ? 0 : (short)vals[i];
      style->margin_auto =
          (style->margin_auto & ~(1u << i)) | ((vals[i] == INT_MAX) << i);
    }
    style->flags |= STYLE_MARGIN;
  } else if (strcasecmp(p, "padding") == 0) {
    int vals[4];
    if (!split_box(v, vals, 0)) {
      goto bad;
    }
    for (int i = 0; i < 4; i++) {
      if (vals[i] < 0) {
        goto bad;
      }
      style->padding[i] = (short)vals[i];
    }
    style->flags |= STYLE_PADDING;
  } else if (strcasecmp(p, "margin-top") == 0 || strcasecmp(p, "margin-right") == 0 ||
             strcasecmp(p, "margin-bottom") == 0 || strcasecmp(p, "margin-left") == 0) {
    int mode, n;
    int idx = p[7] == 't' ? 0 : p[7] == 'r' ? 1 : p[7] == 'b' ? 2 : 3;
    if (!parse_length(v, &mode, &n, 1, 0)) {
      goto bad;
    }
    style->margin_auto =
        (style->margin_auto & ~(1u << idx)) | ((mode == STYLE_AUTO) << idx);
    style->margin[idx] = (short)n;
    style->flags |= STYLE_MARGIN;
  } else if (strcasecmp(p, "padding-top") == 0 || strcasecmp(p, "padding-right") == 0 ||
             strcasecmp(p, "padding-bottom") == 0 ||
             strcasecmp(p, "padding-left") == 0) {
    int mode, n;
    int idx = p[8] == 't' ? 0 : p[8] == 'r' ? 1 : p[8] == 'b' ? 2 : 3;
    if (!parse_length(v, &mode, &n, 0, 0) || mode != STYLE_PX || n < 0) {
      goto bad;
    }
    style->padding[idx] = (short)n;
    style->flags |= STYLE_PADDING;
  } else if (strcasecmp(p, "width") == 0 || strcasecmp(p, "height") == 0) {
    int mode, n;
    const CssWidth *expression = NULL;
    if (p[0] == 'w' && !strcasecmp(v, "fit-content")) {
      mode = STYLE_AUTO;
      n = STYLE_FIT_CONTENT;
    } else if (!parse_size(v, &mode, &n, 1, 1, STYLE_SIZE_MAX)) {
      CssNumericContext context = {em_base, root_font, css_viewport_extent(0),
                                   css_viewport_extent(1), lh_base};
      if (p[0] != 'w' || !strchr(v, '%') || !strchr(v, '(') ||
          !css_numeric_length(v, &context, 100, &n)) {
        goto bad;
      }
      mode = STYLE_CALC;
      n = 0;
      if (!dry) {
        expression = width_expression(v, &context);
      }
    }
    if (p[0] == 'w') {
      style->width_expression = expression;
      style->width_mode = (unsigned char)mode;
      style->width = n;
      style->flags |= STYLE_WIDTH;
    } else {
      style->height_mode = (unsigned char)mode;
      style->height = n;
      style->flags |= STYLE_HEIGHT;
    }
  } else if (strcasecmp(p, "background") == 0 ||
             strcasecmp(p, "background-color") == 0) {
    u32 c;
    unsigned alpha;
    if (strcasecmp(v, "none") == 0) {
      style->bg = STYLE_TRANSPARENT;
      style->flags |= STYLE_BG;
    } else {
      if (!css_color(v, style, parent, &c, &alpha)) {
        goto bad;
      }
      style->bg = style_background_color(c, alpha);
      style->flags |= STYLE_BG;
    }
    if (!strcasecmp(p, "background")) {
      style->background_gradient = NULL;
    }
  } else if (strcasecmp(p, "color") == 0) {
    u32 c;
    unsigned alpha;
    if (!css_color(v, NULL, parent, &c, &alpha)) {
      goto bad;
    }
    style->color = style_background_color(c, alpha);
    style->flags |= STYLE_COLOR;
  } else if (strcasecmp(p, "font-size") == 0) {
    /* em and percentages in font-size resolve against the parent size, not
     * the element's final font size; the list base returns afterwards. */
    int mode = 0, n = 0;
    double saved = em_base;
    double parent_base =
        parent && (parent->flags & STYLE_SIZE) && parent->size ? parent->size : 16;
    em_base = parent_base;
    int ok = parse_length(v, &mode, &n, 0, 1) && mode != STYLE_AUTO;
    double resolved = n;
    if (mode == STYLE_PERCENT) {
      resolved = parent_base * n / 100.0;
    }
    em_base = saved;
    if (!ok || resolved < 1 || resolved > 255) {
      goto bad;
    }
    style->size = (float)resolved;
    style->flags |= STYLE_SIZE;
  } else if (strcasecmp(p, "font-family") == 0) {
    if (!css_supports_font_family(v)) {
      goto bad;
    }
    if (!source || strcmp(source, "supports")) {
      css_font_family_apply(style, v);
    }
  } else if (strcasecmp(p, "font-weight") == 0) {
    if (strcmp(v, "bold") == 0) {
      style->weight = 70;
      style->flags |= STYLE_WEIGHT;
    } else if (strcmp(v, "normal") == 0) {
      style->weight = 40;
      style->flags |= STYLE_WEIGHT;
    } else {
      char *end;
      long n = strtol(v, &end, 10);
      if (*end || n < 100 || n > 900) {
        goto bad;
      }
      style->weight = n / 10;
      style->flags |= STYLE_WEIGHT;
    }
  } else if (strcasecmp(p, "font-style") == 0) {
    if (strcmp(v, "italic") == 0 || strcmp(v, "oblique") == 0) {
      style->italic = 1;
      style->flags |= STYLE_ITALIC;
    } else if (strcmp(v, "normal") == 0) {
      style->italic = 0;
      style->flags |= STYLE_ITALIC;
    } else {
      goto bad;
    }
  } else if (strcasecmp(p, "field-sizing") == 0) {
    if (!strcasecmp(v, "content")) {
      style->field_sizing = 1;
    } else if (!strcasecmp(v, "fixed") || wide_keyword(v)) {
      style->field_sizing = 0;
    } else {
      goto bad;
    }
  } else if (strcasecmp(p, "border-collapse") == 0) {
    if (!strcasecmp(v, "collapse")) {
      style->border_collapse = 1;
    } else if (!strcasecmp(v, "separate")) {
      style->border_collapse = 0;
    } else {
      goto bad;
    }
  } else if (strcasecmp(p, "word-spacing") == 0) {
    if (!strcasecmp(v, "normal")) {
      style->word_spacing = 0;
    } else {
      int mode;
      double n;
      if (!css_parse_length_float(v, &mode, &n, 0, 0) || mode != STYLE_PX) {
        goto bad;
      }
      style->word_spacing = (float)n;
    }
  } else if (strcasecmp(p, "fill") == 0) {
    unsigned rgb, alpha;
    if (!strcasecmp(v, "none")) {
      style->fill = STYLE_TRANSPARENT;
      style->fill_set = 1 | 4;
    } else if (!strcasecmp(v, "currentColor")) {
      style->fill_set = 2 | 4;
    } else if (css_color(v, style, parent, &rgb, &alpha)) {
      style->fill = style_background_color(rgb, alpha);
      style->fill_set = 1 | 4;
    } else {
      goto bad;
    }
  } else if (strcasecmp(p, "display") == 0) {
    int old = !strcasecmp(v, "-webkit-box") || !strcasecmp(v, "-webkit-inline-box");
    int root = !strcasecmp(v, "flow-root");
    if (root || !strcasecmp(v, "block") || !strcasecmp(v, "inline-block")) {
      style->display = STYLE_DISPLAY_BLOCK;
    } else if (!strcasecmp(v, "inline")) {
      style->display = STYLE_DISPLAY_INLINE;
    } else if (!strcasecmp(v, "list-item")) {
      style->display = STYLE_DISPLAY_LIST_ITEM;
    } else if (old || !strcasecmp(v, "flex") || !strcasecmp(v, "inline-flex") ||
               !strcasecmp(v, "-webkit-flex") ||
               !strcasecmp(v, "-webkit-inline-flex")) {
      style->display = STYLE_DISPLAY_FLEX;
    } else if (strcasecmp(v, "none") == 0) {
      style->display = STYLE_DISPLAY_NONE;
    } else if (!strcasecmp(v, "grid") || !strcasecmp(v, "inline-grid")) {
      style->display = STYLE_DISPLAY_GRID;
    } else if (!strcasecmp(v, "table") || !strcasecmp(v, "inline-table")) {
      style->display = STYLE_DISPLAY_TABLE;
    } else if (!strcasecmp(v, "table-row-group")) {
      style->display = STYLE_DISPLAY_TABLE_ROW_GROUP;
    } else if (!strcasecmp(v, "table-header-group")) {
      style->display = STYLE_DISPLAY_TABLE_HEADER_GROUP;
    } else if (!strcasecmp(v, "table-footer-group")) {
      style->display = STYLE_DISPLAY_TABLE_FOOTER_GROUP;
    } else if (!strcasecmp(v, "table-row")) {
      style->display = STYLE_DISPLAY_TABLE_ROW;
    } else if (!strcasecmp(v, "table-cell")) {
      style->display = STYLE_DISPLAY_TABLE_CELL;
    } else {
      goto bad;
    }
    style->inline_box = !strncasecmp(v + (*v == '-' ? 8 : 0), "inline-", 7);
    style->old_box = (unsigned char)old;
    style->flow_root = (unsigned char)root;
    style->flags |= STYLE_DISPLAY;
  } else if (strcasecmp(p, "flex-direction") == 0) {
    if (strcasecmp(v, "row") == 0) {
      style->direction = FLEX_ROW;
    } else if (strcasecmp(v, "column") == 0) {
      style->direction = FLEX_COLUMN;
    } else if (strcasecmp(v, "row-reverse") == 0) {
      style->direction = FLEX_ROW_REVERSE;
    } else if (strcasecmp(v, "column-reverse") == 0) {
      style->direction = FLEX_COLUMN_REVERSE;
    } else {
      goto bad;
    }
    style->flags |= STYLE_DIRECTION;
  } else if (strcasecmp(p, "flex-wrap") == 0) {
    if (strcasecmp(v, "nowrap") == 0 || strcasecmp(v, "initial") == 0) {
      style->wrap = FLEX_WRAP_NOWRAP;
    } else if (strcasecmp(v, "wrap") == 0) {
      style->wrap = FLEX_WRAP_WRAP;
    } else if (strcasecmp(v, "wrap-reverse") == 0) {
      style->wrap = FLEX_WRAP_REVERSE;
    } else {
      goto bad;
    }
  } else if (strcasecmp(p, "flex-flow") == 0) {
    /* flex-flow = <flex-direction> || <flex-wrap>, in either order. */
    char buf[sizeof vbuf];
    CssToken tokens[4];
    snprintf(buf, sizeof buf, "%s", v);
    int count = split_value_tokens(buf, tokens, 4);
    int seen_direction = 0, seen_wrap = 0;
    if (count < 1 || count > 2) {
      goto bad;
    }
    for (int i = 0; i < count; i++) {
      char token[64];
      if (!token_text(&tokens[i], token, sizeof token)) {
        goto bad;
      }
      const char *directions[] = {"row", "column", "row-reverse", "column-reverse"};
      int matched = 0;
      for (int d = 0; d < 4; d++) {
        if (!strcasecmp(token, directions[d])) {
          style->direction = d == 0   ? FLEX_ROW
                             : d == 1 ? FLEX_COLUMN
                             : d == 2 ? FLEX_ROW_REVERSE
                                      : FLEX_COLUMN_REVERSE;
          style->flags |= STYLE_DIRECTION;
          seen_direction = 1;
          matched = 1;
          break;
        }
      }
      if (matched) {
        continue;
      }
      if (!strcasecmp(token, "nowrap") || !strcasecmp(token, "wrap") ||
          !strcasecmp(token, "wrap-reverse")) {
        if (seen_wrap) {
          goto bad;
        }
        Style saved = *style;
        if (!apply_prop("flex-wrap", token, style, parent, source, scope)) {
          *style = saved;
          goto bad;
        }
        seen_wrap = 1;
        continue;
      }
      goto bad;
    }
    (void)seen_direction;
  } else if (strcasecmp(p, "justify-content") == 0) {
    if (strcasecmp(v, "flex-start") == 0 || strcasecmp(v, "start") == 0) {
      style->justify = JUSTIFY_START;
    } else if (strcasecmp(v, "center") == 0) {
      style->justify = JUSTIFY_CENTER;
    } else if (strcasecmp(v, "flex-end") == 0 || strcasecmp(v, "end") == 0) {
      style->justify = JUSTIFY_END;
    } else if (strcasecmp(v, "space-between") == 0) {
      style->justify = JUSTIFY_SPACE_BETWEEN;
    } else if (strcasecmp(v, "space-around") == 0) {
      style->justify = JUSTIFY_SPACE_AROUND;
    } else if (strcasecmp(v, "space-evenly") == 0) {
      style->justify = JUSTIFY_SPACE_EVENLY;
    } else {
      goto bad;
    }
    style->flags |= STYLE_JUSTIFY;
  } else if (strcasecmp(p, "align-items") == 0) {
    if (strcasecmp(v, "flex-start") == 0 || strcasecmp(v, "start") == 0) {
      style->align = ALIGN_START;
    } else if (strcasecmp(v, "center") == 0) {
      style->align = ALIGN_CENTER;
    } else if (strcasecmp(v, "flex-end") == 0 || strcasecmp(v, "end") == 0) {
      style->align = ALIGN_END;
    } else if (strcasecmp(v, "stretch") == 0) {
      style->align = ALIGN_STRETCH;
    } else if (strcasecmp(v, "baseline") == 0 || strcasecmp(v, "first baseline") == 0) {
      style->align = ALIGN_BASELINE;
    } else {
      goto bad;
    }
    style->flags |= STYLE_ALIGN;
  } else if (strcasecmp(p, "align-content") == 0) {
    /* One more than the justify distribution; zero is the default, which stretches. */
    if (strcasecmp(v, "flex-start") == 0 || strcasecmp(v, "start") == 0) {
      style->align_content = JUSTIFY_START + 1;
    } else if (strcasecmp(v, "center") == 0) {
      style->align_content = JUSTIFY_CENTER + 1;
    } else if (strcasecmp(v, "flex-end") == 0 || strcasecmp(v, "end") == 0) {
      style->align_content = JUSTIFY_END + 1;
    } else if (strcasecmp(v, "space-between") == 0) {
      style->align_content = JUSTIFY_SPACE_BETWEEN + 1;
    } else if (strcasecmp(v, "space-around") == 0) {
      style->align_content = JUSTIFY_SPACE_AROUND + 1;
    } else if (strcasecmp(v, "space-evenly") == 0) {
      style->align_content = JUSTIFY_SPACE_EVENLY + 1;
    } else if (strcasecmp(v, "stretch") == 0 || strcasecmp(v, "normal") == 0 ||
               strcasecmp(v, "initial") == 0) {
      style->align_content = 0;
    } else {
      goto bad;
    }
    return 1;
  } else if (strcasecmp(p, "align-self") == 0) {
    if (strcasecmp(v, "auto") == 0 || strcasecmp(v, "initial") == 0) {
      style->align_self = ALIGN_SELF_AUTO;
      return 1;
    }
    Style saved = *style;
    if (apply_prop("align-items", v, style, parent, source, scope)) {
      style->align_self = style->align == ALIGN_START ? ALIGN_SELF_START : style->align;
      style->align = saved.align;
      style->flags = saved.flags;
      return 1;
    }
    *style = saved;
    goto bad;
  } else if (strcasecmp(p, "order") == 0) {
    char *end;
    long n = strtol(v, &end, 10);
    if (*end || !isfinite((double)n) || n < -32768 || n > 32767) {
      goto bad;
    }
    style->order = (short)n;
  } else if (strcasecmp(p, "gap") == 0 || strcasecmp(p, "row-gap") == 0 ||
             strcasecmp(p, "column-gap") == 0) {
    int modes[2], vals[2];
    int sides = strcasecmp(p, "gap") == 0 ? 2 : 1;
    if (sides == 2) {
      char buf[512];
      CssToken tokens[3];
      snprintf(buf, sizeof buf, "%s", v);
      int count = split_value_tokens(buf, tokens, 3);
      if (count > 2) {
        goto bad;
      }
      for (int i = 0; i < count; i++) {
        char token[128];
        if (!token_text(&tokens[i], token, sizeof token) ||
            !parse_length(token, &modes[i], &vals[i], 1, 1)) {
          goto bad;
        }
      }
      if (count == 1) {
        modes[1] = modes[0];
        vals[1] = vals[0];
      }
    } else {
      if (!parse_length(v, &modes[0], &vals[0], 1, 1)) {
        goto bad;
      }
      modes[1] = modes[0];
      vals[1] = vals[0];
    }
    /* Only pixel gaps resolve in this engine's layout; percentages stay
     * unsupported and drop the declaration. */
    for (int i = 0; i < 2; i++) {
      if (modes[i] != STYLE_PX) {
        goto bad;
      }
    }
    if (sides == 1 && !strcasecmp(p, "row-gap")) {
      style->row_gap = (short)vals[0];
    } else if (sides == 1) {
      style->column_gap = (short)vals[0];
    } else {
      style->row_gap = (short)vals[0];
      style->column_gap = (short)vals[1];
    }
    style->gap = (short)vals[0];
    style->flags |= STYLE_GAP;
  } else if (strcasecmp(p, "min-width") == 0 || strcasecmp(p, "max-width") == 0) {
    int mode, n;
    if (!strcasecmp(v, "none") && p[1] == 'a') {
      style->flags &= ~(unsigned)STYLE_MAX_WIDTH;
      return 1;
    }
    if (!parse_length(v, &mode, &n, 0, 1) || n < 0) {
      const char *cursor = v;
      CssLexeme unit;
      css_token_next(&cursor, &unit);
      if (unit.kind != CSS_TOKEN_DIMENSION || *cursor || strcasecmp(unit.text, "ch") ||
          !isfinite(unit.number) || unit.number < 0 || unit.number > 3276) {
        goto bad;
      }
      mode = STYLE_CH;
      n = (int)(unit.number * 10 + .5);
    }
    if (p[1] == 'i') {
      style->min_width = (short)n;
      style->min_width_mode = (unsigned char)mode;
      style->flags |= STYLE_MIN_WIDTH;
    } else {
      style->max_width = (short)n;
      style->max_width_mode = (unsigned char)mode;
      style->flags |= STYLE_MAX_WIDTH;
    }
  } else if (!strcasecmp(p, "min-height") || !strcasecmp(p, "max-height")) {
    int mode, n;
    if (!parse_length(v, &mode, &n, 0, 0) || n < 0) {
      goto bad;
    }
    if (p[1] == 'i') {
      style->min_height = (short)n;
      style->flags |= STYLE_MIN_HEIGHT;
    } else {
      style->max_height = (short)n;
      style->flags |= STYLE_MAX_HEIGHT;
    }
  } else if (!strcasecmp(p, "box-shadow")) {
    if (!css_shadows(v, &style->shadows, style, parent)) {
      goto bad;
    }
    style->flags |= STYLE_SHADOW;
  } else if (!strcasecmp(p, "accent-color")) {
    u32 color;
    unsigned alpha;
    /* Accent colors render as opaque RGB; alpha-carrying values are not
     * supported and their declaration is dropped. */
    if (!css_color(v, style, parent, &color, &alpha) || alpha != 255) {
      goto bad;
    }
    style->accent = color;
    style->flags |= STYLE_ACCENT;
  } else if (!strcasecmp(p, "overflow") || !strcasecmp(p, "overflow-x") ||
             !strcasecmp(p, "overflow-y")) {
    if (!overflow_parse(style, p, v)) {
      goto bad;
    }
  } else if (!strcasecmp(p, "transform")) {
    if (!transform_parse(style, v)) {
      goto bad;
    }
  } else if (!strcasecmp(p, "transform-box")) {
    int box = geometry_box(v);
    if (box < 0 || box == CSS_BOX_PADDING || box == CSS_BOX_MARGIN) {
      goto bad;
    }
    style->transform_box = box;
  } else if (!strcasecmp(p, "transform-origin")) {
    if (!transform_origin_parse(style, v)) {
      goto bad;
    }
  } else if (!strcasecmp(p, "clip")) {
    return clip_rect_parse(style, v);
  } else if (!strcasecmp(p, "clip-path")) {
    if (!clip_path_parse(style, v, &image_context)) {
      goto bad;
    }
  } else if (!strcasecmp(p, "pointer-events")) {
    if (!strcasecmp(v, "auto") || !strcasecmp(v, "initial")) {
      style->pointer_events = 0;
    } else if (!strcasecmp(v, "none")) {
      style->pointer_events = 1;
    } else if (!strcasecmp(v, "inherit") || !strcasecmp(v, "unset")) {
      style->pointer_events = 2;
    } else {
      goto bad;
    }
  } else if (!strcasecmp(p, "scrollbar-width")) {
    style->no_scrollbar = !strcasecmp(v, "none");
  } else if (!strcasecmp(p, "unicode-bidi")) {
    static const char *const names[] = {
        "normal", "embed", "isolate", "bidi-override", "isolate-override", "plaintext"};
    int value = 0;
    while (value < 6 && strcasecmp(v, names[value])) {
      value++;
    }
    if (value == 6) {
      goto bad;
    }
    style->unicode_bidi = (unsigned char)value;
  } else if (!strcasecmp(p, "text-align") && !strcasecmp(v, "match-parent")) {
    inherit_property(p, style, parent);
    if (style->text_align == TEXT_ALIGN_START || style->text_align == TEXT_ALIGN_END) {
      const int side =
          text_align_side(style->text_align, parent ? parent->text_direction : 0);
      style->text_align = side ? TEXT_ALIGN_RIGHT : TEXT_ALIGN_LEFT;
    }
    style->flags |= STYLE_TEXT_ALIGN;
  } else if (!strcasecmp(p, "user-select")) {
    static const char *const names[] = {"none", "text", "all", "contain", "auto"};
    int value = 0;
    while (value <= USER_SELECT_INHERIT && strcasecmp(v, names[value])) {
      value++;
    }
    if (value > USER_SELECT_INHERIT) {
      goto bad;
    }
    style->user_select = (unsigned char)value;
  } else if (!strcasecmp(p, "touch-action")) {
    if (wide_keyword(v)) {
      style->touch_action =
          parent && !strcasecmp(v, "inherit") ? parent->touch_action : TOUCH_AUTO;
    } else if (!strcasecmp(v, "auto") || !strcasecmp(v, "none") ||
               !strcasecmp(v, "manipulation")) {
      style->touch_action = !strcasecmp(v, "auto")   ? TOUCH_AUTO
                            : !strcasecmp(v, "none") ? TOUCH_NONE
                                                     : TOUCH_MANIPULATION;
    } else {
      char parts[3][512];
      int count = css_value_parts(v, parts, 3, 0), mask = 0;
      if (count < 1) {
        goto bad;
      }
      for (int i = 0; i < count; ++i) {
        const char *part = parts[i];
        int x = TOUCH_LEFT | TOUCH_RIGHT, y = TOUCH_UP | TOUCH_DOWN;
        int bit = !strcasecmp(part, "pan-x")        ? x
                  : !strcasecmp(part, "pan-left")   ? TOUCH_LEFT
                  : !strcasecmp(part, "pan-right")  ? TOUCH_RIGHT
                  : !strcasecmp(part, "pan-y")      ? y
                  : !strcasecmp(part, "pan-up")     ? TOUCH_UP
                  : !strcasecmp(part, "pan-down")   ? TOUCH_DOWN
                  : !strcasecmp(part, "pinch-zoom") ? TOUCH_ZOOM
                                                    : 0;
        if (!bit || (mask & ((bit & x) ? x : (bit & y) ? y : TOUCH_ZOOM))) {
          goto bad;
        }
        mask |= bit;
      }
      style->touch_action = (unsigned char)mask;
    }
  } else if (strcasecmp(p, "cursor") == 0) {
    if (!strcmp(v, "auto") || !strcmp(v, "default")) {
      style->cursor = CURSOR_AUTO;
    } else if (!strcmp(v, "pointer")) {
      style->cursor = CURSOR_POINTER;
    } else if (!strcmp(v, "text")) {
      style->cursor = CURSOR_TEXT;
    } else if (!strcmp(v, "col-resize") || !strcmp(v, "ew-resize")) {
      style->cursor = CURSOR_COL_RESIZE;
    } else if (!strcmp(v, "none")) {
      style->cursor = CURSOR_NONE;
    } else if (!strcmp(v, "not-allowed")) {
      style->cursor = CURSOR_NOT_ALLOWED;
    } else {
      goto bad;
    }
    style->flags |= STYLE_CURSOR;
  } else if (strcasecmp(p, "flex-grow") == 0 || strcasecmp(p, "flex-shrink") == 0) {
    char *end;
    float n = ascii_strtof(v, &end);
    while (isspace((unsigned char)*end)) {
      end++;
    }
    if (end == v || *end || !isfinite(n) || n < 0) {
      goto bad;
    }
    if (p[5] == 'g') {
      style->grow = n;
      style->flags |= STYLE_GROW;
    } else {
      style->shrink = n;
      style->flags |= STYLE_SHRINK;
    }
  } else if (strcasecmp(p, "flex-basis") == 0) {
    int mode, n;
    if (!flex_basis(v, &mode, &n)) {
      goto bad;
    }
    style->basis_mode = (unsigned char)mode;
    style->basis = (short)n;
  } else if (strcasecmp(p, "flex") == 0) {
    if (!parse_flex(style, v)) {
      goto bad;
    }
  } else if (strcasecmp(p, "outline-offset") == 0) {
    int mode, n;
    if (!parse_length(v, &mode, &n, 0, 0) || mode != STYLE_PX) {
      goto bad;
    }
    style->outline_offset = (short)n;
    style->flags |= STYLE_OUTLINE_OFFSET;
  } else if (strcasecmp(p, "outline") == 0) {
    if (!strcmp(v, "none")) {
      style->outline = 0;
      style->flags |= STYLE_OUTLINE;
      return 1;
    }
    char value[512];
    snprintf(value, sizeof value, "%s", v);
    CssToken tokens[16];
    int count = split_value_tokens(value, tokens, 16);
    int width = -1;
    u32 color = 0;
    int has_color = 0;
    for (int i = 0; i < count; i++) {
      char part[128];
      int mode, n;
      if (!token_text(&tokens[i], part, sizeof part)) {
        goto bad;
      }
      if (token_is(&tokens[i], "solid")) {
        continue;
      }
      if (parse_length(part, &mode, &n, 0, 0) && mode == STYLE_PX && n >= 0 &&
          n <= 255) {
        width = n;
      } else {
        unsigned alpha;
        if (!css_color(part, style, parent, &color, &alpha) || alpha != 255) {
          goto bad;
        }
        has_color = 1;
      }
    }
    if (width < 0 || !has_color) {
      goto bad;
    }
    style->outline = (short)width;
    style->outline_color = color;
    style->flags |= STYLE_OUTLINE;
  } else if (strcasecmp(p, "appearance") == 0) {
    if (!strcasecmp(v, "auto")) {
      style->native_appearance = STYLE_NATIVE_AUTO;
    } else if (!strcasecmp(v, "none")) {
      style->native_appearance = STYLE_NATIVE_NONE;
    } else if (!strcmp(v, "-ziran-primary-button")) {
      style->native_appearance = STYLE_NATIVE_PRIMARY;
    } else if (!strcmp(v, "-ziran-flat-button")) {
      style->native_appearance = STYLE_NATIVE_FLAT;
    } else if (!strcmp(v, "-ziran-danger-button")) {
      style->native_appearance = STYLE_NATIVE_DANGER;
    } else if (!strcmp(v, "-ziran-switch")) {
      style->native_appearance = STYLE_NATIVE_SWITCH;
    } else {
      goto bad;
    }
  } else if (strcasecmp(p, "border-radius") == 0) {
    int mode, n;
    if (!parse_length(v, &mode, &n, 0, 0) || mode != STYLE_PX || n < 0 || n > 255) {
      goto bad;
    }
    style->radius = (unsigned char)n;
    style->flags |= STYLE_RADIUS;
  } else if (strcasecmp(p, "border-width") == 0) {
    int mode, n;
    if (!parse_length(v, &mode, &n, 0, 0) || mode != STYLE_PX || n < 0 || n > 255) {
      goto bad;
    }
    style->border = (unsigned char)n;
    style->flags |= STYLE_BORDER;
    style->edge_width_set = 0;
  } else if (strcasecmp(p, "border-color") == 0) {
    u32 c;
    unsigned alpha;
    if (!css_color(v, style, parent, &c, &alpha)) {
      goto bad;
    }
    style->border_color = style_background_color(c, alpha);
    style->flags |= STYLE_BORDER_COLOR;
    style->edge_color_set = 0;
  } else if (strcasecmp(p, "border") == 0) {
    char bbuf[512];
    CssToken tokens[8];
    int n;
    if (strcasecmp(v, "none") == 0) {
      style->edge_width_set = style->edge_color_set = 0;
      style->border = 0;
      style->flags |= STYLE_BORDER;
      return 1;
    }
    snprintf(bbuf, sizeof bbuf, "%s", v);
    n = split_value_tokens(bbuf, tokens, 8);
    for (int i = 0; i < n; i++) {
      int mode, w;
      u32 c;
      unsigned alpha;
      char tok[128];
      if (!token_text(&tokens[i], tok, sizeof tok)) {
        goto bad;
      }
      if (token_is(&tokens[i], "solid")) {
        continue;
      }
      if (parse_length(tok, &mode, &w, 0, 0) && mode == STYLE_PX) {
        if (w < 0 || w > 255) {
          goto bad;
        }
        style->border = (unsigned char)w;
        style->flags |= STYLE_BORDER;
      } else if (css_color(tok, style, parent, &c, &alpha)) {
        style->border_color = style_background_color(c, alpha);
        style->flags |= STYLE_BORDER_COLOR;
      } else {
        goto bad;
      }
    }
    style->edge_width_set = style->edge_color_set = 0;
  } else if (strcasecmp(p, "box-sizing") == 0) {
    if (!strcasecmp(v, "border-box")) {
      style->box_sizing = BOX_SIZING_BORDER;
    } else if (!strcasecmp(v, "content-box")) {
      style->box_sizing = BOX_SIZING_CONTENT;
    } else {
      goto bad;
    }
  } else if (strcasecmp(p, "position") == 0) {
    if (!strcasecmp(v, "static")) {
      style->position = POSITION_STATIC;
    } else if (!strcasecmp(v, "relative")) {
      style->position = POSITION_RELATIVE;
    } else if (!strcasecmp(v, "absolute")) {
      style->position = POSITION_ABSOLUTE;
    } else if (!strcasecmp(v, "fixed")) {
      style->position = POSITION_FIXED;
    } else if (!strcasecmp(v, "sticky")) {
      style->position = POSITION_STICKY;
    } else {
      goto bad;
    }
  } else if (!strcasecmp(p, "top") || !strcasecmp(p, "right") ||
             !strcasecmp(p, "bottom") || !strcasecmp(p, "left")) {
    int side = !strcasecmp(p, "top")      ? 0
               : !strcasecmp(p, "right")  ? 1
               : !strcasecmp(p, "bottom") ? 2
                                          : 3;
    int mode, n;
    if (!parse_length(v, &mode, &n, 1, 1)) {
      goto bad;
    }
    style->inset[side] = (short)n;
    style->inset_mode[side] = (unsigned char)mode;
  } else if (!strcasecmp(p, "inset")) {
    int vals[4], modes[4];
    char buf[512];
    CssToken tokens[5];
    snprintf(buf, sizeof buf, "%s", v);
    int count = split_value_tokens(buf, tokens, 5);
    if (count < 1 || count > 4) {
      goto bad;
    }
    for (int i = 0; i < count; i++) {
      char token[128];
      if (!token_text(&tokens[i], token, sizeof token) ||
          !parse_length(token, &modes[i], &vals[i], 1, 1)) {
        goto bad;
      }
    }
    int order[4];
    if (count == 1) {
      order[0] = order[1] = order[2] = order[3] = 0;
    } else if (count == 2) {
      order[0] = order[2] = 0;
      order[1] = order[3] = 1;
    } else if (count == 3) {
      order[0] = 0;
      order[1] = order[3] = 1;
      order[2] = 2;
    } else {
      order[0] = 0;
      order[1] = 1;
      order[2] = 2;
      order[3] = 3;
    }
    for (int side = 0; side < 4; side++) {
      style->inset[side] = (short)vals[order[side]];
      style->inset_mode[side] = (unsigned char)modes[order[side]];
    }
  } else if (!strcasecmp(p, "z-index")) {
    if (!strcasecmp(v, "auto")) {
      style->z_index = 0;
      style->z_index_set = 0;
      return 1;
    }
    char *end;
    long n = strtol(v, &end, 10);
    if (*end || !isfinite((double)n) || n < -32768 || n > 32767) {
      goto bad;
    }
    style->z_index = (short)n;
    style->z_index_set = 1;
  } else if (!strcasecmp(p, "list-style") || !strcasecmp(p, "list-style-type") ||
             !strcasecmp(p, "list-style-position")) {
    static const char *types[] = {"disc",
                                  "none",
                                  "circle",
                                  "square",
                                  "decimal",
                                  "decimal-leading-zero",
                                  "lower-alpha",
                                  "upper-alpha",
                                  "lower-roman",
                                  "upper-roman",
                                  "disclosure-closed",
                                  "disclosure-open"};
    char buf[sizeof vbuf];
    CssToken tokens[4];
    snprintf(buf, sizeof buf, "%s", v);
    int count = split_value_tokens(buf, tokens, 4);
    int shorthand = !strcasecmp(p, "list-style");
    int seen_type = 0, seen_position = 0;
    if (count < 1 || count > (shorthand ? 2 : 1)) {
      goto bad;
    }
    if (shorthand) {
      style->list_type = LIST_DISC;
      style->list_position = LIST_OUTSIDE;
    }
    for (int i = 0; i < count; i++) {
      char token[64];
      if (!token_text(&tokens[i], token, sizeof token)) {
        goto bad;
      }
      if (strcasecmp(p, "list-style-type") &&
          (!strcasecmp(token, "inside") || !strcasecmp(token, "outside"))) {
        if (seen_position++) {
          goto bad;
        }
        style->list_position =
            !strcasecmp(token, "inside") ? LIST_INSIDE : LIST_OUTSIDE;
      } else {
        if (!strcasecmp(p, "list-style-position") || seen_type++) {
          goto bad;
        }
        int type = -1;
        for (size_t j = 0; j < sizeof types / sizeof *types; j++) {
          if (!strcasecmp(token, types[j])) {
            type = (int)j;
            break;
          }
        }
        if (!strcasecmp(token, "lower-latin")) {
          type = LIST_LOWER_ALPHA;
        }
        if (!strcasecmp(token, "upper-latin")) {
          type = LIST_UPPER_ALPHA;
        }
        if (type < 0) {
          goto bad;
        }
        style->list_type = (unsigned char)type;
      }
    }
  } else if (!strcasecmp(p, "text-transform")) {
    if (!strcasecmp(v, "none") || !strcasecmp(v, "initial") ||
        !strcasecmp(v, "unset")) {
      style->text_transform = TEXT_TRANSFORM_NONE;
    } else if (!strcasecmp(v, "uppercase")) {
      style->text_transform = TEXT_TRANSFORM_UPPERCASE;
    } else if (!strcasecmp(v, "lowercase")) {
      style->text_transform = TEXT_TRANSFORM_LOWERCASE;
    } else if (!strcasecmp(v, "capitalize")) {
      style->text_transform = TEXT_TRANSFORM_CAPITALIZE;
    } else {
      goto bad;
    }
  } else if (!strcasecmp(p, "visibility")) {
    if (!strcasecmp(v, "visible") || !strcasecmp(v, "initial")) {
      style->visibility = VISIBILITY_VISIBLE;
    } else if (!strcasecmp(v, "hidden")) {
      style->visibility = VISIBILITY_HIDDEN;
    } else if (!strcasecmp(v, "unset")) {
      /* visibility inherits; unset takes the parent value. */
      style->visibility = parent ? parent->visibility : VISIBILITY_VISIBLE;
    } else if (!strcasecmp(v, "inherit")) {
      style->visibility = parent ? parent->visibility : VISIBILITY_VISIBLE;
    } else {
      goto bad;
    }
  } else if (!strcasecmp(p, "color-scheme")) {
    if (!color_scheme(v, &style->color_scheme)) {
      goto bad;
    }
  } else if (!strcasecmp(p, "text-decoration")) {
    /* Supported lines: underline and line-through, with an optional color. */
    char buf[512];
    CssToken tokens[8];
    snprintf(buf, sizeof buf, "%s", v);
    int count = split_value_tokens(buf, tokens, 8);
    unsigned char decoration = 0;
    u32 color = 0;
    int has_color = 0;
    for (int i = 0; i < count; i++) {
      char token[64];
      if (!token_text(&tokens[i], token, sizeof token)) {
        goto bad;
      }
      if (!strcasecmp(token, "none") || !strcasecmp(token, "solid") ||
          !strcasecmp(token, "currentcolor")) {
        continue;
      }
      if (!strcasecmp(token, "underline")) {
        decoration |= DECORATION_UNDERLINE;
        continue;
      }
      if (!strcasecmp(token, "line-through")) {
        decoration |= DECORATION_LINE_THROUGH;
        continue;
      }
      unsigned alpha;
      if (css_color(token, style, parent, &color, &alpha) && alpha == 255) {
        has_color = 1;
        continue;
      }
      goto bad;
    }
    if (strcasecmp(v, "none") != 0 || has_color) {
      style->decoration = decoration;
      style->decoration_set = 1;
      if (has_color) {
        style->decoration_color = color;
      }
    } else {
      style->decoration = 0;
      style->decoration_set = 1;
    }
  } else if (!strcasecmp(p, "grid-template-columns") ||
             !strcasecmp(p, "grid-template-rows")) {
    const struct CssGridTracks *tracks = css_grid_intern(v, &image_context);
    if (!tracks) {
      goto bad;
    }
    if (strcasecmp(p, "grid-template-columns") == 0) {
      style->grid_columns = tracks;
    } else {
      style->grid_rows = tracks;
    }
  } else if (!strcasecmp(p, "grid-column") || !strcasecmp(p, "grid-row")) {
    /* <start> / <end>: 1-based line numbers; a plain number spans one cell. */
    char buf[sizeof vbuf];
    CssToken tokens[4];
    snprintf(buf, sizeof buf, "%s", v);
    int count = split_value_tokens(buf, tokens, 4);
    short *lines =
        strcasecmp(p, "grid-column") == 0 ? style->grid_column : style->grid_row;
    if (count == 1) {
      char token[64];
      if (!token_text(&tokens[0], token, sizeof token)) {
        goto bad;
      }
      char *end;
      long value = strtol(token, &end, 10);
      if (*end || value < 1 || value > 1000) {
        goto bad;
      }
      lines[0] = (short)value;
      lines[1] = 0;
    } else if (count == 3 && token_is(&tokens[1], "/")) {
      char start_text[64], end_text[64];
      if (!token_text(&tokens[0], start_text, sizeof start_text) ||
          !token_text(&tokens[2], end_text, sizeof end_text)) {
        goto bad;
      }
      char *end;
      long start = strtol(start_text, &end, 10);
      if (*end || start < 1 || start > 1000) {
        goto bad;
      }
      long span = 1;
      if (!strcasecmp(end_text, "span")) {
        goto bad;
      }
      long stop = strtol(end_text, &end, 10);
      if (*end || stop < start || stop > 1001) {
        goto bad;
      }
      span = stop - start;
      lines[0] = (short)start;
      lines[1] = (short)span;
    } else {
      goto bad;
    }
  } else if (!strcasecmp(p, "justify-items")) {
    if (grid_alignment(&style->justify_items, v)) {
      return 1;
    }
    goto bad;
  } else if (!strcasecmp(p, "justify-self")) {
    unsigned char value;
    if (!grid_alignment(&value, v)) {
      goto bad;
    }
    style->justify_self = value;
    return 1;
  } else if (!strcasecmp(p, "place-items")) {
    char buf[sizeof vbuf];
    CssToken tokens[4];
    snprintf(buf, sizeof buf, "%s", v);
    int count = split_value_tokens(buf, tokens, 4);
    if (count < 1 || count > 2) {
      goto bad;
    }
    char align_text[64], justify_text[64];
    if (!token_text(&tokens[0], align_text, sizeof align_text)) {
      goto bad;
    }
    if (count == 2) {
      if (!token_text(&tokens[1], justify_text, sizeof justify_text)) {
        goto bad;
      }
    } else {
      snprintf(justify_text, sizeof justify_text, "%s", align_text);
    }
    unsigned char value;
    if (!grid_alignment(&value, justify_text)) {
      goto bad;
    }
    Style saved = *style;
    if (!apply_prop("align-items", align_text, style, parent, source, scope)) {
      *style = saved;
      goto bad;
    }
    style->justify_items = value + 1;
    return 1;
  } else {
    return css_text_property(p, v, style);
  }
  return 1;
bad:
  (void)source;
  return 0;
}

int css_supports_declaration(const char *name, const char *value) {
  char text[CSS_MAX_DECLS];
  if (!name || !value || strlen(name) >= sizeof((CssDeclaration *)0)->name ||
      strlen(value) >= sizeof((CssDeclaration *)0)->value) {
    return 0;
  }
  int variable;
  if (!css_supports_value_valid(value, &variable)) {
    return 0;
  }
  snprintf(text, sizeof text, "%s:%s", name, value);
  const char *cursor = text;
  CssDeclaration declaration, extra;
  if (!css_declaration(&cursor, &declaration) || css_declaration(&cursor, &extra) ||
      strcasecmp(declaration.name, name)) {
    return 0;
  }
  if (name[0] == '-' && name[1] == '-' && name[2]) {
    return 1;
  }
  name = css_property_name(name);
  Style style = {0};
  double saved = em_base;
  em_base = 16;
  /* A syntactically valid var() is checked after substitution at computed-value
   * time. Query the property's initial value without resolving any variables. */
  if (css_property_grammar(name, variable ? "initial" : declaration.value)) {
    em_base = saved;
    return 1;
  }
  int result = apply_prop(name, variable ? "initial" : declaration.value, &style, NULL,
                          "supports", NULL);
  em_base = saved;
  return result;
}

/* Evaluate an ordinary declaration while its element's variable scope is
 * current. Retain the substituted tokens for style queries, including values
 * with no field in the layout Style structure. */
int css_specified_value(const char *name, const char *value, char out[512]) {
  char expanded[512];
  if (!resolve_vars(value, expanded, sizeof expanded, 0)) {
    return 0;
  }
  const char *text = first_valid(name, trim(expanded));
  if (!text || !css_supports_declaration(name, text)) {
    return 0;
  }
  strcpy(out, text);
  return 1;
}

/* Resolve the list's final font size first so em lengths resolve the way a
 * browser computes them, independent of declaration order. Important
 * declarations win, then source order. */
static void prepare_em_base(const CssProperty *decls, const Style *style,
                            const Style *parent) {
  double reference = css_font_reference(style, parent), selected = reference;
  const CssProperty *decls_size = decls;
  int chosen = 0, chosen_important = 0;
  CssNumericContext ctx = {reference, root_font, css_viewport_extent(0),
                           css_viewport_extent(1), 0};
  if (settled_em) {
    decls_size = NULL;
    selected = settled_em;
  }
  for (const CssProperty *scan = decls_size; scan; scan = scan->next) {
    if ((strcasecmp(scan->name, "font-size") && strcasecmp(scan->name, "font")) ||
        (chosen && chosen_important > scan->important)) {
      continue;
    }
    Style font = *style;
    if (css_font_declaration(scan->name, scan->value, &font, parent, &ctx, 1) > 0) {
      selected = font.size;
      chosen = 1;
      chosen_important = scan->important;
    }
  }
  em_base = selected;
  lh_base = (style->flags & STYLE_LINE_HEIGHT) && style->line_height >= 0
                ? style->line_height * (style->line_height_relative ? selected : 1)
                : 1.2 * selected;
  int lh_important = 0, lh_chosen = 0;
  for (const CssProperty *scan = decls; scan; scan = scan->next) {
    if (strcasecmp(scan->name, "line-height") ||
        (lh_chosen && lh_important > scan->important)) {
      continue;
    }
    char *unit;
    double number = ascii_strtod(scan->value, &unit);
    while (*unit == ' ') {
      unit++;
    }
    if (!strcasecmp(scan->value, "normal")) {
      lh_base = 1.2 * selected;
    } else if (unit == scan->value) {
      continue;
    } else if (!*unit) {
      lh_base = number * selected;
    } else if (!strcasecmp(unit, "px")) {
      lh_base = number;
    } else if (!strcasecmp(unit, "em")) {
      lh_base = number * selected;
    } else if (!strcmp(unit, "%")) {
      lh_base = number * selected / 100;
    } else {
      continue;
    }
    lh_chosen = 1;
    lh_important = scan->important;
  }
}

void css_writing_declarations(const CssProperty *text, Style *style,
                              const Style *parent, int important) {
  for (const CssProperty *declaration = text; declaration;
       declaration = declaration->next) {
    if (declaration->important != important ||
        (strcasecmp(declaration->name, "all") &&
         strcasecmp(declaration->name, "writing-mode") &&
         strcasecmp(declaration->name, "direction"))) {
      continue;
    }
    char value[512];
    if (!resolve_vars(declaration->value, value, sizeof value, 0)) {
      continue;
    }
    if (!strcasecmp(declaration->name, "all")) {
      if (wide_keyword(trim(value))) {
        style->writing_mode =
            parent && strcasecmp(trim(value), "initial") ? parent->writing_mode : 0;
      }
    } else {
      css_writing_value(declaration->name, trim(value), parent, style);
    }
  }
}

void css_color_declarations(const CssProperty *text, Style *style, const Style *parent,
                            int important) {
  for (const CssProperty *declaration = text; declaration;
       declaration = declaration->next) {
    if (declaration->important == important && !strcasecmp(declaration->name, "all")) {
      char value[512];
      if (resolve_vars(declaration->value, value, sizeof value, 0) &&
          wide_keyword(trim(value))) {
        inherit_property("color", style,
                         !strcasecmp(trim(value), "initial") ? NULL : parent);
      }
    } else if (declaration->important == important &&
               !strcasecmp(declaration->name, "color")) {
      Style before = *style;
      if (!apply_prop(declaration->name, declaration->value, style, parent, "color",
                      NULL)) {
        *style = before;
      }
    }
  }
}

void css_font_size_declarations(const CssProperty *decls, Style *font,
                                const Style *parent, int important) {
  for (const CssProperty *decl = decls; decl; decl = decl->next) {
    if (decl->important != important ||
        (strcasecmp(decl->name, "font-size") && strcasecmp(decl->name, "font") &&
         strcasecmp(decl->name, "font-family") && strcasecmp(decl->name, "all"))) {
      continue;
    }
    Style before = *font;
    if (!apply_prop(decl->name, decl->value, font, parent, "font", NULL)) {
      *font = before;
    }
  }
}

void css_declarations(const CssProperty *decls, Style *style, const Style *parent,
                      const char *source, int important, const char *scope) {
  prepare_em_base(decls, style, parent);
  for (const CssProperty *decl = decls; decl; decl = decl->next) {
    if (decl->important != important) {
      continue;
    }
    Style before = *style;
    Style candidate = *style;
    Style *target = !strcasecmp(decl->name, "color") ? &candidate : style;
    if (!apply_prop(decl->name, decl->value, target, parent, source, scope)) {
      *style = before;
    } else if (important) {
      style->animation_important |= css_motion_properties(decl->name);
    }
  }
  /* A legacy box that clamps its lines is a block, as in browsers. */
  if (style->old_box &&
      (style->display == STYLE_DISPLAY_FLEX || style->display == STYLE_DISPLAY_BLOCK)) {
    style->display = style->old_vertical && style->line_clamp ? STYLE_DISPLAY_BLOCK
                                                              : STYLE_DISPLAY_FLEX;
  }
}

uint64_t css_keyframe_declarations(const CssProperty *text, Style *style,
                                   const Style *parent, const char *scope) {
  uint64_t mask = 0;
  prepare_em_base(text, style, parent);
  for (const CssProperty *decl = text; decl; decl = decl->next) {
    if (decl->important) {
      continue;
    }
    uint64_t properties = css_motion_properties(decl->name);
    if (!properties && strcasecmp(decl->name, "animation-timing-function")) {
      continue;
    }
    Style before = *style;
    if (apply_prop(decl->name, decl->value, style, parent, "keyframes", scope)) {
      mask |= properties;
    } else {
      *style = before;
    }
  }
  return mask;
}
