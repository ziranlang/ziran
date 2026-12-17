#include <zx.h>

int main(void) {
  Value parse = zx_import("../../../modules/csv/csv.ts", "parse");
  Value format = zx_import("../../../modules/csv/csv.ts", "format");
  Value rows = zx_call(parse, "city,region\n\"Lima, Peru\",PE", ",");
  zxv_print(zx_get(zx_get(rows, 1), 0));
  zxv_print(zx_call(format, rows, "|"));
  return 0;
}
