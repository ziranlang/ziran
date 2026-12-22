/* A module that keeps a state in objects, for the JavaScript and Python tests. */
#include <zx.h>
static zx_value key;

static zx_value mark(zx_value object, zx_value value) {
  zxv_state_set(object, key, zx("Clock"), value);
  return object;
}

static zx_value read_state(zx_value object) {
  return zxv_state_get(object, key);
}

static zx_value make(zx_value value) {
  return mark(zx_object(), value);
}

static zx_value forge(zx_value object) {
  return zxv_state_set(object, zx_object(), zx("Clock"), zx(0));
}

static void zx_module_init(void) {
  key = zx_object();
  zxv_export("mark", zxv_callback(mark));
  zxv_export("readState", zxv_callback(read_state));
  zxv_export("make", zxv_callback(make));
  zxv_export("forge", zxv_callback(forge));
}
