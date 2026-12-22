#include <zx.h>

static zx_value test(zx_value value, zx_value kind) {
  return zxv_boolean(zxv_boxed_is(value, zxv_as_number(kind)));
}

static void zx_module_init(void) {
  zxv_type_source(
      "export declare const test: (value: unknown, kind: number) => boolean;");
  zxv_export("test", zxv_callback(test));
}
