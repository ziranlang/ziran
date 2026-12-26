#include "standards.h"

int transform(uint32_t *s, int n, int m, uint32_t *out) {
  return zx_unicode_transform(s, n, m, out);
}

int boundaries(uint32_t *s, int n, int m, unsigned char *out) {
  return zx_unicode_breaks(s, n, m, out);
}
