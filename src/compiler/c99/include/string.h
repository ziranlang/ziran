/* Portable byte and string operations. The compiler lowers these to real
 * in-image helper functions; other facilities are not provided yet. */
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

#endif
