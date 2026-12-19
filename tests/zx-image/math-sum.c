#include "../../modules/math/sum.h"
#include <ziran_value.h>

/* Another frontend calls the same header compiled into this saved image.
 * This test adapter accepts finite numbers only; no language coercion. */
static zx_value sum_finite(zx_value context, zx_value arguments) {
  (void)context;
  zx_value values = zxv_get(arguments, zxv_number(0));
  ZiranSum sum;
  ziran_sum_init(&sum);
  for (size_t i = 0; i < (size_t)zxv_length(values); i++) {
    zx_value value = zxv_get(values, zxv_number(i));
    if (!zxv_is_number(value) || !ziran_sum_add(&sum, zxv_as_number(value))) {
      zxv_throw(zxv_type_error(__zxv_literal_string("expected finite numbers")));
    }
  }
  return zxv_number(ziran_sum_result(&sum, 0));
}

static void zx_module_init(void) {
  zxv_export("sumFinite", zxv_bind(sum_finite, zxv_null()));
}
