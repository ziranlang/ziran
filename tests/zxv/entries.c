/* Exercise callbacks as well as direct calls across both C entry ABIs. */
#include <assert.h>
#include <zx.h>

static zx_value identity(zx_value item) {
  return item;
}

static zx_value construct(void) {
  return zxv_object();
}

static zx_value bound(zx_value context, zx_value arguments) {
  return zxv_get(arguments, context);
}

static zx_value pick(zx_value context, zx_value first, zx_value second) {
  return zxv_equal(context, first) ? second : first;
}

static zx_value collect(zx_value context, zx_value arguments) {
  assert(zxv_equal(context, zxv_number(42)));
  /* Arguments arrive as one plain array; Lua value packs were retired. */
  assert(zxv_value_type(arguments) == ZXV_ARRAY);
  return arguments;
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
  zx_value method = zxv_bind_method(bound, zxv_number(0));
  assert(zxv_equal(zxv_call1(method, object), object));
  zx_value partial = zx_bind(pick, 19);
  assert(zxv_equal(zxv_call2(partial, zxv_number(19), object), object));
  zx_value collect_args = zxv_bind(collect, zxv_number(42));
  zx_value empty = zxv_call0(collect_args);
  assert(zxv_length(empty) == 0);
  zxv_set(empty, zxv_number(0), object);
  assert(zxv_length(zxv_call0(collect_args)) == 0);
  zx_value values = zxv_call3(collect_args, object, zxv_undefined(), zxv_null());
  assert(zxv_length(values) == 3);
  assert(zxv_equal(zxv_get(values, zxv_number(0)), object));
  assert(zxv_equal(zxv_get(values, zxv_number(1)), zxv_undefined()));
  assert(zxv_equal(zxv_get(values, zxv_number(2)), zxv_null()));
  zx_value seven = zxv_call1(zxv_callback(numeric_parameter), zxv_number(6));
  assert(zxv_as_number(seven) == 7.0);
  assert(zxv_as_number(zxv_call1(zxv_callback(numeric_result), seven)) == 14.0);
  zxv_print(zxv_string("PASS C value entries"));
  return 0;
}
