#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zx.h>

static unsigned handlers, bodies;
static zx_value token, body;

static zx_value success_body(zx_value context, zx_value arguments) {
  bodies++;
  assert(zxv_length(arguments) == 0);
  zxv_gc_collect();
  return context;
}

static zx_value throw_body(zx_value context, zx_value arguments) {
  bodies++;
  assert(zxv_length(arguments) == 0);
  zxv_gc_collect();
  zxv_throw(context);
  return zxv_undefined();
}

static void check_failing_frame(void) {
  int found = 0;
  for (unsigned depth = 0; depth < 64; depth++) {
    zx_value frame = zxv_frame_at(depth, zxv_undefined());
    if (zxv_value_type(frame) == ZXV_UNDEFINED) {
      break;
    }
    zx_value function = zxv_get(frame, zxv_number(0));
    zx_value info = zxv_function_info(function);
    char *name = zxv_utf8(zxv_get(info, zxv_number(6)));
    assert(name);
    found |= !strcmp(name, "throw_body");
    free(name);
  }
  assert(found);
}

static zx_value handle_error(zx_value context, zx_value arguments) {
  handlers++;
  assert(zxv_length(arguments) == 1);
  check_failing_frame();
  zx_value error = zxv_get(arguments, zxv_number(0));
  zxv_gc_collect();
  if (zxv_as_number(context) == 1) {
    zxv_throw(zxv_number(97));
  }
  if (zxv_as_number(context) == 2) {
    zx_value nested = zxv_handle_call(zxv_bind(throw_body, error),
                                      zxv_bind(handle_error, zxv_number(0)));
    assert(!zxv_truth(zxv_get(nested, zxv_number(0))));
    assert(zxv_same(zxv_get(nested, zxv_number(1)), error));
  }
  return error;
}

static zx_value invalid_handler(zx_value context, zx_value arguments) {
  (void)context;
  (void)arguments;
  return zxv_handle_call(body, zxv_number(3));
}

static zx_value invalid_body(zx_value context, zx_value arguments) {
  (void)context;
  (void)arguments;
  return zxv_handle_call(zxv_number(3), zxv_bind(handle_error, zxv_number(0)));
}

static zx_value probe(zx_value context, zx_value arguments) {
  (void)context;
  (void)arguments;
  return zxv_string("PASS handled calls: values, pre-unwind frames, nesting and GC");
}

static void zx_module_init(void) {
  token = zxv_array();
  zxv_set(token, zxv_number(0), zxv_undefined());
  zxv_set(token, zxv_number(1), zxv_number(83));
  zx_value handler = zxv_bind(handle_error, zxv_number(0));
  body = zxv_bind(success_body, token);
  zx_value result = zxv_handle_call(body, handler);
  assert(zxv_truth(zxv_get(result, zxv_number(0))));
  assert(zxv_same(zxv_get(result, zxv_number(1)), token));
  assert(handlers == 0 && bodies == 1);
  body = zxv_bind(throw_body, token);
  result = zxv_handle_call(body, handler);
  assert(!zxv_truth(zxv_get(result, zxv_number(0))));
  assert(zxv_same(zxv_get(result, zxv_number(1)), token));
  assert(handlers == 1 && bodies == 2);
  result = zxv_handle_call(body, zxv_bind(handle_error, zxv_number(1)));
  assert(!zxv_truth(zxv_get(result, zxv_number(0))));
  assert(zxv_as_number(zxv_get(result, zxv_number(1))) == 97);
  assert(handlers == 2 && bodies == 3);
  result = zxv_handle_call(body, zxv_bind(handle_error, zxv_number(2)));
  assert(!zxv_truth(zxv_get(result, zxv_number(0))));
  assert(zxv_same(zxv_get(result, zxv_number(1)), token));
  assert(handlers == 4 && bodies == 5);
  for (unsigned mode = 0; mode < 2; mode++) {
    zx_value check = mode ? zxv_bind(invalid_body, zxv_undefined())
                          : zxv_bind(invalid_handler, zxv_undefined());
    result = zxv_protect(check);
    assert(!zxv_truth(zxv_get(result, zxv_number(0))));
    char *error = zxv_utf8(zxv_get(result, zxv_number(1)));
    assert(error && strstr(error, "HandledCallArgumentError:"));
    free(error);
    assert(handlers == 4 && bodies == 5);
  }
  zxv_export("probe", zxv_bind(probe, zxv_undefined()));
  puts("PASS handled calls: values, pre-unwind frames, nesting and GC");
}

int main(void) {
  return 0;
}
