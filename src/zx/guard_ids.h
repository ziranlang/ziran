#ifndef ZIRAN_GUARD_IDS_H
#define ZIRAN_GUARD_IDS_H

/* Function wrapper mode 0 omits arguments, 1 materializes strict arguments. */
enum { ZX_WRAP_REST = 2, ZX_TRACE_REMAINDER = 47, ZX_TRACE_PLAIN = 48 };

/* The selector is part of the portable intrinsic, independent of helper names. */
enum {
  ZX_GUARD_ADD,
  ZX_GUARD_SUB,
  ZX_GUARD_MUL,
  ZX_GUARD_DIV,
  ZX_GUARD_FLOOR_DIV,
  ZX_GUARD_FLOOR_MOD,
  ZX_GUARD_EQ,
  ZX_GUARD_NE,
  ZX_GUARD_LT,
  ZX_GUARD_LE,
  ZX_GUARD_GT,
  ZX_GUARD_GE,
  ZX_GUARD_TRUTH,
  ZX_GUARD_INDEX,
  ZX_GUARD_POSITIONAL,
  ZX_GUARD_STORE,
  ZX_GUARD_APPEND,
  ZX_GUARD_ITER_VALUE,
  ZX_GUARD_RANGE_LIST,
  ZX_GUARD_SUM,
  ZX_GUARD_MIN,
  ZX_GUARD_MAX,
  ZX_GUARD_LENGTH,
  ZX_GUARD_RANGE_SUM,
  ZX_GUARD_MAP_GET,
  ZX_GUARD_MAP_GET_DEFAULT,
  ZX_GUARD_MEMBER,
  ZX_GUARD_INT,
  ZX_GUARD_TEXT,
  ZX_GUARD_TEXT_CHAIN,
  ZX_GUARD_BIT_AND,
  ZX_GUARD_BIT_OR,
  ZX_GUARD_BIT_XOR,
  ZX_GUARD_LEFT_SHIFT,
  ZX_GUARD_RIGHT_SHIFT,
  ZX_GUARD_FLOAT,
  ZX_GUARD_ABS
};

static inline int zx_guard_unary(unsigned op) {
  return op == ZX_GUARD_INT || op == ZX_GUARD_FLOAT || op == ZX_GUARD_ABS;
}

static inline int zx_guard_bits(unsigned op) {
  return op >= ZX_GUARD_BIT_AND && op <= ZX_GUARD_RIGHT_SHIFT;
}

static inline int zx_guard_comparison(unsigned op) {
  return op >= ZX_GUARD_EQ && op <= ZX_GUARD_GE;
}

enum { ZX_TEXT_CHAIN_LIMIT = 8 };
#endif
