#include "zx/runtime.h"

void zx_react_prepare(ZxRuntime *, void *);
void zx_scroll_prepare(ZxRuntime *, void *);

void zx_native_bind(ZxRuntime *runtime) {
  zx_react_prepare(runtime, NULL);
  zx_scroll_prepare(runtime, NULL);
}
