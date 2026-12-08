#ifndef BUNDLE_BYTES_H
#define BUNDLE_BYTES_H

#include <stddef.h>

static inline int rd8(const unsigned char *d, size_t n, size_t *p, int *v) {
  if (*p >= n) {
    return 0;
  }
  *v = d[(*p)++];
  return 1;
}

static inline int rd16(const unsigned char *d, size_t n, size_t *p, int *v) {
  if (*p + 2 > n) {
    return 0;
  }
  *v = d[*p] | (d[*p + 1] << 8);
  *p += 2;
  return 1;
}

static inline int rd32(const unsigned char *d, size_t n, size_t *p, unsigned long *v) {
  if (*p + 4 > n) {
    return 0;
  }
  *v = (unsigned long)d[*p] | ((unsigned long)d[*p + 1] << 8) |
       ((unsigned long)d[*p + 2] << 16) | ((unsigned long)d[*p + 3] << 24);
  *p += 4;
  return 1;
}

#endif
