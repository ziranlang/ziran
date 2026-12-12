#ifndef ZIRAN_WCHAR_H
#define ZIRAN_WCHAR_H
#include <__wide.h>
#include <__multibyte.h>
#include <string.h>
#include <__wide_io.h>

static inline size_t wcslen(const wchar_t *s) {
  size_t n = 0;
  while (s[n]) {
    n++;
  }
  return n;
}

static inline int wcsncmp(const wchar_t *a, const wchar_t *b, size_t n) {
  for (size_t i = 0; i < n; i++) {
    if (a[i] != b[i]) {
      return a[i] < b[i] ? -1 : 1;
    }
    if (!a[i]) {
      break;
    }
  }
  return 0;
}

static inline int wcscmp(const wchar_t *a, const wchar_t *b) {
  return wcsncmp(a, b, (size_t)-1);
}

static inline wchar_t *wcschr(const wchar_t *s, wchar_t value) {
  while (*s != value) {
    if (!*s) {
      return NULL;
    }
    s++;
  }
  return (wchar_t *)s;
}

#define __unit wchar_t
#define __search wchar_t
#define __str(name) wcs##name
#include <__string_ops.h>

static inline wchar_t *wcstok(wchar_t *s, const wchar_t *sep, wchar_t **state) {
  return wcs_split(s, sep, state);
}

static inline wchar_t *wmemcpy(wchar_t *d, const wchar_t *s, size_t n) {
  return memcpy(d, s, n * sizeof(wchar_t));
}

static inline wchar_t *wmemmove(wchar_t *d, const wchar_t *s, size_t n) {
  return memmove(d, s, n * sizeof(wchar_t));
}

static inline wchar_t *wmemset(wchar_t *d, wchar_t value, size_t n) {
  for (size_t i = 0; i < n; i++) {
    d[i] = value;
  }
  return d;
}

static inline int wmemcmp(const wchar_t *a, const wchar_t *b, size_t n) {
  for (size_t i = 0; i < n; i++) {
    if (a[i] != b[i]) {
      return a[i] < b[i] ? -1 : 1;
    }
  }
  return 0;
}

static inline wchar_t *wmemchr(const wchar_t *s, wchar_t value, size_t n) {
  for (size_t i = 0; i < n; i++) {
    if (s[i] == value) {
      return (wchar_t *)(s + i);
    }
  }
  return NULL;
}

#define __unit wchar_t
#define __convert(name) wcs##name
#include <__strto.h>
#endif
