#include "../../zx/runtime.h"

/* A page finds installed applications in the browser's storage, through the service in
 * installed.ts. The engine has no folder of applications to look into. */

ZxValue zx_apps_service(ZxRuntime *r, ZxValue name, ZxValue request) {
  (void)r;
  (void)name;
  (void)request;
  return zx_void();
}

int zx_apps_listen(ZxRuntime *r) {
  (void)r;
  return 1;
}

int zx_apps_listener(ZxRuntime *r) {
  (void)r;
  return -1;
}

int zx_apps_dispatch(ZxRuntime *r) {
  (void)r;
  return 0;
}

void zx_apps_dispose(ZxRuntime *r) {
  (void)r;
}
