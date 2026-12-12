#ifndef ZIRAN_WIDE_IO_H
#define ZIRAN_WIDE_IO_H
#include <stdio.h>

static inline int fwide(FILE *f, int mode) {
  return __c_orient(f, mode);
}

static inline wint_t fputwc(wchar_t ch, FILE *f) {
  if (fwide(f, 1) < 0) {
    return WEOF;
  }
  char bytes[4];
  size_t size = wcrtomb(bytes, ch, NULL);
  if (size == (size_t)-1) {
    f->error = 1;
    return WEOF;
  }
  for (size_t i = 0; i < size; i++) {
    if (__c_write_byte(f, bytes[i]) == EOF) {
      return WEOF;
    }
  }
  return ch;
}

static inline wint_t fgetwc(FILE *f) {
  if (fwide(f, 1) < 0) {
    return WEOF;
  }
  if (f->has_pushback) {
    f->has_pushback = 0;
    return f->pushed;
  }
  mbstate_t state = {0};
  for (;;) {
    int n = __c_read_byte(f);
    if (n == EOF) {
      if (!mbsinit(&state)) {
        errno = EILSEQ;
        f->error = 1;
      }
      return WEOF;
    }
    char byte = n;
    wchar_t ch;
    size_t size = mbrtowc(&ch, &byte, 1, &state);
    if (size == (size_t)-1) {
      f->error = 1;
      return WEOF;
    }
    if (size != (size_t)-2) {
      return ch;
    }
  }
}

static inline wint_t ungetwc(wint_t c, FILE *f) {
  return c == WEOF || fwide(f, 1) < 0 ? WEOF : (wint_t)__c_pushback(c, f);
}

static inline wint_t getwc(FILE *f) {
  return fgetwc(f);
}

static inline wint_t putwc(wchar_t c, FILE *f) {
  return fputwc(c, f);
}

static inline wint_t getwchar(void) {
  return getwc(stdin);
}

static inline wint_t putwchar(wchar_t c) {
  return putwc(c, stdout);
}

static inline int fputws(const wchar_t *s, FILE *f) {
  while (*s) {
    if (fputwc(*s++, f) == WEOF) {
      return -1;
    }
  }
  return 0;
}

static inline wchar_t *fgetws(wchar_t *s, int n, FILE *f) {
  if (n <= 0) {
    return NULL;
  }
  int count = 0;
  while (count < n - 1) {
    wint_t c = fgetwc(f);
    if (c == WEOF) {
      if (!count || ferror(f)) {
        return NULL;
      }
      break;
    }
    s[count++] = c;
    if (c == '\n') {
      break;
    }
  }
  s[count] = 0;
  return s;
}

#define __unit wchar_t
#define __fmt(name) name##w
#define __read fgetwc
#define __write fputwc
#define __unread ungetwc
#define __wide_format 1
#include <__format.h>

static inline int vfwprintf(FILE *file, const wchar_t *fmt, va_list ap) {
  return __printw(file, NULL, 0, fmt, ap);
}

static inline int fwprintf(FILE *file, const wchar_t *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  int result = vfwprintf(file, fmt, ap);
  va_end(ap);
  return result;
}

static inline int vwprintf(const wchar_t *fmt, va_list ap) {
  return __printw(stdout, NULL, 0, fmt, ap);
}

static inline int wprintf(const wchar_t *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  int result = vwprintf(fmt, ap);
  va_end(ap);
  return result;
}

static inline int vswprintf(wchar_t *buffer, size_t size, const wchar_t *fmt,
                            va_list ap) {
  int n = __printw(NULL, buffer, size, fmt, ap);
  return n < 0 || (size_t)n >= size ? -1 : n;
}

static inline int swprintf(wchar_t *buffer, size_t size, const wchar_t *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  int result = vswprintf(buffer, size, fmt, ap);
  va_end(ap);
  return result;
}

static inline int vfwscanf(FILE *file, const wchar_t *fmt, va_list ap) {
  return __scanw(file, NULL, fmt, ap);
}

static inline int fwscanf(FILE *file, const wchar_t *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  int result = vfwscanf(file, fmt, ap);
  va_end(ap);
  return result;
}

static inline int vwscanf(const wchar_t *fmt, va_list ap) {
  return __scanw(stdin, NULL, fmt, ap);
}

static inline int wscanf(const wchar_t *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  int result = vwscanf(fmt, ap);
  va_end(ap);
  return result;
}

static inline int vswscanf(const wchar_t *buffer, const wchar_t *fmt, va_list ap) {
  return __scanw(NULL, buffer, fmt, ap);
}

static inline int swscanf(const wchar_t *buffer, const wchar_t *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  int result = vswscanf(buffer, fmt, ap);
  va_end(ap);
  return result;
}
#endif
