#ifndef ZIRAN_COMPILER_WORD_RANGE_H
#define ZIRAN_COMPILER_WORD_RANGE_H

#include "../zx/i32.h"
#include <stdlib.h>

/* A Number can be both signed and unsigned in [0, INT32_MAX]. Neither
 * representation includes negative zero. A set bit in possible means that
 * bit may survive ToUint32, not that the bit must be set. */
enum {
  WORD_NUMBER = 1,
  WORD_SIGNED = 2,
  WORD_UNSIGNED = 4,
  WORD_CONSTANT = 8,
  WORD_IMUL = 16
};

typedef struct {
  uint32_t id, flags, possible;
  uint32_t bits; /* i32 SSA value plus one, including signed projections */
} WordFact;

typedef struct {
  WordFact *values;
  size_t capacity;
} WordRanges;

/* Facts belong to immutable graph values. A reused register, debug local
 * or a new block parameter never inherits its predecessor's proof. */
static WordFact word_fact(const WordRanges *ranges, uint32_t id) {
  if (id < ranges->capacity && ranges->values[id].flags) {
    return ranges->values[id];
  }
  return (WordFact){id, 0, UINT32_MAX, 0};
}

static void word_record(WordRanges *ranges, WordFact fact) {
  if (fact.id >= ranges->capacity) {
    size_t n = 2 * (size_t)fact.id + 32;
    if (n < fact.id || n > SIZE_MAX / sizeof *ranges->values) {
      zx_error("ZX01 word analysis too large");
    }
    ranges->values = realloc(ranges->values, n * sizeof *ranges->values);
    if (!ranges->values) {
      zx_error("out of memory");
    }
    memset(ranges->values + ranges->capacity, 0,
           (n - ranges->capacity) * sizeof *ranges->values);
    ranges->capacity = n;
  }
  ranges->values[fact.id] = fact;
}

static void word_number(WordRanges *ranges, uint32_t id, uint32_t op,
                        const uint32_t *args) {
  WordFact fact = {id, WORD_NUMBER, UINT32_MAX, 0};
  if (op == ZX01_CONST) {
    uint64_t bits = (uint64_t)args[1] << 32 | args[0];
    double x;
    memcpy(&x, &bits, sizeof x);
    fact.flags |= WORD_CONSTANT;
    fact.possible = zx_to_uint32(x);
    if (!(x == 0 && signbit(x))) {
      if (x == zx_i32_signed(fact.possible)) {
        fact.flags |= WORD_SIGNED;
      }
      if (x == fact.possible) {
        fact.flags |= WORD_UNSIGNED;
      }
    }
  }
  word_record(ranges, fact);
}

/* These are the Number bitwise operations of ZX_OP_BINARY. A successful
 * operation with one Number cannot produce BigInt. Keep the original
 * operation whenever a conversion could still invoke user code or throw. */
static uint32_t word_binary(WordFact x, WordFact y, uint32_t op, WordFact *out) {
  uint32_t id = out->id, left = x.id, right = y.id;
  if (op != 17 && !((x.flags | y.flags) & WORD_NUMBER)) {
    return id;
  }
  WordFact result = {id, WORD_NUMBER | WORD_SIGNED, UINT32_MAX, 0};
  switch (op) {
  case 12: /* & */
    result.possible = x.possible & y.possible;
    if ((x.flags & WORD_SIGNED) && (y.flags & WORD_CONSTANT) &&
        result.possible == x.possible) {
      return left;
    }
    if ((y.flags & WORD_SIGNED) && (x.flags & WORD_CONSTANT) &&
        result.possible == y.possible) {
      return right;
    }
    break;
  case 13: /* | */
  case 14: /* ^ */
    if ((x.flags & WORD_SIGNED) && (y.flags & WORD_CONSTANT) && !y.possible) {
      return left;
    }
    if ((y.flags & WORD_SIGNED) && (x.flags & WORD_CONSTANT) && !x.possible) {
      return right;
    }
    result.possible = x.possible | y.possible;
    break;
  case 15: /* << */
  case 16: /* >> */
  case 17: /* >>> */
    if (op == 17) {
      result.flags = WORD_NUMBER | WORD_UNSIGNED;
    }
    if (y.flags & WORD_CONSTANT) {
      unsigned shift = y.possible & 31;
      if (!shift && (x.flags & (op == 17 ? WORD_UNSIGNED : WORD_SIGNED))) {
        return left;
      }
      result.possible = op == 15   ? x.possible << shift
                        : op == 16 ? zx_i32_ashr(x.possible, shift)
                                   : x.possible >> shift;
    }
    break;
  default:
    return id;
  }
  if (result.possible <= INT32_MAX) {
    result.flags |= WORD_SIGNED | WORD_UNSIGNED;
  }
  *out = result;
  return id;
}

#endif
