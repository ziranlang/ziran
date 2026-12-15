#include <ziran_value.h>

/* Exercise the public portable parser and generator, without a host parser. */
static zx_value observe(zx_value context, zx_value arguments) {
  (void)context;
  zx_value text = zxv_get(arguments, zxv_number(0));
  zx_value parsed = zxv_json_parse_safe(text);
  if (!zxv_truth(zxv_get(parsed, zxv_string("ok")))) {
    return zxv_string("reject");
  }
  zx_value value = zxv_get(parsed, zxv_string("value"));
  return zxv_concat(zxv_string("accept "), zxv_json_stringify(value));
}

static void zx_module_init(void) {
  zx_value api = zxv_object();
  zxv_set(api, zxv_string("observe"), zxv_bind(observe, zxv_undefined()));
  zxv_export("Json", api, "{ observe(text: string): string }");
}
