#include "platform/files.h"
#include "zx/runtime.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const char zx_app_root[];
double provider_twice(double value);

void client_prepare(ZxRuntime *runtime, void *platform) {
  (void)platform;
  if (provider_twice(21) != 42) {
    zx_error("unexpected result from the provider DLL");
  }
  /* The other built-ins must still be available when math is replaced. */
  zx_native(runtime, zx_utf8(runtime, "host.service"));
  zx_native(runtime, zx_utf8(runtime, "json.isObject"));
  zx_native(runtime, zx_utf8(runtime, "lua.open"));
  size_t size = strlen(zx_app_root) + sizeof "/marker";
  char *path = malloc(size);
  if (!path) {
    zx_error("out of memory");
  }
  snprintf(path, size, "%s/marker", zx_app_root);
  if (!host_readable(path)) {
    zx_error("cannot find marker relative to %s", zx_app_root);
  }
  free(path);
  puts("linked client");
}
