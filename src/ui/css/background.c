#include "background.h"
#include <math.h>
#include <strings.h>
#include <string.h>
#include <stdio.h>

static int equal(const char *a, const char *b) {
  return !strcasecmp(a, b);
}

static int box(const char *s) {
  return equal(s, "border-box")    ? 0
         : equal(s, "padding-box") ? 1
         : equal(s, "content-box") ? 2
                                   : -1;
}

static int repeat(const char *s) {
  return equal(s, "repeat")      ? 0
         : equal(s, "no-repeat") ? 1
         : equal(s, "round")     ? 2
         : equal(s, "space")     ? 3
                                 : -1;
}

static int length(const char *s, const CssNumericContext *ctx, float *v, int *pc) {
  CssNumeric n;
  if (!css_numeric_read(s, ctx, &n) || fabs(n.value) > 32767 ||
      !(n.unit == CSS_NUM_PX || n.unit == CSS_NUM_PERCENT ||
        (n.unit == CSS_NUM_NUMBER && n.value == 0))) {
    return 0;
  }
  *v = (float)n.value;
  *pc = n.unit == CSS_NUM_PERCENT;
  return 1;
}

/* Logical declarations are resolved using the final writing mode pre-pass. */
static int axis(const Style *s, const char *suffix, int *reverse) {
  *reverse = 0;
  if (equal(suffix, "x")) {
    return 0;
  }
  if (equal(suffix, "y")) {
    return 1;
  }
  if (equal(suffix, "inline")) {
    *reverse = s->text_direction != (s->writing_mode == 4);
    return s->writing_mode ? 1 : 0;
  }
  if (equal(suffix, "block")) {
    *reverse = s->writing_mode == 1 || s->writing_mode == 3;
    return s->writing_mode ? 0 : 1;
  }
  return -1;
}

static int position_axis(const char *text, int a, int reverse, int logical,
                         const CssNumericContext *ctx, CssBackground *b) {
  char t[3][512];
  int n = css_value_parts(text, t, 3, 0), pc = 0, end = reverse, start = 0;
  float v = 0;
  if (n < 1 || n > 2) {
    return 0;
  }
  if (equal(t[0], "center")) {
    if (n != 1) {
      return 0;
    }
    v = 50;
    pc = 1;
    end = 0;
  } else {
    if (equal(t[0], logical ? "start"
                    : a     ? "top"
                            : "left") ||
        equal(t[0], a ? "y-start" : "x-start")) {
      start = 1;
    } else if (equal(t[0], logical ? "end"
                           : a     ? "bottom"
                                   : "right") ||
               equal(t[0], a ? "y-end" : "x-end")) {
      start = 1;
      end = !reverse;
    }
    if (start) {
      if (n == 2 && !length(t[1], ctx, &v, &pc)) {
        return 0;
      }
    } else if (n != 1 || !length(t[0], ctx, &v, &pc)) {
      return 0;
    }
  }
  unsigned bit = 1u << a;
  b->position[a] = v;
  b->percent = (b->percent & ~bit) | (pc ? bit : 0);
  b->from_end = (b->from_end & ~bit) | (end ? bit : 0);
  b->set |= bit;
  return 1;
}

static int position(const char *text, const CssNumericContext *ctx, CssBackground *b) {
  CssNumeric p[2];
  unsigned char end[2];
  if (!css_position_read(text, ctx, p, end)) {
    return 0;
  }
  for (int a = 0; a < 2; a++) {
    b->position[a] = (float)p[a].value;
    unsigned bit = 1u << a;
    b->percent = (b->percent & ~bit) | (p[a].unit == CSS_NUM_PERCENT ? bit : 0);
    b->from_end = (b->from_end & ~bit) | (end[a] ? bit : 0);
  }
  b->set |= 3;
  return 1;
}

static int size(const char *text, const CssNumericContext *ctx, CssBackground *b) {
  char t[3][512];
  int n = css_value_parts(text, t, 3, 0);
  if (n < 1 || n > 2) {
    return 0;
  }
  b->size_set = b->size_percent = 0;
  if (n == 1 && (equal(t[0], "cover") || equal(t[0], "contain"))) {
    b->set |= 16;
    return 1;
  }
  for (int a = 0; a < n; a++) {
    if (equal(t[a], "auto")) {
      continue;
    }
    int pc;
    float v;
    if (!length(t[a], ctx, &v, &pc) || v < 0) {
      return 0;
    }
    b->size[a] = v;
    b->size_set |= 1u << a;
    if (pc) {
      b->size_percent |= 1u << a;
    }
  }
  b->set |= 16;
  return 1;
}

static int repeats(const char *text, CssBackground *b) {
  char t[3][512];
  int n = css_value_parts(text, t, 3, 0);
  if (n < 1 || n > 2) {
    return 0;
  }
  if (n == 1 && (equal(t[0], "repeat-x") || equal(t[0], "repeat-y"))) {
    b->repeat[0] = equal(t[0], "repeat-y");
    b->repeat[1] = equal(t[0], "repeat-x");
  } else {
    int x = repeat(t[0]), y = n == 1 ? x : repeat(t[1]);
    if (x < 0 || y < 0) {
      return 0;
    }
    b->repeat[0] = x;
    b->repeat[1] = y;
  }
  b->set |= 12;
  return 1;
}

static int shorthand(const char *text, Style *s, const Style *parent,
                     const CssNumericContext *ctx, int dry) {
  char t[20][512];
  int n = css_value_parts(text, t, 20, 1);
  if (n < 1) {
    return 0;
  }
  Style next = *s;
  next.background_css = (CssBackground){0};
  next.background_gradient = NULL;
  next.background_image = NULL;
  next.bg = STYLE_TRANSPARENT;
  next.flags |= STYLE_BG;
  int image = 0, color = 0, rep = 0, attach = 0, boxes = 0, pos = 0, slash = 0;
  for (int i = 0; i < n; i++) {
    int q = box(t[i]);
    unsigned rgb, alpha;
    if (q >= 0) {
      if (boxes == 2) {
        return 0;
      }
      if (boxes++ == 0) {
        next.background_css.origin = q;
      }
      next.background_css.clip = q;
      next.background_css.set |= 96;
    } else if (equal(t[i], "scroll")) {
      if (attach++) {
        return 0;
      }
      next.background_css.set |= 128;
    } else if (repeat(t[i]) >= 0 || equal(t[i], "repeat-x") ||
               equal(t[i], "repeat-y")) {
      if (rep++) {
        return 0;
      }
      char v[1024];
      snprintf(v, sizeof v, "%s", t[i]);
      if (i + 1 < n && repeat(t[i]) >= 0 && repeat(t[i + 1]) >= 0) {
        snprintf(v, sizeof v, "%s %s", t[i], t[i + 1]);
        i++;
      }
      if (!repeats(v, &next.background_css)) {
        return 0;
      }
    } else if (!strcmp(t[i], "/")) {
      if (!pos || slash++ || i + 1 == n) {
        return 0;
      }
      char v[1024];
      snprintf(v, sizeof v, "%s", t[++i]);
      if (i + 1 < n) {
        float f;
        int pc;
        if (equal(t[i + 1], "auto") || length(t[i + 1], ctx, &f, &pc)) {
          size_t k = strlen(v);
          snprintf(v + k, sizeof v - k, " %s", t[++i]);
        }
      }
      if (!size(v, ctx, &next.background_css)) {
        return 0;
      }
    } else if (equal(t[i], "none") || strstr(t[i], "gradient(") ||
               !strncasecmp(t[i], "url(", 4)) {
      if (image++ || css_gradient_declaration("background-image", t[i], &next, parent,
                                              ctx, dry) != 1) {
        return 0;
      }
    } else if (css_color(t[i], &next, parent, &rgb, &alpha)) {
      if (color++) {
        return 0;
      }
      next.bg = style_background_color(rgb, alpha);
    } else {
      if (pos++) {
        return 0;
      }
      char v[2048];
      snprintf(v, sizeof v, "%s", t[i]);
      while (i + 1 < n && strcmp(t[i + 1], "/")) {
        float f;
        int pc;
        const char *q = t[i + 1];
        if (!(equal(q, "left") || equal(q, "right") || equal(q, "top") ||
              equal(q, "bottom") || equal(q, "center") || length(q, ctx, &f, &pc))) {
          break;
        }
        size_t k = strlen(v);
        if (k + strlen(q) + 2 > sizeof v) {
          return 0;
        }
        snprintf(v + k, sizeof v - k, " %s", t[++i]);
      }
      if (!position(v, ctx, &next.background_css)) {
        return 0;
      }
    }
  }
  *s = next;
  return 1;
}

int css_background_declaration(const char *p, const char *text, Style *s,
                               const Style *parent, const CssNumericContext *ctx,
                               int dry) {
  int whole = equal(p, "background"), a = -1, pa = -1, reverse = 0, logical = 0;
  unsigned mask = 0;
  int kind = 0;
  if (whole) {
    mask = 255;
  } else if (equal(p, "background-position")) {
    mask = 3;
    kind = 1;
  } else if (!strncasecmp(p, "background-position-", 20)) {
    a = axis(s, p + 20, &reverse);
    logical = equal(p + 20, "block") || equal(p + 20, "inline");
    if (a < 0) {
      return 0;
    }
    pa = parent ? axis(parent, p + 20, &kind) : a;
    mask = 1u << a;
    kind = 2;
  } else if (equal(p, "background-repeat")) {
    mask = 12;
    kind = 3;
  } else if (!strncasecmp(p, "background-repeat-", 18)) {
    a = axis(s, p + 18, &reverse);
    if (a < 0) {
      return 0;
    }
    pa = parent ? axis(parent, p + 18, &kind) : a;
    mask = 4u << a;
    kind = 4;
  } else if (equal(p, "background-size")) {
    mask = 16;
    kind = 5;
  } else if (equal(p, "background-origin")) {
    mask = 32;
    kind = 6;
  } else if (equal(p, "background-clip")) {
    mask = 64;
    kind = 7;
  } else if (equal(p, "background-attachment")) {
    mask = 128;
    kind = 8;
  } else {
    return 0;
  }
  Style next = *s;
  CssBackground *b = &next.background_css;
  int inherit = equal(text, "inherit"),
      reset = equal(text, "initial") || equal(text, "unset") || equal(text, "revert") ||
              equal(text, "revert-layer");
  if (inherit || reset) {
    CssBackground from =
        inherit && parent ? parent->background_css : (CssBackground){0};
    for (int i = 0; i < 2; i++) {
      int j = a == i && pa >= 0 ? pa : i;
      unsigned bit = 1u << i, pbit = 1u << j;
      if (mask & bit) {
        b->position[i] = from.position[j];
        b->percent = (b->percent & ~bit) | ((from.percent & pbit) ? bit : 0);
        b->from_end = (b->from_end & ~bit) | ((from.from_end & pbit) ? bit : 0);
      }
      if (mask & (bit << 2)) {
        b->repeat[i] = from.repeat[j];
      }
    }
    if (mask & 16) {
      memcpy(b->size, from.size, sizeof b->size);
      b->size_set = from.size_set;
      b->size_percent = from.size_percent;
    }
    if (mask & 32) {
      b->origin = (from.set & 32) ? from.origin : 1;
    }
    if (mask & 64) {
      b->clip = from.clip;
    }
    b->set |= mask;
    if (whole) {
      next.background_gradient = inherit && parent ? parent->background_gradient : NULL;
      next.background_image = inherit && parent ? parent->background_image : NULL;
      next.bg = inherit && parent && (parent->flags & STYLE_BG) ? parent->bg
                                                                : STYLE_TRANSPARENT;
      next.flags |= STYLE_BG;
    }
  } else if (whole) {
    if (!shorthand(text, &next, parent, ctx, dry)) {
      return -1;
    }
  } else if (kind == 1) {
    if (!position(text, ctx, b)) {
      return -1;
    }
  } else if (kind == 2) {
    if (!position_axis(text, a, reverse, logical, ctx, b)) {
      return -1;
    }
  } else if (kind == 3) {
    if (!repeats(text, b)) {
      return -1;
    }
  } else if (kind == 4) {
    int v = repeat(text);
    if (v < 0) {
      return -1;
    }
    b->repeat[a] = v;
    b->set |= mask;
  } else if (kind == 5) {
    if (!size(text, ctx, b)) {
      return -1;
    }
  } else if (kind == 6 || kind == 7) {
    int v = box(text);
    if (v < 0) {
      return -1;
    }
    if (kind == 6) {
      b->origin = v;
    } else {
      b->clip = v;
    }
    b->set |= mask;
  } else {
    if (!equal(text, "scroll")) {
      return -1;
    }
    b->set |= mask;
  }
  *s = next;
  return 1;
}

static void insets(int box, const Style *s, const float border[4], float out[4]) {
  for (int i = 0; i < 4; i++) {
    out[i] = box ? border[i] + (box == 2 ? s->padding[i] : 0) : 0;
  }
}

void css_background_prepare(const Style *s, int w, int h, const float border[4],
                            CssBackgroundPaint *out) {
  memset(out, 0, sizeof *out);
  const CssBackground *b = &s->background_css;
  float inset[4];
  insets((b->set & 32) ? b->origin : 1, s, border, inset);
  insets(b->clip, s, border, out->clip);
  out->origin[0] = inset[3];
  out->origin[1] = inset[0];
  out->area[0] = fmaxf(0, w - inset[1] - inset[3]);
  out->area[1] = fmaxf(0, h - inset[0] - inset[2]);
  for (int a = 0; a < 2; a++) {
    unsigned bit = 1u << a;
    float area = out->area[a];
    float v = (b->size_set & bit)
                  ? b->size[a] * ((b->size_percent & bit) ? area / 100 : 1)
                  : area;
    if (v > 0 && b->repeat[a] == 2) {
      v = area / fmaxf(1, roundf(area / v));
    }
    out->size[a] = v;
    out->repeat[a] = b->repeat[a];
    float spare = area - v,
          offset = b->position[a] * ((b->percent & bit) ? spare / 100 : 1);
    out->offset[a] = (b->from_end & bit) ? spare - offset : offset;
  }
}

/* Where the pixel AT lands in the image along axis A, or -1 where none is painted. */
static double image_point(const CssBackgroundPaint *b, int a, double at) {
  double v = b->size[a];
  if (!(v > 0)) {
    return -1;
  }
  double q = at - b->origin[a] - b->offset[a];
  if (b->repeat[a] == 1 || (b->repeat[a] == 3 && floor(b->area[a] / v) < 2)) {
    return q >= 0 && q < v ? q : -1;
  }
  double period = v;
  if (b->repeat[a] == 3) {
    double n = floor(b->area[a] / v);
    period = v + (b->area[a] - n * v) / (n - 1);
    q = at - b->origin[a];
  }
  q = fmod(q, period);
  if (q < 0) {
    q += period;
  }
  return q < v ? q : -1;
}

uint32_t css_background_sample(const CssBackgroundPaint *b, const CssGradientPaint *g,
                               double x, double y) {
  x = image_point(b, 0, x);
  y = image_point(b, 1, y);
  return x < 0 || y < 0 ? 0 : css_gradient_sample(g, x, y);
}

void css_background_row(const CssBackgroundPaint *b, const CssGradientPaint *g,
                        double x, double y, unsigned count, uint32_t *pixels) {
  if (!count) {
    return;
  }
  double left = image_point(b, 0, x), right = image_point(b, 0, x + count - 1);
  double at = image_point(b, 1, y);
  /* No copy of the image ends in this row, so its colors follow one another. */
  if (at >= 0 && left >= 0 && fabs(right - left - (count - 1)) < 1e-3) {
    css_gradient_row(g, left, at, count, pixels);
    return;
  }
  for (unsigned i = 0; i < count; i++) {
    pixels[i] = css_background_sample(b, g, x + i, y);
  }
}
