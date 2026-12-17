/* JavaScript BigInt values on the shared big-integer core. Values are
 * immutable once published; only published values belong to the GC. */
#include "../../modules/math/bigint.h"

typedef ZiranBigInt BigInt;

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
  return ziran_bigint_trim(a);
}

static ZxValue big_value(ZxRuntime *r, BigInt *v) {
  r->allocation_bytes += sizeof *v + v->n * sizeof *v->words;
  return zx_userdata(r, &bigint_class, big_trim(v), zx_void());
}

static BigInt *big_parts(uint64_t magnitude, int negative) {
  return ziran_bigint_set_u64(big_new(2), magnitude, negative);
}

ZxValue zx_bigint_i64(ZxRuntime *r, int64_t integer) {
  uint64_t bits = (uint64_t)integer;
  return big_value(r, big_parts(integer < 0 ? 0 - bits : bits, integer < 0));
}

static uint64_t big_low64(const BigInt *v) {
  return ziran_bigint_low64(v);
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
  BigInt *v = big_new(ziran_bigint_digits_capacity(end - i, base));
  if (!ziran_bigint_parse(v, s + i, end - i, base, negative)) {
    free(v);
    return NULL;
  }
  return v;
}

static ZxValue big_convert(ZxRuntime *r, ZxValue v) {
  if (big_data(v)) {
    return v;
  }
  if (v.type == ZX_BOOLEAN) {
    return zx_bigint_i64(r, zx_truth(v));
  }
  if (v.type == ZX_NUMBER && isfinite(v.number) && trunc(v.number) == v.number) {
    BigInt *result = big_new(ziran_bigint_double_capacity(fabs(v.number)));
    return big_value(r, ziran_bigint_from_double(result, v.number));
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

static double big_number(const BigInt *v) {
  return ziran_bigint_to_double(v);
}

static char *big_digits(const BigInt *a, unsigned base) {
  uint32_t *scratch = allocate(a->n * sizeof *scratch);
  char *s = allocate(ziran_bigint_text_capacity(a));
  ziran_bigint_to_text(s, scratch, a, base);
  free(scratch);
  return s;
}

static ZxValue big_text(ZxRuntime *r, const BigInt *a, unsigned base) {
  char *s = big_digits(a, base);
  ZxValue result = zx_utf8(r, s);
  free(s);
  return result;
}

static int big_magnitude(const BigInt *a, const BigInt *b) {
  return ziran_bigint_magnitude(a, b);
}

static int big_compare(const BigInt *a, const BigInt *b) {
  return ziran_bigint_compare(a, b);
}

static BigInt *big_sum(const BigInt *a, const BigInt *b, int subtract) {
  return ziran_bigint_sum(big_new((a->n > b->n ? a->n : b->n) + 1), a, b, subtract);
}

static BigInt *big_product(const BigInt *a, const BigInt *b) {
  return ziran_bigint_product(big_new(a->n + b->n), a, b);
}

static BigInt *big_divide(const BigInt *a, const BigInt *b, int remainder) {
  BigInt *q = big_new(a->n), *rem = big_new(b->n + 1);
  ziran_bigint_divide(q, rem, a, b);
  free(remainder ? q : rem);
  return remainder ? rem : q;
}

static BigInt *big_window(const BigInt *a, size_t n) {
  return ziran_bigint_window(big_new(n), a, n);
}

static BigInt *big_decode(BigInt *v, size_t width, int is_signed) {
  return ziran_bigint_decode(v, width, is_signed);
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

/* A negative distance reverses the direction. A right shift past every limb
 * leaves the sign; any other distance beyond 32 bits cannot be represented. */
static BigInt *big_shift(ZxRuntime *r, const BigInt *a, const BigInt *distance,
                         int right) {
  right ^= distance->negative;
  if (!a->n || !distance->n) {
    return big_copy(a);
  }
  if (right && distance->n > 1) {
    return big_parts(a->negative, a->negative);
  }
  if (distance->n > 1) {
    zx_throw_error(r, ZX_BUILTIN_RANGE_ERROR, "BigInt shift is too large");
  }
  uint32_t count = distance->words[0];
  size_t n = ziran_bigint_shift_capacity(a, count, right);
  BigInt *v = big_new(n), *window = big_new(n);
  ziran_bigint_shift(v, window, a, count, right);
  free(window);
  return v;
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
  size_t n = ziran_bigint_bitwise_capacity(a, b);
  BigInt *v = big_new(n), *scratch = big_new(n);
  ziran_bigint_bitwise(v, scratch, a, b,
                       op == 12   ? ZIRAN_BIGINT_AND
                       : op == 13 ? ZIRAN_BIGINT_OR
                                  : ZIRAN_BIGINT_XOR);
  free(scratch);
  return v;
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
