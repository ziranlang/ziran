#include "motion.h"
#include <limits.h>
#include <math.h>
#include <strings.h>
#include <string.h>

typedef enum {
  ALPHA_COLOR,
  COLOR,
  BYTE,
  SHORT,
  SIZE,
  NUMBER,
  FONT_SIZE,
  OPACITY
} PropertyKind;

typedef struct {
  const char *name;
  size_t offset, mode;
  unsigned flag;
  PropertyKind kind;
} Property;

#define FIELD(name, member, flag, kind)                                                \
  {name, offsetof(Style, member), sizeof(Style), flag, kind}
#define DIMENSION(name, member, mode, flag, kind)                                      \
  {name, offsetof(Style, member), offsetof(Style, mode), flag, kind}

static const Property properties[] = {
    FIELD("background-color", bg, STYLE_BG, ALPHA_COLOR),
    FIELD("color", color, STYLE_COLOR, ALPHA_COLOR),
    FIELD("border-color", border_color, STYLE_BORDER_COLOR, ALPHA_COLOR),
    FIELD("outline-color", outline_color, STYLE_OUTLINE, ALPHA_COLOR),
    FIELD("accent-color", accent, STYLE_ACCENT, COLOR),
    DIMENSION("width", width, width_mode, STYLE_WIDTH, SIZE),
    DIMENSION("height", height, height_mode, STYLE_HEIGHT, SIZE),
    DIMENSION("min-width", min_width, min_width_mode, STYLE_MIN_WIDTH, SHORT),
    DIMENSION("max-width", max_width, max_width_mode, STYLE_MAX_WIDTH, SHORT),
    FIELD("min-height", min_height, STYLE_MIN_HEIGHT, SHORT),
    FIELD("max-height", max_height, STYLE_MAX_HEIGHT, SHORT),
    FIELD("margin-top", margin[0], STYLE_MARGIN, SHORT),
    FIELD("margin-right", margin[1], STYLE_MARGIN, SHORT),
    FIELD("margin-bottom", margin[2], STYLE_MARGIN, SHORT),
    FIELD("margin-left", margin[3], STYLE_MARGIN, SHORT),
    FIELD("padding-top", padding[0], STYLE_PADDING, SHORT),
    FIELD("padding-right", padding[1], STYLE_PADDING, SHORT),
    FIELD("padding-bottom", padding[2], STYLE_PADDING, SHORT),
    FIELD("padding-left", padding[3], STYLE_PADDING, SHORT),
    FIELD("gap", gap, STYLE_GAP, SHORT),
    FIELD("flex-grow", grow, STYLE_GROW, NUMBER),
    FIELD("flex-shrink", shrink, STYLE_SHRINK, NUMBER),
    FIELD("font-size", size, STYLE_SIZE, FONT_SIZE),
    FIELD("font-weight", weight, STYLE_WEIGHT, BYTE),
    DIMENSION("line-height", line_height, line_height_relative, STYLE_LINE_HEIGHT,
              NUMBER),
    FIELD("letter-spacing", letter_spacing, STYLE_LETTER_SPACING, NUMBER),
    FIELD("border-radius", radius, STYLE_RADIUS, BYTE),
    FIELD("border-width", border, STYLE_BORDER, BYTE),
    FIELD("outline-width", outline, STYLE_OUTLINE, SHORT),
    FIELD("outline-offset", outline_offset, STYLE_OUTLINE_OFFSET, SHORT),
    FIELD("opacity", opacity, 0, OPACITY),
};

_Static_assert(sizeof properties / sizeof *properties == CSS_MOTION_PROPERTIES,
               "native CSS motion property count");

#undef FIELD
#undef DIMENSION

uint64_t css_motion_properties(const char *name) {
  if (!strcasecmp(name, "all")) {
    return (UINT64_C(1) << CSS_MOTION_PROPERTIES) - 1;
  }
  if (!strcasecmp(name, "background")) {
    name = "background-color";
  }
  size_t length = strlen(name);
  int shorthand = !strcasecmp(name, "margin") || !strcasecmp(name, "padding") ||
                  !strcasecmp(name, "border") || !strcasecmp(name, "outline") ||
                  !strcasecmp(name, "flex");
  uint64_t mask = 0;
  for (unsigned i = 0; i < CSS_MOTION_PROPERTIES; i++) {
    const char *property = properties[i].name;
    if (!strcasecmp(name, property) ||
        (shorthand && !strncasecmp(name, property, length) && property[length] == '-' &&
         strcmp(property, "border-radius") && strcmp(property, "outline-offset"))) {
      mask |= UINT64_C(1) << i;
    }
  }
  return mask;
}

CssMotionValue css_motion_get(const Style *style, unsigned index) {
  const Property *p = &properties[index];
  const unsigned char *bytes = (const unsigned char *)style;
  const void *value = bytes + p->offset;
  CssMotionValue result = {.specified = !!(style->flags & p->flag)};
  if (p->mode < sizeof *style) {
    result.mode = bytes[p->mode];
  }
  switch (p->kind) {
  case ALPHA_COLOR:
  case COLOR:
    result.number = *(const unsigned long *)value;
    break;
  case BYTE:
    result.number = *(const unsigned char *)value;
    break;
  case SIZE:
    result.number = *(const int *)value;
    break;
  case SHORT:
    result.number = *(const short *)value;
    break;
  case NUMBER:
  case FONT_SIZE:
    result.number = *(const float *)value;
    break;
  case OPACITY:
    result.number = style->opacity_set ? style->opacity : 1;
    result.specified = 1;
    break;
  }
  return result;
}

void css_motion_set(Style *style, unsigned index, CssMotionValue value) {
  const Property *p = &properties[index];
  unsigned char *bytes = (unsigned char *)style;
  void *field = bytes + p->offset;
  if (value.specified) {
    style->flags |= p->flag;
  }
  if (p->mode < sizeof *style) {
    bytes[p->mode] = value.mode;
  }
  switch (p->kind) {
  case ALPHA_COLOR:
  case COLOR:
    *(unsigned long *)field = (unsigned long)value.number;
    break;
  case BYTE:
    *(unsigned char *)field =
        (unsigned char)lround(fmin(UCHAR_MAX, fmax(0, value.number)));
    break;
  case SIZE:
    *(int *)field =
        (int)lround(fmin(STYLE_SIZE_MAX, fmax(-STYLE_SIZE_MAX, value.number)));
    break;
  case SHORT:
    *(short *)field = (short)lround(fmin(SHRT_MAX, fmax(SHRT_MIN, value.number)));
    break;
  case NUMBER:
    *(float *)field = (float)value.number;
    break;
  case FONT_SIZE:
    /* In steps, so that a slow animation opens a few fonts and not one per frame. */
    *(float *)field = (float)(round(fmin(UCHAR_MAX, fmax(0, value.number)) * 8) / 8);
    break;
  case OPACITY:
    style->opacity = (float)fmin(1, fmax(0, value.number));
    style->opacity_set = 1;
    break;
  }
}

int css_motion_equal(CssMotionValue a, CssMotionValue b) {
  return a.specified == b.specified && a.mode == b.mode && a.number == b.number;
}

int css_motion_interpolable(unsigned index, CssMotionValue a, CssMotionValue b) {
  const Property *p = &properties[index];
  return a.mode == b.mode && a.specified && b.specified &&
         (p->kind != COLOR ||
          (a.number != STYLE_TRANSPARENT && b.number != STYLE_TRANSPARENT));
}

CssMotionValue css_motion_interpolate(unsigned index, CssMotionValue from,
                                      CssMotionValue to, double progress) {
  if (!css_motion_interpolable(index, from, to)) {
    return progress < 0.5 ? from : to;
  }
  PropertyKind kind = properties[index].kind;
  if (kind == COLOR || kind == ALPHA_COLOR) {
    unsigned long a = (unsigned long)from.number, b = (unsigned long)to.number;
    unsigned long color = 0;
    unsigned from_alpha = kind == ALPHA_COLOR ? style_background_alpha(a) : 255;
    unsigned to_alpha = kind == ALPHA_COLOR ? style_background_alpha(b) : 255;
    double alpha = from_alpha + ((int)to_alpha - (int)from_alpha) * progress;
    if (alpha <= 0) {
      from.number = STYLE_TRANSPARENT;
      return from;
    }
    for (unsigned bit = 0; bit < 24; bit += 8) {
      int x = ((a >> bit) & 255) * from_alpha, y = ((b >> bit) & 255) * to_alpha;
      double channel = (x + (y - x) * progress) / alpha;
      color |= (unsigned long)lround(fmin(255, fmax(0, channel))) << bit;
    }
    from.number = style_background_color(color, (unsigned)lround(fmin(255, alpha)));
  } else {
    from.number += (to.number - from.number) * progress;
  }
  return from;
}
