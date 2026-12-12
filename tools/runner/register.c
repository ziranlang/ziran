#include "zx/runtime.h"

void zx_math_register(ZxRuntime *, void *);
void zx_json_register(ZxRuntime *, void *);
void zx_lua_register(ZxRuntime *, void *);
void zx_host_register(ZxRuntime *, void *);

void zx_runner_register(ZxRuntime *r, void *platform) {
  zx_math_register(r, platform);
  zx_json_register(r, platform);
  zx_lua_register(r, platform);
  zx_host_register(r, platform);
}
