#include "zx/runtime.h"
#include <stdio.h>

/* The second DLL imports this symbol from the packaged provider. */
double provider_twice(double value) {
  return 2 * value;
}

static ZxValue twice(ZxRuntime *runtime, ZxValue self, const ZxValue *args,
                     size_t count) {
  (void)runtime;
  (void)self;
  return zx_number(provider_twice(zx_check_number(args, count, 0, "math.twice")));
}

/* A project-supplied replacement for one of the runner's built-in modules. */
void zx_math_register(ZxRuntime *runtime, void *platform) {
  (void)platform;
  zx_register_native(runtime, "math.twice", twice);
  puts("project math");
}
