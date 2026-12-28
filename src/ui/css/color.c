#include "color.h"
#include "numeric.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

/* The CSS named colors, in CSS Color 4 order. */
static const struct {
  const char *name;
  unsigned rgb;
} named_colors[] = {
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

typedef struct {
  const char *cursor;
  CssLexeme token;
  int space;
  unsigned depth;
  const Style *style, *parent;
} Parser;

typedef struct {
  double v;
  CssNumericUnit unit;
  int missing;
} Channel;

typedef struct {
  double rgb[3], alpha;
  unsigned missing;
} Color;

static double clamp(double value, double maximum) {
  return fmin(maximum, fmax(0, value));
}

static void next(Parser *p) {
  p->space = 0;
  do {
    css_token_next(&p->cursor, &p->token);
    if (p->token.kind == CSS_TOKEN_WHITESPACE) {
      p->space = 1;
    }
  } while (p->token.kind == CSS_TOKEN_WHITESPACE);
  if (p->token.kind == CSS_TOKEN_DELIM && p->token.text[0] == '/') {
    p->token.kind = (CssTokenKind)'/';
  }
}

static int is(const Parser *p, const char *name) {
  return p->token.kind == CSS_TOKEN_IDENT && !strcasecmp(p->token.text, name);
}

static int take(Parser *p, int kind) {
  if ((int)p->token.kind != kind) {
    return 0;
  }
  next(p);
  return 1;
}

static int component(Parser *p, Channel *out) {
  *out = (Channel){0};
  if (is(p, "none")) {
    out->missing = 1;
    next(p);
    return 1;
  }
  if (p->token.kind == CSS_TOKEN_NUMBER || p->token.kind == CSS_TOKEN_PERCENTAGE) {
    out->v = p->token.number;
    out->unit =
        p->token.kind == CSS_TOKEN_PERCENTAGE ? CSS_NUM_PERCENT : CSS_NUM_NUMBER;
    next(p);
    return isfinite(out->v);
  }
  const char *start = p->token.start;
  size_t length = p->token.length;
  if (p->token.kind == CSS_TOKEN_FUNCTION) {
    unsigned depth = 1;
    do {
      next(p);
      if (!p->token.kind) {
        return 0;
      }
      if (p->token.kind == CSS_TOKEN_FUNCTION || (int)p->token.kind == '(') {
        depth++;
      } else if ((int)p->token.kind == ')') {
        depth--;
      }
    } while (depth);
    length = (size_t)(p->cursor - start);
  } else if (p->token.kind != CSS_TOKEN_DIMENSION) {
    return 0;
  }
  char text[512];
  if (length >= sizeof text) {
    return 0;
  }
  memcpy(text, start, length);
  text[length] = 0;
  CssNumeric value;
  const CssNumericContext context = {16, 16, 1000, 760, 0};
  if (!css_numeric_calculate(text, &context, &value)) {
    return 0;
  }
  out->v = isnan(value.value) ? 0 : value.value;
  out->unit = value.unit;
  next(p);
  return 1;
}

static int scalar(Channel c) {
  return c.unit == CSS_NUM_NUMBER || c.unit == CSS_NUM_PERCENT;
}

static int alpha(Parser *p, Color *color) {
  Channel c;
  if (!component(p, &c) || !scalar(c)) {
    return 0;
  }
  color->alpha = clamp(c.v / (c.unit == CSS_NUM_PERCENT ? 100 : 1), 1);
  if (c.missing) {
    color->missing |= 8;
  }
  return 1;
}

static double hue(double degrees) {
  if (!isfinite(degrees)) {
    return 0;
  }
  double h = fmod(degrees, 360);
  return h < 0 ? h + 360 : h;
}

static void hsl(double h, double s, double l, double rgb[3]) {
  h = hue(h) / 30;
  double a = s * fmin(l, 1 - l);
  const double offsets[] = {0, 8, 4};
  for (int i = 0; i < 3; i++) {
    double k = fmod(h + offsets[i], 12);
    rgb[i] = l - a * fmax(-1, fmin(fmin(k - 3, 9 - k), 1));
  }
}

static int rgb_hsl(Parser *p, Color *out, int cylindrical) {
  Channel c[3];
  if (!component(p, &c[0])) {
    return 0;
  }
  int legacy = (int)p->token.kind == ',';
  for (int i = 1; i < 3; i++) {
    if (legacy ? !take(p, ',') : !p->space) {
      return 0;
    }
    if (!component(p, &c[i])) {
      return 0;
    }
  }
  if (cylindrical) {
    if ((c[0].unit != CSS_NUM_NUMBER && c[0].unit != CSS_NUM_DEG) || !scalar(c[1]) ||
        !scalar(c[2])) {
      return 0;
    }
    if (legacy && (c[1].unit != CSS_NUM_PERCENT || c[2].unit != CSS_NUM_PERCENT)) {
      return 0;
    }
    hsl(c[0].v, clamp(c[1].v, 100) / 100, clamp(c[2].v, 100) / 100, out->rgb);
  } else {
    for (int i = 0; i < 3; i++) {
      if (!scalar(c[i]) || (legacy && c[i].unit != c[0].unit)) {
        return 0;
      }
      out->rgb[i] = clamp(c[i].v / (c[i].unit == CSS_NUM_PERCENT ? 100 : 255), 1);
      if (c[i].missing) {
        out->missing |= 1u << i;
      }
    }
  }
  for (int i = 0; i < 3; i++) {
    if (legacy && c[i].missing) {
      return 0;
    }
  }
  if ((int)p->token.kind == (legacy ? ',' : '/')) {
    next(p);
    if (!alpha(p, out) || (legacy && (out->missing & 8))) {
      return 0;
    }
  }
  return take(p, ')');
}

static void matrix(const double m[3][3], double value[3]) {
  double out[3] = {0};
  for (int i = 0; i < 3; i++) {
    for (int j = 0; j < 3; j++) {
      out[i] += m[i][j] * value[j];
    }
  }
  memcpy(value, out, sizeof out);
}

static double signed_power(double v, double power) {
  return copysign(pow(fabs(v), power), v);
}

static double linear_srgb(double v) {
  return fabs(v) <= .04045
             ? v / 12.92
             : signed_power((fabs(v) + .055) / 1.055, 2.4) * (v < 0 ? -1 : 1);
}

static double encoded_srgb(double v) {
  return fabs(v) <= .0031308 ? 12.92 * v
                             : copysign(1.055 * pow(fabs(v), 1 / 2.4) - .055, v);
}

/* Colorimetric conversions use the CSS Color 4 reference white points and
 * transfer functions: https://www.w3.org/TR/css-color-4/#color-conversion-code */
static void d50_to_d65(double xyz[3]) {
  static const double m[3][3] = {
      {.955473421488075, -.0230984549487647, .0632592432005707},
      {-.0283697093338637, 1.0099953980813, .0210414411919173},
      {.0123140148644819, -.02050764929889896, 1.33036592624212}};
  matrix(m, xyz);
}

static void xyz_to_srgb(double value[3]) {
  static const double m[3][3] = {
      {3.2409699419045226, -1.537383177570094, -.4986107602930034},
      {-.9692436362808796, 1.8759675015077202, .04155505740717559},
      {.05563007969699366, -.20397695888897652, 1.0569715142428786}};
  matrix(m, value);
  for (int i = 0; i < 3; i++) {
    value[i] = encoded_srgb(value[i]);
  }
}

static int predefined(const char *name, double v[3]) {
  if (!strcasecmp(name, "srgb")) {
    return 1;
  }
  if (!strcasecmp(name, "srgb-linear")) {
    for (int i = 0; i < 3; i++) {
      v[i] = encoded_srgb(v[i]);
    }
    return 1;
  }
  if (!strcasecmp(name, "xyz") || !strcasecmp(name, "xyz-d65")) {
    xyz_to_srgb(v);
    return 1;
  }
  if (!strcasecmp(name, "xyz-d50")) {
    d50_to_d65(v);
    xyz_to_srgb(v);
    return 1;
  }
  int p3 = !strcasecmp(name, "display-p3"),
      p3_linear = !strcasecmp(name, "display-p3-linear"),
      a98 = !strcasecmp(name, "a98-rgb"), prophoto = !strcasecmp(name, "prophoto-rgb"),
      rec2020 = !strcasecmp(name, "rec2020");
  if (!p3 && !p3_linear && !a98 && !prophoto && !rec2020) {
    return 0;
  }
  for (int i = 0; i < 3; i++) {
    if (p3) {
      v[i] = linear_srgb(v[i]);
    } else if (a98) {
      v[i] = signed_power(v[i], 563.0 / 256);
    } else if (prophoto) {
      v[i] = fabs(v[i]) <= .03125 ? v[i] / 16 : signed_power(v[i], 1.8);
    } else if (rec2020) {
      const double a = 1.09929682680944, b = .018053968510807;
      v[i] = fabs(v[i]) < b * 4.5
                 ? v[i] / 4.5
                 : copysign(pow((fabs(v[i]) + a - 1) / a, 1 / .45), v[i]);
    }
  }
  static const double matrices[4][3][3] = {
      {{.4865709486482162, .26566769316909306, .1982172852343625},
       {.2289745640697488, .6917385218365064, .079286914093745},
       {0, .04511338185890264, 1.043944368900976}},
      {{.5766690429101305, .1855582379065463, .1882286462349947},
       {.2973449752505361, .6273635662554661, .0752914584939979},
       {.0270313613864123, .0706888525358272, .9913375368376388}},
      {{.7977666449006423, .13518129740053308, .0313477341283922},
       {.2880748288194013, .711835234241873, .00008993693872564},
       {0, 0, .8251046025104601}},
      {{.6369580483012914, .14461690358620832, .1688809751641721},
       {.2627002120112671, .6779980715188708, .059301716469862},
       {0, .02807269304908743, 1.060985057710791}}};
  matrix(matrices[p3 || p3_linear ? 0 : a98 ? 1 : prophoto ? 2 : 3], v);
  if (prophoto) {
    d50_to_d65(v);
  }
  xyz_to_srgb(v);
  return 1;
}

void css_display_p3_to_srgb(double rgb[3]) {
  predefined("display-p3", rgb);
}

static double lab_inverse(double v) {
  double cube = v * v * v;
  return cube > 216.0 / 24389 ? cube : (116 * v - 16) / (24389.0 / 27);
}

static int modern_color(Parser *p, const char *name, Color *out) {
  char space[64] = {0};
  int color = !strcasecmp(name, "color"), hwb = !strcasecmp(name, "hwb"),
      ok = !strcasecmp(name, "oklab") || !strcasecmp(name, "oklch"),
      polar = !strcasecmp(name, "lch") || !strcasecmp(name, "oklch");
  if (color) {
    if (p->token.kind != CSS_TOKEN_IDENT || strlen(p->token.text) >= sizeof space) {
      return 0;
    }
    strcpy(space, p->token.text);
    next(p);
    if (!p->space) {
      return 0;
    }
  }
  Channel c[3];
  for (int i = 0; i < 3; i++) {
    if ((i && !p->space) || !component(p, &c[i])) {
      return 0;
    }
    if ((hwb && i == 0) || (polar && i == 2)) {
      if (c[i].unit != CSS_NUM_DEG && c[i].unit != CSS_NUM_NUMBER) {
        return 0;
      }
    } else if (!scalar(c[i])) {
      return 0;
    }
  }
  if (take(p, '/')) {
    if (!alpha(p, out)) {
      return 0;
    }
  }
  if (!take(p, ')')) {
    return 0;
  }
  if (hwb) {
    double white = clamp(c[1].v, 100) / 100, black = clamp(c[2].v, 100) / 100;
    hsl(c[0].v, 1, .5, out->rgb);
    for (int i = 0; i < 3; i++) {
      out->rgb[i] = white + black >= 1 ? white / (white + black)
                                       : out->rgb[i] * (1 - white - black) + white;
    }
  } else if (color) {
    for (int i = 0; i < 3; i++) {
      out->rgb[i] = c[i].v / (c[i].unit == CSS_NUM_PERCENT ? 100 : 1);
      if (!strcasecmp(space, "srgb") && c[i].missing) {
        out->missing |= 1u << i;
      }
    }
    if (!predefined(space, out->rgb)) {
      return 0;
    }
  } else {
    double l = c[0].v / (ok && c[0].unit == CSS_NUM_PERCENT ? 100 : 1);
    l = clamp(l, ok ? 1 : 100);
    double a = c[1].v * (c[1].unit == CSS_NUM_PERCENT ? (ok      ? .004
                                                         : polar ? 1.5
                                                                 : 1.25)
                                                      : 1);
    double b =
        c[2].v * (!polar && c[2].unit == CSS_NUM_PERCENT ? (ok ? .004 : 1.25) : 1);
    if (polar) {
      a = fmax(0, a);
      double angle = hue(b) * 3.14159265358979323846 / 180;
      b = a * sin(angle);
      a *= cos(angle);
    }
    if (ok) {
      double m = l - .1055613458 * a - .0638541728 * b,
             s = l - .0894841775 * a - 1.291485548 * b;
      l += .3963377774 * a + .2158037573 * b;
      l = l * l * l;
      m = m * m * m;
      s = s * s * s;
      out->rgb[0] = encoded_srgb(4.0767416621 * l - 3.3077115913 * m + .2309699292 * s);
      out->rgb[1] =
          encoded_srgb(-1.2684380046 * l + 2.6097574011 * m - .3413193965 * s);
      out->rgb[2] = encoded_srgb(-.0041960863 * l - .7034186147 * m + 1.707614701 * s);
    } else {
      double f = (l + 16) / 116;
      out->rgb[0] = .9642956764295677 * lab_inverse(f + a / 500);
      out->rgb[1] = lab_inverse(f);
      out->rgb[2] = .8251046025104601 * lab_inverse(f - b / 200);
      d50_to_d65(out->rgb);
      xyz_to_srgb(out->rgb);
    }
  }
  return 1;
}

static int parse(Parser *, Color *);

static int mix(Parser *p, Color *out) {
  if (!is(p, "in")) {
    return 0;
  }
  next(p);
  int linear = is(p, "srgb-linear");
  if (!p->space || (!linear && !is(p, "srgb"))) {
    return 0;
  }
  next(p);
  Color colors[2];
  double weights[2] = {-1, -1};
  for (int i = 0; i < 2; i++) {
    if (!take(p, ',') || !parse(p, &colors[i])) {
      return 0;
    }
    if (p->token.kind == CSS_TOKEN_PERCENTAGE) {
      if (!p->space || p->token.number < 0 || p->token.number > 100) {
        return 0;
      }
      weights[i] = p->token.number;
      next(p);
    }
  }
  if (!take(p, ')')) {
    return 0;
  }
  if (weights[0] < 0 && weights[1] < 0) {
    weights[0] = weights[1] = 50;
  } else if (weights[0] < 0) {
    weights[0] = 100 - weights[1];
  } else if (weights[1] < 0) {
    weights[1] = 100 - weights[0];
  }
  double sum = weights[0] + weights[1];
  if (sum <= 0 || !isfinite(sum)) {
    return 0;
  }
  double weight = weights[0] / sum;
  /* Missing sRGB channels borrow the corresponding component before premultiplication.
   */
  for (int i = 0; i < 4; i++) {
    double *a = i == 3 ? &colors[0].alpha : &colors[0].rgb[i],
           *b = i == 3 ? &colors[1].alpha : &colors[1].rgb[i];
    if (colors[0].missing & (1u << i)) {
      *a = *b;
    } else if (colors[1].missing & (1u << i)) {
      *b = *a;
    }
  }
  double a = colors[0].alpha * weight, b = colors[1].alpha * (1 - weight),
         opacity = a + b;
  out->alpha = opacity * fmin(1, sum / 100);
  for (int i = 0; i < 3; i++) {
    double first = colors[0].rgb[i], second = colors[1].rgb[i];
    if (linear) {
      first = linear_srgb(first);
      second = linear_srgb(second);
    }
    out->rgb[i] = opacity ? (first * a + second * b) / opacity : 0;
    if (linear) {
      out->rgb[i] = encoded_srgb(out->rgb[i]);
    }
  }
  return 1;
}

static int parse(Parser *p, Color *out) {
  if (++p->depth > 16 || p->token.truncated) {
    return 0;
  }
  *out = (Color){.alpha = 1};
  int valid = 0;
  if (p->token.kind == CSS_TOKEN_HASH) {
    const char *hex = p->token.text;
    size_t n = strlen(hex);
    if (n == 3 || n == 4 || n == 6 || n == 8) {
      unsigned channels[4] = {0, 0, 0, 255};
      valid = 1;
      for (size_t i = 0; i < n; i++) {
        char c = hex[i];
        int digit = c >= '0' && c <= '9'   ? c - '0'
                    : c >= 'a' && c <= 'f' ? c - 'a' + 10
                    : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                           : -1;
        if (digit < 0) {
          valid = 0;
          break;
        }
        if (n <= 4) {
          channels[i] = (unsigned)digit * 17;
        } else if (!(i % 2)) {
          channels[i / 2] = (unsigned)digit * 16;
        } else {
          channels[i / 2] += (unsigned)digit;
        }
      }
      for (int i = 0; i < 3; i++) {
        out->rgb[i] = channels[i] / 255.0;
      }
      out->alpha = channels[3] / 255.0;
    }
    next(p);
  } else if (p->token.kind == CSS_TOKEN_IDENT) {
    unsigned rgb = 0;
    if (is(p, "transparent")) {
      out->alpha = 0;
      valid = 1;
    } else if (is(p, "currentcolor")) {
      const Style *s =
          p->style && (p->style->flags & STYLE_COLOR) ? p->style : p->parent;
      if (s && (s->flags & STYLE_COLOR)) {
        rgb = (unsigned)s->color;
        out->alpha = style_background_alpha(s->color) / 255.0;
      }
      valid = 1;
    } else {
      for (size_t i = 0; i < sizeof named_colors / sizeof *named_colors; i++) {
        if (!strcasecmp(p->token.text, named_colors[i].name)) {
          rgb = named_colors[i].rgb;
          valid = 1;
          break;
        }
      }
    }
    for (int i = 0; i < 3; i++) {
      out->rgb[i] = ((rgb >> (16 - i * 8)) & 255) / 255.0;
    }
    next(p);
  } else if (p->token.kind == CSS_TOKEN_FUNCTION) {
    char name[512];
    strcpy(name, p->token.text);
    next(p);
    if (!strcasecmp(name, "rgb") || !strcasecmp(name, "rgba")) {
      valid = rgb_hsl(p, out, 0);
    } else if (!strcasecmp(name, "hsl") || !strcasecmp(name, "hsla")) {
      valid = rgb_hsl(p, out, 1);
    } else if (!strcasecmp(name, "hwb") || !strcasecmp(name, "lab") ||
               !strcasecmp(name, "lch") || !strcasecmp(name, "oklab") ||
               !strcasecmp(name, "oklch") || !strcasecmp(name, "color")) {
      valid = modern_color(p, name, out);
    } else if (!strcasecmp(name, "color-mix")) {
      valid = mix(p, out);
    }
  }
  p->depth--;
  return valid;
}

int css_color(const char *text, const Style *style, const Style *parent, unsigned *rgb,
              unsigned *opacity) {
  if (!text || strlen(text) >= 512) {
    return 0;
  }
  Parser p = {.cursor = text, .style = style, .parent = parent};
  Color color;
  next(&p);
  if (!parse(&p, &color) || p.token.kind) {
    return 0;
  }
  unsigned result = 0;
  for (int i = 0; i < 3; i++) {
    if (!isfinite(color.rgb[i])) {
      return 0;
    }
    result = result << 8 | (unsigned)lround(clamp(color.rgb[i], 1) * 255);
  }
  if (!isfinite(color.alpha)) {
    return 0;
  }
  *rgb = result;
  *opacity = (unsigned)lround(clamp(color.alpha, 1) * 255);
  return 1;
}
