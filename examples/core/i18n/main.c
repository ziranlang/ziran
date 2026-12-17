#include <zx.h>

int main(void) {
  Value create = zx_import("../../../modules/i18n/i18n.ts", "createI18n");
  Value translate = zx_call(create, zx_list("hello|Hello\n", "hello|Hola\n"));
  zxv_print(zx_call(translate, 0, "hello"));
  zxv_print(zx_call(translate, 1, "hello"));
  return 0;
}
