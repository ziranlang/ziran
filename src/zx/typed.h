#ifndef ZIRAN_ZX_TYPED_H
#define ZIRAN_ZX_TYPED_H

#include "i32.h"
#include "memory.h"
#include <math.h>
#include <stdint.h>
#include <string.h>

/* Typed registers in a frame keep one exact representation per type.
   An i32 holds its unsigned word in the Number payload and shares every
   existing i32 operation. f32 and f64 hold their value as a Number, and
   i64 holds its bit pattern in the word payload under its own scalar tag,
   so a dynamic Number can never be mistaken for one. None is a heap value. */
enum { ZX_WORD = -20 };

static inline uint64_t zx_typed_bits(unsigned type, ZxValue v) {
  switch (type) {
  case ZX01_I32:
    return (uint32_t)v.number;
  case ZX01_F32: {
    float f = (float)v.number;
    uint32_t bits;
    memcpy(&bits, &f, sizeof bits);
    return bits;
  }
  case ZX01_F64: {
    uint64_t bits;
    memcpy(&bits, &v.number, sizeof bits);
    return bits;
  }
  case ZX01_BOOL:
    return v.type == ZX_BOOLEAN && v.number != 0;
  default:
    return v.word;
  }
}

static inline ZxValue zx_typed_value(unsigned type, uint64_t bits) {
  switch (type) {
  case ZX01_I32:
    return (ZxValue){ZX_NUMBER, .number = (uint32_t)bits};
  case ZX01_F32: {
    uint32_t word = (uint32_t)bits;
    float f;
    memcpy(&f, &word, sizeof f);
    return (ZxValue){ZX_NUMBER, .number = f};
  }
  case ZX01_F64: {
    double d;
    memcpy(&d, &bits, sizeof d);
    return (ZxValue){ZX_NUMBER, .number = d};
  }
  case ZX01_BOOL:
    return zx_boolean(bits != 0);
  default:
    return (ZxValue){ZX_WORD, .word = bits};
  }
}

static inline ZxValue zx_typed_const(unsigned type, uint32_t lo, uint32_t hi) {
  return zx_typed_value(type, (uint64_t)lo | ((uint64_t)hi << 32));
}

static inline uint64_t zx_i64_ashr(uint64_t x, uint64_t y) {
  unsigned shift = y & 63;
  return (x >> shift) | ((UINT64_C(0) - (x >> 63)) & ~(UINT64_MAX >> shift));
}

static inline uint64_t zx_i64_operation(unsigned op, uint64_t x, uint64_t y) {
  switch (op) {
  case ZX01_ADD:
    return x + y;
  case ZX01_SUB:
    return x - y;
  case ZX01_MUL:
    return x * y;
  case ZX01_NEG:
    return UINT64_C(0) - x;
  case ZX01_SDIV:
  case ZX01_SREM: {
    if (!y) {
      zx_error("i64 division by zero");
    }
    if (x == UINT64_C(0x8000000000000000) && y == UINT64_MAX) {
      return op == ZX01_SDIV ? x : 0;
    }
    int64_t a = (int64_t)x, b = (int64_t)y;
    return (uint64_t)(op == ZX01_SDIV ? a / b : a % b);
  }
  case ZX01_UDIV:
  case ZX01_UREM:
    if (!y) {
      zx_error("i64 division by zero");
    }
    return op == ZX01_UDIV ? x / y : x % y;
  case ZX01_BAND:
    return x & y;
  case ZX01_BOR:
    return x | y;
  case ZX01_XOR:
    return x ^ y;
  case ZX01_SHL:
    return x << (y & 63);
  case ZX01_LSHR:
    return x >> (y & 63);
  case ZX01_ASHR:
    return zx_i64_ashr(x, y);
  default:
    zx_error("invalid i64 operation");
  }
}

static inline double zx_float_operation(unsigned type, unsigned op, double x,
                                        double y) {
  if (type == ZX01_F32) {
    float a = (float)x, b = (float)y;
    switch (op) {
    case ZX01_ADD:
      return a + b;
    case ZX01_SUB:
      return a - b;
    case ZX01_MUL:
      return a * b;
    case ZX01_DIV:
      return a / b;
    case ZX01_FREM:
      return fmodf(a, b);
    case ZX01_NEG:
      return -a;
    }
  } else {
    switch (op) {
    case ZX01_ADD:
      return x + y;
    case ZX01_SUB:
      return x - y;
    case ZX01_MUL:
      return x * y;
    case ZX01_DIV:
      return x / y;
    case ZX01_FREM:
      return fmod(x, y);
    case ZX01_NEG:
      return -x;
    }
  }
  zx_error("invalid float operation");
}

static inline ZxValue zx_typed(unsigned type, unsigned op, ZxValue x, ZxValue y) {
  switch (type) {
  case ZX01_I32:
    return zx_i32(op, 0, x, y);
  case ZX01_I64:
    return (ZxValue){ZX_WORD, .word = zx_i64_operation(op, x.word, y.word)};
  case ZX01_F32:
  case ZX01_F64:
    return (ZxValue){ZX_NUMBER,
                     .number = zx_float_operation(type, op, x.number, y.number)};
  default:
    zx_error("invalid typed operation");
  }
}

/* Predicates follow the portable compare table: equal, unequal, signed and
   unsigned orders, then ordered float orders. NaN is only unequal. */
static inline ZxValue zx_typed_compare(unsigned type, unsigned predicate, ZxValue x,
                                       ZxValue y) {
  int result;
  if (type == ZX01_F32 || type == ZX01_F64) {
    double a = x.number, b = y.number;
    switch (predicate) {
    case 0:
      result = a == b;
      break;
    case 1:
      result = a != b;
      break;
    case 10:
      result = a < b;
      break;
    case 11:
      result = a <= b;
      break;
    case 12:
      result = a > b;
      break;
    case 13:
      result = a >= b;
      break;
    default:
      zx_error("invalid float predicate");
    }
    return zx_boolean(result);
  }
  uint64_t a = zx_typed_bits(type, x), b = zx_typed_bits(type, y);
  if (type == ZX01_I32 && predicate >= 2 && predicate <= 5) {
    a = (uint64_t)(int64_t)(int32_t)(uint32_t)a;
    b = (uint64_t)(int64_t)(int32_t)(uint32_t)b;
  }
  int64_t sa = (int64_t)a, sb = (int64_t)b;
  switch (predicate) {
  case 0:
    result = a == b;
    break;
  case 1:
    result = a != b;
    break;
  case 2:
    result = sa < sb;
    break;
  case 3:
    result = sa <= sb;
    break;
  case 4:
    result = sa > sb;
    break;
  case 5:
    result = sa >= sb;
    break;
  case 6:
    result = a < b;
    break;
  case 7:
    result = a <= b;
    break;
  case 8:
    result = a > b;
    break;
  case 9:
    result = a >= b;
    break;
  default:
    zx_error("invalid integer predicate");
  }
  return zx_boolean(result);
}

static inline uint64_t zx_float_integer(double value, unsigned to, int is_signed) {
  double t = trunc(value);
  int ok;
  if (to == ZX01_I32) {
    ok = is_signed ? t >= -0x1p31 && t < 0x1p31 : t >= 0 && t < 0x1p32;
  } else {
    ok = is_signed ? t >= -0x1p63 && t < 0x1p63 : t >= 0 && t < 0x1p64;
  }
  if (!ok) {
    zx_error("out of range integer conversion");
  }
  if (is_signed) {
    return (uint64_t)(int64_t)t;
  }
  return (uint64_t)t;
}

/* Modes: 0 truncate, 1 sign-extend, 2 zero-extend, 3 signed to float,
   4 unsigned to float, 5 float to signed, 6 float to unsigned, 7 widen,
   8 narrow. Bits reinterprets an equal-width value. */
static inline ZxValue zx_typed_convert(unsigned mode, unsigned from, unsigned to,
                                       ZxValue x) {
  uint64_t bits = zx_typed_bits(from, x);
  switch (mode) {
  case 0:
    return zx_typed_value(to, (uint32_t)bits);
  case 1:
    return zx_typed_value(to, (uint64_t)(int64_t)(int32_t)(uint32_t)bits);
  case 2:
    return zx_typed_value(to, (uint32_t)bits);
  case 3:
  case 4: {
    int32_t s32 = (int32_t)(uint32_t)bits;
    uint32_t u32 = (uint32_t)bits;
    double d;
    if (to == ZX01_F32) {
      float f = from == ZX01_I32 ? (mode == 3 ? (float)s32 : (float)u32)
                                 : (mode == 3 ? (float)(int64_t)bits : (float)bits);
      d = f;
    } else {
      d = from == ZX01_I32 ? (mode == 3 ? (double)s32 : (double)u32)
                           : (mode == 3 ? (double)(int64_t)bits : (double)bits);
    }
    return (ZxValue){ZX_NUMBER, .number = d};
  }
  case 5:
  case 6:
    return zx_typed_value(to, zx_float_integer(x.number, to, mode == 5));
  case 7:
    return (ZxValue){ZX_NUMBER, .number = x.number};
  case 8:
    return (ZxValue){ZX_NUMBER, .number = (float)x.number};
  case 9:
    return zx_typed_value(to, bits);
  default:
    zx_error("invalid conversion");
  }
}

/* A typed caller passes the exact representation. A dynamic caller can
   reach a typed body only through an adapter that converts explicitly. */
static inline ZxValue zx_typed_argument(unsigned type, ZxValue v) {
  if (type == ZX01_I64 ? v.type != ZX_WORD : v.type != ZX_NUMBER) {
    zx_error("invalid typed argument");
  }
  return type == ZX01_F32 ? (ZxValue){ZX_NUMBER, .number = (float)v.number} : v;
}

/* A dynamic value enters typed code only through an exact tag check. */
static inline ZxValue zx_typed_unbox(unsigned type, ZxValue v) {
  if (type == ZX01_BOOL ? v.type != ZX_BOOLEAN
                        : type != ZX01_F64 || v.type != ZX_NUMBER) {
    zx_error("unbox type mismatch");
  }
  return v;
}

/* The same rule without raising; the interpreter reports a failing unbox
   with the read, both types and the source position. */
static inline int zx_unbox_matches(unsigned type, ZxValue v) {
  return type == ZX01_BOOL ? v.type == ZX_BOOLEAN
                           : type == ZX01_F64 && v.type == ZX_NUMBER;
}

/* ---------- linear C memory ---------- */

static inline uint32_t zx_typed_address(ZxValue v) {
  return (uint32_t)v.number;
}

static inline ZxValue zx_typed_load(ZxRuntime *r, unsigned kind, ZxValue address) {
  ZxMemory *m = &r->memory;
  uint32_t at = zx_typed_address(address);
  const unsigned char *p = m->base + at;
  switch (kind) {
  case ZX_LOAD_U8:
    return zx_typed_value(ZX01_I32, p[0]);
  case ZX_LOAD_S8:
    return zx_typed_value(ZX01_I32, (uint32_t)(int32_t)(int8_t)p[0]);
  case ZX_LOAD_U16:
  case ZX_LOAD_S16: {
    uint16_t v;
    memcpy(&v, p, sizeof v);
    return zx_typed_value(ZX01_I32,
                          kind == ZX_LOAD_U16 ? v : (uint32_t)(int32_t)(int16_t)v);
  }
  case ZX_LOAD_I32:
  case ZX_LOAD_POINTER: {
    uint32_t v;
    memcpy(&v, p, sizeof v);
    return zx_typed_value(ZX01_I32, v);
  }
  case ZX_LOAD_I64: {
    uint64_t v;
    memcpy(&v, p, sizeof v);
    return zx_typed_value(ZX01_I64, v);
  }
  case ZX_LOAD_F32: {
    float v;
    memcpy(&v, p, sizeof v);
    return (ZxValue){ZX_NUMBER, .number = v};
  }
  case ZX_LOAD_F64: {
    double v;
    memcpy(&v, p, sizeof v);
    return (ZxValue){ZX_NUMBER, .number = v};
  }
  case ZX_LOAD_VALUE:
    return zx_memory_load_value(m, at);
  default:
    zx_error("invalid load");
  }
}

static inline void zx_typed_store(ZxRuntime *r, unsigned kind, ZxValue address,
                                  ZxValue value) {
  ZxMemory *m = &r->memory;
  uint32_t at = zx_typed_address(address);
  unsigned char *p = m->base + at;
  switch (kind) {
  case ZX_STORE_I8:
    p[0] = (unsigned char)zx_typed_bits(ZX01_I32, value);
    return;
  case ZX_STORE_I16: {
    uint16_t v = (uint16_t)zx_typed_bits(ZX01_I32, value);
    memcpy(p, &v, sizeof v);
    return;
  }
  case ZX_STORE_I32: {
    uint32_t v = (uint32_t)zx_typed_bits(ZX01_I32, value);
    memcpy(p, &v, sizeof v);
    return;
  }
  case ZX_STORE_POINTER: {
    uint64_t v = (uint32_t)zx_typed_bits(ZX01_I32, value);
    memcpy(p, &v, sizeof v);
    return;
  }
  case ZX_STORE_I64:
    memcpy(p, &value.word, sizeof value.word);
    return;
  case ZX_STORE_F32: {
    float v = (float)value.number;
    memcpy(p, &v, sizeof v);
    return;
  }
  case ZX_STORE_F64:
    memcpy(p, &value.number, sizeof value.number);
    return;
  case ZX_STORE_VALUE:
    zx_memory_store_value(m, at, value);
    return;
  default:
    zx_error("invalid store");
  }
}

static inline ZxValue zx_typed_memory(ZxRuntime *r, unsigned op, ZxValue x, ZxValue y,
                                      ZxValue z) {
  ZxMemory *m = &r->memory;
  switch (op) {
  case ZX_MEMORY_TEXT:
    return zx_utf8(r, (const char *)m->base + zx_typed_address(x));
  case ZX_MEMORY_TEXT_BYTES:
    return zx_utf8_bytes(r, (const char *)m->base + zx_typed_address(x),
                         zx_typed_address(y));
  case ZX_MEMORY_ARRAY: {
    uint32_t address = zx_typed_address(x), count = zx_typed_address(y);
    if (count > (UINT32_MAX - address) / 4 || count > m->size / 4) {
      zx_error("invalid memory operation");
    }
    ZxValue *values = malloc(count ? count * sizeof *values : sizeof *values);
    if (!values) {
      zx_error("out of memory");
    }
    for (uint32_t i = 0; i < count; i++) {
      values[i] = zx_memory_load_value(m, address + 4 * i);
    }
    ZxValue array = zx_array(r, values, count);
    free(values);
    return array;
  }
  case ZX_MEMORY_DATA: {
    uint32_t a = zx_typed_address(x);
    ZxHeap *bytes = y.heap;
    for (uint32_t i = 0; i < bytes->length; i++) {
      m->base[a + i] = (unsigned char)bytes->text[i];
    }
    return zx_void();
  }
  case ZX_MEMORY_UTF8: {
    size_t length;
    char *text = zx_to_utf8_bytes(r, x, &length);
    uint32_t address =
        length < UINT32_MAX ? zx_memory_alloc(m, (uint32_t)length + 1) : 0;
    if (address) {
      memcpy(m->base + address, text, length);
      m->base[address + length] = 0;
    }
    free(text);
    return zx_typed_value(ZX01_I32, address);
  }
  default: {
    uint32_t types[3], result;
    zx01_memory_shape(op, types, &result);
    uint32_t value = zx_memory_operation(m, op, zx_typed_address(x),
                                         zx_typed_address(y), zx_typed_address(z));
    return result ? zx_typed_value(ZX01_I32, value) : zx_void();
  }
  }
}

#endif
