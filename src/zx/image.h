#ifndef ZX_IMAGE_H
#define ZX_IMAGE_H

#include "wire.h"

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

#endif
