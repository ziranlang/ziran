#include "native_abi.h"

/* Linked once into each Linux provider, including the standalone packs. */
__attribute__((visibility("default"))) int zx_provider_abi_v1(const uint32_t *layout,
                                                              size_t bytes) {
  return zx_same_native_layout(layout, bytes);
}
