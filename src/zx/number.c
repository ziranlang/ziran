#include "runtime.h"
#include "../numeric_text.h"
#include "../../modules/math/digits.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Number::toString(10): the shortest round-trip digits from the shared math
 * core, laid out in fixed notation for exponents in [-6, 21) and in
 * exponential notation otherwise. */
void zx_format_number(double n, char *s, size_t cap) {
  if (isnan(n)) {
    snprintf(s, cap, "NaN");
    return;
  }
  if (isinf(n)) {
    snprintf(s, cap, "%sInfinity", n < 0 ? "-" : "");
    return;
  }
  /* Integer fields dominate persisted snapshots. Avoid digit generation for
   * each date and timestamp. Unsigned subtraction also handles INT32_MIN. */
  if (cap >= 12 && n >= INT32_MIN && n <= INT32_MAX && (double)(int32_t)n == n) {
    int32_t integer = (int32_t)n;
    uint32_t magnitude = (uint32_t)integer;
    if (integer < 0) {
      *s++ = '-';
      magnitude = 0u - magnitude;
    }
    char digits[10];
    size_t length = 0;
    do {
      digits[length++] = (char)('0' + magnitude % 10);
      magnitude /= 10;
    } while (magnitude);
    while (length) {
      *s++ = digits[--length];
    }
    *s = 0;
    return;
  }
  if (!n) {
    snprintf(s, cap, "0");
    return;
  }
  char digits[18], text[40];
  int point, count = ziran_shortest_digits(fabs(n), digits, &point);
  size_t at = 0;
  if (n < 0) {
    text[at++] = '-';
  }
  if (point > 21 || point <= -6) {
    text[at++] = digits[0];
    if (count > 1) {
      text[at++] = '.';
      memcpy(text + at, digits + 1, (size_t)count - 1);
      at += (size_t)count - 1;
    }
    at += (size_t)snprintf(text + at, sizeof text - at, "e%c%d", point > 0 ? '+' : '-',
                           abs(point - 1));
  } else if (point <= 0) {
    text[at++] = '0';
    text[at++] = '.';
    for (int i = 0; i < -point; i++) {
      text[at++] = '0';
    }
    memcpy(text + at, digits, (size_t)count);
    at += (size_t)count;
  } else {
    for (int i = 0; i < point || i < count; i++) {
      if (i == point) {
        text[at++] = '.';
      }
      text[at++] = i < count ? digits[i] : '0';
    }
  }
  text[at] = 0;
  snprintf(s, cap, "%s", text);
}

static int space(uint16_t c) {
  return (c >= 9 && c <= 13) || c == 32 || c == 0xa0 || c == 0x1680 ||
         (c >= 0x2000 && c <= 0x200a) || c == 0x2028 || c == 0x2029 || c == 0x202f ||
         c == 0x205f || c == 0x3000 || c == 0xfeff;
}

static int digit(char c) {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  if (c >= 'a' && c <= 'z') {
    return c - 'a' + 10;
  }
  if (c >= 'A' && c <= 'Z') {
    return c - 'A' + 10;
  }
  return -1;
}

/* Keep 53 significant bits, then round once using the guard and sticky bits. */
static double radix_number(const char *s, size_t n, int width) {
  if (!n) {
    return NAN;
  }
  uint64_t mantissa = 0;
  int bits = 0, guard = 0, sticky = 0;
  for (size_t i = 0; i < n; i++) {
    int d = digit(s[i]);
    if (d < 0 || d >= (1 << width)) {
      return NAN;
    }
    for (int k = width - 1; k >= 0; k--) {
      int bit = (d >> k) & 1;
      if (!bits && !bit) {
        continue;
      }
      if (bits < 1025) {
        bits++;
      }
      if (bits <= 53) {
        mantissa = (mantissa << 1) | bit;
      } else if (bits == 54) {
        guard = bit;
      } else {
        sticky |= bit;
      }
    }
  }
  if (bits > 1024) {
    return INFINITY;
  }
  if (guard && (sticky || (mantissa & 1))) {
    mantissa++;
  }
  return ldexp((double)mantissa, bits > 53 ? bits - 53 : 0);
}

static int decimal_digit(char c) {
  return c >= '0' && c <= '9';
}

static double decimal_number(const char *s, size_t n) {
  size_t i = s[0] == '+' || s[0] == '-' ? 1 : 0;
  if (n - i == 8 && !memcmp(s + i, "Infinity", 8)) {
    return s[0] == '-' ? -INFINITY : INFINITY;
  }
  size_t digits = 0;
  while (i < n && decimal_digit(s[i])) {
    i++;
    digits++;
  }
  if (i < n && s[i] == '.') {
    i++;
    while (i < n && decimal_digit(s[i])) {
      i++;
      digits++;
    }
  }
  if (!digits) {
    return NAN;
  }
  if (i < n && (s[i] == 'e' || s[i] == 'E')) {
    i++;
    if (i < n && (s[i] == '+' || s[i] == '-')) {
      i++;
    }
    size_t first = i;
    while (i < n && decimal_digit(s[i])) {
      i++;
    }
    if (first == i) {
      return NAN;
    }
  }
  if (i != n) {
    return NAN;
  }
  return ascii_strtod(s, NULL);
}

/* StringNumericLiteral has Unicode trim, no separators, and unsigned radix forms. */
static double string_number(const ZxHeap *string) {
  size_t start = 0, end = string->length;
  while (start < end && space(string->text[start])) {
    start++;
  }
  while (end > start && space(string->text[end - 1])) {
    end--;
  }
  if (start == end) {
    return 0;
  }
  size_t n = end - start;
  char *text = malloc(n + 1);
  if (!text) {
    zx_error("out of memory");
  }
  for (size_t i = 0; i < n; i++) {
    uint16_t c = string->text[start + i];
    if (!c || c > 127) {
      free(text);
      return NAN;
    }
    text[i] = (char)c;
  }
  text[n] = 0;
  int width = n >= 2 && text[0] == '0' ? (text[1] == 'x' || text[1] == 'X'   ? 4
                                          : text[1] == 'o' || text[1] == 'O' ? 3
                                          : text[1] == 'b' || text[1] == 'B' ? 1
                                                                             : 0)
                                       : 0;
  double result =
      width ? radix_number(text + 2, n - 2, width) : decimal_number(text, n);
  free(text);
  return result;
}

ZxValue zx_builtin_number(ZxRuntime *r, const ZxValue *args, size_t n) {
  (void)r;
  if (!n) {
    return zx_number(0);
  }
  switch (args[0].type) {
  case ZX_NUMBER:
  case ZX_BOOLEAN:
    return zx_number(args[0].number);
  case ZX_NULL:
    return zx_number(0);
  case ZX_VOID:
    return zx_number(NAN);
  case ZX_STRING:
    return zx_number(string_number(args[0].heap));
  default:
    zx_throw_error(r, ZX_BUILTIN_TYPE_ERROR, "Number requires a primitive value");
  }
}

/* parseFloat consumes a decimal prefix. Incomplete exponents stop at the 'e',
 * and C's extra strtod spellings (notably hex and inf) are not JS decimals. */
static double parse_float_prefix(char *text, size_t n) {
  size_t i = text[0] == '+' || text[0] == '-';
  if (n - i >= 8 && !memcmp(text + i, "Infinity", 8)) {
    return text[0] == '-' ? -INFINITY : INFINITY;
  }
  size_t first = i;
  while (decimal_digit(text[i])) {
    i++;
  }
  int has_digits = i > first;
  if (text[i] == '.') {
    first = ++i;
    while (decimal_digit(text[i])) {
      i++;
    }
    has_digits |= i > first;
  }
  if (!has_digits) {
    return NAN;
  }
  if (text[i] == 'e' || text[i] == 'E') {
    size_t exponent = i++;
    if (text[i] == '+' || text[i] == '-') {
      i++;
    }
    first = i;
    while (decimal_digit(text[i])) {
      i++;
    }
    if (first == i) {
      i = exponent;
    }
  }
  text[i] = 0;
  return ascii_strtod(text, NULL);
}

static double parse_integer_prefix(char *text, uint32_t radix) {
  int negative = *text == '-';
  if (negative || *text == '+') {
    text++;
  }
  if ((radix == 0 || radix == 16) && text[0] == '0' &&
      (text[1] == 'x' || text[1] == 'X')) {
    radix = 16;
    text += 2;
  }
  if (!radix) {
    radix = 10;
  }
  if (radix < 2 || radix > 36) {
    return NAN;
  }
  size_t count = 0;
  while ((unsigned)digit(text[count]) < radix) {
    count++;
  }
  if (!count) {
    return NAN;
  }
  text[count] = 0;
  double magnitude = 0;
  if (radix == 10) {
    magnitude = ascii_strtod(text, NULL);
  } else if (!(radix & (radix - 1))) {
    int width = 0;
    while ((radix >>= 1)) {
      width++;
    }
    magnitude = radix_number(text, count, width);
  } else {
    for (size_t i = 0; i < count; i++) {
      magnitude = magnitude * radix + digit(text[i]);
    }
  }
  return negative ? -magnitude : magnitude;
}

ZxValue zx_parse_number(ZxValue value, int integer, uint32_t radix) {
  const ZxHeap *string = value.heap;
  size_t first = 0;
  while (first < string->length && space(string->text[first])) {
    first++;
  }
  char *text = malloc(string->length - first + 1);
  if (!text) {
    zx_error("out of memory");
  }
  size_t used = 0;
  while (first < string->length && string->text[first] && string->text[first] <= 127) {
    text[used++] = (char)string->text[first++];
  }
  text[used] = 0;
  double number =
      integer ? parse_integer_prefix(text, radix) : parse_float_prefix(text, used);
  free(text);
  return zx_number(number);
}

/* Convert the integer significand by shifting one binary digit at a time.
 * Keeping all integer digits avoids a lossy double division for large values. */
ZxValue zx_radix_string(ZxRuntime *r, double number, double base) {
  base = trunc(base);
  if (!(base >= 2 && base <= 36)) {
    zx_throw_error(r, ZX_BUILTIN_RANGE_ERROR, "number radix must be between 2 and 36");
  }
  if (base == 10 || !isfinite(number) || number == 0) {
    return zx_text(r, zx_number(number));
  }
  static const char alphabet[] = "0123456789abcdefghijklmnopqrstuvwxyz";
  unsigned radix = (unsigned)base;
  double value = fabs(number);
  int exponent;
  double mantissa = frexp(value, &exponent);
  unsigned char digits[1025] = {0};
  size_t count = 1;
  for (int bit = 0; bit < exponent; bit++) {
    mantissa *= 2;
    unsigned carry = (unsigned)mantissa;
    mantissa -= carry;
    for (size_t i = 0; i < count; i++) {
      unsigned next = digits[i] * 2u + carry;
      digits[i] = next % radix;
      carry = next / radix;
    }
    if (carry) {
      digits[count++] = carry;
    }
  }
  char result[1100];
  size_t at = 0;
  if (number < 0) {
    result[at++] = '-';
  }
  while (count) {
    result[at++] = alphabet[digits[--count]];
  }
  long double fraction = value - floor(value);
  if (fraction) {
    result[at++] = '.';
    /* Stop as soon as the prefix rounds back to the input. An exact power
     * of two has a smaller spacing to its predecessor. */
    long double lower = (long double)(value - nextafter(value, 0)) / 2;
    long double upper = (long double)(nextafter(value, INFINITY) - value) / 2;
    while (fraction && at < sizeof result - 1) {
      fraction *= radix;
      lower *= radix;
      upper *= radix;
      unsigned d = (unsigned)fraction;
      fraction -= d;
      int down = fraction < lower, up = 1 - fraction < upper;
      if (up && (!down || fraction > 0.5L || (fraction == 0.5L && (d & 1)))) {
        d++;
        while (d == radix) {
          if (result[at - 1] == '.') {
            at--;
          }
          d = (unsigned)digit(result[--at]) + 1;
        }
      }
      result[at++] = alphabet[d];
      if (down || up) {
        break;
      }
    }
  }
  result[at] = 0;
  return zx_utf8(r, result);
}

/* The exact expansion of a binary64 value needs at most 767 significant
 * decimal digits. Round that expansion once, with ties away from zero, rather
 * than rounding the shortest spelling or using printf's ties-to-even. */
static int decimal_significand(double value, char *digits, int shortest) {
  if (shortest) {
    if (!value) {
      strcpy(digits, "0");
      return 1;
    }
    int point, count = ziran_shortest_digits(value, digits, &point);
    digits[count] = 0;
    return point;
  }
  char text[820];
  NumericLocale locale = numeric_locale_enter();
  snprintf(text, sizeof text, "%.767e", value);
  numeric_locale_leave(locale);
  char *power = strchr(text, 'e');
  int position = (int)strcspn(text, ".e") + (power ? atoi(power + 1) : 0);
  int used = 0;
  for (char *p = text; *p && *p != 'e'; p++) {
    if (*p == '.') {
      continue;
    }
    if (!used && *p == '0') {
      position--;
      continue;
    }
    digits[used++] = *p;
  }
  if (!used) {
    digits[used++] = '0';
    position = 1;
  }
  digits[used] = 0;
  return position;
}

ZxValue zx_number_string(ZxRuntime *r, double number, double precision, int fixed,
                         int exponential) {
  precision = isnan(precision) ? 0 : trunc(precision);
  if (!fixed && !isfinite(number)) {
    return zx_text(r, zx_number(number));
  }
  if (precision < (!fixed && !exponential ? 1 : 0) || precision > 100) {
    zx_throw_error(r, ZX_BUILTIN_RANGE_ERROR, "number precision out of range");
  }
  if (!isfinite(number) || (fixed && fabs(number) >= 1e21)) {
    return zx_text(r, zx_number(number));
  }
  char digits[770] = {0}, text[150];
  int point = decimal_significand(fabs(number), digits, exponential < 0);
  int keep = fixed             ? point + (int)precision
             : exponential < 0 ? (int)strlen(digits)
                               : (int)precision + exponential;
  if (keep >= 0 && digits[keep] >= '5') {
    int i = keep;
    while (i && digits[i - 1] == '9') {
      digits[--i] = '0';
    }
    if (i) {
      digits[i - 1]++;
    } else {
      digits[0] = '1';
      point++;
      if (fixed) {
        if (keep) {
          digits[keep] = '0';
        }
        keep++;
      }
    }
  }
  int scientific = exponential || (!fixed && (point < -5 || point > keep));
  int at = 0;
  if (number < 0) {
    text[at++] = '-';
  }
  if (scientific) {
    text[at++] = digits[0];
    if (keep > 1) {
      text[at++] = '.';
    }
    for (int i = 1; i < keep; i++) {
      text[at++] = digits[i] ? digits[i] : '0';
    }
    at += snprintf(text + at, sizeof text - (size_t)at, "e%+d", point - 1);
  } else {
    if (point <= 0) {
      text[at++] = '0';
    }
    for (int i = 0; i < point; i++) {
      text[at++] = digits[i] ? digits[i] : '0';
    }
    if (keep > point) {
      text[at++] = '.';
    }
    for (int i = point; i < keep; i++) {
      text[at++] = i < 0 || !digits[i] ? '0' : digits[i];
    }
  }
  text[at] = 0;
  return zx_utf8(r, text);
}
