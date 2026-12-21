#include <zx.h>
#include "../../modules/lua/value.h"

static void check(int condition) {
  if (!condition) {
    zxv_throw(zxv_string("Lua module storage invariant failed"));
  }
}

static zx_value countdown;

static zx_value bounce(zx_value context, zx_value arguments) {
  (void)context;
  double remaining = zxv_as_number(lua_slot(arguments, 0));
  if (remaining == 0) {
    return zxv_number(42);
  }
  zx_value next = zxv_array();
  lua_store(next, 0, zxv_number(remaining - 1));
  return lua_tail_request(countdown, next);
}

static void zx_module_init(void) {
  zx_value table = zxv_table_new(zxv_number(3), zxv_number(2));
  check(type_of(table) == T_TABLE);
  for (unsigned i = 1; i <= 120; i++) {
    zxv_table_set(table, zxv_number(i), zxv_number(i * 2));
  }
  for (unsigned i = 0; i < 90; i++) {
    zxv_table_set(table, zxv_number(i + 0.5), zxv_number(i));
  }
  check(zxv_table_length(table) == 120);
  check(zxv_as_number(zxv_table_get(table, zxv_number(83))) == 166);
  check(zxv_as_number(zxv_table_get(table, zxv_number(82.5))) == 82);
  zxv_table_set(table, zxv_number(120), undefined());
  check(zxv_table_length(table) == 119);
  zx_value key = undefined();
  unsigned count = 0;
  for (;;) {
    zx_value pair = zxv_table_entry(table, key);
    if (is_nothing(pair)) {
      break;
    }
    key = zxv_get(pair, zxv_number(0));
    zxv_table_set(table, key, undefined());
    count++;
  }
  check(count == 209);
  check(zxv_table_length(table) == 0);
  zx_value keys = zxv_array();
  double identity = zxv_value_id(table);
  check(identity != 0);
  for (unsigned i = 0; i < 64; i++) {
    zx_value item = zxv_table_new(zxv_number(0), zxv_number(0));
    check(zxv_value_id(item) != 0 && zxv_value_id(item) != identity);
    zxv_set(keys, zxv_number(i), item);
    zxv_table_set(table, item, zxv_number(i + 1));
  }
  for (unsigned i = 0; i < 64; i++) {
    zx_value item = zxv_get(keys, zxv_number(i));
    check(zxv_as_number(zxv_table_get(table, item)) == i + 1);
    zxv_table_set(table, item, undefined());
    check(is_nothing(zxv_table_get(table, item)));
  }
  check(zxv_value_id(table) == identity);
  zx_value meta = zxv_table_new(zxv_number(0), zxv_number(0));
  zxv_value_set_meta(table, meta);
  check(zxv_same(zxv_value_meta(table), meta));
  zx_value pack = zxv_pack(zxv_array());
  check(zxv_is_pack(pack));
  check(!zxv_is_pack(table));
  check(is_nothing(first(pack)));
  zxv_set(pack, zxv_number(0), zxv_number(42));
  check(zxv_as_number(first(pack)) == 42);
  zx_value bytes = zxv_as_bytes(zxv_string("é"));
  check(zxv_length(bytes) == 2);
  check(zxv_char_code(bytes, 0) == 195);
  check(zxv_char_code(bytes, 1) == 169);
  countdown = zxv_bind(bounce, undefined());
  zxv_table_set(table, countdown, zxv_number(7));
  check(zxv_as_number(zxv_table_get(table, countdown)) == 7);
  zxv_table_set(table, zxv_string("__index"), meta);
  check(zxv_same(zxv_table_get(table, zxv_string("__index")), meta));
  zx_value arguments = zxv_array();
  lua_store(arguments, 0, zxv_number(1000));
  check(zxv_as_number(lua_invoke(countdown, arguments)) == 42);
  zxv_export("ok", zxv_number(42));
}
