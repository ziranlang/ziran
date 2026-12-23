#include <ziran_value.h>

void emit(zx_value value) {
  zxv_print(zxv_json_stringify(zxv_list(value)));
}

static zx_value resolved(zx_value data, zx_value value) {
  emit(value);
  return zxv_undefined();
}

static zx_value rejected(zx_value data, zx_value error) {
  zxv_throw(error);
  return zxv_undefined();
}

void emit_async(zx_value value) {
  zxv_awaitable_react(value, zxv_callback(resolved), zxv_callback(rejected),
                      zxv_undefined());
}

zx_value has(zx_value collection, zx_value key) {
  return zxv_method1(collection, "has", key);
}

/* Callbacks run inside the C probe with the same inputs as the other frontends. */
#define FIRST zxv_get(args, zxv_number(0))
#define TEXT zxv_get(FIRST, zxv_string("text"))

static zx_value hook_mode(zx_value hooks, zx_value block) {
  zxv_set(hooks, zxv_string("block"), block);
  return hooks;
}

static zx_value visit(zx_value self, zx_value args) {
  return zxv_get(FIRST, zxv_string("type"));
}

static zx_value heading(zx_value self, zx_value args) {
  return zxv_concat(zxv_concat(zxv_string("["), TEXT), zxv_string("]"));
}

static zx_value preprocess(zx_value self, zx_value args) {
  return zxv_concat(zxv_string("# "), FIRST);
}

static zx_value uppercase(zx_value self, zx_value args) {
  if (zxv_equal(visit(self, args), zxv_string("text"))) {
    zxv_set(FIRST, zxv_string("text"), zxv_method0(TEXT, "toUpperCase"));
  }
  return zxv_undefined();
}

static zx_value bookmark(zx_value self, zx_value args) {
  if (zxv_char_code(FIRST, 0) != '@' || zxv_char_code(FIRST, 1) != '@') {
    return zxv_undefined();
  }
  return zxv_record("type", zxv_string("pin"), "raw", zxv_string("@@"), "text",
                    zxv_string("here"));
}

static zx_value start_pin(zx_value self, zx_value args) {
  return zxv_method1(FIRST, "indexOf", zxv_string("@@"));
}

static zx_value custom_heading(zx_value self, zx_value args) {
  if (zxv_char_code(FIRST, 0) != '!' || zxv_char_code(FIRST, 1) != ' ') {
    return zxv_boolean(0);
  }
  return zxv_record("type", zxv_string("html"), "raw", FIRST, "text",
                    zxv_string("alert"));
}
