/* Immutable sign and magnitude in base 2^32. All arithmetic on a limb and
 * its carry fits a C99 uint64_t. Only published values belong to the GC. */
typedef struct {
  size_t n;
  int negative;
  uint32_t words[];
} BigInt;

static const ZxClass bigint_class = {"BigInt", free, NULL};
static int named(ZxValue, const char *);
static double property_number(ZxRuntime *, ZxValue);

static const BigInt *big_data(ZxValue v) {
  return zx_userdata_data(v, &bigint_class);
}

static BigInt *big_new(size_t n) {
  if (n > (UINT32_MAX / 32)) {
    zx_error("BigInt is too large");
  }
  BigInt *v = allocate(sizeof *v + n * sizeof *v->words);
  v->n = n;
  return v;
}

static BigInt *big_copy(const BigInt *v) {
  BigInt *a = big_new(v->n);
  a->negative = v->negative;
  memcpy(a->words, v->words, v->n * sizeof *v->words);
  return a;
}

static BigInt *big_trim(BigInt *a) {
  while (a->n && !a->words[a->n - 1]) {
    a->n--;
  }
  if (!a->n) {
    a->negative = 0;
  }
  return a;
}

static ZxValue big_value(ZxRuntime *r, BigInt *v) {
  r->allocation_bytes += sizeof *v + v->n * sizeof *v->words;
  return zx_userdata(r, &bigint_class, big_trim(v), zx_void());
}

static BigInt *big_parts(uint64_t magnitude, int negative) {
  BigInt *a = big_new(2);
  a->words[0] = (uint32_t)magnitude;
  a->words[1] = (uint32_t)(magnitude >> 32);
  a->negative = negative;
  return big_trim(a);
}

ZxValue zx_bigint_i64(ZxRuntime *r, int64_t integer) {
  uint64_t bits = (uint64_t)integer;
  return big_value(r, big_parts(integer < 0 ? 0 - bits : bits, integer < 0));
}

static uint64_t big_low64(const BigInt *v) {
  uint64_t bits = v->n ? v->words[0] : 0;
  if (v->n > 1) {
    bits |= (uint64_t)v->words[1] << 32;
  }
  return v->negative ? 0 - bits : bits;
}

static int big_space(uint16_t c) {
  return (c >= 9 && c <= 13) || c == 32 || c == 160 || c == 0x1680 ||
         (c >= 0x2000 && c <= 0x200a) || c == 0x2028 || c == 0x2029 || c == 0x202f ||
         c == 0x205f || c == 0x3000 || c == 0xfeff;
}

static BigInt *big_parse(ZxValue text) {
  const uint16_t *s = text.heap->text;
  size_t i = 0, end = text.heap->length;
  while (i < end && big_space(s[i])) {
    i++;
  }
  while (end > i && big_space(s[end - 1])) {
    end--;
  }
  if (i == end) {
    return big_new(0);
  }
  unsigned base = 10;
  int negative = s[i] == '-';
  if (negative || s[i] == '+') {
    i++;
  } else if (i + 1 < end && s[i] == '0') {
    int prefix = s[i + 1] | 32;
    base = prefix == 'x' ? 16 : prefix == 'o' ? 8 : prefix == 'b' ? 2 : 10;
    if (base != 10) {
      i += 2;
    }
  }
  if (i == end) {
    return NULL;
  }
  BigInt *v = big_new((end - i - 1) / 8 + 1);
  v->n = 0;
  v->negative = negative;
  for (; i < end; i++) {
    int c = s[i];
    unsigned digit = c >= '0' && c <= '9'                 ? c - '0'
                     : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10
                                                          : 16;
    if (digit >= base) {
      free(v);
      return NULL;
    }
    uint64_t carry = digit;
    for (size_t j = 0; j < v->n; j++) {
      carry += (uint64_t)v->words[j] * base;
      v->words[j] = (uint32_t)carry;
      carry >>= 32;
    }
    if (carry) {
      v->words[v->n++] = (uint32_t)carry;
    }
  }
  return big_trim(v);
}

static ZxValue big_convert(ZxRuntime *r, ZxValue v) {
  if (big_data(v)) {
    return v;
  }
  if (v.type == ZX_BOOLEAN) {
    return zx_bigint_i64(r, zx_truth(v));
  }
  if (v.type == ZX_NUMBER && isfinite(v.number) && trunc(v.number) == v.number) {
    double magnitude = fabs(v.number);
    if (magnitude < 0x1p64) {
      return big_value(r, big_parts((uint64_t)magnitude, v.number < 0));
    }
    /* Integral binary64 already contains the exact significand. Split it
       into base-2^32 limbs without a decimal string or a temporary heap value. */
    int exponent;
    frexp(magnitude, &exponent);
    BigInt *result = big_new((exponent + 31) / 32);
    result->negative = v.number < 0;
    for (size_t i = result->n; i--;) {
      int shift = 32 * (int)i;
      uint32_t word = (uint32_t)ldexp(magnitude, -shift);
      result->words[i] = word;
      magnitude -= ldexp((double)word, shift);
    }
    return big_value(r, result);
  }
  if (v.type != ZX_STRING) {
    zx_throw_error(r, ZX_BUILTIN_TYPE_ERROR,
                   "BigInt requires an integer, boolean or string");
  }
  BigInt *parsed = big_parse(v);
  if (!parsed) {
    zx_throw_error(r, ZX_BUILTIN_SYNTAX_ERROR, "invalid BigInt string");
  }
  return big_value(r, parsed);
}

/* Convert the magnitude directly to binary64. Keep the leading 64 bits
 * and round the top 53 once, including all lower limbs in a halfway tie. */
static double big_number(const BigInt *v) {
  size_t n = v->n;
  if (n <= 2) {
    uint64_t bits = big_low64(v);
    return v->negative ? -(double)(0 - bits) : (double)bits;
  }
  if (n > 32) {
    return v->negative ? -INFINITY : INFINITY;
  }
  int width;
  frexp((double)v->words[n - 1], &width);
  uint64_t high = ((uint64_t)v->words[n - 1] << 32) | v->words[n - 2];
  uint64_t low = v->words[n - 3];
  uint64_t top = (high << (32 - width)) | (low >> width);
  uint64_t significand = top >> 11;
  if (top & 1024) {
    int round_up =
        (top & 1023) || (significand & 1) || (low & ((UINT64_C(1) << width) - 1));
    for (size_t i = 0; !round_up && i < n - 3; i++) {
      round_up = v->words[i] != 0;
    }
    significand += round_up;
  }
  double number = ldexp((double)significand, 32 * (int)(n - 1) + width - 53);
  return v->negative ? -number : number;
}

static char *big_digits(const BigInt *a, unsigned base) {
  BigInt *v = big_copy(a);
  size_t n = 0;
  char *s = allocate(v->n * 32 + 3);
  do {
    uint64_t rem = 0;
    for (size_t j = v->n; j--;) {
      uint64_t x = (rem << 32) | v->words[j];
      v->words[j] = (uint32_t)(x / base);
      rem = x % base;
    }
    s[n++] = "0123456789abcdefghijklmnopqrstuvwxyz"[rem];
  } while (big_trim(v)->n);
  free(v);
  if (a->negative) {
    s[n++] = '-';
  }
  for (size_t i = 0; i < n / 2; i++) {
    char tmp = s[i];
    s[i] = s[n - 1 - i];
    s[n - 1 - i] = tmp;
  }
  return s;
}

static ZxValue big_text(ZxRuntime *r, const BigInt *a, unsigned base) {
  char *s = big_digits(a, base);
  ZxValue result = zx_utf8(r, s);
  free(s);
  return result;
}

static int big_magnitude(const BigInt *a, const BigInt *b) {
  if (a->n != b->n) {
    return a->n > b->n ? 1 : -1;
  }
  for (size_t i = a->n; i--;) {
    if (a->words[i] != b->words[i]) {
      return a->words[i] > b->words[i] ? 1 : -1;
    }
  }
  return 0;
}

static int big_compare(const BigInt *a, const BigInt *b) {
  if (a->negative != b->negative) {
    return a->negative ? -1 : 1;
  }
  return a->negative ? -big_magnitude(a, b) : big_magnitude(a, b);
}

static void big_subtract(BigInt *a, const BigInt *b) {
  uint64_t borrow = 0;
  for (size_t i = 0; i < a->n; i++) {
    uint64_t difference = (uint64_t)a->words[i] - (i < b->n ? b->words[i] : 0) - borrow;
    a->words[i] = (uint32_t)difference;
    borrow = difference >> 63;
  }
  big_trim(a);
}

static BigInt *big_sum(const BigInt *a, const BigInt *b, int subtract) {
  int sign = a->negative, other = b->negative ^ subtract;
  if (big_magnitude(a, b) < 0) {
    const BigInt *tmp = a;
    a = b;
    b = tmp;
    int swap = sign;
    sign = other;
    other = swap;
  }
  if (sign != other) {
    BigInt *v = big_copy(a);
    v->negative = sign;
    big_subtract(v, b);
    return v;
  }
  BigInt *v = big_new(a->n + 1);
  v->negative = sign;
  uint64_t carry = 0;
  for (size_t i = 0; i < a->n; i++) {
    carry += (uint64_t)a->words[i] + (i < b->n ? b->words[i] : 0);
    v->words[i] = (uint32_t)carry;
    carry >>= 32;
  }
  v->words[a->n] = (uint32_t)carry;
  return big_trim(v);
}

static BigInt *big_product(const BigInt *a, const BigInt *b) {
  BigInt *v = big_new(a->n + b->n);
  v->negative = a->negative ^ b->negative;
  for (size_t i = 0; i < a->n; i++) {
    uint64_t carry = 0;
    for (size_t j = 0; j < b->n; j++) {
      carry += (uint64_t)a->words[i] * b->words[j] + v->words[i + j];
      v->words[i + j] = (uint32_t)carry;
      carry >>= 32;
    }
    v->words[i + b->n] = (uint32_t)carry;
  }
  return big_trim(v);
}

static BigInt *big_divide(const BigInt *a, const BigInt *b, int remainder) {
  BigInt *q = big_new(a->n), *rem = big_new(b->n + 1);
  rem->n = 0;
  for (size_t bit = a->n * 32; bit--;) {
    uint64_t carry = (a->words[bit / 32] >> (bit % 32)) & 1;
    for (size_t j = 0; j < rem->n; j++) {
      carry |= (uint64_t)rem->words[j] << 1;
      rem->words[j] = (uint32_t)carry;
      carry >>= 32;
    }
    if (carry) {
      rem->words[rem->n++] = (uint32_t)carry;
    }
    if (big_magnitude(rem, b) >= 0) {
      big_subtract(rem, b);
      q->words[bit / 32] |= UINT32_C(1) << (bit % 32);
    }
  }
  rem->negative = a->negative;
  q->negative = a->negative ^ b->negative;
  free(remainder ? q : rem);
  return big_trim(remainder ? rem : q);
}

/* Read and write a finite window of the infinite two's-complement expansion.
 * The extra sign word on bitwise operations keeps the top bit unambiguous. */
static void big_complement(BigInt *v) {
  uint64_t carry = 1;
  for (size_t i = 0; i < v->n; i++) {
    carry += (uint32_t)~v->words[i];
    v->words[i] = (uint32_t)carry;
    carry >>= 32;
  }
}

static BigInt *big_window(const BigInt *a, size_t n) {
  BigInt *v = big_new(n);
  memcpy(v->words, a->words, (a->n < n ? a->n : n) * sizeof *a->words);
  if (a->negative) {
    big_complement(v);
  }
  return v;
}

static BigInt *big_decode(BigInt *v, size_t width, int is_signed) {
  if (!width) {
    return v;
  }
  uint32_t sign = UINT32_C(1) << ((width - 1) % 32);
  uint32_t mask = sign | (sign - 1);
  if (is_signed && (v->words[v->n - 1] & sign)) {
    big_complement(v);
    v->negative = 1;
  }
  v->words[v->n - 1] &= mask;
  return big_trim(v);
}

static ZxValue big_truncate(ZxRuntime *r, ZxValue width, ZxValue value, int is_signed) {
  const BigInt *a = big_data(value);
  double d = trunc(width.number);
  if (width.type != ZX_NUMBER || d < 0 || d > 9007199254740991.0) {
    zx_throw_error(r, ZX_BUILTIN_RANGE_ERROR, "invalid BigInt width");
  }
  if (!a) {
    zx_throw_error(r, ZX_BUILTIN_TYPE_ERROR, "expected a BigInt");
  }
  if (!d || isnan(d)) {
    return zx_bigint_i64(r, 0);
  }
  if (d > a->n * 32 && (is_signed || !a->negative)) {
    return value;
  }
  if (d > UINT32_MAX - 31) {
    zx_throw_error(r, ZX_BUILTIN_RANGE_ERROR, "BigInt is too large");
  }
  size_t bits = (size_t)d;
  return big_value(r, big_decode(big_window(a, (bits + 31) / 32), bits, is_signed));
}

static BigInt *big_shift(ZxRuntime *r, const BigInt *a, const BigInt *distance,
                         int right) {
  right ^= distance->negative;
  if (!a->n || !distance->n) {
    return big_copy(a);
  }
  uint32_t count = distance->words[0];
  if (right && (distance->n > 1 || count >= 32 * a->n)) {
    return big_parts(a->negative, a->negative);
  }
  if (distance->n > 1) {
    zx_throw_error(r, ZX_BUILTIN_RANGE_ERROR, "BigInt shift is too large");
  }
  size_t whole = count / 32, part = count % 32;
  size_t n = right ? a->n + 1 : a->n + whole + 2;
  BigInt *v = big_new(n);
  BigInt *x = big_window(a, n);
  for (size_t i = 0; i < n; i++) {
    if (right) {
      size_t k = i + whole;
      uint32_t fill = a->negative ? UINT32_MAX : 0;
      uint64_t pair = k < n ? x->words[k] : fill;
      pair |= (uint64_t)(k + 1 < n ? x->words[k + 1] : fill) << 32;
      v->words[i] = (uint32_t)(pair >> part);
    } else if (i >= whole) {
      size_t k = i - whole;
      v->words[i] = x->words[k] << part;
      if (k && part) {
        v->words[i] |= x->words[k - 1] >> (32 - part);
      }
    }
  }
  free(x);
  return big_decode(v, n * 32, 1);
}

static BigInt *big_power(ZxRuntime *r, const BigInt *a, const BigInt *b) {
  if (b->negative) {
    zx_throw_error(r, ZX_BUILTIN_RANGE_ERROR, "negative BigInt exponent");
  }
  if (!b->n) {
    return big_parts(1, 0);
  }
  if (!a->n || (a->n == 1 && a->words[0] == 1)) {
    return big_parts(a->n, a->negative && (b->words[0] & 1));
  }
  if (b->n > 1) {
    zx_throw_error(r, ZX_BUILTIN_RANGE_ERROR, "BigInt exponent is too large");
  }
  BigInt *power = big_copy(a), *result = big_parts(1, 0);
  for (uint32_t k = b->words[0]; k; k >>= 1) {
    if (k & 1) {
      BigInt *next = big_product(result, power);
      free(result);
      result = next;
    }
    if (k > 1) {
      BigInt *next = big_product(power, power);
      free(power);
      power = next;
    }
  }
  free(power);
  return result;
}

static BigInt *big_bits(unsigned op, const BigInt *a, const BigInt *b) {
  size_t n = (a->n > b->n ? a->n : b->n) + 1;
  BigInt *x = big_window(a, n), *y = big_window(b, n);
  for (size_t i = 0; i < n; i++) {
    uint32_t p = x->words[i], q = y->words[i];
    x->words[i] = op == 12 ? p & q : op == 13 ? p | q : p ^ q;
  }
  free(y);
  return big_decode(x, n * 32, 1);
}

/* Endpoints and counts of a progression can exceed 53 bits even though
   every input fits. Multiply the integer factors before publishing them. */
ZxValue zx_wide_product(ZxRuntime *r, int64_t factor, uint64_t count) {
  zx_heap_safepoint(r);
  uint64_t bits = (uint64_t)factor;
  BigInt *a = big_parts(factor < 0 ? 0 - bits : bits, factor < 0);
  BigInt *b = big_parts(count, 0);
  BigInt *product = big_product(a, b);
  free(a);
  free(b);
  return big_value(r, product);
}

/* A three-word magnitude leaves room for every term of a trace batch.
   Only accept widened values so a completely skipped reduction cannot
   change the representation of its input. */
int zx_accumulator_start(ZxValue start, ZxAccumulator *a) {
  const BigInt *v = big_data(start);
  if (!v || v->n > 3 || v->n < 2 || (v->n == 2 && v->words[1] < (1u << 21))) {
    return 0;
  }
  a->lo = big_low64(v);
  uint64_t hi = v->n == 3 ? v->words[2] : 0;
  a->hi = v->negative ? ~hi + (a->lo == 0) : hi;
  return 1;
}

ZxValue zx_accumulator_result(ZxRuntime *r, ZxAccumulator a) {
  uint64_t lo = a.lo, hi = a.hi;
  int negative = hi >> 63;
  if (negative) {
    lo = 0 - lo;
    hi = ~hi + (lo == 0);
  }
  if (!hi && lo < (UINT64_C(1) << 53)) {
    return zx_number(negative ? -(double)lo : (double)lo);
  }
  BigInt *sum = big_new(4);
  sum->words[0] = (uint32_t)lo;
  sum->words[1] = (uint32_t)(lo >> 32);
  sum->words[2] = (uint32_t)hi;
  sum->words[3] = (uint32_t)(hi >> 32);
  sum->negative = negative;
  return big_value(r, sum);
}

/* Recheck the entire prefix on widening. Even when the partial sum looks
   integral, its inputs may have included fractions. */
int zx_wide_sum(ZxRuntime *r, const ZxHeap *list, ZxValue start, ZxValue *out) {
  if (start.type == ZX_VOID) {
    start = zx_number(0);
  }
  if (!zx_range_integer(start)) {
    return 0;
  }
  ZxAccumulator a = {(uint64_t)(int64_t)start.number,
                     start.number < 0 ? UINT64_MAX : 0};
  for (size_t i = 0; i < list->length; ++i) {
    ZxValue v = list->items[i];
    if (!zx_range_integer(v)) {
      return 0;
    }
    zx_accumulate(&a, (int64_t)v.number);
  }
  zx_heap_safepoint(r);
  *out = zx_accumulator_result(r, a);
  return 1;
}

/* Exact integer guards can cross the binary64 boundary. Borrow existing
   magnitudes and publish only the result, narrowing it whenever possible.
   Never enter this path for a conversion that could invoke user code. */
int zx_wide_integer(ZxRuntime *r, unsigned op, ZxValue left, ZxValue right,
                    ZxValue *out) {
  const BigInt *a = big_data(left), *b = big_data(right);
  if ((!a && !zx_range_integer(left)) || (!b && !zx_range_integer(right)) ||
      (op >= ZX_GUARD_LEFT_SHIFT && (b || right.number < 0 || right.number > 52))) {
    return 0;
  }
  BigInt *x = NULL, *y = NULL;
  if (!a) {
    a = x = big_parts((uint64_t)fabs(left.number), left.number < 0);
  }
  if (!b) {
    b = y = big_parts((uint64_t)fabs(right.number), right.number < 0);
  }
  BigInt *result;
  if (op <= ZX_GUARD_SUB) {
    result = big_sum(a, b, op == ZX_GUARD_SUB);
  } else if (op == ZX_GUARD_MUL) {
    result = big_product(a, b);
  } else if (op <= ZX_GUARD_BIT_XOR) {
    result = big_bits(12 + op - ZX_GUARD_BIT_AND, a, b);
  } else {
    result = big_shift(r, a, b, op == ZX_GUARD_RIGHT_SHIFT);
  }
  free(x);
  free(y);
  if (result->n < 2 || (result->n == 2 && result->words[1] < (1u << 21))) {
    uint64_t bits = big_low64(result);
    *out = zx_number(result->negative ? -(double)(0 - bits) : (double)bits);
    free(result);
  } else {
    *out = big_value(r, result);
  }
  return 1;
}

static ZxValue big_binary(ZxRuntime *r, unsigned op, ZxValue left, ZxValue right) {
  const BigInt *a = big_data(left), *b = big_data(right);
  if (op >= 8 && op <= 11) {
    if (zx_is_symbol(left) || zx_is_symbol(right)) {
      zx_throw_error(r, ZX_BUILTIN_TYPE_ERROR, "cannot compare BigInt and Symbol");
    }
    int cmp;
    if (a && b) {
      cmp = big_compare(a, b);
    } else {
      ZxValue other = a ? right : left;
      if (other.type == ZX_STRING) {
        /* StringToBigInt is exact. Invalid syntax gives an unordered
         * comparison, even for <= and >=, and never throws SyntaxError. */
        BigInt *parsed = big_parse(other);
        if (!parsed) {
          return zx_boolean(0);
        }
        cmp = big_compare(a ? a : b, parsed);
        free(parsed);
      } else {
        if (other.type == ZX_BOOLEAN || other.type == ZX_NULL) {
          other = zx_number(zx_truth(other));
        }
        if (other.type != ZX_NUMBER || isnan(other.number)) {
          return zx_boolean(0);
        }
        double x = other.number;
        if (isinf(x)) {
          cmp = x > 0 ? -1 : 1;
        } else {
          ZxValue integral = big_convert(r, zx_number(trunc(x)));
          cmp = big_compare(a ? a : b, big_data(integral));
          if (!cmp && trunc(x) != x) {
            cmp = x > 0 ? -1 : 1;
          }
        }
      }
      if (!a) {
        cmp = -cmp;
      }
    }
    return zx_boolean(op == 8    ? cmp < 0
                      : op == 9  ? cmp <= 0
                      : op == 10 ? cmp > 0
                                 : cmp >= 0);
  }
  if (!a || !b) {
    ZxValue message = zx_utf8(r, "cannot mix BigInt and other numeric types");
    zx_throw(r, zx_call(r, zx_builtin(r, ZX_BUILTIN_TYPE_ERROR), &message, 1));
  }
  switch (op) {
  case 0:
  case 1:
    return big_value(r, big_sum(a, b, op == 1));
  case 2:
    return big_value(r, big_product(a, b));
  case 3:
  case 4:
    if (!b->n) {
      ZxValue message = zx_utf8(r, "BigInt division by zero");
      zx_throw(r, zx_call(r, zx_builtin(r, ZX_BUILTIN_RANGE_ERROR), &message, 1));
    }
    return big_value(r, big_divide(a, b, op == 4));
  case 5:
    return big_value(r, big_power(r, a, b));
  case 12:
  case 13:
  case 14: {
    return big_value(r, big_bits(op, a, b));
  }
  case 15:
  case 16:
    return big_value(r, big_shift(r, a, b, op == 16));
  case 17:
    zx_throw_error(r, ZX_BUILTIN_TYPE_ERROR, "BigInt has no unsigned right shift");
  default:
    zx_error("unsupported BigInt operation");
  }
}

static ZxValue big_locale(ZxRuntime *, ZxValue, const ZxValue *, size_t);

static ZxValue big_method(ZxRuntime *r, ZxValue receiver, ZxValue key,
                          const ZxValue *args, size_t n) {
  if (named(key, "valueOf")) {
    return receiver;
  }
  if (named(key, "toLocaleString")) {
    return big_locale(r, receiver, args, n);
  }
  double base = !n || args[0].type == ZX_VOID ? 10 : trunc(property_number(r, args[0]));
  if (!(base >= 2 && base <= 36)) {
    zx_throw_error(r, ZX_BUILTIN_RANGE_ERROR, "invalid BigInt radix");
  }
  return big_text(r, big_data(receiver), (unsigned)base);
}
