#ifndef ZIRAN_OPS03_H
#define ZIRAN_OPS03_H

#include "opcodes.h"
#include <stdint.h>
#include <string.h>

/* The shared execution IR has explicit destinations, while the portable
 * graph numbers each non-void result implicitly in definition order. */
enum {
  V3_VOID = 0,
  V3_BOOL = 1,
  V3_I32 = 4,
  V3_F64 = 7,
  V3_DYN = 8,
  V3_TEXT = 9,
  V3_BYTES = 10,
  V3_FN = 11,
  V3_CELL = 12,
  V3_ARRAY = 15,
  V3_OBJECT = 16,
  V3_NULL_VALUE = 17
};

enum {
  V3_CONST = 1,
  V3_STRING = 2,
  V3_LITERAL = 3,
  V3_UNDEFINED = 4,
  V3_NULL = 5,
  V3_BOX = 6,
  V3_UNBOX = 7,
  V3_ADD = 12,
  V3_SUB = 13,
  V3_MUL = 14,
  V3_DIV = 19,
  V3_GLOBAL_GET = 30,
  V3_GLOBAL_SET = 31,
  V3_NEW = 32,
  V3_GET = 33,
  V3_SET = 34,
  V3_CAPTURE = 35,
  V3_CLOSURE = 36,
  V3_CALL = 37,
  V3_RESOURCE = 40,
  V3_INTRINSIC = 41,
  V3_HOST_BIND = 52,
  V3_ARGUMENT = 54,
  V3_REST = 55,
  V3_RENEW = 56,
  V3_LINE = 61,
  V3_LUA_INFO = 62,
  V3_LUA_SCOPE = 63,
  V3_LUA_ENV = 64,
  V3_JUMP = 80,
  V3_BRANCH = 81,
  V3_RETURN = 82,
  V3_THROW = 83,
  V3_LUA_TAIL = 86,
  V3_SCOPE_EXIT = 87
};

static const char *const zx03_interfaces[] = {"zx.native", "zx.service",
                                              "zx.value-service"};
static const uint32_t zx03_bindings[] = {ZX_OP_NATIVE, ZX_OP_SERVICE,
                                         ZX_OP_VALUE_SERVICE};

/* [entries.android] is part of the portable import contract. The request
   ABI is unchanged, but only Android must register this provider. */
static const char *const zx03_android_interfaces[] = {NULL, "zx.android-service",
                                                      "zx.android-value-service"};

static inline int zx03_interface(uint32_t op) {
  for (int i = 0; i < 3; ++i) {
    if (op == zx03_bindings[i]) {
      return i;
    }
  }
  return -1;
}

/* Operand roles after removal of the destination. The final '*' repeats
 * the previous group. v is a value, s text, n optional text, i immediate. */
static inline const char *zx03_roles(uint32_t op) {
  switch (op) {
  case ZX_OP_GUARDED:
    return "ivv*";
  case ZX_OP_BINARY:
  case ZX_OP_LUA_COMPARE:
    return "ivv";
  case ZX_OP_UNARY:
  case ZX_OP_LUA_UNARY:
    return "iv";
  case ZX_OP_CALL:
  case ZX_OP_ARRAY:
  case ZX_OP_LUA_CONCAT:
    return "v*";
  case ZX_OP_OBJECT:
    return "sv*";
  case ZX_OP_GET:
    return "vv";
  case ZX_OP_SET:
  case ZX_OP_LUA_SET_INDEX:
  case ZX_OP_TRY:
    return "vvv";
  case ZX_OP_BUILTIN:
    return "i";
  case ZX_OP_METHOD:
  case ZX_OP_METHOD_SPREAD:
    return "vsv*";
  case ZX_OP_LUA_INDEX:
    return "vvn";
  case ZX_OP_LUA_ARITH:
    return "ivvnn";
  case ZX_OP_LUA_TEST:
  case ZX_OP_AWAIT:
    return "v";
  case ZX_OP_LUA_CALL:
  case ZX_OP_LUA_VALUES:
    return "iv*";
  case ZX_OP_LUA_METHOD:
    return "ivsv*";
  case ZX_OP_LUA_TABLE:
    return "iiv*";
  case ZX_OP_LUA_SELECT:
  case ZX_OP_LUA_FOR_NUMBER:
    return "vi";
  case ZX_OP_SPREAD_ARRAY:
  case ZX_OP_SPREAD_OBJECT:
  case ZX_OP_CALL_SPREAD:
    return "v*";
  default:
    return NULL;
  }
}

static inline int zx03_setter(uint32_t op) {
  return op == ZX_OP_SET || op == ZX_OP_LUA_SET_INDEX;
}

static inline char zx03_role(uint32_t op, const char *roles, uint32_t index) {
  if (op == ZX_OP_OBJECT) {
    return roles[index % 2];
  }
  size_t size = strlen(roles);
  return roles[size - 1] == '*' && index >= size - 1 ? 'v' : roles[index];
}
#endif
