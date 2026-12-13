#include <zx.h>

static int render_edits(int incremental) {
  Value terminal = zx_call(zx_import("../../../modules/terminal/xterm", "create"),
                           zx_props("cols", 80, "rows", 24, "cursorBlink", zx_bool(0)));
  Value write = zx_get(terminal, "write");
  Value refresh = zx_get(terminal, "refresh");
  for (int i = 0; i < 24; i++) {
    zx_call(write, zx_join(i ? "\r\n" : "", "row ", i, " · full-width 界 · ",
                           "the quick brown fox jumps over the lazy dog"));
  }
  zx_call(write, "\033[10;1H");
  Value children = zx_get(zx_get(zx_method(terminal, "open"), "children"), 0);
  Value rows = zx_call(children);
  for (int i = 0; i < 23; i++) {
    Value old = rows;
    double start = zxv_now();
    zx_call(write, i % 2 ? "\rX" : "\rY");
    if (!incremental) {
      zx_call(refresh, 0, 23);
    }
    rows = zx_call(children);
    double elapsed = zxv_now() - start;
    if (zx_length(rows) != 24) {
      zxv_throw(zx("Expected 24 terminal rows"));
    }
    int reused = 0;
    for (int y = 0; y < 24; y++) {
      reused += zx_equal(zx_get(rows, y), zx_get(old, y));
    }
    if (i >= 3) {
      zxv_print(zxv_json_stringify(
          zx_props("ms", elapsed, "total", 24, "reused", reused, "output", rows)));
    }
  }
  zx_method(terminal, "dispose");
  return 0;
}
