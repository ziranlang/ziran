/* Exercise the Wasm value-service bridge independently of any window. The
 * caller must resume once, preserving locals and a protected exception path. */
#include <zx.h>
#include <stdio.h>

static void read_blob(Value service, int offset) {
  Value result = zx_protect(service, offset);
  Value value = zx_get(result, 1);
  if (!zx_truth(zx_get(result, 0))) {
    zxv_print(value);
    return;
  }
  printf("%d %d %d %d\n", offset, (int)zx_length(value),
         (int)zx_number(zx_get(value, 0)), (int)zx_number(zx_get(value, 1)));
}

int main(void) {
  Value service = zxv_value_service("blob");
  read_blob(service, 0);
  read_blob(service, 1);
  zxv_print(zx_call(service, "size"));
  return 0;
}
