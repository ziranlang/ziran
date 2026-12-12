#include "runtime.h"
#include "../numeric_text.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

void zx_format_number(double n, char *s, size_t cap) {
  if (isnan(n)) {
    snprintf(s, cap, "NaN");
    return;
  }
  if (isinf(n)) {
    snprintf(s, cap, "%sInfinity", n < 0 ? "-" : "");
    return;
  }
  /* Integer fields dominate persisted snapshots. Avoid printf for each date
   * and timestamp. Unsigned subtraction also handles INT32_MIN. */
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
  ascii_shortest_double(n, s, cap);
  char *e = strchr(s, 'e');
  if (e) {
    int exponent = atoi(e + 1);
    char mantissa[32];
    size_t used = 0;
    int negative = s[0] == '-';
    for (char *p = s + negative; p < e; p++) {
      if (*p != '.') {
        mantissa[used++] = *p;
      }
    }
    if (exponent >= -6 && exponent < 21) {
      size_t at = 0;
      if (negative) {
        s[at++] = '-';
      }
      int point = exponent + 1;
      if (point <= 0) {
        s[at++] = '0';
        s[at++] = '.';
        for (int i = 0; i < -point; i++) {
          s[at++] = '0';
        }
      }
      for (size_t i = 0; i < used; i++) {
        if (point > 0 && i == (size_t)point) {
          s[at++] = '.';
        }
        s[at++] = mantissa[i];
      }
      for (int i = (int)used; i < point; i++) {
        s[at++] = '0';
      }
      s[at] = 0;
    } else {
      snprintf(e, cap - (size_t)(e - s), "e%s%d", exponent >= 0 ? "+" : "", exponent);
    }
  }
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
  if (c >= 'a' && c <= 'f') {
    return c - 'a' + 10;
  }
  if (c >= 'A' && c <= 'F') {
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
    zx_error("Number requires a primitive value");
  }
}
