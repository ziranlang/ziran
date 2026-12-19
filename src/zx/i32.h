#ifndef ZIRAN_ZX_I32_H
#define ZIRAN_ZX_I32_H

#include "runtime.h"
#include "ops01.h"
#include <math.h>

/* Every 32-bit pattern is exact in the runtime's Number payload. Only the
   verified graph may treat it as a word. Validate dynamic callers at entry. */
static inline ZxValue zx_i32_argument(ZxValue v) {
  if (v.type != ZX_NUMBER || !(v.number >= 0 && v.number <= UINT32_MAX) ||
      (uint32_t)v.number != v.number) {
    zx_error("invalid i32 argument");
  }
  return (ZxValue){ZX_NUMBER, .number = (uint32_t)v.number};
}

static inline int64_t zx_i32_signed(uint32_t x) {
  return (int64_t)(x ^ UINT32_C(0x80000000)) - INT64_C(2147483648);
}

static inline uint32_t zx_i32_ashr(uint32_t x, uint32_t y) {
  uint32_t shift = y & 31;
  return (x >> shift) | ((0u - (x >> 31)) & ~(UINT32_MAX >> shift));
}

static inline uint32_t zx_to_uint32(double value) {
  /* The signed cast truncates toward zero and the unsigned cast wraps.
     Use an exclusive upper bound since INT64_MAX rounds to 2^63 in double. */
  if (value >= -0x1p63 && value < 0x1p63) {
    return (uint32_t)(int64_t)value;
  }
  /* All larger finite binary64 values are integral already. */
  return isfinite(value) ? (uint32_t)(int64_t)fmod(value, 0x1p32) : 0;
}

/* Repeated sums often need at most one subtraction. For y <= x < 2*y
   that subtraction is exact in binary64 (Sterbenz's lemma). Returning x
   unchanged below y also preserves -0. Range-check both operands before
   casting and use integer remainder only for exact, positive words. */
static inline double zx_number_remainder(double x, double y) {
  if (x >= 0 && y > 0) {
    if (x < y) {
      return x;
    }
    double difference = x - y;
    if (difference < y) {
      return difference;
    }
    if (x <= UINT32_MAX && y >= 1 && (uint32_t)x == x && (uint32_t)y == y) {
      return (uint32_t)x % (uint32_t)y;
    }
  }
  return fmod(x, y);
}

/* Both operands have already passed Number checks. Other dynamic tags
   retain their ordinary coercion and BigInt semantics in zx_binary. */
static inline double zx_bitwise_number(unsigned op, double left, double right) {
  uint32_t x = zx_to_uint32(left), y = zx_to_uint32(right);
  switch (op) {
  case 12:
    return zx_i32_signed(x & y);
  case 13:
    return zx_i32_signed(x | y);
  case 14:
    return zx_i32_signed(x ^ y);
  case 15:
    return zx_i32_signed(x << (y & 31));
  case 16:
    return zx_i32_signed(zx_i32_ashr(x, y));
  case 17:
    return x >> (y & 31);
  default:
    zx_error("invalid bitwise operation");
  }
}

static inline ZxValue zx_i32(unsigned op, unsigned mode, ZxValue left, ZxValue right) {
  if (op == ZX01_CONVERT && mode >= 5) {
    double value = trunc(left.number);
    if (!(mode == 5 ? value >= INT32_MIN && value <= INT32_MAX
                    : value >= 0 && value <= UINT32_MAX)) {
      zx_error("out of range i32 conversion");
    }
    return (ZxValue){ZX_NUMBER, .number = (uint32_t)(int64_t)value};
  }
  uint32_t x = left.number, y = right.number;
  uint32_t bits;
  switch (op) {
  case ZX01_CONVERT:
    return (ZxValue){ZX_NUMBER, .number = mode == 3 ? zx_i32_signed(x) : (int64_t)x};
  case ZX01_ADD:
    bits = x + y;
    break;
  case ZX01_SUB:
    bits = x - y;
    break;
  case ZX01_MUL:
    bits = x * y;
    break;
  case ZX01_NEG:
    bits = 0u - x;
    break;
  case ZX01_SDIV:
  case ZX01_UDIV:
  case ZX01_SREM:
  case ZX01_UREM:
    if (!y) {
      zx_error("i32 division by zero");
    }
    /* Widen before division so INT32_MIN / -1 is defined. */
    if (op == ZX01_SDIV || op == ZX01_SREM) {
      int64_t a = zx_i32_signed(x), b = zx_i32_signed(y);
      bits = (uint32_t)(op == ZX01_SDIV ? a / b : a % b);
    } else {
      bits = op == ZX01_UDIV ? x / y : x % y;
    }
    break;
  case ZX01_BAND:
    bits = x & y;
    break;
  case ZX01_BOR:
    bits = x | y;
    break;
  case ZX01_XOR:
    bits = x ^ y;
    break;
  case ZX01_SHL:
    bits = x << (y & 31);
    break;
  case ZX01_LSHR:
    bits = x >> (y & 31);
    break;
  case ZX01_ASHR:
    bits = zx_i32_ashr(x, y);
    break;
  case ZX01_COMPARE:
    /* Flipping the sign bit maps signed order to unsigned order. */
    if (mode >= 2 && mode < 6) {
      x ^= UINT32_C(0x80000000);
      y ^= UINT32_C(0x80000000);
    }
    switch (mode) {
    case 0:
      return zx_boolean(x == y);
    case 1:
      return zx_boolean(x != y);
    case 2:
    case 6:
      return zx_boolean(x < y);
    case 3:
    case 7:
      return zx_boolean(x <= y);
    case 4:
    case 8:
      return zx_boolean(x > y);
    case 5:
    case 9:
      return zx_boolean(x >= y);
    }
    zx_error("invalid i32 predicate");
  default:
    zx_error("invalid i32 instruction");
  }
  return (ZxValue){ZX_NUMBER, .number = bits};
}
#endif
