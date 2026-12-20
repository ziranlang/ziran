/* Java numeric compatibility, compiled into the consumer image.
 * Typed C99 operations need no JavaScript Math namespace or engine hook.
 * Apply Java NaN/saturation policy before C's checked integer cast. */
#include <stdint.h>

double java_f32(double value) {
  return (double)(float)value;
}

double java_i32(double value) {
  if (value != value) {
    return 0;
  }
  if (value >= 2147483647.0) {
    return 2147483647.0;
  }
  if (value <= -2147483648.0) {
    return -2147483648.0;
  }
  return (double)(int32_t)value;
}

double java_mul32(double left, double right) {
  /* Inputs have undergone Java binary numeric promotion. Unsigned arithmetic
   * retains the low word without signed C overflow. */
  /* Nondecimal int literals may arrive as their unsigned word spelling.
   * Map signed inputs into that same range before the checked C99 cast. */
  uint32_t a = (uint32_t)(left < 0 ? left + 4294967296.0 : left);
  uint32_t b = (uint32_t)(right < 0 ? right + 4294967296.0 : right);
  uint32_t product = a * b;
  return product <= 2147483647u ? (double)product : (double)product - 4294967296.0;
}
