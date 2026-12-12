#ifndef ZIRAN_STRING_H
#define ZIRAN_STRING_H

#include <stddef.h>

void *memcpy(void *, const void *, size_t);
void *memmove(void *, const void *, size_t);
void *memset(void *, int, size_t);
size_t strlen(const char *);
int strcmp(const char *, const char *);
int strncmp(const char *, const char *, size_t);

static inline int memcmp(const void *left, const void *right, size_t length) {
  const unsigned char *a = left, *b = right;
  for (size_t at = 0; at < length; at++) {
    if (a[at] != b[at]) {
      return (int)a[at] - (int)b[at];
    }
  }
  return 0;
}

static inline char *strchr(const char *text, int value) {
  char byte = (char)value;
  while (*text != byte) {
    if (*text == 0) {
      return NULL;
    }
    text++;
  }
  return (char *)text;
}

static inline void *memchr(const void *p, int value, size_t n) {
  const unsigned char *s = p;
  for (size_t i = 0; i < n; i++) {
    if (s[i] == (unsigned char)value) {
      return (void *)(s + i);
    }
  }
  return NULL;
}

#define __unit char
#define __search int
#define __str(name) str##name
#include <__string_ops.h>

static char *__str_state;

static inline char *strtok(char *s, const char *sep) {
  return str_split(s, sep, &__str_state);
}

static inline char *strerror(int code) {
  switch (code) {
  case 0:
    return "Success";
  case 33:
    return "Numerical argument out of domain";
  case 34:
    return "Numerical result out of range";
  case 84:
    return "Invalid byte sequence";
  default:
    return "Unknown error";
  }
}
#endif
