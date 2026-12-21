#include <assert.h>
#include <ziran_value.h>

static void zx_module_init(void) {
  zx_value compile = zxv_native("lua.compile");
  zx_value result =
      zxv_call2(compile, zxv_bytes_from("return 42", 9), zxv_string("=provider"));
  zx_value bytes = zxv_get(result, zxv_number(0));
  assert(zxv_is_bytes(bytes));
  assert(zxv_length(bytes) > 12);
  assert(zxv_value_type(zxv_get(result, zxv_number(1))) == 0);
  zxv_export("ok", zxv_number(42));
}

int main(void) {
  return 0;
}
