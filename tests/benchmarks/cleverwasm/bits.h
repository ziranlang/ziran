/* ZX C99 stores floating values in tagged slots. Do not alias those slots
 * through an integer pointer. A tagged NaN cannot attest its original bits. */
static u64 pack_ieee(double number, int fraction, int bias) {
  if (isnan(number)) {
    abort();
  }
  u64 sign = signbit(number) ? (u64)(2 * bias + 2) << fraction : 0;
  if (number == 0) {
    return sign;
  }
  if (isinf(number)) {
    return sign | ((u64)(2 * bias + 1) << fraction);
  }
  int exponent;
  double significand = frexp(fabs(number), &exponent);
  exponent += bias - 1;
  if (exponent <= 0) {
    return sign | (u64)ldexp(fabs(number), bias + fraction - 1);
  }
  return sign | ((u64)exponent << fraction) | (u64)ldexp(2 * significand - 1, fraction);
}

static double unpack_ieee(u64 bits, int fraction, int bias) {
  unsigned top = (u32)(bits >> fraction);
  int exponent = top & (2 * bias + 1);
  u64 tail = bits & (((u64)1 << fraction) - 1);
  double value;
  if (exponent == 2 * bias + 1) {
    /* A canonical quiet NaN can be used as a numeric sentinel. Other
     * payloads and signaling NaNs still require exact bit preservation. */
    if (tail && tail != ((u64)1 << (fraction - 1))) {
      abort();
    }
    value = tail ? NAN : INFINITY;
  } else {
    value = ldexp((exponent ? 1.0 : 0.0) + ldexp((double)tail, -fraction),
                  (exponent ? exponent : 1) - bias);
  }
  return top & (2 * bias + 2) ? -value : value;
}

#define i32_reinterpret_f32(v) ((u32)pack_ieee(v, 23, 127))
#define i64_reinterpret_f64(v) pack_ieee(v, 52, 1023)
#define f32_reinterpret_i32(v) ((f32)unpack_ieee(v, 23, 127))
#define f64_reinterpret_i64(v) unpack_ieee(v, 52, 1023)
