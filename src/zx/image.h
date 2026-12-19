#ifndef ZX_IMAGE_H
#define ZX_IMAGE_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define ZX_IMAGE_MAGIC "ZX01"

/* ZX_IMAGE_REV_TYPES marks images that carry public type descriptors beside
   their exports; rev-1 images stay exactly as before. */
enum { ZX_IMAGE_HEADER_SIZE = 16, ZX_IMAGE_VERSION = 1, ZX_IMAGE_REV_TYPES = 2 };

/* Public type descriptor tags: the low 16 bits of a tag word. Scalars name
   a runtime value kind; BYTES and UNKNOWN are descriptor-space extensions
   beyond ZX_PROMISE. The high 16 bits are reserved and must be zero. */
enum {
  ZX_TYPE_SCALAR = 0,
  ZX_TYPE_ARRAY = 1,
  ZX_TYPE_OBJECT = 2,
  ZX_TYPE_FUNCTION = 3,
  ZX_TYPE_UNION = 4,
  ZX_TYPE_NAMED = 5,
  /* An alias names another entry: [tag, name, target]. A literal carries a
     literal value: [tag, kind, value], where kind is 1 (number) or 3
     (string) and value is the string pool index of its exact text. */
  ZX_TYPE_ALIAS = 6,
  ZX_TYPE_LITERAL = 7
};

#define ZX_TYPE_BYTES 12
#define ZX_TYPE_UNKNOWN 13
/* Declared public types also write the undefined scalar, so an optional
   member reads back as undefined rather than void, and the TypeScript top
   type `unknown`, distinct from the dynamic boundary 13. */
#define ZX_TYPE_UNDEFINED 14
#define ZX_TYPE_TOP 15

/* Function descriptor flags bit 4: a word of per-parameter optional bits
   (one bit per parameter, set for optional, trailing parameters first)
   follows the flags word. Readers that predate the bit skip flags values
   above 3. */
#define ZX_TYPE_FN_PARAM_FLAGS 0x10u

/* The common instruction fits in one word. Extended counts retain the full
   operand range, with one canonical encoding for each size. */
static inline uint32_t zx_instruction_header(uint32_t op, uint32_t type, uint32_t n) {
  return op | (type << 8) | ((n < UINT16_MAX ? n : UINT16_MAX) << 16);
}

/* Optional byte positions from the validating reader. Only inspectors request
 * these tables. The caller owns all three allocated arrays. version is the
 * header revision the image carries (1, or 2 with type descriptors). */
typedef struct {
  uint32_t blocks, values, version;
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

/* Host file API, excluded from libzx.a (ZX_PORTABLE).
 * Maps an image file and loads it resident, keeping the mapping for the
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
  if (!zx_image_has_magic(bytes, size)) {
    return 0;
  }
  uint32_t rev = zx_image_word(p + 4);
  return (rev == ZX_IMAGE_VERSION || rev == ZX_IMAGE_REV_TYPES) &&
         zx_image_word(p + 8) == size && zx_image_word(p + 12) == 0;
}

#endif
