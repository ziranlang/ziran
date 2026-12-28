#include "zx/runtime.h"

void zx_clib_register(ZxRuntime *runtime);
void zx_time_register(ZxRuntime *runtime, void *platform);
void zx_process_prepare(ZxRuntime *runtime, void *platform);

/* The interpreter registers these services. Use the same providers when
 * running the emitted program as a standalone native executable. */
void python_coverage_register(ZxRuntime *runtime, void *platform) {
  zx_clib_register(runtime);
  zx_time_register(runtime, platform);
  zx_process_prepare(runtime, platform);
}
