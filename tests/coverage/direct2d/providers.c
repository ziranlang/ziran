#include "zx/runtime.h"

void zx_clib_register(ZxRuntime *runtime);

/* The image writes the embedded font to its C file namespace. Register the
 * same process identity provider as the ZX runner for that namespace. */
void prepare_direct2d_services(ZxRuntime *runtime, void *platform) {
  (void)platform;
  zx_clib_register(runtime);
}
