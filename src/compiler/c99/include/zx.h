/* Short forms for C99 apps that call ZX modules. */
#ifndef ZIRAN_ZX_APP_H
#define ZIRAN_ZX_APP_H

#include <ziran_value.h>

typedef zx_value Value;

/* The compiler converts each argument using its C type. The leading tag
 * supplies a fixed parameter for C99 varargs and emits no instructions. */
Value __zxv_box(int tag, ...);
Value __zxv_items(int tag, ...);
Value __zxv_join(int tag, ...);
Value __zxv_apply(Value function, ...);
Value __zxv_method(Value receiver, const char *method, ...);
Value __zxv_props(const char *key, ...);
Value __zxv_partial(Value function, Value context);

#define zx(value) __zxv_box(0, (value))
#define zx_list(...) __zxv_items(0, __VA_ARGS__)
#define zx_join(...) __zxv_join(0, __VA_ARGS__)
#define zx_call __zxv_apply
#define zx_method __zxv_method
#define zx_props __zxv_props
#define zx_get(object, key) zxv_get((object), zx(key))
#define zx_set(object, key, value) zxv_set((object), zx(key), zx(value))
#define zx_bind(function, context) __zxv_partial(zxv_callback(function), zx(context))

#define zx_import zxv_import
#define zx_load zxv_load
#define zx_array zxv_array
#define zx_object zxv_object
#define zx_null zxv_null
#define zx_undefined zxv_undefined
#define zx_bool zxv_boolean
#define zx_number(value) zxv_as_number(zx(value))
#define zx_text(value) zxv_to_string(zx(value))
#define zx_truth(value) zxv_truth(zx(value))
#define zx_equal(left, right) zxv_equal(zx(left), zx(right))
#define zx_length zxv_length
#define zx_char_code zxv_char_code

#endif
