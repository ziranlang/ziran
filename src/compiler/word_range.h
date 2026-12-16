#ifndef ZIRAN_COMPILER_WORD_RANGE_H
#define ZIRAN_COMPILER_WORD_RANGE_H

#include "../zx/i32.h"

/* A Number can be both signed and unsigned in [0, INT32_MAX]. Neither
 * representation includes negative zero. A set bit in possible means that
 * bit may survive ToUint32, not that the bit must be set. */
enum { WORD_NUMBER = 1, WORD_SIGNED = 2, WORD_UNSIGNED = 4, WORD_CONSTANT = 8 };

typedef struct {
  uint32_t id, flags, possible;
} WordFact;

enum { WORD_SLOTS = 128 };

typedef struct {
  WordFact values[WORD_SLOTS];
} WordRanges;

/* Facts belong to immutable graph values. A reused register, debug local
 * or a new block parameter never inherits its predecessor's proof. */
static WordFact word_fact(const WordRanges *ranges, uint32_t id) {
  WordFact fact = ranges->values[id % WORD_SLOTS];
  if (fact.id != id || !fact.flags) {
    return (WordFact){id, 0, UINT32_MAX};
  }
  return fact;
}

static void word_number(WordRanges *ranges, uint32_t id, uint32_t op,
                        const uint32_t *args) {
  WordFact fact = {id, WORD_NUMBER, UINT32_MAX};
  if (op == V3_CONST) {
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
  ranges->values[id % WORD_SLOTS] = fact;
}

/* These are the Number bitwise operations of ZX_OP_BINARY. A successful
 * operation with one Number cannot produce BigInt. Keep the original
 * operation whenever a conversion could still invoke user code or throw. */
static uint32_t word_binary(WordRanges *ranges, uint32_t id, uint32_t op, uint32_t left,
                            uint32_t right) {
  WordFact x = word_fact(ranges, left), y = word_fact(ranges, right);
  if (!((x.flags | y.flags) & WORD_NUMBER)) {
    return id;
  }
  WordFact result = {id, WORD_NUMBER | WORD_SIGNED, UINT32_MAX};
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
  ranges->values[id % WORD_SLOTS] = result;
  return id;
}

#endif
