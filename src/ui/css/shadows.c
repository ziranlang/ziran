#include "internal.h"
#include <math.h>

static int length(const char *s, float *result, int *relative) {
  char *end;
  float n = ascii_strtof(s, &end);
  if (end == s || !isfinite(n)) {
    return 0;
  }
  *relative = !*end;
  if (!strcmp(end, "rem")) {
    n *= 16;
    end += 3;
  } else if (!strcmp(end, "px")) {
    end += 2;
  }
  if (*end || n < -32768 || n > 32767) {
    return 0;
  }
  *result = n;
  return 1;
}

static int shadow_color(const char *s, unsigned int *color) {
  if (*s == '#') {
    size_t n = strlen(++s);
    if (n != 6 && n != 8) {
      return 0;
    }
    for (size_t i = 0; i < n; i++) {
      if (!isxdigit((unsigned char)s[i])) {
        return 0;
      }
    }
    unsigned int c = (unsigned int)strtoul(s, NULL, 16);
    *color = n == 8 ? (c >> 8) | (c << 24) : c | 0xff000000u;
    return 1;
  }
  int r, g, b, n = 0;
  float a = 1;
  NumericLocale locale = numeric_locale_enter();
  int parsed = sscanf(s, "rgba(%d,%d,%d,%f)%n", &r, &g, &b, &a, &n) == 4 ||
               sscanf(s, "rgb(%d,%d,%d)%n", &r, &g, &b, &n) == 3;
  numeric_locale_leave(locale);
  if (!parsed) {
    return 0;
  }
  if (s[n] || r < 0 || r > 255 || g < 0 || g > 255 || b < 0 || b > 255 ||
      !isfinite(a) || a < 0 || a > 1) {
    return 0;
  }
  *color = ((unsigned)(a * 255 + .5f) << 24) | ((unsigned)r << 16) |
           ((unsigned)g << 8) | (unsigned)b;
  return 1;
}

int css_shadows(const char *value, BoxShadows *out) {
  *out = (BoxShadows){0};
  if (!strcmp(value, "none")) {
    return 1;
  }
  while (*value) {
    if (out->count == 3) {
      return 0;
    }
    BoxShadow shadow = {0};
    float lengths[4] = {0};
    int count = 0, has_color = 0;
    while (*value && *value != ',') {
      while (isspace((unsigned char)*value)) {
        value++;
      }
      if (!*value || *value == ',') {
        break;
      }
      const char *start = value;
      int depth = 0;
      do {
        if (*value == '(') {
          depth++;
        }
        if (*value == ')') {
          depth--;
        }
        value++;
      } while (*value && (depth || (!isspace((unsigned char)*value) && *value != ',')));
      size_t n = (size_t)(value - start);
      char token[128];
      if (n >= sizeof token) {
        return 0;
      }
      memcpy(token, start, n);
      token[n] = 0;
      int relative = 0;
      float px;
      if (length(token, &px, &relative)) {
        if (count == 4) {
          return 0;
        }
        lengths[count++] = px;
      } else {
        if (has_color || !shadow_color(token, &shadow.color)) {
          return 0;
        }
        has_color = 1;
      }
    }
    if (count < 2 || !has_color || lengths[2] < 0 || lengths[2] > 128) {
      return 0;
    }
    shadow.x = (short)roundf(lengths[0]);
    shadow.y = (short)roundf(lengths[1]);
    shadow.blur = (short)roundf(lengths[2]);
    shadow.spread = (short)roundf(lengths[3]);
    out->layers[out->count++] = shadow;
    if (*value == ',') {
      value++;
      if (!*value) {
        return 0;
      }
    }
  }
  return out->count > 0;
}
