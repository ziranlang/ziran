#include "font.h"
#include <math.h>
#include <string.h>
#include <strings.h>
#include <stdio.h>

static int equal(const char *a, const char *b) {
  return !strcasecmp(a, b);
}

static int reserved(const char *s) {
  return equal(s, "inherit") || equal(s, "initial") || equal(s, "unset") ||
         equal(s, "revert") || equal(s, "revert-layer") || equal(s, "default");
}

static int generic(const char *s) {
  static const char *const names[] = {
      "serif", "sans-serif", "monospace",     "cursive",      "fantasy",   "system-ui",
      "math",  "ui-serif",   "ui-sans-serif", "ui-monospace", "ui-rounded"};
  for (unsigned i = 0; i < sizeof names / sizeof *names; i++) {
    if (equal(s, names[i])) {
      return 1;
    }
  }
  return 0;
}

int css_font_families(const char *text, char out[BUNDLE_MAX_FONTFAM][BUNDLE_FONTNAME]) {
  char result[BUNDLE_MAX_FONTFAM][BUNDLE_FONTNAME] = {{0}};
  const char *p = text;
  int count = 0, parts = 0, quoted = 0, gen = 0;
  for (;;) {
    CssLexeme t;
    css_token_next(&p, &t);
    if (t.kind == CSS_TOKEN_WHITESPACE) {
      continue;
    }
    if (t.truncated) {
      return 0;
    }
    if (!t.kind || t.kind == ',') {
      if (!parts) {
        return 0;
      }
      count++;
      if (!t.kind) {
        memcpy(out, result, sizeof result);
        return count;
      }
      if (count == BUNDLE_MAX_FONTFAM) {
        return 0;
      }
      parts = quoted = gen = 0;
      continue;
    }
    if (t.kind == CSS_TOKEN_STRING) {
      if (parts || !*t.text) {
        return 0;
      }
      quoted = 1;
    } else if (t.kind == CSS_TOKEN_IDENT) {
      if (quoted || reserved(t.text) || gen) {
        return 0;
      }
      if (generic(t.text)) {
        if (parts) {
          return 0;
        }
        gen = 1;
      }
    } else {
      return 0;
    }
    size_t a = strlen(result[count]), n = strlen(t.text);
    if (a + n + (parts ? 1 : 0) >= BUNDLE_FONTNAME) {
      return 0;
    }
    if (parts) {
      result[count][a++] = ' ';
    }
    memcpy(result[count] + a, t.text, n + 1);
    parts++;
  }
}

int css_font_stack_register(
    const char *text, int *count, int lengths[BUNDLE_MAX_FONTSTACKS],
    char stacks[BUNDLE_MAX_FONTSTACKS][BUNDLE_MAX_FONTFAM][BUNDLE_FONTNAME]) {
  char names[BUNDLE_MAX_FONTFAM][BUNDLE_FONTNAME];
  int n = css_font_families(text, names);
  if (!n || *count < 0 || *count > BUNDLE_MAX_FONTSTACKS) {
    return 0;
  }
  int i = 1;
  for (; i < *count; i++) {
    if (lengths[i] == n && !memcmp(stacks[i], names, sizeof names)) {
      return i;
    }
  }
  if (i == BUNDLE_MAX_FONTSTACKS) {
    return 0;
  }
  memcpy(stacks[i], names, sizeof names);
  lengths[i] = n;
  *count = i + 1;
  return i;
}

void css_font_family_apply(Style *style, const char *value) {
  css_font_family(style, value);
  style->monospace = equal(value, "monospace");
}

/* Whether a size such as 1.5em or 90% means a part of the parent's. */
static int follows_parent(const char *size) {
  size_t number = strspn(size, "+-.0123456789");
  const char *unit = size + number;
  return number && (equal(unit, "%") || equal(unit, "em") || equal(unit, "ex") ||
                    equal(unit, "ch"));
}

/* FIXED tells whether the size is independent of the parent's, as px and rem are. */
static int size_value(const char *text, const Style *parent,
                      const CssNumericContext *ctx, float *out, unsigned char *fixed) {
  static const char *const names[] = {"xx-small", "x-small", "small",    "medium",
                                      "large",    "x-large", "xx-large", "xxx-large"};
  static const int sizes[] = {9, 10, 13, 16, 18, 24, 32, 48};
  for (int i = 0; i < 8; i++) {
    if (equal(text, names[i])) {
      *out = sizes[i];
      *fixed = 0;
      return 1;
    }
  }
  double base =
             parent && (parent->flags & STYLE_SIZE) && parent->size ? parent->size : 16,
         n;
  unsigned char kept = parent ? parent->size_fixed : 0;
  if (equal(text, "larger")) {
    n = base * 1.2;
  } else if (equal(text, "smaller")) {
    n = base / 1.2;
  } else {
    CssNumeric v;
    CssNumericContext c = *ctx;
    c.em = base;
    if (!css_numeric_read(text, &c, &v)) {
      return 0;
    }
    n = v.value;
    if (v.unit == CSS_NUM_PERCENT) {
      n *= base / 100;
    } else if (v.unit != CSS_NUM_PX && v.unit != CSS_NUM_NUMBER) {
      return 0;
    }
    kept |= !follows_parent(text);
  }
  if (!isfinite(n) || n < 1 || n > 255) {
    return 0;
  }
  *out = (float)n;
  *fixed = kept;
  return 1;
}

int css_font_declaration(const char *p, const char *text, Style *s, const Style *parent,
                         const CssNumericContext *ctx, int dry) {
  int whole = equal(p, "font");
  if (!whole && !equal(p, "font-size")) {
    return 0;
  }
  if (reserved(text)) {
    if (!whole) {
      return 0;
    }
    if (equal(text, "default")) {
      return -1;
    }
    int inherits = equal(text, "inherit") || equal(text, "unset");
    Style from = inherits && parent ? *parent : (Style){0};
    s->size = (from.flags & STYLE_SIZE) ? from.size : 16;
    s->weight = (from.flags & STYLE_WEIGHT) ? from.weight : 40;
    s->italic = from.italic;
    s->font = from.font;
    s->size_fixed = from.size_fixed;
    s->monospace = from.monospace;
    s->line_height = (from.flags & STYLE_LINE_HEIGHT) ? from.line_height : -1;
    s->line_height_relative = from.line_height_relative;
    s->flags |=
        STYLE_SIZE | STYLE_WEIGHT | STYLE_ITALIC | STYLE_FONT | STYLE_LINE_HEIGHT;
    return 1;
  }
  float size;
  unsigned char fixed;
  if (!whole) {
    if (!size_value(text, parent, ctx, &size, &fixed)) {
      return -1;
    }
    s->size = size;
    s->size_fixed = fixed;
    s->flags |= STYLE_SIZE;
    return 1;
  }
  char t[24][512];
  int n = css_value_parts(text, t, 24, 1);
  if (n < 2) {
    return -1;
  }
  Style next = *s;
  next.italic = 0;
  next.weight = 40;
  next.line_height = -1;
  next.line_height_relative = 0;
  int i = 0, weight = 0, italic = 0, normal = 0;
  for (; i < n; i++) {
    CssNumeric token_number;
    int bare = css_numeric_read(t[i], ctx, &token_number) &&
               token_number.unit == CSS_NUM_NUMBER;
    if (!bare && size_value(t[i], parent, ctx, &size, &fixed)) {
      break;
    }
    if (equal(t[i], "normal")) {
      if (++normal > 4) {
        return -1;
      }
    } else if (equal(t[i], "italic") || equal(t[i], "oblique")) {
      if (italic++) {
        return -1;
      }
      next.italic = 1;
    } else {
      CssNumeric v;
      if (weight++ || (!equal(t[i], "bold") &&
                       (!css_numeric_read(t[i], ctx, &v) || v.unit != CSS_NUM_NUMBER ||
                        v.value < 100 || v.value > 900))) {
        return -1;
      }
      next.weight = equal(t[i], "bold") ? 70 : (unsigned char)lround(v.value / 10);
    }
  }
  if (i == n) {
    return -1;
  }
  next.size = size;
  next.size_fixed = fixed;
  i++;
  if (i < n && !strcmp(t[i], "/")) {
    if (++i == n) {
      return -1;
    }
    if (!equal(t[i], "normal")) {
      CssNumeric v;
      CssNumericContext c = *ctx;
      c.em = size;
      if (!css_numeric_read(t[i], &c, &v) || v.value < 0) {
        return -1;
      }
      if (v.unit == CSS_NUM_NUMBER) {
        next.line_height = v.value;
        next.line_height_relative = 1;
      } else if (v.unit == CSS_NUM_PERCENT) {
        next.line_height = v.value / 100;
        next.line_height_relative = LINE_HEIGHT_PERCENT;
      } else if (v.unit == CSS_NUM_PX && v.value <= 32767) {
        next.line_height = v.value;
      } else {
        return -1;
      }
    }
    i++;
  }
  if (i == n) {
    return -1;
  }
  char family[4096] = "";
  for (; i < n; i++) {
    size_t a = strlen(family), b = strlen(t[i]);
    if (a + b + 2 > sizeof family) {
      return -1;
    }
    snprintf(family + a, sizeof family - a, "%s%s", a ? " " : "", t[i]);
  }
  char names[BUNDLE_MAX_FONTFAM][BUNDLE_FONTNAME];
  if (!css_font_families(family, names)) {
    return -1;
  }
  if (!dry) {
    css_font_family_apply(&next, family);
  }
  next.flags |= STYLE_SIZE | STYLE_WEIGHT | STYLE_ITALIC | STYLE_LINE_HEIGHT;
  *s = next;
  return 1;
}
