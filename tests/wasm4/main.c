#include <zx.h>

void start(void);
void update(void);

void main(void) {
  zxv_load("./cart.c");
  zxv_call(zxv_import("../../modules/wasm4", "play"),
           zx_list("provider-test", zxv_callback(update), zxv_callback(start)));
}
