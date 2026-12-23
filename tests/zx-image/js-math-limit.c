/* Compile the same private iterator consumer at its real count boundary.
 * No test-only count override or export enters the product module. */
#define JS_STRING_NUMBER_IMPORT "../../modules/javascript/string-number.c"
#define zx_module_init javascript_math_init
#include "../../modules/javascript/math.c"
#undef zx_module_init

static Value near_limit(Value iterator) {
  return sum_iterator(iterator, zx_get(iterator, "next"), UINT64_C(9007199254740991));
}

static void zx_module_init(void) {
  zxv_export("nearLimit", zxv_callback(near_limit));
}
