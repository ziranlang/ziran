#include "grid_values.h"
#include "border.h"
#include "corner.h"
#include "background.h"
#include "font.h"
#include "outline.h"
#include "shadow_values.h"
#include "text_decoration.h"
#include "gradient.h"
#include "internal.h"
#include "motion.h"
#include "logical.h"
#include "color.h"
#include "supports.h"
#include <strings.h>
#include <math.h>

static double em_base = 16;

static double em_reference(const Style *style, const Style *parent) {
  if ((style->flags & STYLE_SIZE) && style->size) {
    return style->size;
  }
  if (parent && (parent->flags & STYLE_SIZE) && parent->size) {
    return parent->size;
  }
  return 16;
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

typedef struct {
  char name[64];
  char value[512];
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

void css_variable(const char *name, const char *value) {
  int at = -1;
  for (int i = 0; i < nvars; i++) {
    if (!strcmp(vars[i].name, name)) {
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
  snprintf(vars[at].name, sizeof vars[at].name, "%s", name);
  snprintf(vars[at].value, sizeof vars[at].value, "%s", value);
}

static int find_var(const char *name) {
  for (int i = nvars - 1; i >= 0; i--) {
    if (strcmp(vars[i].name, name) == 0) {
      return i;
    }
  }
  return -1;
}

static void resolve_vars(const char *value, char *out, int cap, int depth);

static void resolve_vars(const char *value, char *out, int cap, int depth) {
  int o = 0;

  if (depth > 8) {
    fprintf(stderr, "css: variable expansion too deep\n");
    exit(1);
  }
  while (*value) {
    if (strncmp(value, "var(", 4) == 0) {
      const char *start = value + 4;
      const char *end = start;
      int par = 1;
      char name[64];
      char fallback[256];
      char *comma = NULL;
      int vi;
      const char *use;
      char expanded[512];

      while (*end && par) {
        if (*end == '(') {
          par++;
        } else if (*end == ')') {
          par--;
        }
        if (par) {
          end++;
        }
      }
      if (par) {
        fprintf(stderr, "css: unterminated var()\n");
        exit(1);
      }
      for (const char *q = start; q < end; q++) {
        if (*q == ',') {
          comma = (char *)q;
          break;
        }
      }
      {
        size_t n = comma ? (size_t)(comma - start) : (size_t)(end - start);
        while (n && isspace((unsigned char)*start)) {
          start++;
          n--;
        }
        while (n && isspace((unsigned char)start[n - 1])) {
          n--;
        }
        if (n >= sizeof name) {
          fprintf(stderr, "css: variable name too long\n");
          exit(1);
        }
        memcpy(name, start, n);
        name[n] = 0;
      }
      vi = find_var(name);
      if (vi >= 0) {
        use = vars[vi].value;
      } else if (comma) {
        size_t n = (size_t)(end - comma - 1);
        while (n && isspace((unsigned char)comma[1])) {
          comma++;
          n--;
        }
        while (n && isspace((unsigned char)comma[n])) {
          n--;
        }
        if (n >= sizeof fallback) {
          n = sizeof fallback - 1;
        }
        memcpy(fallback, comma + 1, n);
        fallback[n] = 0;
        use = fallback;
      } else {
        fprintf(stderr, "css: undefined variable %s\n", name);
        exit(1);
      }
      resolve_vars(use, expanded, sizeof expanded, depth + 1);
      for (const char *q = expanded; *q; q++) {
        if (o >= cap - 1) {
          fprintf(stderr, "css: value too long\n");
          exit(1);
        }
        out[o++] = *q;
      }
      value = end + 1;
    } else {
      if (o >= cap - 1) {
        fprintf(stderr, "css: value too long\n");
        exit(1);
      }
      out[o++] = *value++;
    }
  }
  out[o] = 0;
}

static int parse_color_value(const char *text, const Style *style, const Style *parent,
                             u32 *rgb) {
  unsigned alpha;
  return css_color(text, style, parent, rgb, &alpha) && alpha == 255;
}

static int parse_length(const char *s, int *mode, int *value, int allow_auto,
                        int allow_percent) {
  char buf[128];
  char *q;
  char *end;
  double v;
  int unit = 0;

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
  v = ascii_strtod(q, &end);
  if (end == q) {
    return 0;
  }
  while (isspace((unsigned char)*end)) {
    end++;
  }
  if (*end == '%') {
    if (!allow_percent) {
      return 0;
    }
    unit = 1;
    end++;
  } else if (strcasecmp(end, "px") == 0) {
    end += 2;
  } else if (strcasecmp(end, "em") == 0) {
    v *= em_base;
    end += 2;
  } else if (strcasecmp(end, "rem") == 0) {
    v *= 16.0;
    end += 3;
  } else if (strcasecmp(end, "vw") == 0 || strcasecmp(end, "vh") == 0) {
    v *= css_viewport_extent(end[1] == 'h' || end[1] == 'H') / 100.0;
    end += 2;
  } else if (*end) {
    return 0;
  }
  while (isspace((unsigned char)*end)) {
    end++;
  }
  if (*end) {
    return 0;
  }
  if (unit) {
    *mode = STYLE_PERCENT;
  } else {
    *mode = STYLE_PX;
  }
  if (v < -32768 || v > 32767) {
    return 0;
  }
  *value = (int)(v < 0 ? v - 0.5 : v + 0.5);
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
  char buf[512], *t[3], *save = NULL;
  int count = 0;
  if (strlen(value) >= sizeof buf) {
    return 0;
  }
  strcpy(buf, value);
  for (char *token = strtok_r(buf, " \t\r\n", &save); token;
       token = strtok_r(NULL, " \t\r\n", &save)) {
    if (count == 3) {
      return 0;
    }
    t[count++] = token;
  }
  float grow = 1, shrink = 1;
  int mode = STYLE_PX, basis = 0;
  if (count == 1 && strcasecmp(t[0], "none") == 0) {
    grow = 0;
    shrink = 0;
    mode = STYLE_AUTO;
  } else if (count == 1 && strcasecmp(t[0], "auto") == 0) {
    mode = STYLE_AUTO;
  } else if (count == 1 && strcasecmp(t[0], "initial") == 0) {
    grow = 0;
    mode = STYLE_AUTO;
  } else if (count == 1) {
    if (!flex_factor(t[0], &grow) && !flex_basis(t[0], &mode, &basis)) {
      return 0;
    }
  } else if (count == 2) {
    if (flex_factor(t[0], &grow)) {
      if (!flex_factor(t[1], &shrink) && !flex_basis(t[1], &mode, &basis)) {
        return 0;
      }
    } else if (!flex_basis(t[0], &mode, &basis) || !flex_factor(t[1], &grow)) {
      return 0;
    }
  } else if (count == 3) {
    if (flex_factor(t[0], &grow)) {
      if (!flex_factor(t[1], &shrink) || !flex_basis(t[2], &mode, &basis)) {
        return 0;
      }
    } else if (!flex_basis(t[0], &mode, &basis) || !flex_factor(t[1], &grow) ||
               !flex_factor(t[2], &shrink)) {
      return 0;
    }
  } else {
    return 0;
  }
  style->grow = grow;
  style->shrink = shrink;
  style->basis_mode = (unsigned char)mode;
  style->basis = (short)basis;
  style->flags |= STYLE_GROW | STYLE_SHRINK;
  return 1;
}

static int split_box(const char *value, int out[4]) {
  char buf[256];
  char *tok[5];
  int n = 0;
  char *save = NULL;

  snprintf(buf, sizeof buf, "%s", value);
  for (char *t = strtok_r(buf, " \t\r\n", &save); t && n < 5;
       t = strtok_r(NULL, " \t\r\n", &save)) {
    tok[n++] = t;
  }
  if (n < 1 || n > 4) {
    return 0;
  }
  {
    int vals[4];
    for (int i = 0; i < n; i++) {
      int mode, v;
      if (!parse_length(tok[i], &mode, &v, 0, 0) || mode != STYLE_PX) {
        return 0;
      }
      vals[i] = v;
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

static int inherit_property(const char *p, Style *style, const Style *parent) {
  static const Style initial;
  const Style *from = parent ? parent : &initial;
  if (!strcasecmp(p, "width") || !strcasecmp(p, "height")) {
    if (!strcasecmp(p, "width")) {
      style->width = from->width;
      style->width_mode = from->width_mode;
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
  } else if (!strcasecmp(p, "font-family")) {
    inherit_fields(style, from, STYLE_FONT);
    style->font = from->font;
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
  } else if (!strcasecmp(p, "text-align")) {
    inherit_fields(style, from, STYLE_TEXT_ALIGN);
    style->text_align = from->text_align;
  } else if (!strcasecmp(p, "white-space")) {
    style->white_space = from->white_space;
  } else if (!strcasecmp(p, "text-overflow")) {
    style->text_overflow = from->text_overflow;
  } else {
    return 0;
  }
  return 1;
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
  resolve_vars(value, vbuf, sizeof vbuf, 0);
  v = trim(vbuf);

  CssNumericContext image_context = {em_base, 16, css_viewport_extent(0),
                                     css_viewport_extent(1)};
  int decoration_result = css_text_decoration_declaration(p, v, style, parent);
  if (decoration_result) {
    return decoration_result > 0;
  }
  int outline_result = css_outline_declaration(p, v, style, parent, &image_context);
  if (outline_result) {
    return outline_result > 0;
  }
  int shadow_result = css_shadow_declaration(p, v, style, parent, &image_context);
  if (shadow_result) {
    return shadow_result > 0;
  }
  int font_result = css_font_declaration(p, v, style, parent, &image_context,
                                         source && !strcmp(source, "supports"));
  if (font_result) {
    return font_result > 0;
  }
  int background_result = css_background_declaration(
      p, v, style, parent, &image_context, source && !strcmp(source, "supports"));
  if (background_result) {
    return background_result > 0;
  }
  int image_result = css_gradient_declaration(p, v, style, parent, &image_context,
                                              source && !strcmp(source, "supports"));
  if (image_result) {
    return image_result > 0;
  }

  int grid_result = css_grid_declaration(p, v, style, parent, &image_context,
                                         source && !strcmp(source, "supports"));
  if (grid_result) {
    return grid_result > 0;
  }

  int corner_result = css_corner_declaration(p, v, style, parent, &image_context);
  if (corner_result) {
    return corner_result > 0;
  }

  int border_result = css_border_declaration(p, v, style, parent, &image_context);
  if (border_result) {
    return border_result > 0;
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

  if ((!strcasecmp(v, "inherit") ||
       (!strcasecmp(v, "unset") && !strcasecmp(p, "white-space"))) &&
      inherit_property(p, style, parent)) {
    return 1;
  }
  static const char *const edges[] = {"border-top", "border-right", "border-bottom",
                                      "border-left"};
  for (int side = 0; side < 4; side++) {
    size_t length = strlen(edges[side]);
    if (strncasecmp(p, edges[side], length)) {
      continue;
    }
    const char *suffix = p + length;
    if (*suffix && strcasecmp(suffix, "-width") && strcasecmp(suffix, "-color")) {
      continue;
    }
    unsigned bit = 1u << side;
    if (!strcasecmp(v, "initial") || !strcasecmp(v, "unset")) {
      if (strcasecmp(suffix, "-color")) {
        style->edge_width[side] = 0;
        style->edge_width_set |= bit;
      }
      if (strcasecmp(suffix, "-width")) {
        style->edge_color_set &= ~bit;
      }
      return 1;
    }
    if (!strcasecmp(v, "inherit")) {
      if (strcasecmp(suffix, "-color")) {
        style->edge_width[side] =
            parent ? (parent->edge_width_set & bit ? parent->edge_width[side]
                                                   : parent->border)
                   : 0;
        style->edge_width_set |= bit;
      }
      if (strcasecmp(suffix, "-width")) {
        style->edge_color[side] =
            parent ? (parent->edge_color_set & bit ? parent->edge_color[side]
                                                   : parent->border_color)
                   : 0;
        style->edge_color_set |= bit;
      }
      return 1;
    }
    Style edge = {0};
    const char *property = !*suffix                        ? "border"
                           : !strcasecmp(suffix, "-width") ? "border-width"
                                                           : "border-color";
    if (!apply_prop(property, v, &edge, parent, source, scope)) {
      return 0;
    }
    if (strcasecmp(suffix, "-color")) {
      style->edge_width[side] = edge.border;
      style->edge_width_set |= bit;
    }
    if (strcasecmp(suffix, "-width")) {
      if (edge.flags & STYLE_BORDER_COLOR) {
        style->edge_color[side] = edge.border_color;
        style->edge_color_set |= bit;
      } else {
        style->edge_color_set &= ~bit;
      }
    }
    return 1;
  }
  if (strcasecmp(p, "opacity") == 0) {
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
    if (!split_box(v, vals)) {
      goto bad;
    }
    for (int i = 0; i < 4; i++) {
      style->margin[i] = (short)vals[i];
    }
    style->flags |= STYLE_MARGIN;
  } else if (strcasecmp(p, "padding") == 0) {
    int vals[4];
    if (!split_box(v, vals)) {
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
    if (!parse_length(v, &mode, &n, 0, 0) || mode != STYLE_PX) {
      goto bad;
    }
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
    if (!parse_length(v, &mode, &n, 1, 1)) {
      goto bad;
    }
    if (p[0] == 'w') {
      style->width_mode = (unsigned char)mode;
      style->width = (short)n;
      style->flags |= STYLE_WIDTH;
    } else {
      style->height_mode = (unsigned char)mode;
      style->height = (short)n;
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
    /* Text colors render as opaque RGB; alpha-carrying values are not
     * supported and their declaration is dropped. */
    if (!css_color(v, NULL, parent, &c, &alpha) || alpha != 255) {
      goto bad;
    }
    style->color = c;
    style->flags |= STYLE_COLOR;
  } else if (strcasecmp(p, "font-size") == 0) {
    int mode, n;
    if (!parse_length(v, &mode, &n, 0, 0) || mode != STYLE_PX || n < 1 || n > 255) {
      goto bad;
    }
    style->size = (unsigned char)n;
    style->flags |= STYLE_SIZE;
  } else if (strcasecmp(p, "font-family") == 0) {
    if (!css_supports_font_family(v)) {
      goto bad;
    }
    if (!source || strcmp(source, "supports")) {
      css_font_family(style, v);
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
  } else if (strcasecmp(p, "display") == 0) {
    if (strcasecmp(v, "block") == 0) {
      style->display = STYLE_DISPLAY_BLOCK;
    } else if (strcasecmp(v, "flex") == 0) {
      style->display = STYLE_DISPLAY_FLEX;
    } else if (strcasecmp(v, "none") == 0) {
      style->display = STYLE_DISPLAY_NONE;
    } else {
      goto bad;
    }
    style->flags |= STYLE_DISPLAY;
  } else if (strcasecmp(p, "flex-direction") == 0) {
    if (strcasecmp(v, "row") == 0) {
      style->direction = FLEX_ROW;
    } else if (strcasecmp(v, "column") == 0) {
      style->direction = FLEX_COLUMN;
    } else {
      goto bad;
    }
    style->flags |= STYLE_DIRECTION;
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
    } else {
      goto bad;
    }
    style->flags |= STYLE_ALIGN;
  } else if (strcasecmp(p, "gap") == 0) {
    int mode, n;
    if (!parse_length(v, &mode, &n, 0, 0) || mode != STYLE_PX) {
      goto bad;
    }
    style->gap = (short)n;
    style->flags |= STYLE_GAP;
  } else if (strcasecmp(p, "min-width") == 0 || strcasecmp(p, "max-width") == 0) {
    int mode, n;
    if (!parse_length(v, &mode, &n, 0, 1) || n < 0) {
      goto bad;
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
    if (!parse_color_value(v, style, parent, &color)) {
      goto bad;
    }
    style->accent = color;
    style->flags |= STYLE_ACCENT;
  } else if (!strcasecmp(p, "overflow") || !strcasecmp(p, "overflow-x") ||
             !strcasecmp(p, "overflow-y")) {
    if (!overflow_parse(style, p, v)) {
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
    char value[512], *save = NULL;
    snprintf(value, sizeof value, "%s", v);
    int width = -1;
    u32 color = 0;
    int has_color = 0;
    for (char *part = strtok_r(value, " \t", &save); part;
         part = strtok_r(NULL, " \t", &save)) {
      int mode, n;
      if (!strcmp(part, "solid")) {
        continue;
      }
      if (parse_length(part, &mode, &n, 0, 0) && mode == STYLE_PX && n >= 0 &&
          n <= 255) {
        width = n;
      } else if (parse_color_value(part, style, parent, &color)) {
        has_color = 1;
      } else {
        goto bad;
      }
    }
    if (width < 0 || !has_color) {
      goto bad;
    }
    style->outline = (short)width;
    style->outline_color = color;
    style->flags |= STYLE_OUTLINE;
  } else if (strcasecmp(p, "appearance") == 0) {
    if (!strcmp(v, "auto")) {
      style->native_appearance = STYLE_NATIVE_AUTO;
    } else if (!strcmp(v, "none")) {
      style->native_appearance = STYLE_NATIVE_NONE;
    } else if (!strcmp(v, "-ziran-primary-button")) {
      style->native_appearance = STYLE_NATIVE_PRIMARY;
    } else if (!strcmp(v, "-ziran-flat-button")) {
      style->native_appearance = STYLE_NATIVE_FLAT;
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
    if (!parse_color_value(v, style, parent, &c)) {
      goto bad;
    }
    style->border_color = c;
    style->flags |= STYLE_BORDER_COLOR;
    style->edge_color_set = 0;
  } else if (strcasecmp(p, "border") == 0) {
    char bbuf[512];
    char *tok[8];
    int n = 0;
    char *save = NULL;
    if (strcasecmp(v, "none") == 0) {
      style->edge_width_set = style->edge_color_set = 0;
      style->border = 0;
      style->flags |= STYLE_BORDER;
      return 1;
    }
    snprintf(bbuf, sizeof bbuf, "%s", v);
    for (char *t = strtok_r(bbuf, " \t", &save); t && n < 8;
         t = strtok_r(NULL, " \t", &save)) {
      tok[n++] = t;
    }
    for (int i = 0; i < n; i++) {
      int mode, w;
      u32 c;
      if (strcasecmp(tok[i], "solid") == 0) {
        continue;
      }
      if (parse_length(tok[i], &mode, &w, 0, 0) && mode == STYLE_PX) {
        if (w < 0 || w > 255) {
          goto bad;
        }
        style->border = (unsigned char)w;
        style->flags |= STYLE_BORDER;
      } else if (parse_color_value(tok[i], style, parent, &c)) {
        style->border_color = c;
        style->flags |= STYLE_BORDER_COLOR;
      } else {
        goto bad;
      }
    }
    style->edge_width_set = style->edge_color_set = 0;
  } else if (strcasecmp(p, "box-sizing") == 0) {
    if (strcasecmp(v, "border-box") != 0) {
      goto bad;
    }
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
  Style style = {0};
  double saved = em_base;
  em_base = 16;
  /* A syntactically valid var() is checked after substitution at computed-value
   * time. Query the property's initial value without resolving any variables. */
  int result = apply_prop(name, variable ? "initial" : declaration.value, &style, NULL,
                          "supports", NULL);
  em_base = saved;
  return result;
}

/* Resolve the list's final font size first so em lengths resolve the way a
 * browser computes them, independent of declaration order. Important
 * declarations win, then source order. */
static void prepare_em_base(const char *decls, const Style *style,
                            const Style *parent) {
  CssDeclaration scan;
  const char *cursor = decls;
  double reference = em_reference(style, parent), selected = reference;
  int chosen = 0, chosen_important = 0;
  CssNumericContext ctx = {reference, 16, css_viewport_extent(0),
                           css_viewport_extent(1)};
  while (css_declaration(&cursor, &scan)) {
    if ((strcasecmp(scan.name, "font-size") && strcasecmp(scan.name, "font")) ||
        (chosen && chosen_important > scan.important)) {
      continue;
    }
    Style font = *style;
    if (css_font_declaration(scan.name, scan.value, &font, parent, &ctx, 1) > 0) {
      selected = font.size;
      chosen = 1;
      chosen_important = scan.important;
    }
  }
  em_base = selected;
}

void css_writing_declarations(const char *text, Style *style, const Style *parent,
                              int important) {
  CssDeclaration declaration;
  while (css_declaration(&text, &declaration)) {
    if (declaration.important != important ||
        (strcasecmp(declaration.name, "writing-mode") &&
         strcasecmp(declaration.name, "direction"))) {
      continue;
    }
    char value[512];
    resolve_vars(declaration.value, value, sizeof value, 0);
    css_writing_value(declaration.name, trim(value), parent, style);
  }
}

void css_color_declarations(const char *text, Style *style, const Style *parent,
                            int important) {
  CssDeclaration declaration;
  while (css_declaration(&text, &declaration)) {
    if (declaration.important == important && !strcasecmp(declaration.name, "color")) {
      Style before = *style;
      if (!apply_prop(declaration.name, declaration.value, style, parent, "color",
                      NULL)) {
        *style = before;
      }
    }
  }
}

void css_declarations(const char *decls, Style *style, const Style *parent,
                      const char *source, int important, const char *scope) {
  if (important && !strchr(decls, '!')) {
    return;
  }
  prepare_em_base(decls, style, parent);
  CssDeclaration decl;
  while (css_declaration(&decls, &decl)) {
    if (decl.important != important) {
      continue;
    }
    Style before = *style;
    Style candidate = *style;
    Style *target = !strcasecmp(decl.name, "color") ? &candidate : style;
    if (!apply_prop(decl.name, decl.value, target, parent, source, scope)) {
      *style = before;
    } else if (important) {
      style->animation_important |= css_motion_properties(decl.name);
    }
  }
}

uint64_t css_keyframe_declarations(const char *text, Style *style, const Style *parent,
                                   const char *scope) {
  uint64_t mask = 0;
  CssDeclaration decl;
  prepare_em_base(text, style, parent);
  while (css_declaration(&text, &decl)) {
    if (decl.important) {
      continue;
    }
    uint64_t properties = css_motion_properties(decl.name);
    if (!properties && strcasecmp(decl.name, "animation-timing-function")) {
      continue;
    }
    Style before = *style;
    if (apply_prop(decl.name, decl.value, style, parent, "keyframes", scope)) {
      mask |= properties;
    } else {
      *style = before;
    }
  }
  return mask;
}
