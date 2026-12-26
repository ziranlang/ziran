#include "zx/runtime.h"

void ziran_lua_compiler_register(ZxRuntime *, void *);
void zx_time_register(ZxRuntime *, void *);
void zx_math_register(ZxRuntime *, void *);
void zx_json_register(ZxRuntime *, void *);
void zx_host_register(ZxRuntime *, void *);

void zx_runner_register(ZxRuntime *r, void *platform) {
  ziran_lua_compiler_register(r, platform);
  zx_time_register(r, platform);
  zx_math_register(r, platform);
  zx_json_register(r, platform);
  zx_host_register(r, platform);
}
