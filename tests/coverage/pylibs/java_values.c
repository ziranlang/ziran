/* Generic value operations for Java coverage clients. No probes, inputs or
 * library-specific behavior belong here: Java supplies every value and call. */
#include <zx.h>

static Value call(Value context, Value args) {
  (void)context;
  return zxv_call(zx_get(args, 0), zx_get(args, 1));
}

static Value get(Value context, Value args) {
  (void)context;
  return zxv_get(zx_get(args, 0), zx_get(args, 1));
}

static Value set(Value context, Value args) {
  (void)context;
  zxv_set(zx_get(args, 0), zx_get(args, 1), zx_get(args, 2));
  return zx_undefined();
}

static Value record(Value context, Value args) {
  (void)context;
  Value pairs = zx_get(args, 0), result = zx_object();
  for (int i = 0; i < zx_length(pairs); i += 2) {
    zxv_set(result, zx_get(pairs, i), zx_get(pairs, i + 1));
  }
  return result;
}

static Value object(Value context, Value args) {
  (void)context;
  (void)args;
  return zx_object();
}

static Value truth(Value context, Value args) {
  (void)context;
  return zx_bool(zx_truth(zx_get(args, 0)));
}

static Value equal(Value context, Value args) {
  (void)context;
  return zx_bool(zx_equal(zx_get(args, 0), zx_get(args, 1)));
}

static Value number(Value context, Value args) {
  (void)context;
  return zxv_number(zx_number(zx_get(args, 0)));
}

static Value length(Value context, Value args) {
  (void)context;
  return zxv_number(zx_length(zx_get(args, 0)));
}

static Value text(Value context, Value args) {
  (void)context;
  return zx_text(zx_get(args, 0));
}

static Value json(Value context, Value args) {
  (void)context;
  return zxv_json_stringify(zx_get(args, 0));
}

static Value protect(Value context, Value args) {
  (void)context;
  return zxv_protect(zx_get(args, 0));
}

static void zx_module_init(void) {
  Value api = zx_object();
  zx_set(api, "call", zxv_bind(call, zx_undefined()));
  zx_set(api, "get", zxv_bind(get, zx_undefined()));
  zx_set(api, "set", zxv_bind(set, zx_undefined()));
  zx_set(api, "record", zxv_bind(record, zx_undefined()));
  zx_set(api, "object", zxv_bind(object, zx_undefined()));
  zx_set(api, "truth", zxv_bind(truth, zx_undefined()));
  zx_set(api, "equal", zxv_bind(equal, zx_undefined()));
  zx_set(api, "number", zxv_bind(number, zx_undefined()));
  zx_set(api, "length", zxv_bind(length, zx_undefined()));
  zx_set(api, "text", zxv_bind(text, zx_undefined()));
  zx_set(api, "json", zxv_bind(json, zx_undefined()));
  zx_set(api, "protect", zxv_bind(protect, zx_undefined()));
  zxv_export("Values", api,
             "{ call(fn: any, args: any[]): any;"
             " get(value: any, key: any): any;"
             " set(value: any, key: any, item: any): void;"
             " record(pairs: any[]): any; object(): any;"
             " truth(value: any): boolean; equal(a: any, b: any): boolean;"
             " number(value: any): number; length(value: any): number;"
             " text(value: any): string; json(value: any): string;"
             " protect(fn: any): any }");
}
