#include "zx/runtime.h"

void ziran_lua_compiler_register(ZxRuntime *, void *);
void zx_files_register(ZxRuntime *, void *);
void zx_audio_register(ZxRuntime *, void *);
void zx_tcpip_register(ZxRuntime *, void *);
void zx_time_register(ZxRuntime *, void *);
void zx_math_register(ZxRuntime *, void *);
void zx_json_register(ZxRuntime *, void *);
void zx_host_register(ZxRuntime *, void *);
#ifdef _WIN32
void zx_process_register(ZxRuntime *);
#else
void zx_process_register(ZxRuntime *, void *);
#endif

void zx_runner_register(ZxRuntime *r, void *platform) {
  ziran_lua_compiler_register(r, platform);
  zx_files_register(r, platform);
  zx_audio_register(r, platform);
  zx_tcpip_register(r, platform);
  zx_time_register(r, platform);
  zx_math_register(r, platform);
  zx_json_register(r, platform);
  zx_host_register(r, platform);
#ifdef _WIN32
  zx_process_register(r);
#else
  zx_process_register(r, platform);
#endif
}
