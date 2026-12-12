/* Shared by strto* and wcsto*. The portable C locale accepts ASCII digits. */
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <float.h>

static inline int __convert(_digit)(int c) {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  if (c >= 'a' && c <= 'z') {
    return c - 'a' + 10;
  }
  if (c >= 'A' && c <= 'Z') {
    return c - 'A' + 10;
  }
  return 36;
}

static inline unsigned long __convert(_integer)(const __unit *text, __unit **end,
                                                int base, int unsign) {
  const __unit *p = text;
  if (end) {
    *end = (__unit *)text;
  }
  if (base < 0 || base == 1 || base > 36) {
    return 0;
  }
  while (isspace(*p)) {
    p++;
  }
  int negative = *p == '-';
  if (negative || *p == '+') {
    p++;
  }
  if ((!base || base == 16) && *p == '0' && (p[1] == 'x' || p[1] == 'X') &&
      __convert(_digit)(p[2]) < 16) {
    base = 16;
    p += 2;
  }
  if (!base) {
    base = *p == '0' ? 8 : 10;
  }
  unsigned long limit = unsign ? ULONG_MAX : (unsigned long)LONG_MAX + negative;
  unsigned long cutoff = limit / base, remainder = limit % base, n = 0;
  int overflow = 0;
  while (__convert(_digit)(*p) < base) {
    unsigned digit = __convert(_digit)(*p++);
    if (n > cutoff || (n == cutoff && digit > remainder)) {
      overflow = 1;
    } else {
      n = n * base + digit;
    }
    if (end) {
      *end = (__unit *)p;
    }
  }
  if (overflow) {
    errno = ERANGE;
    return unsign || !negative ? limit : (unsigned long)LONG_MIN;
  }
  return negative ? 0UL - n : n;
}

static inline long __convert(tol)(const __unit *s, __unit **end, int base) {
  return (long)__convert(_integer)(s, end, base, 0);
}

static inline unsigned long __convert(toul)(const __unit *s, __unit **end, int base) {
  return __convert(_integer)(s, end, base, 1);
}

static inline long long __convert(toll)(const __unit *s, __unit **end, int base) {
  return __convert(tol)(s, end, base);
}

static inline unsigned long long __convert(toull)(const __unit *s, __unit **end,
                                                  int base) {
  return __convert(toul)(s, end, base);
}

static inline int __convert(_match)(const __unit *s, const char *word) {
  while (*word) {
    if (tolower(*s++) != *word++) {
      return 0;
    }
  }
  return 1;
}

static inline double __convert(tod)(const __unit *text, __unit **end) {
  const __unit *p = text;
  if (end) {
    *end = (__unit *)text;
  }
  while (isspace(*p)) {
    p++;
  }
  int negative = *p == '-';
  if (negative || *p == '+') {
    p++;
  }
  if (__convert(_match)(p, "inf")) {
    p += __convert(_match)(p + 3, "inity") ? 8 : 3;
    if (end) {
      *end = (__unit *)p;
    }
    return negative ? -1.0 / 0.0 : 1.0 / 0.0;
  }
  if (__convert(_match)(p, "nan")) {
    p += 3;
    if (*p == '(') {
      const __unit *q = p + 1;
      while (isalnum(*q) || *q == '_') {
        q++;
      }
      if (*q == ')') {
        p = q + 1;
      }
    }
    if (end) {
      *end = (__unit *)p;
    }
    return 0.0 / 0.0;
  }
  int hex =
      p[0] == '0' && (p[1] == 'x' || p[1] == 'X') &&
      (__convert(_digit)(p[2]) < 16 || (p[2] == '.' && __convert(_digit)(p[3]) < 16));
  if (hex) {
    p += 2;
  }
  int base = hex ? 16 : 10, exponent = 0, point = 0, digits = 0;
  double value = 0;
  for (;;) {
    if (!point && *p == '.') {
      point = 1;
    } else {
      int digit = __convert(_digit)(*p);
      if (digit >= base) {
        break;
      }
      if (value < 1e18) {
        value = value * base + digit;
      } else {
        exponent++;
      }
      exponent -= point;
      digits++;
    }
    p++;
  }
  if (!digits) {
    return 0;
  }
  if (hex) {
    exponent *= 4;
  }
  if (tolower(*p) == (hex ? 'p' : 'e')) {
    const __unit *q = p + 1;
    int minus = *q == '-';
    if (minus || *q == '+') {
      q++;
    }
    if (isdigit(*q)) {
      int n = 0;
      while (isdigit(*q)) {
        if (n < 1000000) {
          n = n * 10 + (*q - '0');
        }
        q++;
      }
      exponent += minus ? -n : n;
      p = q;
    }
  }
  if (end) {
    *end = (__unit *)p;
  }
  if (value) {
    double scale = hex ? 2 : 10;
    while (exponent > 0 && value <= DBL_MAX) {
      value *= scale;
      exponent--;
    }
    while (exponent < 0 && value) {
      value /= scale;
      exponent++;
    }
    if (value > DBL_MAX || value < DBL_MIN) {
      errno = ERANGE;
    }
  }
  return negative ? -value : value;
}

static inline float __convert(tof)(const __unit *s, __unit **end) {
  double x = __convert(tod)(s, end);
  float result = (float)x;
  if ((result == 0 && x != 0) ||
      ((x > FLT_MAX || x < -FLT_MAX) && x <= DBL_MAX && x >= -DBL_MAX)) {
    errno = ERANGE;
  }
  return result;
}

static inline long double __convert(told)(const __unit *s, __unit **end) {
  return __convert(tod)(s, end);
}

#undef __convert
#undef __unit
