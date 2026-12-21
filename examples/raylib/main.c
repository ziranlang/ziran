#include <zx.h>
#include "sample.c"

Value zx_view(void) {
  return zx_call(zx_import("../raylib/preview.tsx", "preview"), sample, zx_bool(0));
}
