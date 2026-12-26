/* Each conversion oracle consumes one signed Unix timestamp per line. */
#include <stdio.h>
#include <zx.h>

static Value timestamps(Value self, Value args) {
  (void)self;
  (void)args;
  Value out = zx_array();
  int c;
  while ((c = getchar()) != EOF) {
    int negative = c == '-';
    if (negative) {
      c = getchar();
    }
    if (c < '0' || c > '9') {
      return zx_array();
    }
    double value = 0;
    do {
      value = value * 10 + (c - '0');
      c = getchar();
    } while (c >= '0' && c <= '9');
    if (c != '\n' && c != EOF) {
      return zx_array();
    }
    zx_set(out, zx_length(out), negative ? -value : value);
  }
  return out;
}

static void zx_module_init(void) {
  zxv_export("timestamps", zxv_bind(timestamps, zx_null()));
  zxv_type_source("export declare function timestamps(): number[];\n");
}
