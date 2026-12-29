#include "../../modules/math/scalar.h"
#include "../../modules/math/decimal.h"
#include <assert.h>
#include <stdio.h>

/* The C99 consumer reaches the typed numeric ABI rather than the JS adapter. */
int main(void) {
  assert(ziran_scalar(ZIRAN_POW, 1, INFINITY) == 1);
  assert(ziran_scalar(ZIRAN_POW, -1, INFINITY) == 1);
  assert(ziran_scalar(ZIRAN_POW, NAN, 0) == 1);
  assert(ziran_scalar(ZIRAN_CBRT, 27, 0) == ziran_cbrt(27));
  assert(ziran_scalar(ZIRAN_CLZ32, NAN, 0) == 32);
  assert(ziran_scalar(ZIRAN_IMUL, 4294967295.0, 5) == -5);
  assert(signbit(ziran_scalar(ZIRAN_ROUND_HALF_UP, -0.5, 0)));
  assert(signbit(ziran_scalar(ZIRAN_MINIMUM, 0, -0.0)));
  assert(!signbit(ziran_scalar(ZIRAN_MAXIMUM, -0.0, 0)));
  assert(isnan(ziran_scalar(ZIRAN_MINIMUM, NAN, 1)));
  assert(ziran_scalar(ZIRAN_HYPOT, NAN, INFINITY) == INFINITY);
  assert(ziran_scalar(ZIRAN_FROUND, 16777217, 0) == 16777216);
  assert(ziran_scalar(ZIRAN_F16ROUND, 2049, 0) == 2048);
  assert(ziran_decimal("9007199254740993", 16, 0) == 9007199254740992.0);
  assert(ziran_decimal("49406564584124654", 17, -340) == 0x1p-1074);
  assert(ziran_radix_integer("20000000000001", 14, 4) == 9007199254740992.0);
  puts("43");
  return 0;
}
