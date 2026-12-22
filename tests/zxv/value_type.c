/* Pass distinct live value kinds through one shared tag read. */
#include <assert.h>
#include <ziran_value.h>

static double kind(zx_value value) {
  return zxv_value_type(value);
}

/* A bound C function is a live function value. Lua tables were retired with
   the runtime's table semantics, so no value reports ZXV_TABLE any more. */
static zx_value echo(zx_value context, zx_value arguments) {
  (void)arguments;
  return context;
}

int main(void) {
  assert(kind(zxv_undefined()) == 0);
  assert(kind(zxv_number(-3.5)) == 1);
  assert(kind(zxv_boolean(0)) == 2);
  assert(kind(zxv_string("test")) == 3);
  assert(kind(zxv_array()) == 4);
  assert(kind(zxv_object()) == 5);
  assert(kind(zxv_null()) == 7);
  assert(kind(zxv_bind(echo, zxv_undefined())) == 6);
  zxv_print(zxv_string("PASS value types"));
  return 0;
}
