#include <zx.h>

int main(void) {
  Value parse = zx_import("../../../modules/csv/csv.c", "zx_csv_parse");
  Value rows = zx_call(parse, "a,\"b,c\",\"d\"\"e\"\r\n1,2,", ",");
  zxv_print(zxv_json_stringify(rows));
  return 0;
}
