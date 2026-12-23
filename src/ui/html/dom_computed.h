/* Serialize resolved style values the way CSSOM reports computed values:
   quoted URLs, lowercase keywords, rgb() colors, completed positions and
   counters, normalized path data and 2D transforms as matrices. */

typedef struct {
  char *text;
  size_t size, length;
} ComputedText;

static void computed_append(ComputedText *out, const char *text, size_t length) {
  if (out->length + length + 1 > out->size) {
    length = out->size - out->length - 1;
  }
  memcpy(out->text + out->length, text, length);
  out->length += length;
  out->text[out->length] = 0;
}

static void computed_put(ComputedText *out, const char *text) {
  computed_append(out, text, strlen(text));
}

static void computed_number(char *buffer, size_t size, double number) {
  ascii_snprintf(buffer, size, "%.6g", number);
}

static int computed_has_url(const char *value) {
  for (const char *p = value; *p; p++) {
    if (!strncasecmp(p, "url(", 4)) {
      return 1;
    }
  }
  return 0;
}

/* Splits a value at top-level whitespace and commas, keeping functions whole. */
static size_t computed_token(const char *s, size_t *start) {
  size_t at = *start;
  while (s[at] == ' ' || s[at] == '\t' || s[at] == '\n') {
    at++;
  }
  *start = at;
  if (s[at] == ',') {
    return 1;
  }
  int depth = 0;
  char quote = 0;
  size_t end = at;
  for (; s[end]; end++) {
    char c = s[end];
    if (quote) {
      quote = c == quote ? 0 : quote;
    } else if (c == '"' || c == '\'') {
      quote = c;
    } else if (c == '(') {
      depth++;
    } else if (c == ')') {
      depth--;
    } else if (!depth && (c == ' ' || c == '\t' || c == '\n' || c == ',')) {
      break;
    }
  }
  return end - at;
}

/* The opacity of a color: two digits if they give the same ALPHA of 255. */
static double opacity_of(unsigned alpha) {
  double two = round(alpha / 2.55) / 100;
  return round(two * 255) == alpha ? two : alpha / 255.0;
}

static int computed_color_token(const char *token, size_t length, char *rgb,
                                size_t size) {
  char copy[128];
  unsigned color, alpha;
  if (!length || length >= sizeof copy) {
    return 0;
  }
  memcpy(copy, token, length);
  copy[length] = 0;
  if (!strcasecmp(copy, "currentcolor") ||
      !css_color(copy, NULL, NULL, &color, &alpha)) {
    return 0;
  }
  if (alpha == 255) {
    snprintf(rgb, size, "rgb(%u, %u, %u)", color >> 16, color >> 8 & 255, color & 255);
  } else {
    ascii_snprintf(rgb, size, "rgba(%u, %u, %u, %.3g)", color >> 16, color >> 8 & 255,
                   color & 255, opacity_of(alpha));
  }
  return 1;
}

static void computed_quote_urls(char *value, size_t size) {
  char result[512];
  ComputedText out = {result, sizeof result, 0};
  result[0] = 0;
  for (const char *p = value; *p;) {
    if (!strncasecmp(p, "url(", 4) && p[4] != '"' && p[4] != '\'') {
      const char *end = strchr(p + 4, ')');
      if (!end) {
        break;
      }
      const char *inner = p + 4;
      while (*inner == ' ') {
        inner++;
      }
      size_t length = (size_t)(end - inner);
      while (length && inner[length - 1] == ' ') {
        length--;
      }
      computed_put(&out, "url(\"");
      computed_append(&out, inner, length);
      computed_put(&out, "\")");
      p = end + 1;
    } else {
      computed_append(&out, p, 1);
      p++;
    }
  }
  snprintf(value, size, "%s", result);
}

/* Each shadow lists its color first and every length, as getComputedStyle does. */
static void computed_shadows(char *value, size_t size, int spread) {
  if (!strcmp(value, "none")) {
    return;
  }
  char result[512];
  ComputedText out = {result, sizeof result, 0};
  result[0] = 0;
  size_t at = 0;
  while (value[at]) {
    char color[64] = "", lengths[4][32];
    int count = 0, inset = 0;
    for (size_t length; (length = computed_token(value, &at)); at += length) {
      if (value[at] == ',') {
        at++;
        break;
      }
      char rgb[64];
      if (computed_color_token(value + at, length, rgb, sizeof rgb)) {
        snprintf(color, sizeof color, "%s", rgb);
      } else if (length == 5 && !strncasecmp(value + at, "inset", 5)) {
        inset = 1;
      } else if (count < 4 && length < sizeof lengths[0]) {
        memcpy(lengths[count], value + at, length);
        lengths[count++][length] = 0;
      }
    }
    if (out.length) {
      computed_put(&out, ", ");
    }
    computed_put(&out, *color ? color : "rgb(0, 0, 0)");
    for (int i = 0; i < (spread ? 4 : 3); i++) {
      computed_put(&out, " ");
      computed_put(&out, i < count ? lengths[i] : "0px");
    }
    if (inset) {
      computed_put(&out, " inset");
    }
    if (!count) {
      return;
    }
  }
  snprintf(value, size, "%s", result);
}

static void computed_counters(char *value, size_t size, const char *fallback) {
  if (!strcmp(value, "none")) {
    return;
  }
  char result[512];
  ComputedText out = {result, sizeof result, 0};
  result[0] = 0;
  size_t at = 0;
  for (size_t length; (length = computed_token(value, &at));) {
    if (out.length) {
      computed_put(&out, " ");
    }
    computed_append(&out, value + at, length);
    at += length;
    size_t next = at, following = computed_token(value, &next);
    char *end;
    if (following &&
        (strtol(value + next, &end, 10), end == value + next + following)) {
      computed_put(&out, " ");
      computed_append(&out, value + next, following);
      at = next + following;
    } else {
      computed_put(&out, " ");
      computed_put(&out, fallback);
    }
  }
  snprintf(value, size, "%s", result);
}

/* path("M0 0L5 10") serializes as path("M 0 0 L 5 10"). */
static void computed_path(char *value, size_t size) {
  const char *open = strstr(value, "path(\"");
  if (!open) {
    return;
  }
  const char *data = open + 6, *close = strchr(data, '"');
  if (!close) {
    return;
  }
  char result[512];
  ComputedText out = {result, sizeof result, 0};
  result[0] = 0;
  computed_append(&out, value, (size_t)(data - value));
  int first = 1;
  for (const char *p = data; p < close;) {
    if (*p == ' ' || *p == ',' || *p == '\t' || *p == '\n') {
      p++;
      continue;
    }
    if (!first) {
      computed_put(&out, " ");
    }
    first = 0;
    if (isalpha((unsigned char)*p) && *p != 'e' && *p != 'E') {
      computed_append(&out, p, 1);
      p++;
      continue;
    }
    char *end;
    double number = ascii_strtod(p, &end);
    if (end == p) {
      return;
    }
    char text[32];
    computed_number(text, sizeof text, number);
    computed_put(&out, text);
    p = end;
  }
  computed_put(&out, close);
  snprintf(value, size, "%s", result);
}

static int computed_keyword_axis(const char *token, size_t length, int *horizontal) {
  static const struct {
    const char *name;
    int axis;
    const char *percent;
  } keywords[] = {{"left", 1, "0%"},
                  {"right", 1, "100%"},
                  {"top", 0, "0%"},
                  {"bottom", 0, "100%"},
                  {"center", -1, "50%"}};

  for (size_t i = 0; i < sizeof keywords / sizeof *keywords; i++) {
    if (strlen(keywords[i].name) == length &&
        !strncasecmp(token, keywords[i].name, length)) {
      *horizontal = keywords[i].axis;
      return (int)i;
    }
  }
  return -1;
}

/* Resolves one position component to pixels along an axis of the given size. */
static int computed_offset(const char *token, size_t length, double extent,
                           double *pixels) {
  int axis;
  int keyword = computed_keyword_axis(token, length, &axis);
  if (keyword >= 0) {
    static const double fractions[] = {0, 1, 0, 1, 0.5};
    *pixels = extent * fractions[keyword];
    return 1;
  }
  char copy[32], *unit;
  if (length >= sizeof copy) {
    return 0;
  }
  memcpy(copy, token, length);
  copy[length] = 0;
  double number = ascii_strtod(copy, &unit);
  if (unit == copy) {
    return 0;
  }
  if (!strcmp(unit, "%")) {
    *pixels = extent * number / 100;
  } else if (!strcmp(unit, "px") || (!*unit && number == 0)) {
    *pixels = number;
  } else {
    return 0;
  }
  return 1;
}

/* transform-origin and perspective-origin report used lengths in pixels. */
static void computed_origin(char *value, size_t size, double width, double height) {
  size_t at = 0, lengths[3], starts[3];
  int count = 0;
  for (size_t length; count < 3 && (length = computed_token(value, &at));
       at += length) {
    starts[count] = at;
    lengths[count++] = length;
  }
  if (!count) {
    return;
  }
  const char *x = value + starts[0], *y = count > 1 ? value + starts[1] : "center";
  size_t xl = lengths[0], yl = count > 1 ? lengths[1] : 6;
  int axis;
  if (computed_keyword_axis(x, xl, &axis) >= 0 && axis == 0) {
    const char *swap = x;
    size_t swap_length = xl;
    x = y;
    xl = yl;
    y = swap;
    yl = swap_length;
  }
  double px, py;
  if (!computed_offset(x, xl, width, &px) || !computed_offset(y, yl, height, &py)) {
    return;
  }
  char a[32], b[32], result[160];
  computed_number(a, sizeof a, px);
  computed_number(b, sizeof b, py);
  if (count == 3) {
    char z[32];
    snprintf(z, sizeof z, "%.*s", (int)lengths[2], value + starts[2]);
    snprintf(result, sizeof result, "%spx %spx %s", a, b, z);
  } else {
    snprintf(result, sizeof result, "%spx %spx", a, b);
  }
  snprintf(value, size, "%s", result);
}

/* A single position keyword or length gains the centered second component. */
static void computed_position(char *value, size_t size) {
  size_t at = 0, length = computed_token(value, &at), next = at + length;
  if (!length || computed_token(value, &next) ||
      (value[at] == '-' && value[at + 1] == '-')) {
    return;
  }
  int axis;
  int keyword = computed_keyword_axis(value + at, length, &axis);
  char result[160];
  if (keyword < 0) {
    snprintf(result, sizeof result, "%.*s 50%%", (int)length, value + at);
  } else {
    static const char *percent[] = {"0%", "100%", "0%", "100%", "50%"};
    snprintf(result, sizeof result, axis == 0 ? "50%% %s" : "%s 50%%",
             percent[keyword]);
  }
  snprintf(value, size, "%s", result);
}

static double computed_angle(const char *text) {
  const double pi = 3.14159265358979323846;
  char *unit;
  double number = ascii_strtod(text, &unit);
  if (!strncmp(unit, "deg", 3)) {
    return number * pi / 180;
  }
  if (!strncmp(unit, "grad", 4)) {
    return number * pi / 200;
  }
  if (!strncmp(unit, "turn", 4)) {
    return number * 2 * pi;
  }
  return number;
}

static int computed_length(const char *text, double extent, double *pixels) {
  char *unit;
  double number = ascii_strtod(text, &unit);
  if (unit == text) {
    return 0;
  }
  while (*unit == ' ') {
    unit++;
  }
  if (*unit == '%') {
    *pixels = extent * number / 100;
  } else if (!strncmp(unit, "px", 2) ||
             (number == 0 && (!*unit || *unit == ',' || *unit == ')'))) {
    *pixels = number;
  } else {
    return 0;
  }
  return 1;
}

/* Composes 2D transform functions into matrix(a, b, c, d, e, f). */
static void computed_transform(char *value, size_t size, double width, double height) {
  if (!strcmp(value, "none")) {
    return;
  }
  double m[6] = {1, 0, 0, 1, 0, 0};
  for (const char *p = value; *p;) {
    while (*p == ' ') {
      p++;
    }
    if (!*p) {
      break;
    }
    const char *open = strchr(p, '('), *close = open ? strchr(open, ')') : NULL;
    if (!open || !close) {
      return;
    }
    char name[24], args[160];
    size_t name_length = (size_t)(open - p), args_length = (size_t)(close - open - 1);
    if (name_length >= sizeof name || args_length >= sizeof args) {
      return;
    }
    memcpy(name, p, name_length);
    name[name_length] = 0;
    memcpy(args, open + 1, args_length);
    args[args_length] = 0;
    double a[6] = {0};
    int count = 0;
    char *parts[6];
    for (char *part = args; part && count < 6;) {
      char *comma = strchr(part, ',');
      if (comma) {
        *comma = 0;
      }
      parts[count++] = part + strspn(part, " ");
      part = comma ? comma + 1 : NULL;
    }
    double t[6] = {1, 0, 0, 1, 0, 0};
    if (!strcasecmp(name, "translate") || !strcasecmp(name, "translateX") ||
        !strcasecmp(name, "translateY")) {
      int vertical = !strcasecmp(name, "translateY");
      if (count < 1 || !computed_length(parts[0], vertical ? height : width, &a[0]) ||
          (count > 1 && !computed_length(parts[1], height, &a[1]))) {
        return;
      }
      t[vertical ? 5 : 4] = a[0];
      if (!vertical && count > 1) {
        t[5] = a[1];
      }
    } else if (!strcasecmp(name, "scale") || !strcasecmp(name, "scaleX") ||
               !strcasecmp(name, "scaleY")) {
      if (count < 1) {
        return;
      }
      a[0] = ascii_strtod(parts[0], NULL);
      a[1] = count > 1 ? ascii_strtod(parts[1], NULL) : a[0];
      if (!strcasecmp(name, "scaleX")) {
        t[0] = a[0];
      } else if (!strcasecmp(name, "scaleY")) {
        t[3] = a[0];
      } else {
        t[0] = a[0];
        t[3] = a[1];
      }
    } else if (!strcasecmp(name, "rotate") || !strcasecmp(name, "rotateZ")) {
      double angle = count ? computed_angle(parts[0]) : 0;
      t[0] = cos(angle);
      t[1] = sin(angle);
      t[2] = -sin(angle);
      t[3] = cos(angle);
    } else if (!strcasecmp(name, "skew") || !strcasecmp(name, "skewX") ||
               !strcasecmp(name, "skewY")) {
      double x = count ? computed_angle(parts[0]) : 0;
      double y = count > 1 ? computed_angle(parts[1]) : 0;
      if (!strcasecmp(name, "skewY")) {
        t[1] = tan(x);
      } else {
        t[2] = tan(x);
        t[1] = tan(y);
      }
    } else if (!strcasecmp(name, "matrix") && count == 6) {
      for (int i = 0; i < 6; i++) {
        t[i] = ascii_strtod(parts[i], NULL);
      }
    } else {
      return;
    }
    double r[6] = {m[0] * t[0] + m[2] * t[1],        m[1] * t[0] + m[3] * t[1],
                   m[0] * t[2] + m[2] * t[3],        m[1] * t[2] + m[3] * t[3],
                   m[0] * t[4] + m[2] * t[5] + m[4], m[1] * t[4] + m[3] * t[5] + m[5]};
    memcpy(m, r, sizeof m);
    p = close + 1;
  }
  char parts[6][32], result[256];
  for (int i = 0; i < 6; i++) {
    computed_number(parts[i], sizeof parts[i], m[i]);
  }
  snprintf(result, sizeof result, "matrix(%s, %s, %s, %s, %s, %s)", parts[0], parts[1],
           parts[2], parts[3], parts[4], parts[5]);
  snprintf(value, size, "%s", result);
}

enum {
  COMPUTED_COLORS = 1,
  COMPUTED_WIDTHS = 2,
  COMPUTED_LENGTHS = 4,
  COMPUTED_UNITLESS = 8,
  COMPUTED_NUMBERS = 16
};

typedef struct {
  double width, height, font_size;
  const char *current_color;
  int vertical;
} ComputedBox;

static int computed_token_is(const char *token, size_t length, const char *word) {
  return strlen(word) == length && !strncasecmp(token, word, length);
}

/* Rewrites one top-level token; returns 0 to keep it unchanged. */
static int computed_convert(const char *token, size_t length, int flags,
                            const ComputedBox *box, char *out, size_t size) {
  if (flags & COMPUTED_COLORS) {
    if (computed_token_is(token, length, "currentcolor") && box->current_color) {
      snprintf(out, size, "%s", box->current_color);
      return 1;
    }
    if (computed_color_token(token, length, out, size)) {
      return 1;
    }
  }
  if (flags & COMPUTED_WIDTHS) {
    static const char *names[] = {"thin", "medium", "thick"},
                      *pixels[] = {"1px", "3px", "5px"};
    for (int i = 0; i < 3; i++) {
      if (computed_token_is(token, length, names[i])) {
        snprintf(out, size, "%s", pixels[i]);
        return 1;
      }
    }
  }
  char copy[48], *unit;
  if (length >= sizeof copy) {
    return 0;
  }
  memcpy(copy, token, length);
  copy[length] = 0;
  double number = ascii_strtod(copy, &unit);
  if (unit == copy) {
    return 0;
  }
  char text[32];
  if ((flags & COMPUTED_LENGTHS) &&
      (!strcasecmp(unit, "em") || !strcasecmp(unit, "rem"))) {
    computed_number(text, sizeof text,
                    number * (!strcasecmp(unit, "em") ? box->font_size : 16));
    snprintf(out, size, "%spx", text);
    return 1;
  }
  if ((flags & COMPUTED_NUMBERS) && (!*unit || !strcmp(unit, "%"))) {
    computed_number(text, sizeof text, *unit ? number / 100 : number);
    snprintf(out, size, "%s", text);
    return 1;
  }
  if ((flags & COMPUTED_UNITLESS) && !*unit) {
    computed_number(text, sizeof text, number);
    snprintf(out, size, "%spx", text);
    return 1;
  }
  return 0;
}

static void computed_rewrite(char *value, size_t size, int flags,
                             const ComputedBox *box) {
  char result[512], converted[64];
  ComputedText out = {result, sizeof result, 0};
  result[0] = 0;
  size_t at = 0;
  for (size_t length; (length = computed_token(value, &at)); at += length) {
    if (value[at] == ',') {
      computed_put(&out, ",");
      continue;
    }
    if (out.length) {
      computed_put(&out, " ");
    }
    if (computed_convert(value + at, length, flags, box, converted, sizeof converted)) {
      computed_put(&out, converted);
    } else {
      computed_append(&out, value + at, length);
    }
  }
  snprintf(value, size, "%s", result);
}

static int computed_ends_with(const char *text, const char *suffix) {
  size_t length = strlen(text), tail = strlen(suffix);
  return length >= tail && !strcmp(text + length - tail, suffix);
}

/* list-style lists position, image and marker type, filling the initial
 * values; a lone none clears both image and type. */
static void computed_list_style(char *value, size_t size) {
  char position[32] = "outside", image[256] = "none", type[64] = "disc";
  int nones = 0, typed = 0, imaged = 0;
  size_t at = 0;
  for (size_t length; (length = computed_token(value, &at)); at += length) {
    const char *token = value + at;
    if (computed_token_is(token, length, "inside") ||
        computed_token_is(token, length, "outside")) {
      snprintf(position, sizeof position, "%.*s", (int)length, token);
    } else if (computed_token_is(token, length, "none")) {
      nones++;
    } else if (!strncasecmp(token, "url(", 4)) {
      snprintf(image, sizeof image, "%.*s", (int)length, token);
      imaged = 1;
    } else {
      snprintf(type, sizeof type, "%.*s", (int)length, token);
      typed = 1;
    }
  }
  if (nones && !typed) {
    snprintf(type, sizeof type, "none");
  }
  if (nones > 1 || (nones && typed && !imaged)) {
    snprintf(image, sizeof image, "none");
  }
  char result[512];
  snprintf(result, sizeof result, "%s %s %s", position, image, type);
  snprintf(value, size, "%s", result);
}

/* border-image completes slice, width, outset and repeat after the source. */
static void computed_border_image(char *value, size_t size) {
  if (!strcmp(value, "none") || strchr(value, '/') || strchr(value, ' ')) {
    return;
  }
  char result[512];
  snprintf(result, sizeof result, "%s 100%% / 1 / 0 stretch", value);
  snprintf(value, size, "%s", result);
}

static int computed_needs_box(const char *key) {
  return !strcmp(key, "transform") || !strcmp(key, "transform-origin") ||
         !strcmp(key, "perspective-origin");
}

static int computed_color_property(const char *key) {
  return (computed_ends_with(key, "-color") && strcmp(key, "accent-color")) ||
         !strcmp(key, "fill") || !strcmp(key, "stroke") ||
         !strcmp(key, "column-rule") || !strcmp(key, "row-rule") ||
         !strcmp(key, "rule") || !strcmp(key, "outline") ||
         !strcmp(key, "text-decoration") ||
         (!strncmp(key, "border", 6) && strcmp(key, "border-shape") &&
          strncmp(key, "border-image", 12));
}

static void computed_serialize(const char *key, char *value, size_t size,
                               const ComputedBox *box) {
  if (strstr(value, "var(")) {
    return;
  }
  if (computed_has_url(value)) {
    computed_quote_urls(value, size);
  }
  if (strcmp(key, "font-size")) {
    computed_rewrite(value, size, COMPUTED_LENGTHS, box);
  }
  if (!strcmp(key, "color-interpolation") ||
      !strcmp(key, "color-interpolation-filters") || !strcmp(key, "color-rendering") ||
      !strcmp(key, "image-rendering") || !strcmp(key, "shape-rendering") ||
      !strcmp(key, "text-rendering")) {
    for (char *c = value; *c; c++) {
      *c = (char)tolower((unsigned char)*c);
    }
  } else if (!strcmp(key, "text-shadow")) {
    computed_shadows(value, size, 0);
  } else if (!strcmp(key, "box-shadow")) {
    computed_shadows(value, size, 1);
  } else if (!strcmp(key, "text-size-adjust") && !strcasecmp(value, "none")) {
    snprintf(value, size, "100%%");
  } else if (!strcmp(key, "text-box")) {
    /* An omitted trim with an explicit edge means trim-both. The initial
     * auto edge is omitted when serializing an explicit trim. */
    if (!strcasecmp(value, "auto")) {
      snprintf(value, size, "trim-both");
    } else if (!strncmp(value, "trim-", 5) && computed_ends_with(value, " auto")) {
      value[strlen(value) - 5] = 0;
    }
  } else if (!strcmp(key, "text-emphasis") || !strcmp(key, "text-emphasis-style")) {
    if (!strcasecmp(value, "filled") || !strcasecmp(value, "open")) {
      int open = !strcasecmp(value, "open");
      snprintf(value, size, "%s%s", open ? "open " : "",
               box->vertical ? "sesame" : "dot");
    }
    if (!strncmp(value, "filled ", 7) || !strncmp(value, "open ", 5)) {
      size_t at = 0, length = computed_token(value, &at), next = at + length;
      int shape = 0;
      if (computed_token(value, &next)) {
        shape = !strncmp(value + next, "dot", 3) ||
                !strncmp(value + next, "circle", 6) ||
                !strncmp(value + next, "double-circle", 13) ||
                !strncmp(value + next, "triangle", 8) ||
                !strncmp(value + next, "sesame", 6);
      }
      if (shape && !strncmp(value, "filled ", 7)) {
        memmove(value, value + 7, strlen(value + 7) + 1);
      }
    }
    if (!strcmp(key, "text-emphasis-style")) {
      return;
    }
    computed_rewrite(value, size, COMPUTED_COLORS, box);
    size_t at = 0, last = 0, length;
    for (; (length = computed_token(value, &at)); at += length) {
      last = at;
    }
    char rgb[64];
    if (box->current_color &&
        !computed_color_token(value + last, strlen(value + last), rgb, sizeof rgb) &&
        strncmp(value + last, "rgb", 3)) {
      strncat(value, " ", size - strlen(value) - 1);
      strncat(value, box->current_color, size - strlen(value) - 1);
    }
  } else if ((!strcmp(key, "column-rule") || !strcmp(key, "row-rule") ||
              !strcmp(key, "rule")) &&
             !strcmp(value, "none") && box->current_color) {
    snprintf(value, size, "3px %.100s", box->current_color);
  } else if (computed_color_property(key)) {
    computed_rewrite(value, size, COMPUTED_COLORS | COMPUTED_WIDTHS, box);
  } else if (computed_ends_with(key, "-width") && strcmp(key, "scrollbar-width")) {
    computed_rewrite(value, size, COMPUTED_WIDTHS, box);
  } else if (!strcmp(key, "stroke-dashoffset") || !strcmp(key, "stroke-width") ||
             !strcmp(key, "x") || !strcmp(key, "y") || !strcmp(key, "cx") ||
             !strcmp(key, "cy") || !strcmp(key, "r") || !strcmp(key, "rx") ||
             !strcmp(key, "ry")) {
    computed_rewrite(value, size, COMPUTED_UNITLESS, box);
  } else if (computed_ends_with(key, "opacity") ||
             !strcmp(key, "shape-image-threshold")) {
    computed_rewrite(value, size, COMPUTED_NUMBERS, box);
  } else if (!strcmp(key, "list-style")) {
    computed_list_style(value, size);
  } else if (!strcmp(key, "border-image")) {
    computed_border_image(value, size);
  } else if (!strcmp(key, "mask") && strcmp(value, "none")) {
    computed_position(value, size);
  } else if (!strcmp(key, "offset")) {
    if (!strcmp(value, "none")) {
      snprintf(value, size, "none 0px auto 0deg");
    } else if (!strcmp(value, "auto")) {
      snprintf(value, size, "auto none 0px auto 0deg");
    }
  } else if (!strcmp(key, "scroll-marker-group") &&
             (!strcmp(value, "before") || !strcmp(value, "after"))) {
    strncat(value, " links", size - strlen(value) - 1);
  } else if (!strcmp(key, "timeline-trigger-active-range") &&
             !strncmp(value, "auto ", 5)) {
    if (strlen(value) + 2 < size) {
      memmove(value + 7, value + 5, strlen(value + 5) + 1);
      memcpy(value, "normal ", 7);
    }
  } else if (!strcmp(key, "math-depth") && !strcmp(value, "auto-add")) {
    snprintf(value, size, "0");
  } else if (!strcmp(key, "zoom")) {
    if (!strcmp(value, "normal")) {
      snprintf(value, size, "1");
    } else {
      computed_rewrite(value, size, COMPUTED_NUMBERS, box);
    }
  } else if (!strcmp(key, "text-wrap") && !strcmp(value, "auto")) {
    snprintf(value, size, "wrap");
  } else if ((!strcmp(key, "scroll-timeline") || !strcmp(key, "view-timeline")) &&
             computed_ends_with(value, " block")) {
    value[strlen(value) - 6] = 0;
  } else if (computed_ends_with(key, "rule-inset")) {
    const char *slash = strchr(value, '/');
    size_t at = slash ? (size_t)(slash - value) + 1 : 0, length, count = 0;
    for (size_t scan = at; slash && (length = computed_token(value, &scan));
         scan += length) {
      count++;
    }
    if (slash && count == 1) {
      char copy[64];
      snprintf(copy, sizeof copy, "%s", slash + 1 + strspn(slash + 1, " "));
      strncat(value, " ", size - strlen(value) - 1);
      strncat(value, copy, size - strlen(value) - 1);
    }
  } else if (!strcmp(key, "counter-increment")) {
    computed_counters(value, size, "1");
  } else if (!strcmp(key, "counter-reset") || !strcmp(key, "counter-set")) {
    computed_counters(value, size, "0");
  } else if (!strcmp(key, "d") || !strcmp(key, "border-shape") ||
             !strcmp(key, "clip-path") || !strcmp(key, "offset-path")) {
    computed_path(value, size);
  } else if (!strcmp(key, "aspect-ratio")) {
    char *end;
    ascii_strtod(value, &end);
    if (end != value && !*end) {
      strncat(value, " / 1", size - strlen(value) - 1);
    }
  } else if (!strcmp(key, "word-spacing") && !strcmp(value, "normal")) {
    snprintf(value, size, "0px");
  } else if (!strcmp(key, "offset-rotate")) {
    if (!strcmp(value, "auto")) {
      snprintf(value, size, "auto 0deg");
    } else if (!strcmp(value, "reverse")) {
      snprintf(value, size, "auto 180deg");
    }
  } else if (!strcmp(key, "mask-position") || !strcmp(key, "background-position") ||
             !strcmp(key, "object-position") ||
             (!strcmp(key, "offset-anchor") && strcmp(value, "auto"))) {
    computed_position(value, size);
  } else if (!strcmp(key, "transform-origin") || !strcmp(key, "perspective-origin")) {
    computed_origin(value, size, box->width, box->height);
  } else if (!strcmp(key, "transform")) {
    computed_transform(value, size, box->width, box->height);
  }
}
