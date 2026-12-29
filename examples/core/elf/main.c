#include <zx.h>

int main(void) {
  Value writer = zx_import("ziran/elf/elf.c", "writeFunction");
  Value obj = zx_call(writer, "answer", zx_list(184, 42, 0, 0, 0, 195));
  zxv_print(zx_get(obj, 18));
  zxv_print(zx_get(obj, 65));
  return 0;
}
