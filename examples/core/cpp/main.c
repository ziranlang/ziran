#include <zx.h>

int main(void) {
  Value preprocess = zx_import("ziran/cpp/assembly.c", "preprocess");
  zxv_print(
      zx_call(preprocess, "#define WIDTH 8\n#if WIDTH == 8\n.byte WIDTH\n#endif"));
  return 0;
}
