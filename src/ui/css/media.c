#include "internal.h"
#include "syntax.h"
#include "numeric.h"
#include <strings.h>

#include <math.h>

/* Unknown features stay unknown under negation. Media lengths use initial
 * font metrics, never the style of an element in the document. */
enum { MEDIA_FALSE, MEDIA_TRUE, MEDIA_UNKNOWN };

typedef struct {
  const char *text;
  double width, height;
  int depth, container, vertical;
} MediaParser;

static void space(MediaParser *p) {
  while (isspace((unsigned char)*p->text)) {
    p->text++;
  }
}

static int word(MediaParser *p, const char *wanted) {
  space(p);
  size_t n = strlen(wanted);
  if (strncasecmp(p->text, wanted, n) ||
      (p->text[n] && !isspace((unsigned char)p->text[n]))) {
    return 0;
  }
  p->text += n;
  return 1;
}

static int name(MediaParser *p, char *out, size_t capacity) {
  space(p);
  const char *start = p->text;
  if (!(isalpha((unsigned char)*start) || *start == '-')) {
    return 0;
  }
  while (isalnum((unsigned char)*p->text) || *p->text == '-' || *p->text == '_') {
    p->text++;
  }
  size_t n = (size_t)(p->text - start);
  if (n >= capacity) {
    return 0;
  }
  for (size_t i = 0; i < n; i++) {
    out[i] = (char)tolower((unsigned char)start[i]);
  }
  out[n] = 0;
  return 1;
}

static int negate(int value) {
  return value == MEDIA_UNKNOWN ? value : !value;
}

static int join(int left, int right, int conjunction) {
  if (conjunction && (!left || !right)) {
    return MEDIA_FALSE;
  }
  if (!conjunction && (left == MEDIA_TRUE || right == MEDIA_TRUE)) {
    return MEDIA_TRUE;
  }
  return left == MEDIA_UNKNOWN || right == MEDIA_UNKNOWN ? MEDIA_UNKNOWN : left;
}

static int number(MediaParser *p, double *out) {
  space(p);
  /* strtod also accepts hexadecimal and infinity; CSS numbers do not. */
  const char *end_token = p->text;
  if (*end_token == '+' || *end_token == '-') {
    end_token++;
  }
  int digits = 0;
  while (isdigit((unsigned char)*end_token)) {
    end_token++;
    digits++;
  }
  if (*end_token == '.' && isdigit((unsigned char)end_token[1])) {
    end_token++;
    while (isdigit((unsigned char)*end_token)) {
      end_token++;
      digits++;
    }
  }
  if (!digits) {
    return 0;
  }
  if (*end_token == 'e' || *end_token == 'E') {
    const char *exponent = end_token + 1;
    if (*exponent == '+' || *exponent == '-') {
      exponent++;
    }
    if (isdigit((unsigned char)*exponent)) {
      do {
        exponent++;
      } while (isdigit((unsigned char)*exponent));
      end_token = exponent;
    }
  }
  char *end;
  *out = ascii_strtod(p->text, &end);
  if (end != end_token || !isfinite(*out)) {
    return 0;
  }
  p->text = end;
  return 1;
}

/* Screen defaults describe the engine's CSS pixel coordinate space, sRGB
 * surface and standalone presentation. Hosts can supply their live device
 * capabilities and user preferences independently of stylesheet lifetime. */
typedef struct {
  const char *name, *keywords, *initial;
  char current[40];
} MediaKeyword;

#define DISCRETE(name, initial, allowed) {name, allowed, initial, {0}}
static MediaKeyword discrete[] = {
    DISCRETE("any-hover", "none", "none hover"),
    DISCRETE("hover", "none", "none hover"),
    DISCRETE("any-pointer", "none", "none fine coarse"),
    DISCRETE("pointer", "none", "none fine coarse"),
    DISCRETE("color-gamut", "srgb", "srgb p3 rec2020"),
    DISCRETE("video-color-gamut", "srgb", "srgb p3 rec2020"),
    DISCRETE("display-mode", "standalone",
             "browser standalone fullscreen minimal-ui picture-in-picture "
             "window-controls-overlay tabbed"),
    DISCRETE("display-state", "normal", "normal minimized maximized fullscreen"),
    DISCRETE("dynamic-range", "standard", "standard high"),
    DISCRETE("video-dynamic-range", "standard", "standard high"),
    DISCRETE("environment-blending", "opaque", "opaque additive subtractive"),
    DISCRETE("forced-colors", "none", "none active"),
    DISCRETE("inverted-colors", "none", "none inverted"),
    DISCRETE("nav-controls", "none", "none back"),
    DISCRETE("overflow-block", "scroll", "none scroll paged optional-paged"),
    DISCRETE("overflow-inline", "scroll", "none scroll"),
    DISCRETE("prefers-bold-text", "no-preference", "no-preference bold"),
    DISCRETE("prefers-color-scheme", "light", "light dark"),
    DISCRETE("ua-color-scheme", "light", "light dark"),
    DISCRETE("prefers-contrast", "no-preference", "no-preference more less custom"),
    DISCRETE("prefers-reduced-data", "no-preference", "no-preference reduce"),
    DISCRETE("prefers-reduced-motion", "no-preference", "no-preference reduce"),
    DISCRETE("prefers-reduced-transparency", "no-preference", "no-preference reduce"),
    DISCRETE("resizable", "true", "true false"),
    DISCRETE("scan", "progressive", "interlace progressive"),
    DISCRETE("scripting", "enabled", "none initial-only enabled"),
    DISCRETE("shape", "rect", "rect round"),
    DISCRETE("update", "fast", "none slow fast")};
#undef DISCRETE

typedef enum { COUNT, BOOLEAN, RESOLUTION, RATIO, LENGTH } MediaUnit;

typedef struct {
  const char *name;
  MediaUnit unit;
  double initial, current;
} MediaMetric;

static MediaMetric metrics[] = {{"color", COUNT, 8, 8},
                                {"color-index", COUNT, 0, 0},
                                {"monochrome", COUNT, 0, 0},
                                {"grid", BOOLEAN, 0, 0},
                                {"-webkit-transform-3d", BOOLEAN, 0, 0},
                                {"horizontal-viewport-segments", COUNT, 1, 1},
                                {"vertical-viewport-segments", COUNT, 1, 1},
                                {"resolution", RESOLUTION, 1, 1},
                                {"-webkit-device-pixel-ratio", RATIO, 1, 1},
                                {"front-limit", LENGTH, 0, 0}};

static MediaMetric *metric(const char *key) {
  for (size_t i = 0; i < sizeof metrics / sizeof *metrics; i++) {
    if (!strcmp(metrics[i].name, key)) {
      return metrics + i;
    }
  }
  return NULL;
}

static int keyword_index(const char *choices, const char *key) {
  for (int i = 0; *choices; i++) {
    size_t n = strcspn(choices, " ");
    if (n == strlen(key) && !strncasecmp(key, choices, n)) {
      return i;
    }
    choices += n + !!choices[n];
  }
  return -1;
}

static int metric_value(MediaParser *p, MediaUnit unit, double *out) {
  space(p);
  CssLexeme t;
  css_token_next(&p->text, &t);
  if (t.truncated || !isfinite(t.number) || t.number < 0) {
    return 0;
  }
  if (unit == RESOLUTION || unit == LENGTH) {
    if (unit == LENGTH && t.kind == CSS_TOKEN_NUMBER && !t.number) {
      *out = 0;
      return 1;
    }
    if (t.kind != CSS_TOKEN_DIMENSION || t.length >= 64) {
      return 0;
    }
    char raw[64];
    memcpy(raw, t.start, t.length);
    raw[t.length] = 0;
    CssNumeric result;
    CssNumericContext ctx = {16, 16, p->width, p->height, 0};
    if (!css_numeric_read(raw, &ctx, &result) ||
        result.unit != (unit == LENGTH ? CSS_NUM_PX : CSS_NUM_DPPX)) {
      return 0;
    }
    *out = result.value;
    return 1;
  }
  *out = t.number;
  return t.kind == CSS_TOKEN_NUMBER && (unit == RATIO || t.integer) &&
         (unit != BOOLEAN || t.number <= 1);
}

int css_media_configure(const char *key, const char *setting) {
  if (!key) {
    return 0;
  }
  for (size_t i = 0; i < sizeof discrete / sizeof *discrete; i++) {
    MediaKeyword *d = discrete + i;
    if (strcmp(key, d->name)) {
      continue;
    }
    if (setting && keyword_index(d->keywords, setting) < 0) {
      return 0;
    }
    strcpy(d->current, setting ? setting : "");
    return 1;
  }
  MediaMetric *m = metric(key);
  if (!m) {
    return 0;
  }
  MediaParser input = {.text = setting};
  double v = m->initial;
  if (setting && (!metric_value(&input, m->unit, &v) || *input.text)) {
    return 0;
  }
  m->current = v;
  return 1;
}

static int value(MediaParser *p, const char *feature, double *out) {
  MediaMetric *m = metric(feature);
  if (m) {
    return metric_value(p, m->unit, out);
  }
  if (!number(p, out)) {
    return 0;
  }
  if (!strcmp(feature, "aspect-ratio") || !strcmp(feature, "device-aspect-ratio")) {
    if (*out < 0) {
      return 0;
    }
    space(p);
    if (*p->text == '/') {
      p->text++;
      double denominator;
      if (!number(p, &denominator) || denominator < 0) {
        return 0;
      }
      *out = denominator ? *out / denominator : INFINITY;
    }
    return 1;
  }

  static const struct {
    const char *unit;
    double scale;
  } units[] = {{"px", 1},         {"em", 16},        {"rem", 16},
               {"in", 96},        {"cm", 96 / 2.54}, {"mm", 96 / 25.4},
               {"q", 96 / 101.6}, {"pt", 96 / 72.0}, {"pc", 16}};

  for (size_t i = 0; i < sizeof units / sizeof *units; i++) {
    size_t length = strlen(units[i].unit);
    if (!strncasecmp(p->text, units[i].unit, length) &&
        !isalnum((unsigned char)p->text[length]) && p->text[length] != '-' &&
        p->text[length] != '_') {
      p->text += length;
      *out *= units[i].scale;
      return isfinite(*out);
    }
  }
  return !*out;
}

/* Equality=1, less/less-or-equal=2/3, greater/greater-or-equal=4/5. */
static int comparison(MediaParser *p) {
  space(p);
  char op = *p->text;
  if (!op || !strchr("<>=", op)) {
    return 0;
  }
  p->text++;
  int inclusive = op != '=' && *p->text == '=';
  p->text += inclusive;
  return op == '=' ? 1 : op == '<' ? 2 + inclusive : 4 + inclusive;
}

static int compare(double left, int op, double right) {
  switch (op) {
  case 1:
    return left == right;
  case 2:
    return left < right;
  case 3:
    return left <= right;
  case 4:
    return left > right;
  case 5:
    return left >= right;
  default:
    return 0;
  }
}

static int actual(const MediaParser *p, const char *feature, double *out) {
  if (p->container && !strcmp(feature, "inline-size")) {
    *out = p->vertical ? p->height : p->width;
  } else if (p->container && !strcmp(feature, "block-size")) {
    *out = p->vertical ? p->width : p->height;
  } else if (!strcmp(feature, "width") ||
             (!p->container && !strcmp(feature, "device-width"))) {
    *out = p->width;
  } else if (!strcmp(feature, "height") ||
             (!p->container && !strcmp(feature, "device-height"))) {
    *out = p->height;
  } else if (!strcmp(feature, "aspect-ratio") ||
             !strcmp(feature, "device-aspect-ratio")) {
    if (p->container &&
        (!strcmp(feature, "device-aspect-ratio") || p->height < 0 || p->width < 0)) {
      return 0;
    }
    *out = p->height ? p->width / p->height : INFINITY;
  } else {
    MediaMetric *m = metric(feature);
    if (!m || p->container || m->unit == BOOLEAN) {
      return 0;
    }
    *out = m->current;
  }
  return !p->container || *out >= 0;
}

static int feature(MediaParser *p) {
  MediaParser start = *p;
  char key[64];
  double measured, endpoint;
  if (name(p, key, sizeof key)) {
    space(p);
    int op = 1;
    const char *base = key;
    if (!strncmp(key, "min-", 4) || !strncmp(key, "max-", 4)) {
      base += 4;
      op = key[1] == 'i' ? 5 : 3;
    }
    if (!p->container && op == 1) {
      for (size_t i = 0; i < sizeof discrete / sizeof *discrete; i++) {
        const MediaKeyword *d = discrete + i;
        if (strcmp(key, d->name)) {
          continue;
        }
        const char *setting = *d->current ? d->current : d->initial;
        if (!*p->text) {
          return keyword_index("none no-preference false", setting) < 0;
        }
        char expected[64];
        if (*p->text++ != ':' || !name(p, expected, sizeof expected)) {
          return MEDIA_UNKNOWN;
        }
        space(p);
        int rank = keyword_index(d->keywords, expected);
        if (*p->text || rank < 0) {
          return MEDIA_UNKNOWN;
        }
        int current = keyword_index(d->keywords, setting);
        return strstr(key, "gamut") || strstr(key, "dynamic-range") ? rank <= current
                                                                    : rank == current;
      }
      MediaMetric *m = metric(base);
      if (m && m->unit == BOOLEAN) {
        if (!*p->text) {
          return m->current != 0;
        }
        if (*p->text++ != ':' || !metric_value(p, BOOLEAN, &endpoint)) {
          return MEDIA_UNKNOWN;
        }
        space(p);
        return *p->text ? MEDIA_UNKNOWN : endpoint == m->current;
      }
    }
    if (!strcmp(base, "orientation")) {
      if (p->container && (p->height < 0 || p->width < 0)) {
        return MEDIA_UNKNOWN;
      }
      char direction[32];
      if (op != 1 || *p->text != ':') {
        return MEDIA_UNKNOWN;
      }
      p->text++;
      if (!name(p, direction, sizeof direction)) {
        return MEDIA_UNKNOWN;
      }
      space(p);
      if (!*p->text && !strcmp(direction, "portrait")) {
        return p->height >= p->width;
      }
      if (!*p->text && !strcmp(direction, "landscape")) {
        return p->width > p->height;
      }
      return MEDIA_UNKNOWN;
    }
    if (!actual(p, base, &measured)) {
      return MEDIA_UNKNOWN;
    }
    if (!*p->text) {
      return op == 1 ? measured != 0 : MEDIA_UNKNOWN;
    }
    if (*p->text == ':') {
      p->text++;
    } else if (op != 1 || !(op = comparison(p))) {
      return MEDIA_UNKNOWN;
    }
    if (!value(p, base, &endpoint)) {
      return MEDIA_UNKNOWN;
    }
    space(p);
    return !*p->text ? compare(measured, op, endpoint) : MEDIA_UNKNOWN;
  }
  /* Locate a reversed/chained range's feature before reading its values. */
  while (*p->text && !strchr("<>=", *p->text)) {
    p->text++;
  }
  const char *operator_start = p->text;
  int first = comparison(p);
  if (!first || !name(p, key, sizeof key) || !actual(p, key, &measured) ||
      !value(&start, key, &endpoint)) {
    return MEDIA_UNKNOWN;
  }
  space(&start);
  if (start.text != operator_start) {
    return MEDIA_UNKNOWN;
  }
  int match = compare(endpoint, first, measured);
  space(p);
  if (!*p->text) {
    return match;
  }
  int second = comparison(p);
  if (!second || first == 1 || second == 1 || (first <= 3) != (second <= 3) ||
      !value(p, key, &endpoint)) {
    return MEDIA_UNKNOWN;
  }
  space(p);
  return !*p->text ? match && compare(measured, second, endpoint) : MEDIA_UNKNOWN;
}

static int condition(MediaParser *p, int allow_or);

static int group(MediaParser *p) {
  space(p);
  if (*p->text != '(' || p->depth >= 32) {
    return -1;
  }
  const char *start = ++p->text, *end = start;
  int depth = 1;
  char quote = 0;
  for (; *end; end++) {
    if (*end == '\\' && end[1]) {
      end++;
    } else if (quote) {
      if (*end == quote) {
        quote = 0;
      }
    } else if (*end == '"' || *end == '\'') {
      quote = *end;
    } else if (*end == '(') {
      depth++;
    } else if (*end == ')' && !--depth) {
      break;
    }
  }
  size_t length = (size_t)(end - start);
  char text[512];
  if (!*end || length >= sizeof text) {
    return -1;
  }
  memcpy(text, start, length);
  text[length] = 0;
  MediaParser inner = *p;
  inner.text = text;
  inner.depth++;
  space(&inner);
  MediaParser look = inner;
  int result;
  if (*inner.text == '(' || word(&look, "not")) {
    result = condition(&inner, 1);
    space(&inner);
    if (*inner.text) {
      result = -1;
    }
  } else {
    result = feature(&inner);
  }
  p->text = end + 1;
  return result;
}

static int condition(MediaParser *p, int allow_or) {
  int invert = word(p, "not");
  int result = group(p);
  if (result < 0 || invert) {
    return result < 0 ? -1 : negate(result);
  }
  int operation = 0;
  for (;;) {
    int next = word(p, "and") ? 1 : word(p, "or") ? 2 : 0;
    if (!next) {
      return result;
    }
    if ((!allow_or && next == 2) || (operation && operation != next)) {
      return -1;
    }
    operation = next;
    int right = group(p);
    if (right < 0) {
      return -1;
    }
    result = join(result, right, operation == 1);
  }
}

static int query(MediaParser p) {
  MediaParser start = p;
  int only = word(&p, "only");
  int invert = !only && word(&p, "not");
  char type[64];
  int result;
  if (name(&p, type, sizeof type)) {
    if (!strcmp(type, "and") || !strcmp(type, "or") || !strcmp(type, "not") ||
        !strcmp(type, "only")) {
      return -1;
    }
    result = !strcmp(type, "screen") || !strcmp(type, "all");
    space(&p);
    if (*p.text) {
      if (!word(&p, "and")) {
        return -1;
      }
      int right = condition(&p, 0);
      if (right < 0) {
        return -1;
      }
      result = join(result, right, 1);
    }
    if (invert) {
      result = negate(result);
    }
  } else {
    if (only) {
      return -1;
    }
    p = start;
    result = condition(&p, 1);
  }
  space(&p);
  return !*p.text ? result : -1;
}

int css_media_matches(const char *text, int width, int height) {
  int any = 0, depth = 0;
  const char *start = text;
  char quote = 0;
  for (const char *p = text;; p++) {
    if (!*p || (!depth && !quote && *p == ',')) {
      char part[512];
      size_t length = (size_t)(p - start);
      if (length < sizeof part) {
        memcpy(part, start, length);
        part[length] = 0;
        MediaParser parser = {.text = part, .width = width, .height = height};
        any |= query(parser) == MEDIA_TRUE;
      }
      if (!*p) {
        return any;
      }
      start = p + 1;
    } else if (*p == '\\' && p[1]) {
      p++;
    } else if (quote) {
      if (*p == quote) {
        quote = 0;
      }
    } else if (*p == '"' || *p == '\'') {
      quote = *p;
    } else if (*p == '(') {
      depth++;
    } else if (*p == ')') {
      depth--;
    }
  }
}

int css_container_size_matches(const char *text, int width, int height, int vertical) {
  MediaParser p = {.text = text,
                   .width = width,
                   .height = height,
                   .vertical = vertical,
                   .container = 1};
  int result = condition(&p, 1);
  space(&p);
  return !*p.text && result == MEDIA_TRUE;
}
