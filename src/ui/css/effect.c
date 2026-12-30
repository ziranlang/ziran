#include "effect.h"
#include "border.h"
#include "supports.h"
#include "../effect.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

typedef struct FilterEntry {
  struct FilterEntry *next;
  AppFilter filter;
} FilterEntry;

static FilterEntry *filters;

/* The one filter with these steps. */
static const AppFilter *filter_kept(const AppFilter *filter) {
  for (FilterEntry *entry = filters; entry; entry = entry->next) {
    if (!memcmp(&entry->filter, filter, sizeof *filter)) {
      return &entry->filter;
    }
  }
  FilterEntry *entry = malloc(sizeof *entry);
  if (!entry) {
    return NULL;
  }
  entry->filter = *filter;
  entry->next = filters;
  filters = entry;
  return &entry->filter;
}

/* Rows that keep the part KEEP of each color and mix in the rest of WEIGHTS. */
static void mixes(float *m, double keep, const double weights[3][3],
                  const double own[3][3]) {
  for (int row = 0; row < 3; row++) {
    for (int column = 0; column < 3; column++) {
      m[row * 5 + column] = (float)(weights[row][column] + own[row][column] * keep);
    }
  }
}

static void scales(float *m, double by, double add) {
  for (int i = 0; i < 3; i++) {
    m[i * 5 + i] = (float)by;
    m[i * 5 + 4] = (float)add;
  }
}

/* The matrices of the Filter Effects specification. */
static int color_step(const char *name, double amount, AppEffect *step) {
  static const double gray[3][3] = {
      {.2126, .7152, .0722}, {.2126, .7152, .0722}, {.2126, .7152, .0722}};
  static const double ungray[3][3] = {
      {.7874, -.7152, -.0722}, {-.2126, .2848, -.0722}, {-.2126, -.7152, .9278}};
  static const double brown[3][3] = {
      {.393, .769, .189}, {.349, .686, .168}, {.272, .534, .131}};
  static const double unbrown[3][3] = {
      {.607, -.769, -.189}, {-.349, .314, -.168}, {-.272, -.534, .869}};
  float *m = step->value;
  step->kind = EFFECT_COLORS;
  m[0] = m[6] = m[12] = m[18] = 1;
  if (!strcasecmp(name, "brightness")) {
    scales(m, amount, 0);
  } else if (!strcasecmp(name, "contrast")) {
    scales(m, amount, .5 - .5 * amount);
  } else if (!strcasecmp(name, "invert")) {
    amount = fmin(amount, 1);
    scales(m, 1 - 2 * amount, amount);
  } else if (!strcasecmp(name, "opacity")) {
    m[18] = (float)fmin(amount, 1);
  } else if (!strcasecmp(name, "saturate")) {
    mixes(m, amount, gray, ungray);
  } else if (!strcasecmp(name, "grayscale")) {
    mixes(m, 1 - fmin(amount, 1), gray, ungray);
  } else if (!strcasecmp(name, "sepia")) {
    mixes(m, 1 - fmin(amount, 1), brown, unbrown);
  } else {
    return 0;
  }
  return 1;
}

static void hue_step(double degrees, AppEffect *step) {
  static const double still[3][3] = {
      {.213, .715, .072}, {.213, .715, .072}, {.213, .715, .072}};
  static const double cosine[3][3] = {
      {.787, -.715, -.072}, {-.213, .285, -.072}, {-.213, -.715, .928}};
  static const double sine[3][3] = {
      {-.213, -.715, .928}, {.143, .140, -.283}, {-.787, .715, .072}};
  double c = cos(degrees * acos(-1) / 180), s = sin(degrees * acos(-1) / 180);
  step->kind = EFFECT_COLORS;
  step->value[18] = 1;
  for (int row = 0; row < 3; row++) {
    for (int column = 0; column < 3; column++) {
      step->value[row * 5 + column] =
          (float)(still[row][column] + cosine[row][column] * c + sine[row][column] * s);
    }
  }
}

static int shadow_step(const char *text, const Style *s, const Style *parent,
                       const CssNumericContext *context, AppEffect *step) {
  char parts[4][512];
  int count = css_value_parts(text, parts, 4, 0), lengths = 0;
  unsigned rgb = 0, alpha = 255;
  unsigned long own = (s->flags & STYLE_COLOR) ? s->color : parent ? parent->color : 0;
  rgb = own & 0xffffff;
  step->kind = EFFECT_SHADOW;
  for (int i = 0; i < count; i++) {
    CssNumeric number;
    if (css_numeric_read(parts[i], context, &number)) {
      if (lengths == 3 || (lengths == 2 && number.value < 0) ||
          (number.unit != CSS_NUM_PX && number.value != 0)) {
        return 0;
      }
      step->value[lengths++] = (float)number.value;
    } else if (!css_color(parts[i], s, parent, &rgb, &alpha)) {
      return 0;
    }
  }
  for (int i = 0; i < 3; i++) {
    step->value[3 + i] = (float)(rgb >> (16 - 8 * i) & 255) / 255;
  }
  step->value[6] = (float)alpha / 255;
  return lengths >= 2;
}

static int filter_step(char *function, const Style *s, const Style *parent,
                       const CssNumericContext *context, AppEffect *step) {
  char *open = strchr(function, '('), *close = strrchr(function, ')');
  if (!open || !close) {
    return 0;
  }
  *open = *close = 0;
  const char *text = open + 1;
  text += strspn(text, " \t\r\n\f");
  if (!strcasecmp(function, "drop-shadow")) {
    return shadow_step(text, s, parent, context, step);
  }
  int turns = !strcasecmp(function, "hue-rotate"),
      blurs = !strcasecmp(function, "blur");
  CssNumeric number = {turns || blurs ? 0 : 1, CSS_NUM_NUMBER};
  if (*text && !css_numeric_read(text, context, &number)) {
    return 0;
  }
  if (turns) {
    hue_step(number.value, step);
    return number.unit == CSS_NUM_DEG || number.value == 0;
  }
  if (number.value < 0) {
    return 0;
  }
  if (blurs) {
    step->kind = EFFECT_BLUR;
    step->value[0] = (float)number.value;
    return number.unit == CSS_NUM_PX || number.value == 0;
  }
  return color_step(function,
                    number.unit == CSS_NUM_PERCENT ? number.value / 100 : number.value,
                    step);
}

/* A url() of an SVG filter has no effect here, nor has a longer list. */
static int filter_read(const char *text, const Style *s, const Style *parent,
                       const CssNumericContext *context, AppFilter *out) {
  char parts[EFFECT_STEPS][512];
  int count = css_value_parts(text, parts, EFFECT_STEPS, 0);
  memset(out, 0, sizeof *out);
  for (int i = 0; i < count; i++) {
    if (!filter_step(parts[i], s, parent, context, &out->step[i])) {
      return 0;
    }
  }
  out->count = count;
  return count > 0;
}

static int blend_mode(const char *text) {
  static const char *const names[] = {
      "normal",     "multiply",    "screen",     "overlay",    "darken",
      "lighten",    "color-dodge", "color-burn", "hard-light", "soft-light",
      "difference", "exclusion",   "hue",        "saturation", "color",
      "luminosity", "plus-lighter"};
  for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
    if (!strcasecmp(text, names[i])) {
      return (int)i;
    }
  }
  return 0;
}

int css_effect_declaration(const char *p, const char *text, Style *s,
                           const Style *parent, const CssNumericContext *context) {
  int filter = !strcasecmp(p, "filter"), blend = !strcasecmp(p, "mix-blend-mode");
  if (!filter && !blend && strcasecmp(p, "isolation")) {
    return 0;
  }
  if (!css_property_grammar(p, text)) {
    return -1;
  }
  int inherit = !strcasecmp(text, "inherit") && parent;
  if (blend) {
    s->blend = inherit ? parent->blend : (unsigned char)blend_mode(text);
  } else if (!filter) {
    s->isolated = inherit ? parent->isolated : !strcasecmp(text, "isolate");
  } else if (inherit) {
    s->filter = parent->filter;
  } else {
    AppFilter read;
    s->filter = NULL;
    if (strcasecmp(text, "none") && filter_read(text, s, parent, context, &read)) {
      s->filter = filter_kept(&read);
    }
  }
  return 1;
}
