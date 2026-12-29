#include <zx.h>

int main(void) {
  Value assemble = zx_import("ziran/asm/asm.c", "assemble");
  Value obj = zx_call(assemble, ".globl answer\nanswer: mov $42, %eax\nret\n");
  zxv_print(zx_get(obj, 18));
  zxv_print(zx_get(obj, 65));
  return 0;
}
