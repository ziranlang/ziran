#include <stdio.h>
#include <zx.h>

/* Read through the C filesystem provider as well as Python. Testing only
 * getenv would miss a putenv implementation that never changes the image. */
#define OS(sym) zxv_import("../../../modules/python/os.c", sym)
#define READ_ENV zxv_import("../../../modules/python/builtin_io.c", "_filesystem")
#define KEY "ZX_PYTHON_ENV_PROBE_0A9C"

static int check(const char *expected) {
  zx_value value = zx_call(READ_ENV, "env", KEY);
  return zx_equal(zx_call(OS("getenv"), KEY), zx_null()) &&
         (expected ? zx_equal(value, expected) : zx_equal(value, zx_null()));
}

int main(void) {
  if (!check(NULL)) {
    return 1;
  }
  zx_call(OS("putenv"), KEY, "mutated=twice");
  if (!check("mutated=twice")) {
    return 2;
  }
  zx_call(OS("putenv"), KEY, "");
  if (!check("")) {
    return 3;
  }
  zx_call(OS("unsetenv"), KEY);
  if (!check(NULL)) {
    return 4;
  }
  puts("raw environment and Python snapshot passed");
  return 0;
}
