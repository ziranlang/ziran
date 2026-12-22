/* What a C module receives from Lua and hands back, with parameters of any
 * type. text-boundary.lua holds the checks. */
#include <zx.h>

static zx_value length(zx_value value) {
  return zxv_number(zxv_length(value));
}

static zx_value unit(zx_value value, zx_value index) {
  return zxv_number(zxv_char_code(value, zxv_as_number(index)));
}

static zx_value is_bytes(zx_value value) {
  return zxv_boolean(zxv_is_bytes(value));
}

static zx_value same(zx_value value) {
  return value;
}

static zx_value field(zx_value object, zx_value key) {
  return zxv_number(zxv_length(zxv_get(object, key)));
}

/* The length of a callback's result, or -1 when it is not a string. */
static zx_value call(zx_value function, zx_value value) {
  zx_value result = zxv_call1(function, value);
  return zxv_number(zxv_is_string(result) ? zxv_length(result) : -1.0);
}

static zx_value call_field(zx_value object, zx_value key, zx_value value) {
  return call(zxv_get(object, key), value);
}

static zx_value text(zx_value unused) {
  (void)unused;
  return zxv_string("é😀");
}

/* Every argument in one array, as a variadic function takes them. */
static zx_value last(zx_value context, zx_value arguments) {
  (void)context;
  return zxv_number(
      zxv_length(zxv_get(arguments, zxv_number(zxv_length(arguments) - 1.0))));
}

static void zx_module_init(void) {
  zxv_export("length", zxv_callback(length));
  zxv_export("unit", zxv_callback(unit));
  zxv_export("is_bytes", zxv_callback(is_bytes));
  zxv_export("same", zxv_callback(same));
  zxv_export("field", zxv_callback(field));
  zxv_export("call", zxv_callback(call));
  zxv_export("call_field", zxv_callback(call_field));
  zxv_export("text", zxv_callback(text));
  zxv_export("last", zxv_bind(last, zxv_undefined()));
}
