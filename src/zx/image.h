#ifndef ZX_IMAGE_H
#define ZX_IMAGE_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define ZX_IMAGE_MAGIC "ZX02"

enum { ZX_IMAGE_HEADER_SIZE = 8, ZX_IMAGE_VERSION = 2 };

static inline uint32_t zx_image_word(const unsigned char *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
         ((uint32_t)p[3] << 24);
}

static inline int zx_image_has_magic(const void *bytes, size_t size) {
  return size >= ZX_IMAGE_HEADER_SIZE && !memcmp(bytes, ZX_IMAGE_MAGIC, 4);
}

static inline int zx_image_is_current(const void *bytes, size_t size) {
  return zx_image_has_magic(bytes, size) &&
         zx_image_word((const unsigned char *)bytes + 4) == ZX_IMAGE_VERSION;
}

#endif
