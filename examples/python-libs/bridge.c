#include "main.c"

static Value run_libraries(Value context, Value arguments) {
  (void)context;
  (void)arguments;
  main();
  return zxv_undefined();
}

static void zx_module_init(void) {
  Value api = zxv_object();
  zxv_set(api, zxv_string("run"), zxv_bind(run_libraries, zxv_undefined()));
  zxv_export("Libraries", api, "{ run(): void }");
}
