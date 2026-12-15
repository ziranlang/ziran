#ifndef ZX_IMAGE_H
#define ZX_IMAGE_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define ZX_IMAGE_MAGIC "ZX02"

enum { ZX_IMAGE_HEADER_SIZE = 8, ZX_IMAGE_VERSION = 2 };

/* Optional byte positions from the validating reader. Only inspectors request
 * these tables. The caller owns all three allocated arrays. */
typedef struct {
  uint32_t revision, blocks, values;
  char digest[65];
  size_t modules, functions, entries, resources, end;
  size_t *module_offsets, *function_offsets, *resource_payloads;
} ZxImageLayout;

struct ZxRuntime;

/* Called for native, service and builtin references during validation. The
 * host may record requirements here and bind them after loading succeeds. */
typedef struct {
  void *host;
  void (*visit)(void *, const struct ZxRuntime *, uint32_t opcode, uint32_t id);
} ZxImageBindings;

void zx_load_image(struct ZxRuntime *, const unsigned char *, size_t, ZxImageLayout *,
                   const ZxImageBindings *);
void zx_load_with_layout(struct ZxRuntime *, const unsigned char *, size_t,
                         ZxImageLayout *);

static inline uint32_t zx_image_word(const unsigned char *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
         ((uint32_t)p[3] << 24);
}

static inline int zx_image_has_magic(const void *bytes, size_t size) {
  return size >= ZX_IMAGE_HEADER_SIZE && !memcmp(bytes, ZX_IMAGE_MAGIC, 4);
}

static inline int zx_image_is_current(const void *bytes, size_t size) {
  const unsigned char *p = bytes;
  if (size >= 16 && !memcmp(p, "ZX03", 4)) {
    return zx_image_word(p + 4) == 3 && zx_image_word(p + 8) == size &&
           zx_image_word(p + 12) == 0;
  }
  return zx_image_has_magic(bytes, size) &&
         zx_image_word((const unsigned char *)bytes + 4) == ZX_IMAGE_VERSION;
}

#endif
