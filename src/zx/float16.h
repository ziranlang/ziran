/* Binary16 conversion goes directly from the double precision ZX Number.
 * An intermediate float would round twice at some half-way boundaries. */
static uint16_t encode_half(double number) {
  uint16_t sign = signbit(number) ? 0x8000 : 0;
  double x = fabs(number);
  if (isnan(x)) {
    return sign | 0x7e00;
  }
  if (x >= 65520) {
    return sign | 0x7c00;
  }
  int exponent = 0;
  frexp(x, &exponent);
  int biased = x < 0x1p-14 ? 0 : exponent + 14;
  double scaled = ldexp(x, biased ? 25 - biased : 24);
  unsigned mantissa = (unsigned)scaled;
  double fraction = scaled - mantissa;
  if (fraction > 0.5 || (fraction == 0.5 && (mantissa & 1))) {
    mantissa++;
  }
  /* The implicit leading bit and rounding carry into the exponent field. */
  return sign | (uint16_t)((biased ? (biased - 1) * 1024 : 0) + mantissa);
}

static double decode_half(uint16_t bits) {
  unsigned exponent = (bits >> 10) & 31, mantissa = bits & 1023;
  double x = exponent == 31 ? (mantissa ? NAN : INFINITY)
             : exponent     ? ldexp(1024 + mantissa, (int)exponent - 25)
                            : ldexp(mantissa, -24);
  return bits & 0x8000 ? -x : x;
}
