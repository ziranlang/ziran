/* CSS colors accepted by three.js Color: hex, rgb()/hsl() and named keywords. */
#include "scene3d.h"
#include "../numeric_text.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  const char *name;
  unsigned rgb;
} NamedColor;

static const NamedColor named_colors[] = {
    {"aliceblue", 0xf0f8ff},
    {"antiquewhite", 0xfaebd7},
    {"aqua", 0x00ffff},
    {"aquamarine", 0x7fffd4},
    {"azure", 0xf0ffff},
    {"beige", 0xf5f5dc},
    {"bisque", 0xffe4c4},
    {"black", 0x000000},
    {"blanchedalmond", 0xffebcd},
    {"blue", 0x0000ff},
    {"blueviolet", 0x8a2be2},
    {"brown", 0xa52a2a},
    {"burlywood", 0xdeb887},
    {"cadetblue", 0x5f9ea0},
    {"chartreuse", 0x7fff00},
    {"chocolate", 0xd2691e},
    {"coral", 0xff7f50},
    {"cornflowerblue", 0x6495ed},
    {"cornsilk", 0xfff8dc},
    {"crimson", 0xdc143c},
    {"cyan", 0x00ffff},
    {"darkblue", 0x00008b},
    {"darkcyan", 0x008b8b},
    {"darkgoldenrod", 0xb8860b},
    {"darkgray", 0xa9a9a9},
    {"darkgreen", 0x006400},
    {"darkgrey", 0xa9a9a9},
    {"darkkhaki", 0xbdb76b},
    {"darkmagenta", 0x8b008b},
    {"darkolivegreen", 0x556b2f},
    {"darkorange", 0xff8c00},
    {"darkorchid", 0x9932cc},
    {"darkred", 0x8b0000},
    {"darksalmon", 0xe9967a},
    {"darkseagreen", 0x8fbc8f},
    {"darkslateblue", 0x483d8b},
    {"darkslategray", 0x2f4f4f},
    {"darkslategrey", 0x2f4f4f},
    {"darkturquoise", 0x00ced1},
    {"darkviolet", 0x9400d3},
    {"deeppink", 0xff1493},
    {"deepskyblue", 0x00bfff},
    {"dimgray", 0x696969},
    {"dimgrey", 0x696969},
    {"dodgerblue", 0x1e90ff},
    {"firebrick", 0xb22222},
    {"floralwhite", 0xfffaf0},
    {"forestgreen", 0x228b22},
    {"fuchsia", 0xff00ff},
    {"gainsboro", 0xdcdcdc},
    {"ghostwhite", 0xf8f8ff},
    {"gold", 0xffd700},
    {"goldenrod", 0xdaa520},
    {"gray", 0x808080},
    {"green", 0x008000},
    {"greenyellow", 0xadff2f},
    {"grey", 0x808080},
    {"honeydew", 0xf0fff0},
    {"hotpink", 0xff69b4},
    {"indianred", 0xcd5c5c},
    {"indigo", 0x4b0082},
    {"ivory", 0xfffff0},
    {"khaki", 0xf0e68c},
    {"lavender", 0xe6e6fa},
    {"lavenderblush", 0xfff0f5},
    {"lawngreen", 0x7cfc00},
    {"lemonchiffon", 0xfffacd},
    {"lightblue", 0xadd8e6},
    {"lightcoral", 0xf08080},
    {"lightcyan", 0xe0ffff},
    {"lightgoldenrodyellow", 0xfafad2},
    {"lightgray", 0xd3d3d3},
    {"lightgreen", 0x90ee90},
    {"lightgrey", 0xd3d3d3},
    {"lightpink", 0xffb6c1},
    {"lightsalmon", 0xffa07a},
    {"lightseagreen", 0x20b2aa},
    {"lightskyblue", 0x87cefa},
    {"lightslategray", 0x778899},
    {"lightslategrey", 0x778899},
    {"lightsteelblue", 0xb0c4de},
    {"lightyellow", 0xffffe0},
    {"lime", 0x00ff00},
    {"limegreen", 0x32cd32},
    {"linen", 0xfaf0e6},
    {"magenta", 0xff00ff},
    {"maroon", 0x800000},
    {"mediumaquamarine", 0x66cdaa},
    {"mediumblue", 0x0000cd},
    {"mediumorchid", 0xba55d3},
    {"mediumpurple", 0x9370db},
    {"mediumseagreen", 0x3cb371},
    {"mediumslateblue", 0x7b68ee},
    {"mediumspringgreen", 0x00fa9a},
    {"mediumturquoise", 0x48d1cc},
    {"mediumvioletred", 0xc71585},
    {"midnightblue", 0x191970},
    {"mintcream", 0xf5fffa},
    {"mistyrose", 0xffe4e1},
    {"moccasin", 0xffe4b5},
    {"navajowhite", 0xffdead},
    {"navy", 0x000080},
    {"oldlace", 0xfdf5e6},
    {"olive", 0x808000},
    {"olivedrab", 0x6b8e23},
    {"orange", 0xffa500},
    {"orangered", 0xff4500},
    {"orchid", 0xda70d6},
    {"palegoldenrod", 0xeee8aa},
    {"palegreen", 0x98fb98},
    {"paleturquoise", 0xafeeee},
    {"palevioletred", 0xdb7093},
    {"papayawhip", 0xffefd5},
    {"peachpuff", 0xffdab9},
    {"peru", 0xcd853f},
    {"pink", 0xffc0cb},
    {"plum", 0xdda0dd},
    {"powderblue", 0xb0e0e6},
    {"purple", 0x800080},
    {"rebeccapurple", 0x663399},
    {"red", 0xff0000},
    {"rosybrown", 0xbc8f8f},
    {"royalblue", 0x4169e1},
    {"saddlebrown", 0x8b4513},
    {"salmon", 0xfa8072},
    {"sandybrown", 0xf4a460},
    {"seagreen", 0x2e8b57},
    {"seashell", 0xfff5ee},
    {"sienna", 0xa0522d},
    {"silver", 0xc0c0c0},
    {"skyblue", 0x87ceeb},
    {"slateblue", 0x6a5acd},
    {"slategray", 0x708090},
    {"slategrey", 0x708090},
    {"snow", 0xfffafa},
    {"springgreen", 0x00ff7f},
    {"steelblue", 0x4682b4},
    {"tan", 0xd2b48c},
    {"teal", 0x008080},
    {"thistle", 0xd8bfd8},
    {"tomato", 0xff6347},
    {"turquoise", 0x40e0d0},
    {"violet", 0xee82ee},
    {"wheat", 0xf5deb3},
    {"white", 0xffffff},
    {"whitesmoke", 0xf5f5f5},
    {"yellow", 0xffff00},
    {"yellowgreen", 0x9acd32},
};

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

  size_t low = 0, high = sizeof named_colors / sizeof *named_colors;
  while (low < high) {
    size_t middle = (low + high) / 2;
    int order = strcmp(text, named_colors[middle].name);
    if (!order) {
      unpack(named_colors[middle].rgb, rgb);
      return 1;
    }
    if (order < 0) {
      high = middle;
    } else {
      low = middle + 1;
    }
  }
  return 0;
}
