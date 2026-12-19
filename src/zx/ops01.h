#ifndef ZIRAN_OPS01_H
#define ZIRAN_OPS01_H

#include "opcodes.h"
#include "wire.h"
#include <stdint.h>
#include <string.h>

/* Compiler IR functions tag a typed parameter or result as 0x80 | type,
   including a typed void result. Higher tags keep their dynamic meanings. */
#define ZX01_TYPED_TAG 0x80u

static inline int zx01_typed_tag(unsigned tag) {
  return tag >= ZX01_TYPED_TAG && tag < ZX01_TYPED_TAG + 32;
}

/* Exact successful result tags of closed semantic operations. Coercion and
 * allocation still execute; this proof only removes a later tag check. */
static inline uint32_t zx01_intrinsic_type(uint32_t op, uint32_t selector) {
  switch (op) {
  case ZX_OP_ARRAY:
    return ZX01_ARRAY;
  case ZX_OP_OBJECT:
    return ZX01_OBJECT;
  case ZX_OP_UNARY:
    return selector == 0 ? ZX01_BOOL : selector == 2 ? ZX01_F64 : 0;
  default:
    return 0;
  }
}

static const char *const zx01_interfaces[] = {"zx.native", "zx.service",
                                              "zx.value-service"};
static const uint32_t zx01_bindings[] = {ZX_OP_NATIVE, ZX_OP_SERVICE,
                                         ZX_OP_VALUE_SERVICE};

/* [entries.android] is part of the portable import contract. The request
   ABI is unchanged, but only Android must register this provider. */
static const char *const zx01_android_interfaces[] = {NULL, "zx.android-service",
                                                      "zx.android-value-service"};

static inline int zx01_interface(uint32_t op) {
  for (int i = 0; i < 3; ++i) {
    if (op == zx01_bindings[i]) {
      return i;
    }
  }
  return -1;
}

/* Operand roles after removal of the destination. The final '*' repeats
 * the previous group. v is a value, s text, n optional text, i immediate. */
static inline const char *zx01_roles(uint32_t op) {
  switch (op) {
  case ZX_OP_GUARDED:
    return "ivv*";
  case ZX_OP_BINARY:
    return "ivv";
  case ZX_OP_UNARY:
    return "iv";
  case ZX_OP_CALL:
  case ZX_OP_ARRAY:
    return "v*";
  case ZX_OP_OBJECT:
    return "sv*";
  case ZX_OP_GET:
    return "vv";
  case ZX_OP_SET:
  case ZX_OP_TRY:
    return "vvv";
  case ZX_OP_BUILTIN:
    return "i";
  case ZX_OP_METHOD:
  case ZX_OP_METHOD_SPREAD:
    return "vsv*";
  case ZX_OP_VARARGS:
    return "i";
  case ZX_OP_AWAIT:
    return "v";
  case ZX_OP_SPREAD_ARRAY:
  case ZX_OP_SPREAD_OBJECT:
  case ZX_OP_CALL_SPREAD:
    return "v*";
  default:
    return NULL;
  }
}

static inline int zx01_setter(uint32_t op) {
  return op == ZX_OP_SET;
}

static inline char zx01_role(uint32_t op, const char *roles, uint32_t index) {
  if (op == ZX_OP_OBJECT) {
    return roles[index % 2];
  }
  size_t size = strlen(roles);
  return roles[size - 1] == '*' && index >= size - 1 ? 'v' : roles[index];
}
#endif
