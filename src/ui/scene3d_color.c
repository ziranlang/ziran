/* CSS colors accepted by three.js Color: hex, rgb()/hsl() and named keywords. */
#include "scene3d.h"
#include "../numeric_text.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "../../modules/color/names.h"

static int hex_digit(int c) {
  c = tolower(c);
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  if (c >= 'a' && c <= 'f') {
    return c - 'a' + 10;
  }
  return -1;
}

static void unpack(unsigned rgb, float out[3]) {
  out[0] = (float)((rgb >> 16) & 255) / 255.0f;
  out[1] = (float)((rgb >> 8) & 255) / 255.0f;
  out[2] = (float)(rgb & 255) / 255.0f;
}

static int parse_hex(const char *text, float rgb[3]) {
  size_t length = strlen(text);
  if (length != 3 && length != 6) {
    return 0;
  }
  unsigned value = 0;
  for (size_t i = 0; i < length; i++) {
    int digit = hex_digit((unsigned char)text[i]);
    if (digit < 0) {
      return 0;
    }
    value = length == 3 ? (value << 8) | (unsigned)(digit * 17)
                        : (value << 4) | (unsigned)digit;
  }
  unpack(value, rgb);
  return 1;
}

static int parse_components(const char *text, double values[3], int percent[3]) {
  const char *p = text;
  for (int i = 0; i < 3; i++) {
    while (isspace((unsigned char)*p) || (i && *p == ',')) {
      p++;
    }
    char *end;
    values[i] = ascii_strtod(p, &end);
    if (end == p || !isfinite(values[i])) {
      return 0;
    }
    p = end;
    percent[i] = *p == '%';
    if (percent[i]) {
      p++;
    }
  }
  while (isspace((unsigned char)*p)) {
    p++;
  }
  return *p == ')' && p[1] == 0;
}

static double clamp01(double value) {
  return value < 0 ? 0 : value > 1 ? 1 : value;
}

static double hue_to_rgb(double p, double q, double t) {
  if (t < 0) {
    t += 1;
  }
  if (t > 1) {
    t -= 1;
  }
  if (t < 1.0 / 6) {
    return p + (q - p) * 6 * t;
  }
  if (t < 0.5) {
    return q;
  }
  if (t < 2.0 / 3) {
    return p + (q - p) * 6 * (2.0 / 3 - t);
  }
  return p;
}

int scene3d_css_color(const char *text, float rgb[3]) {
  if (text[0] == '#') {
    return parse_hex(text + 1, rgb);
  }

  if (!strncmp(text, "rgb(", 4)) {
    double values[3];
    int percent[3];
    if (!parse_components(text + 4, values, percent)) {
      return 0;
    }
    for (int i = 0; i < 3; i++) {
      rgb[i] = (float)clamp01(percent[i] ? values[i] / 100 : values[i] / 255);
    }
    return 1;
  }

  if (!strncmp(text, "hsl(", 4)) {
    double values[3];
    int percent[3];
    if (!parse_components(text + 4, values, percent) || percent[0] || !percent[1] ||
        !percent[2]) {
      return 0;
    }
    double h = fmod(values[0] / 360, 1);
    if (h < 0) {
      h += 1;
    }
    double s = clamp01(values[1] / 100), l = clamp01(values[2] / 100);
    double q = l <= 0.5 ? l * (1 + s) : l + s - l * s;
    double p = 2 * l - q;
    rgb[0] = (float)hue_to_rgb(p, q, h + 1.0 / 3);
    rgb[1] = (float)hue_to_rgb(p, q, h);
    rgb[2] = (float)hue_to_rgb(p, q, h - 1.0 / 3);
    return 1;
  }

  int named = zx_color_named(text, 0);
  if (named >= 0) {
    unpack((unsigned)named, rgb);
    return 1;
  }
  return 0;
}
