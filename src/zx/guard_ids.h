#ifndef ZIRAN_GUARD_IDS_H
#define ZIRAN_GUARD_IDS_H

/* Function wrapper mode 0 omits arguments, 1 materializes strict arguments. */
enum { ZX_WRAP_REST = 2, ZX_TRACE_REMAINDER = 47, ZX_TRACE_PLAIN = 48 };

/* Stable internal trace operation IDs. Only ITER_VALUE is accepted as a
   portable GUARDED selector; all other wire selectors are retired. */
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
  /* 14 was positional binding. */
  ZX_GUARD_STORE = 15,
  ZX_GUARD_APPEND,
  ZX_GUARD_ITER_VALUE,
  /* 18 and 23 are retired range selectors. */
  ZX_GUARD_SUM = 19,
  ZX_GUARD_MIN,
  ZX_GUARD_MAX,
  /* 22 was polymorphic length. */
  ZX_GUARD_MAP_GET = 24,
  ZX_GUARD_MAP_GET_DEFAULT,
  /* 26..29 are retired Python method/conversion selectors. */
  ZX_GUARD_BIT_AND = 30,
  ZX_GUARD_BIT_OR,
  ZX_GUARD_BIT_XOR,
  ZX_GUARD_LEFT_SHIFT,
  ZX_GUARD_RIGHT_SHIFT
  /* 35 and 36 are retired Python conversion selectors. */
};

static inline int zx_guard_bits(unsigned op) {
  return op >= ZX_GUARD_BIT_AND && op <= ZX_GUARD_RIGHT_SHIFT;
}

static inline int zx_guard_comparison(unsigned op) {
  return op >= ZX_GUARD_EQ && op <= ZX_GUARD_GE;
}

#endif
