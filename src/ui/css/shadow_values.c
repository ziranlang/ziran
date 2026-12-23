#include "shadow_values.h"
#include "internal.h"
#include <math.h>
#include <string.h>
#include <strings.h>

static int equal(const char *a, const char *b) {
  return !strcasecmp(a, b);
}

/* Commas inside color functions do not separate shadow components. */
static int list(const char *text, char out[3][512]) {
  const char *p = text, *start = text, *end = text;
  int depth = 0, n = 0;
  for (;;) {
    CssLexeme t;
    css_token_next(&p, &t);
    if (t.truncated || t.kind == CSS_TOKEN_BAD_STRING || t.kind == CSS_TOKEN_BAD_URL) {
      return 0;
    }
    if (!depth && (!t.kind || t.kind == ',')) {
      while (start < end && (*start == ' ' || *start == '\t' || *start == '\n')) {
        start++;
      }
      size_t k = end - start;
      if (!k || k >= 512 || n == 3) {
        return 0;
      }
      memcpy(out[n], start, k);
      out[n++][k] = 0;
      if (!t.kind) {
        return n;
      }
      start = end = p;
      continue;
    }
    if (t.kind == CSS_TOKEN_FUNCTION || t.kind == '(') {
      depth++;
    }
    if (t.kind == ')') {
      if (!depth) {
        return 0;
      }
      depth--;
    }
    if (!t.kind) {
      return 0;
    }
    if (t.kind != CSS_TOKEN_WHITESPACE) {
      end = p;
    }
  }
}

static void seed(Style *s) {
  CssShadowValues *v = &s->shadow_css;
  if (v->set) {
    return;
  }
  v->set = 1;
  int n = s->shadows.count;
  for (int j = 0; j < 5; j++) {
    v->count[j] = n ? n : 1;
  }
  if (!n) {
    v->none = 1;
    v->current = 1;
    return;
  }
  for (int i = 0; i < n; i++) {
    const BoxShadow *x = &s->shadows.layers[i];
    v->offset[i][0] = x->x;
    v->offset[i][1] = x->y;
    v->blur[i] = x->blur;
    v->spread[i] = x->spread;
    v->color[i] = x->color;
    v->inset |= x->inset ? 1u << i : 0;
  }
}

static void resolve(Style *s) {
  CssShadowValues *v = &s->shadow_css;
  s->shadows = (BoxShadows){0};
  for (int i = 0; i < v->count[1]; i++) {
    if (v->none & (1u << i)) {
      continue;
    }
    int c = i % v->count[0];
    BoxShadow *p = &s->shadows.layers[s->shadows.count++];
    p->x = v->offset[i][0];
    p->y = v->offset[i][1];
    p->blur = v->blur[i % v->count[2]];
    p->spread = v->spread[i % v->count[3]];
    p->color = (v->current & (1u << c)) ? style_argb(s->color) : v->color[c];
    p->inset = v->inset >> (i % v->count[4]) & 1;
  }
}

static int length(const char *text, const CssNumericContext *ctx, short *out,
                  int blur) {
  CssNumeric n;
  if (!css_numeric_read(text, ctx, &n) || n.value < (blur ? 0 : -32767) ||
      n.value > (blur ? 128 : 32767) ||
      !(n.unit == CSS_NUM_PX || (n.unit == CSS_NUM_NUMBER && n.value == 0))) {
    return 0;
  }
  *out = (short)lround(n.value);
  return 1;
}

int css_shadow_declaration(const char *p, const char *text, Style *s,
                           const Style *parent, const CssNumericContext *ctx) {
  static const char *const props[] = {"box-shadow-color", "box-shadow-offset",
                                      "box-shadow-blur", "box-shadow-spread",
                                      "box-shadow-position"};
  int whole = equal(p, "box-shadow"), kind = -1;
  for (int i = 0; i < 5; i++) {
    if (equal(p, props[i])) {
      kind = i;
    }
  }
  if (!whole && kind < 0) {
    return 0;
  }
  Style next = *s;
  seed(&next);
  CssShadowValues *v = &next.shadow_css;
  int inherit = equal(text, "inherit"),
      reset = equal(text, "initial") || equal(text, "unset") || equal(text, "revert") ||
              equal(text, "revert-layer");
  if (whole) {
    if (inherit || reset) {
      next.shadows = inherit && parent ? parent->shadows : (BoxShadows){0};
    } else if (!css_shadows(text, &next.shadows, s, parent)) {
      return -1;
    }
    memset(v, 0, sizeof *v);
    seed(&next);
    next.flags |= STYLE_SHADOW;
    *s = next;
    return 1;
  }
  if (inherit || reset) {
    Style from = inherit && parent ? *parent : (Style){0};
    seed(&from);
    const CssShadowValues *f = &from.shadow_css;
    if (kind == 0) {
      memcpy(v->color, f->color, sizeof v->color);
      v->current = f->current;
      if (inherit && parent) {
        for (int i = 0; i < f->count[0]; i++) {
          if (f->current & (1u << i)) {
            v->color[i] = style_argb(parent->color);
          }
        }
        v->current = 0;
      }
    } else if (kind == 1) {
      memcpy(v->offset, f->offset, sizeof v->offset);
      v->none = f->none;
    } else if (kind == 2) {
      memcpy(v->blur, f->blur, sizeof v->blur);
    } else if (kind == 3) {
      memcpy(v->spread, f->spread, sizeof v->spread);
    } else {
      v->inset = f->inset;
    }
    v->count[kind] = f->count[kind];
  } else {
    char items[3][512];
    int n = list(text, items);
    if (!n) {
      return -1;
    }
    if (kind == 0) {
      v->current = 0;
    }
    if (kind == 1) {
      v->none = 0;
    }
    if (kind == 4) {
      v->inset = 0;
    }
    for (int i = 0; i < n; i++) {
      if (kind == 0) {
        unsigned rgb, alpha;
        if (equal(items[i], "currentcolor")) {
          v->current |= 1u << i;
          v->color[i] = 0;
        } else if (css_color(items[i], s, parent, &rgb, &alpha)) {
          v->color[i] = rgb | (alpha << 24);
        } else {
          return -1;
        }
      } else if (kind == 1) {
        if (equal(items[i], "none")) {
          v->none |= 1u << i;
          continue;
        }
        char parts[3][512];
        int k = css_value_parts(items[i], parts, 3, 0);
        if (k < 1 || k > 2 || !length(parts[0], ctx, &v->offset[i][0], 0)) {
          return -1;
        }
        if (k == 1) {
          v->offset[i][1] = v->offset[i][0];
        } else if (!length(parts[1], ctx, &v->offset[i][1], 0)) {
          return -1;
        }
      } else if (kind < 4) {
        if (!length(items[i], ctx, kind == 2 ? &v->blur[i] : &v->spread[i],
                    kind == 2)) {
          return -1;
        }
      } else if (equal(items[i], "inset")) {
        v->inset |= 1u << i;
      } else if (!equal(items[i], "outset")) {
        return -1;
      }
    }
    v->count[kind] = n;
  }
  resolve(&next);
  next.flags |= STYLE_SHADOW;
  *s = next;
  return 1;
}
