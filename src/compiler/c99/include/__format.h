/* The two stream families share the conversion engine. A null stream selects
 * a character array. Keep the required length independent of the write limit. */
#include <limits.h>
#include <ctype.h>
#include <math.h>

#if !__wide_format
/* A binary64 number is an integer times a power of two. For negative
 * exponents multiply by 5 instead and place the point that many digits
 * from the right. Keep the exact digits until the single rounding step.
 * At most 767 significant digits and 1074 fractional places are needed. */
static inline int __c_fixed_digits(char *out, double value, int precision, int point,
                                   int *trailing) {
  int exponent;
  double n = frexp((fabs)(value), &exponent);
  while (n != (floor)(n)) {
    n *= 2;
    exponent--;
  }
  int scale = exponent < 0 ? -exponent : 0;
  /* Little-endian base 10^7 blocks. Multipliers of 2^7 or 5^3 keep
   * each product, including its carry, within a signed 32-bit int. */
  int blocks[110], used = 0;
  do {
    double q = (floor)(n / 10000000.0);
    blocks[used++] = (int)(n - q * 10000000.0);
    n = q;
  } while (n);
  while (exponent) {
    int factor = 1, carry = 0;
    while (exponent > 0 && factor < 128) {
      factor *= 2;
      exponent--;
    }
    while (exponent < 0 && factor < 125) {
      factor *= 5;
      exponent++;
    }
    for (int i = 0; i < used; i++) {
      int product = blocks[i] * factor + carry;
      blocks[i] = product % 10000000;
      carry = product / 10000000;
    }
    if (carry) {
      blocks[used++] = carry;
    }
  }
  int length = 0;
  for (int i = 0; i < used; i++) {
    int block = blocks[i];
    do {
      out[length++] = '0' + block % 10;
      block /= 10;
    } while (block || (i + 1 < used && length % 7));
  }
  while (length <= scale) {
    out[length++] = '0';
  }
  if (precision < scale) {
    int cut = scale - precision;
    int first = out[cut - 1] - '0', sticky = 0;
    for (int i = 0; i < cut - 1; i++) {
      sticky |= out[i] != '0';
    }
    int mode = fegetround();
    int up = mode == FE_TONEAREST
                 ? first > 5 || (first == 5 && (sticky || (out[cut] - '0') % 2))
                 : (first || sticky) &&
                       (signbit(value) ? mode == FE_DOWNWARD : mode == FE_UPWARD);
    length -= cut;
    for (int i = 0; i < length; i++) {
      out[i] = out[i + cut];
    }
    if (up) {
      int i = 0;
      while (i < length && out[i] == '9') {
        out[i++] = '0';
      }
      if (i == length) {
        out[length++] = '1';
      } else {
        out[i]++;
      }
    }
    scale = precision;
  }
  *trailing = precision - scale;
  if (precision || point) {
    for (int i = length; i > scale; i--) {
      out[i] = out[i - 1];
    }
    out[scale] = '.';
    length++;
  }
  return length;
}
#endif

static inline int __fmt(__emit)(FILE *file, __unit *dst, size_t size, int *count,
                                int ch) {
  if (*count == INT_MAX) {
    return -1;
  }
  if (file) {
    if ((int)__write(ch, file) == EOF) {
      return -1;
    }
  } else if ((size_t)*count + 1 < size) {
    dst[*count] = ch;
  }
  (*count)++;
  return 0;
}

static inline int __fmt(__print)(FILE *file, __unit *dst, size_t size,
                                 const __unit *fmt, va_list ap) {
  int count = 0;
  while (*fmt) {
    int ch = *fmt++;
    if (ch != '%' || *fmt == '%') {
      if (ch == '%') {
        fmt++;
      }
      if (__fmt(__emit)(file, dst, size, &count, ch)) {
        return -1;
      }
      continue;
    }
    int left = 0, zero = 0, plus = 0, alternate = 0;
    while (*fmt == '-' || *fmt == '0' || *fmt == '+' || *fmt == ' ' || *fmt == '#') {
      if (*fmt == '-') {
        left = 1;
      } else if (*fmt == '0') {
        zero = 1;
      } else if (*fmt == '#') {
        alternate = 1;
      } else if (*fmt == '+' || !plus) {
        plus = *fmt;
      }
      fmt++;
    }
    int width = 0;
    if (*fmt == '*') {
      width = va_arg(ap, int);
      fmt++;
      if (width < 0) {
        if (width == INT_MIN) {
          return -1;
        }
        left = 1;
        width = -width;
      }
    }
    while (isdigit(*fmt)) {
      int digit = *fmt++ - '0';
      if (width > (INT_MAX - digit) / 10) {
        return -1;
      }
      width = width * 10 + digit;
    }
    int precision = -1;
    if (*fmt == '.') {
      fmt++;
      precision = 0;
      if (*fmt == '*') {
        precision = va_arg(ap, int);
        fmt++;
        if (precision < 0) {
          precision = -1;
        }
      } else {
        while (isdigit(*fmt)) {
          int digit = *fmt++ - '0';
          if (precision > (INT_MAX - digit) / 10) {
            return -1;
          }
          precision = precision * 10 + digit;
        }
      }
    }
    int long_arg = 0;
    while (*fmt == 'l' && long_arg < 2) {
      long_arg++;
      fmt++;
    }
    int extended = *fmt == 'L';
    if (extended) {
      fmt++;
    }
    int size_arg = !long_arg && !extended && *fmt == 'z';
    if (size_arg) {
      fmt++;
    }
    ch = *fmt++;
    int fixed = ch == 'f' || ch == 'F';
    if (size_arg && ch != 'd' && ch != 'i' && ch != 'u' && ch != 'o' && ch != 'x' &&
        ch != 'X') {
      return -1;
    }
    if ((alternate || extended) && !fixed) {
      return -1;
    }
    int sign = 0, length = 0, leading_zeroes = 0, trailing = 0;
    char decimal[1077];
    __unit digits[65];
    const __unit *text = digits;
    if (fixed) {
      double value = extended ? va_arg(ap, long double) : va_arg(ap, double);
      sign = signbit(value) ? '-' : plus;
      if (isfinite(value)) {
        length = __c_fixed_digits(decimal, value, precision < 0 ? 6 : precision,
                                  alternate, &trailing);
      } else {
        const char *word =
            isnan(value) ? (ch == 'F' ? "NAN" : "nan") : (ch == 'F' ? "INF" : "inf");
        for (int i = 0; i < 3; i++) {
          decimal[i] = word[2 - i];
        }
        length = 3;
        zero = 0;
      }
    } else if (ch == 's') {
      if (long_arg != __wide_format) {
        return -1;
      }
      text = va_arg(ap, const __unit *);
      while ((precision < 0 || length < precision) && text[length]) {
        length++;
      }
      zero = 0;
    } else if (ch == 'c') {
      digits[0] = va_arg(ap, int);
      length = 1;
      zero = 0;
    } else if (ch == 'd' || ch == 'i' || ch == 'u' || ch == 'o' || ch == 'x' ||
               ch == 'X') {
      unsigned base = ch == 'o' ? 8 : ch == 'x' || ch == 'X' ? 16 : 10;
      unsigned long value;
      if (ch == 'd' || ch == 'i') {
        /* size_t is unsigned int in the portable ABI, so %zd/%zi use int. */
        long number = long_arg ? va_arg(ap, long) : (long)va_arg(ap, int);
        sign = number < 0 ? '-' : plus;
        value = number < 0 ? 0UL - (unsigned long)number : (unsigned long)number;
      } else {
        value = size_arg   ? (unsigned long)va_arg(ap, size_t)
                : long_arg ? va_arg(ap, unsigned long)
                           : (unsigned long)va_arg(ap, unsigned);
      }
      int empty = !value && precision == 0;
      do {
        int digit = (int)(value % base);
        digits[64 - length++] =
            digit < 10 ? '0' + digit : (ch == 'X' ? 'A' : 'a') + digit - 10;
        value /= base;
      } while (value);
      text = digits + (65 - length);
      if (empty) {
        length = 0;
      }
      if (precision >= 0) {
        zero = 0;
        if (precision > length) {
          leading_zeroes = precision - length;
        }
      }
    } else {
      return -1;
    }
    if (length > INT_MAX - leading_zeroes - trailing - (sign != 0)) {
      return -1;
    }
    int padding = width - length - leading_zeroes - trailing - (sign != 0);
    if (sign && zero && !left) {
      if (__fmt(__emit)(file, dst, size, &count, sign)) {
        return -1;
      }
      sign = 0;
    }
    while (!left && padding > 0) {
      if (__fmt(__emit)(file, dst, size, &count, zero ? '0' : ' ')) {
        return -1;
      }
      padding--;
    }
    if (sign && __fmt(__emit)(file, dst, size, &count, sign)) {
      return -1;
    }
    while (leading_zeroes-- > 0) {
      if (__fmt(__emit)(file, dst, size, &count, '0')) {
        return -1;
      }
    }
    for (int i = 0; i < length; i++) {
      int unit = fixed ? decimal[length - 1 - i] : text[i];
      if (__fmt(__emit)(file, dst, size, &count, unit)) {
        return -1;
      }
    }
    if (trailing > INT_MAX - count) {
      return -1;
    }
    while (trailing > 0 && (file || (size_t)count + 1 < size)) {
      if (__fmt(__emit)(file, dst, size, &count, '0')) {
        return -1;
      }
      trailing--;
    }
    count += trailing;
    while (padding-- > 0) {
      if (__fmt(__emit)(file, dst, size, &count, ' ')) {
        return -1;
      }
    }
  }
  if (!file && size) {
    dst[(size_t)count < size ? (size_t)count : size - 1] = 0;
  }
  return count;
}

static inline int __fmt(__input)(FILE *f, const __unit **text) {
  if (f) {
    return (int)__read(f);
  }
  if (!**text) {
    return EOF;
  }
  int ch = **text;
  (*text)++;
  return ch;
}

static inline int __fmt(__scan)(FILE *f, const __unit *text, const __unit *fmt,
                                va_list ap) {
  int assigned = 0;
  int ch = __fmt(__input)(f, &text);
  while (*fmt) {
    if (isspace(*fmt)) {
      fmt++;
      while (isspace(ch)) {
        ch = __fmt(__input)(f, &text);
      }
      continue;
    }
    if (*fmt != '%' || fmt[1] == '%') {
      if (*fmt == '%') {
        fmt++;
      }
      if (ch != *fmt++) {
        break;
      }
      ch = __fmt(__input)(f, &text);
      continue;
    }
    fmt++;
    int skip = *fmt == '*';
    fmt += skip;
    int width = 0;
    while (isdigit(*fmt)) {
      int digit = *fmt++ - '0';
      if (width > (INT_MAX - digit) / 10) {
        return EOF;
      }
      width = width * 10 + digit;
    }
    int wide = *fmt == 'l';
    fmt += wide;
    int op = *fmt++;
    if (!width) {
      width = op == 'c' ? 1 : INT_MAX;
    }
    if (op != 'c') {
      while (isspace(ch)) {
        ch = __fmt(__input)(f, &text);
      }
    }
    if (ch == EOF) {
      return assigned ? assigned : EOF;
    }
    if ((op == 's' || op == 'c') && wide == __wide_format) {
      __unit *dst = skip ? NULL : va_arg(ap, __unit *);
      int length = 0;
      while (length < width && ch != EOF && (op == 'c' || !isspace(ch))) {
        if (!skip) {
          dst[length] = ch;
        }
        length++;
        ch = __fmt(__input)(f, &text);
      }
      if (!skip && op == 's') {
        dst[length] = 0;
      }
    } else if (op == 'd' || op == 'u') {
      int negative = ch == '-';
      if (negative || ch == '+') {
        ch = __fmt(__input)(f, &text);
        width--;
      }
      if (!width || !isdigit(ch)) {
        break;
      }
      unsigned long number = 0;
      while (width-- > 0 && isdigit(ch)) {
        number = number * 10 + ch - '0';
        ch = __fmt(__input)(f, &text);
      }
      if (negative) {
        number = 0UL - number;
      }
      if (!skip) {
        if (wide) {
          *va_arg(ap, unsigned long *) = number;
        } else {
          *va_arg(ap, unsigned *) = (unsigned)number;
        }
      }
    } else {
      break;
    }
    assigned += !skip;
  }
  if (f && ch != EOF) {
    __unread(ch, f);
  }
  return assigned;
}

#undef __unit
#undef __fmt
#undef __read
#undef __write
#undef __unread
#undef __wide_format
