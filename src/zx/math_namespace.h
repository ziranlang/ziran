/* A finite binary64 is an integer multiple of 2^-1074. Summing positive and
 * negative magnitudes separately avoids intermediate overflow and cancellation.
 * The largest finite input needs 2098 bits, plus 53 for the iterable length. */
#define SUM_WORDS 68

static void add_significand(uint32_t *words, uint64_t value, unsigned shift) {
  size_t at = shift / 32;
  unsigned offset = shift % 32;
  uint64_t carry = 0;
  while (value || carry) {
    uint64_t part = (uint64_t)(uint32_t)value << offset;
    uint64_t sum = words[at] + (uint64_t)(uint32_t)part + carry;
    words[at++] = (uint32_t)sum;
    carry = (part >> 32) + (sum >> 32);
    value >>= 32;
  }
}

static double rounded_difference(uint32_t *pos, uint32_t *neg, int minus_zero) {
  int top = SUM_WORDS - 1;
  while (top >= 0 && pos[top] == neg[top]) {
    top--;
  }
  if (top < 0) {
    return minus_zero ? -0. : 0.;
  }
  int negative = neg[top] > pos[top];
  uint32_t *larger = negative ? neg : pos, *smaller = negative ? pos : neg;
  uint64_t borrow = 0;
  for (int i = 0; i <= top; ++i) {
    uint64_t rest = (uint64_t)larger[i] - smaller[i] - borrow;
    larger[i] = (uint32_t)rest;
    borrow = rest >> 63;
  }
  int bit = 32 * top + 31;
  while (!(larger[bit / 32] & (UINT32_C(1) << (bit % 32)))) {
    bit--;
  }
  int discarded = bit > 52 ? bit - 52 : 0;
  uint64_t significant = 0;
  for (; bit >= discarded; bit--) {
    significant = (significant << 1) | ((larger[bit / 32] >> (bit % 32)) & 1);
  }
  if (bit >= 0 && ((larger[bit / 32] >> (bit % 32)) & 1)) {
    /* Halfway results round to an even significand. */
    int sticky = significant & 1;
    for (--bit; !sticky && bit >= 0; --bit) {
      sticky = (larger[bit / 32] >> (bit % 32)) & 1;
    }
    significant += sticky;
  }
  double result = ldexp((double)significant, discarded - 1074);
  return negative ? -result : result;
}

static ZxValue math_sum_precise(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t n) {
  (void)fn;
  if (!n) {
    property_error(r, "Math.sumPrecise requires an iterable");
  }
  ZxValue live[] = {iterator_from(r, args[0]), zx_void()};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  uint32_t positive[SUM_WORDS] = {0}, negative[SUM_WORDS] = {0};
  int minus_zero = 1;
  double exceptional = 0;
  uint64_t count = 0;
  while (iterator_pull(r, live[0], &live[1])) {
    if (++count > UINT64_C(9007199254740991)) {
      ZxValue message = zx_utf8(r, "too many numbers for Math.sumPrecise");
      zx_throw(r, error_new(r, ZX_BUILTIN_RANGE_ERROR, &message, 1));
    }
    if (live[1].type != ZX_NUMBER) {
      ZxValue close = zx_get(r, live[0], zx_utf8(r, "return"));
      if (close.type == ZX_FUNCTION) {
        zx_call(r, close, NULL, 0);
      }
      property_error(r, "Math.sumPrecise requires numbers");
    }
    double x = live[1].number;
    if (!isfinite(x)) {
      exceptional += x;
      continue;
    }
    minus_zero &= x == 0 && signbit(x);
    uint64_t bits;
    memcpy(&bits, &x, sizeof bits);
    unsigned exponent = (bits >> 52) & 2047;
    uint64_t mantissa = bits & ((UINT64_C(1) << 52) - 1);
    if (exponent) {
      mantissa |= UINT64_C(1) << 52;
    }
    add_significand(signbit(x) ? negative : positive, mantissa,
                    exponent ? exponent - 1 : 0);
  }
  r->roots = roots.parent;
  return zx_number(exceptional != 0
                       ? exceptional
                       : rounded_difference(positive, negative, minus_zero));
}

#undef SUM_WORDS

static void math_namespace(ZxRuntime *r, ZxValue object) {
  static const struct {
    const char *name;
    int id;
  } functions[] = {
      {"floor", 5},
      {"ceil", 6},
      {"sin", ZX_BUILTIN_SIN},
      {"cos", ZX_BUILTIN_COS},
      {"tan", ZX_BUILTIN_TAN},
      {"asin", ZX_BUILTIN_ASIN},
      {"acos", ZX_BUILTIN_ACOS},
      {"atan", ZX_BUILTIN_ATAN},
      {"atan2", ZX_BUILTIN_ATAN2},
      {"pow", ZX_BUILTIN_POW},
      {"exp", ZX_BUILTIN_EXP},
      {"log", ZX_BUILTIN_LOG},
      {"log2", ZX_BUILTIN_LOG2},
      {"log10", ZX_BUILTIN_LOG10},
      {"round", ZX_BUILTIN_ROUND},
      {"sign", ZX_BUILTIN_SIGN},
      {"cbrt", ZX_BUILTIN_CBRT},
      {"hypot", ZX_BUILTIN_HYPOT},
      {"acosh", ZX_BUILTIN_ACOSH},
      {"asinh", ZX_BUILTIN_ASINH},
      {"atanh", ZX_BUILTIN_ATANH},
      {"clz32", ZX_BUILTIN_CLZ32},
      {"cosh", ZX_BUILTIN_COSH},
      {"expm1", ZX_BUILTIN_EXPM1},
      {"fround", ZX_BUILTIN_FROUND},
      {"f16round", ZX_BUILTIN_F16ROUND},
      {"log1p", ZX_BUILTIN_LOG1P},
      {"sinh", ZX_BUILTIN_SINH},
      {"tanh", ZX_BUILTIN_TANH},
      {"imul", ZX_BUILTIN_IMUL},
      {"random", ZX_BUILTIN_RANDOM},
      {"trunc", 7},
      {"abs", 8},
      {"sqrt", 9},
      {"min", 10},
      {"max", 11},
  };

  static const struct {
    const char *name;
    double value;
  } constants[] = {
      {"PI", 3.141592653589793},       {"E", 2.718281828459045},
      {"LN2", 0.6931471805599453},     {"LN10", 2.302585092994046},
      {"LOG2E", 1.4426950408889634},   {"LOG10E", 0.4342944819032518},
      {"SQRT1_2", 0.7071067811865476}, {"SQRT2", 1.4142135623730951},
  };

  int method = PROP_WRITE | PROP_CONFIG;
  for (size_t i = 0; i < sizeof functions / sizeof *functions; i++) {
    builtin_field(r, object, functions[i].name, zx_builtin(r, functions[i].id), method);
  }
  for (size_t i = 0; i < sizeof constants / sizeof *constants; i++) {
    builtin_field(r, object, constants[i].name, zx_number(constants[i].value), 0);
  }
  builtin_field(r, object, "sumPrecise",
                zx_native_closure(r, math_sum_precise, NULL, 0), method);
}
