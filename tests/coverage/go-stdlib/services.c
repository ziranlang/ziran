/* Register the same providers that the ZX runner loads for these programs. */
#include "zx/runtime.h"
void zx_time_register(ZxRuntime *, void *);
void zx_process_prepare(ZxRuntime *, void *);
void zx_clib_register(ZxRuntime *);

void prepare_go_services(ZxRuntime *r, void *host) {
  zx_time_register(r, host);
  zx_process_prepare(r, host);
  zx_clib_register(r);
}
