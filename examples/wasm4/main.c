#include <zx.h>
#include "cart.c"

int main(void) {
  zx_call(zx_import("ziran/wasm4", "play"), "orbit", update, start);
  return 0;
}
