#include "sampling.h"

#define XTERM(name) zx_import("../../../modules/terminal/xterm", #name)

static int render_edits(int incremental) {
  Value terminal = zx_call(XTERM(create),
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
  int edit = 0;
  for (int sample = -WARMUP; sample < SAMPLES; sample++) {
    int count = 0, reused = 24;
    double start = zxv_now(), elapsed = 0;
    do {
      Value old = rows;
      zx_call(write, edit++ % 2 ? "\rX" : "\rY");
      if (!incremental) {
        zx_call(refresh, 0, 23);
      }
      rows = zx_call(children);
      if (zx_length(rows) != 24) {
        zxv_throw(zx("Expected 24 terminal rows"));
      }
      int same = 0;
      for (int y = 0; y < 24; y++) {
        same += zx_equal(zx_get(rows, y), zx_get(old, y));
      }
      if (same < reused) {
        reused = same;
      }
      count++;
      elapsed = zxv_now() - start;
    } while (sample >= 0 && (elapsed < SAMPLE_MS || count % 2 == 0));
    if (sample >= 0) {
      zxv_print(
          zxv_json_stringify(zx_props("ms", elapsed / count, "steps", count, "total",
                                      24, "reused", reused, "output", rows)));
    }
  }
  zx_method(terminal, "dispose");
  return 0;
}

/* Every chunk ends with more lines than the screen has rows, so the visible
 * screen is the same after any whole number of writes. */
static int write_output(void) {
  Value terminal = zx_call(XTERM(create), zx_props("cols", 80, "rows", 24));
  Value write = zx_get(terminal, "write");
  Value chunk = zx("");
  for (int i = 0; i < 200; i++) {
    chunk = zx_join(chunk, "\033[38;5;", i % 256, "m", i,
                    "\033[0m the quick brown fox ", "jumps over the lazy dog \033[1;4m",
                    (i * 7919) % 100000, "\033[0m 界面 done\r\n");
  }
  double bytes =
      zx_number(zx_call(zx_import("../../../modules/text/utf8", "byteLength"), chunk));
  for (int sample = -WARMUP; sample < SAMPLES; sample++) {
    int count = 0;
    double start = zxv_now(), elapsed = 0;
    do {
      zx_call(write, chunk);
      count++;
      elapsed = zxv_now() - start;
    } while (sample >= 0 && elapsed < SAMPLE_MS);
    if (sample >= 0) {
      zxv_print(zxv_json_stringify(
          zx_props("ms", elapsed / count, "steps", count, "bytes", bytes)));
    }
  }
  Value buffer = zx_get(zx_get(terminal, "buffer"), "active");
  int base = (int)zx_number(zx_get(buffer, "baseY"));
  Value screen = zx_array();
  for (int y = 0; y < 24; y++) {
    Value line = zx_method(buffer, "getLine", base + y);
    zxv_set(screen, zx(y), zx_method(line, "translateToString", zx_bool(1)));
  }
  zxv_print(zxv_json_stringify(zx_props(
      "output",
      zx_props("screen", screen, "cursorX", zx_get(buffer, "cursorX"), "cursorY",
               zx_get(buffer, "cursorY"), "length", zx_get(buffer, "length")))));
  zx_method(terminal, "dispose");
  return 0;
}
