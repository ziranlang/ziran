#ifndef ZIRAN_ZX_SERIES_H
#define ZIRAN_ZX_SERIES_H

#include "runtime.h"

/* A counted integer input, optionally wrapped and then transformed once in
 * floating point. The compiler proves that the integer part cannot wrap. */
enum {
  ZX_SERIES_INVALID,
  ZX_SERIES_CONSTANT,
  ZX_SERIES_LINEAR,
  ZX_SERIES_NEGATE,
  ZX_SERIES_ADD,
  ZX_SERIES_SUBTRACT,
  ZX_SERIES_REVERSE,
  ZX_SERIES_MULTIPLY,
  ZX_SERIES_DIVIDE,
  ZX_SERIES_QUOTIENT,
  ZX_SERIES_SCALED_QUOTIENT
};

typedef struct {
  uint32_t start, step, modulus, operation;
  double operand;
} ZxSeries;

static inline double zx_series_at(ZxSeries s, uint32_t i) {
  uint32_t value = s.start + s.step * i;
  if (s.operation == ZX_SERIES_QUOTIENT || s.operation == ZX_SERIES_SCALED_QUOTIENT) {
    return (value / s.modulus) * s.operand;
  }
  if (s.modulus) {
    value %= s.modulus;
  }
  double x = value;
  switch (s.operation) {
  case ZX_SERIES_CONSTANT:
    return s.operand;
  case ZX_SERIES_NEGATE:
    return -x;
  case ZX_SERIES_ADD:
    return x + s.operand;
  case ZX_SERIES_SUBTRACT:
    return x - s.operand;
  case ZX_SERIES_REVERSE:
    return s.operand - x;
  case ZX_SERIES_MULTIPLY:
    return x * s.operand;
  case ZX_SERIES_DIVIDE:
    return x / s.operand;
  default:
    return x;
  }
}

/* A period need not be minimal. A zero means there is no known repetition. */
static inline uint32_t zx_series_period(ZxSeries s) {
  if (s.operation == ZX_SERIES_QUOTIENT || s.operation == ZX_SERIES_SCALED_QUOTIENT) {
    return 0;
  }
  return s.operation == ZX_SERIES_CONSTANT ? 1 : s.modulus;
}

/* A provider must validate the entire span before changing any data. It may
 * decline without effects and must never invoke user code, GC or a hook.
 * A write followed by a read of the same argument prefix can be executed in
 * one pass if the provider recognizes the exact reader function. */
struct ZxNumberBatch {
  ZxRuntime *runtime;
  ZxValue receiver;
  ZxSeries args[8];
  unsigned argc, width;
  ZxNative reader;
  unsigned reader_argc;
  uint32_t offset, count;
  double (*results)[2];
};

/* Pure native calls may exchange short binary strings directly when they
 * never escape the loop. Each block holds independently computed rows.
 * Returning zero discards the block and resumes at its first input. */
enum { ZX_ROW_COUNT = 64, ZX_ROW_BYTES = 64, ZX_ROW_FIELDS = 9 };

typedef struct {
  ZxSeries series;
  ZxValue constant;
  int previous;
} ZxRowInput;

struct ZxRows {
  ZxRowInput args[10];
  unsigned argc;
  uint32_t offset, count;
  unsigned size, width;
  uint8_t bytes[ZX_ROW_COUNT][ZX_ROW_BYTES];
  double numbers[ZX_ROW_COUNT][ZX_ROW_FIELDS];
};
#endif
