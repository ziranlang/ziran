#include "internal.h"
#include "color.h"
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

static int shadow_color(const char *value, unsigned *argb, const Style *style,
                        const Style *parent) {
  unsigned rgb, alpha;
  if (!css_color(value, style, parent, &rgb, &alpha)) {
    return 0;
  }
  *argb = rgb | alpha << 24;
  return 1;
}

int css_shadows(const char *value, BoxShadows *out, const Style *style,
                const Style *parent) {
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
    int count = 0, has_color = 0, parted = 0;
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
        if (count == 4 || parted) {
          return 0;
        }
        lengths[count++] = px;
        continue;
      }
      parted = count > 0;
      if (!strcasecmp(token, "inset")) {
        if (shadow.inset) {
          return 0;
        }
        shadow.inset = 1;
      } else {
        if (has_color || !shadow_color(token, &shadow.color, style, parent)) {
          return 0;
        }
        has_color = 1;
      }
    }
    if (count < 2 || lengths[2] < 0 || lengths[2] > 128 ||
        (!has_color && !shadow_color("currentcolor", &shadow.color, style, parent))) {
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
