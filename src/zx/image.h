#ifndef ZX_IMAGE_H
#define ZX_IMAGE_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define ZX_IMAGE_MAGIC "ZX01"

enum { ZX_IMAGE_HEADER_SIZE = 16, ZX_IMAGE_VERSION = 1 };

/* The common instruction fits in one word. Extended counts retain the full
   operand range, with one canonical encoding for each size. */
static inline uint32_t zx_instruction_header(uint32_t op, uint32_t type, uint32_t n) {
  return op | (type << 8) | ((n < UINT16_MAX ? n : UINT16_MAX) << 16);
}

/* Optional byte positions from the validating reader. Only inspectors request
 * these tables. The caller owns all three allocated arrays. */
typedef struct {
  uint32_t blocks, values;
  char digest[65];
  size_t modules, functions, entries, resources, end;
  size_t *module_offsets, *function_offsets, *resource_payloads;
} ZxImageLayout;

struct ZxRuntime;
struct ZxProgram;

/* Classify a verified image without initializing any guest code. */
int zx_image_is_library(const struct ZxRuntime *);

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

/* Loads a resident image: BYTES must stay valid for the runtime's lifetime,
 * typically a file mapping the caller hands over. Function bodies decode on
 * their first call and resource payloads read the image in place, so the
 * runtime releases nothing in BYTES at disposal. */
void zx_load_resident(struct ZxRuntime *, const unsigned char *, size_t,
                      const ZxImageBindings *);

/* Trusted resident load: skips the checked decode. Only callers that verified
 * the image digest themselves may use it — the checks are paid once, when the
 * image is installed, downloaded or built, never on every launch. */
void zx_load_resident_trusted(struct ZxRuntime *, const unsigned char *, size_t,
                              const ZxImageBindings *);

/* Maps an image file and loads it resident, keeping the mapping for the
 * runtime's lifetime. When the platform keeps a digest store, a launch whose
 * sha256 is recorded there skips the checked decode and the first checked
 * launch records the digest. */
void zx_load_image_file(struct ZxRuntime *, const char *path, const ZxImageBindings *);
void zx_load_image_fd(struct ZxRuntime *, int fd, const char *name,
                      const ZxImageBindings *);

/* Releases the resident image mapping and the retained decode tables. */
void zx_image_release(struct ZxProgram *);

static inline uint32_t zx_image_word(const unsigned char *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
         ((uint32_t)p[3] << 24);
}

static inline int zx_image_has_magic(const void *bytes, size_t size) {
  return size >= ZX_IMAGE_HEADER_SIZE && !memcmp(bytes, ZX_IMAGE_MAGIC, 4);
}

static inline int zx_image_is_current(const void *bytes, size_t size) {
  const unsigned char *p = bytes;
  return zx_image_has_magic(bytes, size) && zx_image_word(p + 4) == ZX_IMAGE_VERSION &&
         zx_image_word(p + 8) == size && zx_image_word(p + 12) == 0;
}

#endif
