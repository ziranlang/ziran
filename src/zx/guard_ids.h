#ifndef ZIRAN_GUARD_IDS_H
#define ZIRAN_GUARD_IDS_H

/* Function wrapper mode 0 omits arguments, 1 materializes strict arguments. */
enum { ZX_WRAP_REST = 2, ZX_TRACE_PLAIN = 48 };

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
  ZX_GUARD_TEXT
};
#endif
