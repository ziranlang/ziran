#include <zx.h>

static Value is_undefined(Value value) {
  return zx_bool(zxv_equal(value, zxv_undefined()));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "_isUndefined", zxv_callback(is_undefined));
  zxv_export("_isUndefined", zx_get(api, "_isUndefined"));
  zxv_export("_record",
             zx_get(zx_import("../../../python-libs/values.c", "Values"), "record"));
  Value v_PQescapeBytea = zx_import("ziran/libpq/libpq", "PQescapeBytea");
  zx_set(api, "PQescapeBytea", v_PQescapeBytea);
  zxv_export("PQescapeBytea", v_PQescapeBytea);
  Value v_PQmblen = zx_import("ziran/libpq/libpq", "PQmblen");
  zx_set(api, "PQmblen", v_PQmblen);
  zxv_export("PQmblen", v_PQmblen);
  Value v_PQmblenBounded = zx_import("ziran/libpq/libpq", "PQmblenBounded");
  zx_set(api, "PQmblenBounded", v_PQmblenBounded);
  zxv_export("PQmblenBounded", v_PQmblenBounded);
  Value v_PQunescapeBytea = zx_import("ziran/libpq/libpq", "PQunescapeBytea");
  zx_set(api, "PQunescapeBytea", v_PQunescapeBytea);
  zxv_export("PQunescapeBytea", v_PQunescapeBytea);
  zxv_export("Library", api);
}
