#ifndef ZIRAN_OPS01_H
#define ZIRAN_OPS01_H

#include "opcodes.h"
#include "wire.h"
#include <stdint.h>
#include <string.h>

/* Linear C memory addresses are i32 byte offsets. A load or store names
   its width, signedness and register type. A pointer occupies eight bytes
   and a dynamic value four, held in the memory's side table. */
enum {
  ZX_LOAD_U8,
  ZX_LOAD_S8,
  ZX_LOAD_U16,
  ZX_LOAD_S16,
  ZX_LOAD_I32,
  ZX_LOAD_I64,
  ZX_LOAD_F32,
  ZX_LOAD_F64,
  ZX_LOAD_POINTER,
  ZX_LOAD_VALUE,
  ZX_LOAD_KINDS
};

enum {
  ZX_STORE_I8,
  ZX_STORE_I16,
  ZX_STORE_I32,
  ZX_STORE_I64,
  ZX_STORE_F32,
  ZX_STORE_F64,
  ZX_STORE_POINTER,
  ZX_STORE_VALUE,
  ZX_STORE_KINDS
};

/* memory operations: a, b and c are i32 unless noted. */
enum {
  ZX_MEMORY_ALLOC,      /* size -> address */
  ZX_MEMORY_FREE,       /* address */
  ZX_MEMORY_RESIZE,     /* address size -> address */
  ZX_MEMORY_COPY,       /* to from bytes, overlap-safe */
  ZX_MEMORY_FILL,       /* address byte bytes */
  ZX_MEMORY_COMPARE,    /* left right bytes -> -1, 0 or 1 */
  ZX_MEMORY_ZEROED,     /* count size -> address */
  ZX_MEMORY_TEXT,       /* address -> dyn text of NUL-terminated UTF-8 */
  ZX_MEMORY_ENTER,      /* bytes -> shadow stack frame address */
  ZX_MEMORY_LEAVE,      /* bytes */
  ZX_MEMORY_LENGTH,     /* address -> bytes before NUL */
  ZX_MEMORY_DATA,       /* address dyn-bytes: copy the bytes */
  ZX_MEMORY_UTF8,       /* dyn text -> new NUL-terminated UTF-8 allocation */
  ZX_MEMORY_TEXT_BYTES, /* address bytes -> dyn text of exactly bytes of UTF-8 */
  ZX_MEMORY_ARRAY,      /* address count -> dyn array of count stored values */
  ZX_MEMORY_OPERATIONS
};

static inline uint32_t zx01_load_type(uint32_t kind) {
  return kind == ZX_LOAD_I64     ? ZX01_I64
         : kind == ZX_LOAD_F32   ? ZX01_F32
         : kind == ZX_LOAD_F64   ? ZX01_F64
         : kind == ZX_LOAD_VALUE ? ZX01_DYN
                                 : ZX01_I32;
}

static inline uint32_t zx01_store_type(uint32_t kind) {
  return kind == ZX_STORE_I64     ? ZX01_I64
         : kind == ZX_STORE_F32   ? ZX01_F32
         : kind == ZX_STORE_F64   ? ZX01_F64
         : kind == ZX_STORE_VALUE ? ZX01_DYN
                                  : ZX01_I32;
}

/* Operand count, operand types and result type of a memory operation. */
static inline uint32_t zx01_memory_shape(uint32_t op, uint32_t *operands,
                                         uint32_t *result) {
  static const unsigned char counts[] = {1, 1, 2, 3, 3, 3, 2, 1, 1, 1, 1, 2, 1, 2, 2};
  for (int i = 0; i < 3; i++) {
    operands[i] = ZX01_I32;
  }
  *result =
      op == ZX_MEMORY_FREE || op == ZX_MEMORY_COPY || op == ZX_MEMORY_FILL ||
              op == ZX_MEMORY_LEAVE || op == ZX_MEMORY_DATA
          ? ZX01_VOID
      : op == ZX_MEMORY_TEXT || op == ZX_MEMORY_TEXT_BYTES || op == ZX_MEMORY_ARRAY
          ? ZX01_DYN
          : ZX01_I32;
  if (op == ZX_MEMORY_DATA) {
    operands[1] = ZX01_DYN;
  }
  if (op == ZX_MEMORY_UTF8) {
    operands[0] = ZX01_DYN;
  }
  return op < ZX_MEMORY_OPERATIONS ? counts[op] : 0;
}

/* Compiler IR functions tag a typed parameter or result as 0x80 | type,
   including a typed void result. Higher tags keep their dynamic meanings. */
#define ZX01_TYPED_TAG 0x80u

static inline int zx01_typed_tag(unsigned tag) {
  return tag >= ZX01_TYPED_TAG && tag < ZX01_TYPED_TAG + 32;
}

static inline int zx01_scalar(uint32_t type) {
  return type == ZX01_BOOL || type == ZX01_I32 || type == ZX01_I64 ||
         type == ZX01_F32 || type == ZX01_F64;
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
