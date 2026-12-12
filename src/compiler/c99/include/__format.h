/* The two stream families share the conversion engine. A null stream selects
 * a character array. Keep the required length independent of the write limit. */
#include <limits.h>
#include <ctype.h>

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
    int left = 0, zero = 0, plus = 0;
    while (*fmt == '-' || *fmt == '0' || *fmt == '+' || *fmt == ' ') {
      if (*fmt == '-') {
        left = 1;
      } else if (*fmt == '0') {
        zero = 1;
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
    ch = *fmt++;
    int sign = 0, length = 0, leading_zeroes = 0;
    __unit digits[65];
    const __unit *text = digits;
    if (ch == 's') {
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
        long number = long_arg ? va_arg(ap, long) : (long)va_arg(ap, int);
        sign = number < 0 ? '-' : plus;
        value = number < 0 ? 0UL - (unsigned long)number : (unsigned long)number;
      } else {
        value =
            long_arg ? va_arg(ap, unsigned long) : (unsigned long)va_arg(ap, unsigned);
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
    if (length > INT_MAX - leading_zeroes - (sign != 0)) {
      return -1;
    }
    int padding = width - length - leading_zeroes - (sign != 0);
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
      if (__fmt(__emit)(file, dst, size, &count, text[i])) {
        return -1;
      }
    }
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
