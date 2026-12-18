#include <zx.h>

static Value array(Value unused, Value args) {
  (void)unused;
  return args;
}

static Value record(Value unused, Value args) {
  (void)unused;
  Value out = zx_object();
  for (int i = 0; i < zx_length(args); i += 2) {
    zxv_set(out, zx_get(args, i), zx_get(args, i + 1));
  }
  return out;
}

static Value bytes(Value unused, Value args) {
  (void)unused;
  return zxv_new_bytes(zx_get(args, 0));
}

static Value get(Value unused, Value args) {
  (void)unused;
  return zxv_get(zx_get(args, 0), zx_get(args, 1));
}

static Value map_get(Value unused, Value args) {
  (void)unused;
  return zx_method(zx_get(args, 0), "get", zx_get(args, 1));
}

static Value set(Value unused, Value args) {
  (void)unused;
  zxv_set(zx_get(args, 0), zx_get(args, 1), zx_get(args, 2));
  return zx_null();
}

/* Call a member method of a dynamic value by name. */
static Value method(Value unused, Value args) {
  (void)unused;
  Value receiver = zx_get(args, 0);
  Value function = zxv_get(receiver, zx_get(args, 1));
  Value rest = zxv_array();
  for (int i = 2; i < zx_length(args); i++) {
    zx_method(rest, "push", zx_get(args, i));
  }
  return zxv_call_receiver(function, receiver, rest);
}

static Value add(Value unused, Value args) {
  (void)unused;
  return zx(zx_number(zx_get(args, 0)) + zx_number(zx_get(args, 1)));
}

static Value equal(Value unused, Value args) {
  (void)unused;
  return zx_bool(zxv_equal(zx_get(args, 0), zx_get(args, 1)));
}

static void zx_module_init(void) {
  zxv_export("nullValue", zx_null());
  zxv_export("get", zxv_bind(get, zx_null()));
  zxv_export("bytes", zxv_bind(bytes, zx_null()));
  zxv_export("mapGet", zxv_bind(map_get, zx_null()));
  Value api =
      zx_props("equal", zxv_bind(equal, zx_null()), "array", zxv_bind(array, zx_null()),
               "record", zxv_bind(record, zx_null()), "bytes",
               zxv_bind(bytes, zx_null()), "get", zxv_bind(get, zx_null()), "add",
               zxv_bind(add, zx_null()), "set", zxv_bind(set, zx_null()),
               "method", zxv_bind(method, zx_null()));
  zxv_export("Values", api);
}
