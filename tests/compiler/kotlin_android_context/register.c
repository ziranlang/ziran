#include "zx/runtime.h"

void zx_private_storage_prepare(ZxRuntime *, void *);

void zx_native_bind(ZxRuntime *runtime) {
  zx_private_storage_prepare(runtime, NULL);
}
