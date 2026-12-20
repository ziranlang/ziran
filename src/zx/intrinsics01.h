#ifndef ZIRAN_ZX_INTRINSICS01_H
#define ZIRAN_ZX_INTRINSICS01_H

/* Syntax of the currently supported legacy compatibility records, not new
 * neutral operations or a promise to retain their language policy. Adapter
 * extraction retires these entries and selectors; it must never reuse IDs.
 * Production adoption is coordinated separately from the independent reader. */
#include "wire.h"
#include "builtin_ids.h"

/* Count includes the compatibility operation word. Negative counts give
 * the minimum. Roles after that word: v = dyn SSA, s = text, i = immediate. */
#define ZX01_COMPATIBILITY(X)                                                          \
  X(BINARY, 13, 4, "ivv")                                                              \
  X(UNARY, 14, 3, "iv")                                                                \
  X(CALL, 17, -2, "v*")                                                                \
  X(ARRAY, 20, -1, "v*")                                                               \
  X(OBJECT, 21, -1, "sv*")                                                             \
  X(GET, 22, 3, "vv")                                                                  \
  X(SET, 23, 4, "vvv")                                                                 \
  X(BUILTIN, 24, 2, "i")                                                               \
  X(METHOD, 25, -3, "vsv*")                                                            \
  X(VARARGS, 44, 2, "i")                                                               \
  X(TRY, 66, 4, "vvv")                                                                 \
  X(AWAIT, 67, 2, "v")                                                                 \
  X(SPREAD_ARRAY, 70, -3, "v*")                                                        \
  X(SPREAD_OBJECT, 71, -4, "v*")                                                       \
  X(CALL_SPREAD, 72, -4, "v*")                                                         \
  X(METHOD_SPREAD, 73, -5, "vsv*")                                                     \
  X(GUARDED, 74, -4, "ivv*")

#define ZX01_COMPAT_ID(name, id, count, roles) ZX01_COMPAT_##name = id,

enum { ZX01_COMPATIBILITY(ZX01_COMPAT_ID) };

#undef ZX01_COMPAT_ID

typedef struct {
  uint32_t id;
  int count;
  const char *roles;
} ZxWireIntrinsic;

static inline int zx_wire_intrinsic(uint32_t id, ZxWireIntrinsic *out) {
  switch (id) {
#define ZX01_COMPAT_CASE(name, value, count, roles)                                    \
  case value:                                                                          \
    *out = (ZxWireIntrinsic){value, count, roles};                                     \
    return 1;
    ZX01_COMPATIBILITY(ZX01_COMPAT_CASE)
#undef ZX01_COMPAT_CASE
  default:
    return 0;
  }
}

/* Retired selector holes remain rejected. These widths describe only the
 * legacy operand frame; compatibility adapters own the operation behavior. */
static inline uint32_t zx_wire_guard_count(uint32_t selector) {
  if (selector <= 11 || (selector >= 30 && selector <= 34)) {
    return 6;
  }
  switch (selector) {
  case 12:
  case 17:
  case 20:
  case 21:
  case 22:
    return 4;
  case 13:
  case 19:
    return 5;
  case 14:
    return 10;
  case 15:
  case 16:
  case 24:
    return 6;
  case 25:
    return 7;
  default:
    return 0;
  }
}

static inline int zx_wire_intrinsic_shape(ZxWireIntrinsic schema, uint32_t count,
                                          uint32_t result, uint32_t selector) {
  if (!(schema.count > 0 ? count == (uint32_t)schema.count
                         : count >= (uint32_t)-schema.count) ||
      result != (schema.id == ZX01_COMPAT_SET ? ZX01_VOID : ZX01_DYN)) {
    return 0;
  }
  switch (schema.id) {
  case ZX01_COMPAT_BINARY:
    return selector <= 20;
  case ZX01_COMPAT_UNARY:
    return selector <= 3;
  case ZX01_COMPAT_GUARDED:
    return count == zx_wire_guard_count(selector);
  case ZX01_COMPAT_BUILTIN:
    return selector < ZX_BUILTIN_COUNT && selector != 23 && selector != 24;
  case ZX01_COMPAT_OBJECT:
  case ZX01_COMPAT_SPREAD_ARRAY:
    return (count - 1) % 2 == 0;
  case ZX01_COMPAT_SPREAD_OBJECT:
    return (count - 1) % 3 == 0;
  case ZX01_COMPAT_CALL_SPREAD:
    return (count - 2) % 2 == 0;
  case ZX01_COMPAT_METHOD_SPREAD:
    return (count - 3) % 2 == 0;
  default:
    return 1;
  }
}

static inline char zx_wire_intrinsic_role(ZxWireIntrinsic schema, uint32_t index) {
  if (schema.id == ZX01_COMPAT_OBJECT) {
    return schema.roles[index % 2];
  }
  size_t size = strlen(schema.roles);
  return schema.roles[size - 1] == '*' && index >= size - 1 ? 'v' : schema.roles[index];
}

static inline uint32_t zx_wire_intrinsic_type(uint32_t id, uint32_t selector) {
  switch (id) {
  case ZX01_COMPAT_ARRAY:
    return ZX01_ARRAY;
  case ZX01_COMPAT_OBJECT:
    return ZX01_OBJECT;
  case ZX01_COMPAT_UNARY:
    return selector == 0 ? ZX01_BOOL : selector == 2 ? ZX01_F64 : 0;
  default:
    return 0;
  }
}

#endif
