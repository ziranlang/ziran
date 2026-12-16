/* UI examples supply read/write callbacks backed by the same mutable cell. */
#include <zx.h>

static Value read_cell(Value state, Value args) {
  (void)args;
  return zx_get(state, "value");
}

static Value write_cell(Value state, Value args) {
  zx_set(state, "value", zx_get(args, 0));
  return zxv_undefined();
}

static Value close_cell(Value state, Value args) {
  (void)args;
  zx_set(state, "value", zx_bool(0));
  return zxv_undefined();
}

static Value cell(Value unused, Value args) {
  (void)unused;
  Value state = zx_props("value", zx_get(args, 0));
  return zx_props("read", zxv_bind(read_cell, state), "write",
                  zxv_bind(write_cell, state), "close", zxv_bind(close_cell, state));
}

static void zx_module_init(void) {
  zxv_export("cell", zxv_bind(cell, zx_null()), "(initial: any) => any");
}
