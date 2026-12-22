#include <ziran_value.h>
#include <stdio.h>
#include <assert.h>

/* A closure answers with the result type its function declares. Every other
 * value declares none. */
static zx_value any(zx_value value) {
  return value;
}

static zx_value rest(zx_value context, zx_value arguments) {
  (void)context;
  return arguments;
}

static double number(double value) {
  return value;
}

static int declared(zx_value value) {
  return (int)zxv_result_type(value);
}

int main(void) {
  assert(declared(zxv_callback(any)) == 255);
  assert(declared(zxv_bind(rest, zxv_undefined())) == 255);
  assert(declared(zxv_number(5)) == -1);
  assert(declared(zxv_boolean(1)) == -1);
  assert(declared(zxv_string("text")) == -1);
  assert(declared(zxv_list(zxv_number(1))) == -1);
  assert(declared(zxv_undefined()) == -1);
  assert(declared(zxv_null()) == -1);
  assert(zxv_is_closure(zxv_callback(number)));
  assert(!zxv_is_closure(zxv_number(5)));
  assert(!zxv_is_closure(zxv_undefined()));
  assert(zxv_parameter_type(zxv_callback(number), zxv_number(0)) == ZXV_NUMBER);
  assert(zxv_parameter_type(zxv_callback(any), zxv_number(0)) == 255);
  assert(zxv_parameter_type(zxv_callback(number), zxv_number(1)) == -1);
  assert(zxv_parameter_type(zxv_callback(number), zxv_number(-1)) == -1);
  assert(zxv_parameter_type(zxv_number(5), zxv_number(0)) == 0);
  puts("PASS result types: closures and values without one");
  return 0;
}
