#include <zx.h>

static Value observe(Value api, Value args) {
  Value text = zx_get(args, 0);
  int network = 0;
  for (int i = 0; i < zx_length(text); i++) {
    if (zx_char_code(text, i) == '/') {
      network = 1;
    }
    if (zx_char_code(text, i) == ' ') {
      Value in = zx_method(api, "contains", zx_method(text, "slice", 0, i),
                           zx_method(text, "slice", i + 1));
      return zxv_truth(in) ? zx("yes") : zx("no");
    }
  }
  Value result =
      network ? zx_method(api, "network", text) : zx_method(api, "address", text);
  return zxv_is_string(result) ? result : zx("reject");
}

static void zx_module_init(void) {
  zxv_type_source("export declare const Ip: { observe(text: string): string; };\n");
  Value api = zx_import("ziran/ip/ip.c", "Ip");
  zxv_export("Ip", zx_props("observe", zxv_bind(observe, api)));
}
