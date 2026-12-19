/* Exercise callbacks as well as direct calls across both C entry ABIs. */
#include <assert.h>
#include <ziran_value.h>

static zx_value identity(zx_value item) {
  return item;
}

static zx_value construct(void) {
  return zxv_object();
}

static zx_value bound(zx_value context, zx_value arguments) {
  return zxv_get(arguments, context);
}

static zx_value numeric_parameter(double number) {
  return zxv_number(number + 1.0);
}

static double numeric_result(zx_value item) {
  return zxv_as_number(item) * 2.0;
}

int main(void) {
  zx_value object = zxv_call0(zxv_callback(construct));
  assert(zxv_equal(identity(object), object));
  assert(zxv_equal(zxv_call1(zxv_callback(identity), object), object));
  zx_value callback = zxv_bind(bound, zxv_number(1));
  assert(zxv_equal(zxv_call2(callback, zxv_null(), object), object));
  zx_value seven = zxv_call1(zxv_callback(numeric_parameter), zxv_number(6));
  assert(zxv_as_number(seven) == 7.0);
  assert(zxv_as_number(zxv_call1(zxv_callback(numeric_result), seven)) == 14.0);
  zxv_print(zxv_string("PASS C value entries"));
  return 0;
}
