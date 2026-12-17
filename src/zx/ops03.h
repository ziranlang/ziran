#ifndef ZIRAN_OPS03_H
#define ZIRAN_OPS03_H

#include "opcodes.h"
#include <stdint.h>
#include <string.h>

/* The shared execution IR has explicit destinations, while the portable
 * graph numbers each non-void result implicitly in definition order. */
/* Keep the wire ids used by lowering, verification and inspection together.
   The mnemonic is the spelling in the portable image specification. */
#define ZX03_TYPES(X)                                                                  \
  X(VOID, 0, "void")                                                                   \
  X(BOOL, 1, "bool")                                                                   \
  X(I32, 4, "i32")                                                                     \
  X(I64, 5, "i64")                                                                     \
  X(F32, 6, "f32")                                                                     \
  X(F64, 7, "f64")                                                                     \
  X(DYN, 8, "dyn")                                                                     \
  X(TEXT, 9, "text")                                                                   \
  X(BYTES, 10, "bytes")                                                                \
  X(FN, 11, "fn")                                                                      \
  X(CELL, 12, "cell")                                                                  \
  X(ARRAY, 15, "array")                                                                \
  X(OBJECT, 16, "object")                                                              \
  X(NULL_VALUE, 17, "null")

#define ZX03_OPERATIONS(X)                                                             \
  X(CONST, 1, "const")                                                                 \
  X(STRING, 2, "text.const")                                                           \
  X(LITERAL, 3, "bytes.const")                                                         \
  X(UNDEFINED, 4, "undefined")                                                         \
  X(NULL, 5, "null")                                                                   \
  X(BOX, 6, "box")                                                                     \
  X(UNBOX, 7, "unbox")                                                                 \
  X(CONVERT, 9, "convert")                                                             \
  X(BITS, 10, "bits")                                                                  \
  X(SELECT, 11, "select")                                                              \
  X(ADD, 12, "add")                                                                    \
  X(SUB, 13, "sub")                                                                    \
  X(MUL, 14, "mul")                                                                    \
  X(SDIV, 15, "sdiv")                                                                  \
  X(UDIV, 16, "udiv")                                                                  \
  X(SREM, 17, "srem")                                                                  \
  X(UREM, 18, "urem")                                                                  \
  X(DIV, 19, "fdiv")                                                                   \
  X(FREM, 20, "frem")                                                                  \
  X(BAND, 21, "and")                                                                   \
  X(BOR, 22, "or")                                                                     \
  X(XOR, 23, "xor")                                                                    \
  X(SHL, 24, "shl")                                                                    \
  X(LSHR, 25, "lshr")                                                                  \
  X(ASHR, 26, "ashr")                                                                  \
  X(COMPARE, 27, "compare")                                                            \
  X(NEG, 28, "neg")                                                                    \
  X(NOT, 29, "not")                                                                    \
  X(GLOBAL_GET, 30, "global.get")                                                      \
  X(GLOBAL_SET, 31, "global.set")                                                      \
  X(NEW, 32, "cell.new")                                                               \
  X(GET, 33, "cell.get")                                                               \
  X(SET, 34, "cell.set")                                                               \
  X(CAPTURE, 35, "capture")                                                            \
  X(CLOSURE, 36, "closure")                                                            \
  X(CALL, 37, "call")                                                                  \
  X(RESOURCE, 40, "resource")                                                          \
  X(INTRINSIC, 41, "intrinsic")                                                        \
  X(LOAD, 47, "load")                                                                  \
  X(STORE, 48, "store")                                                                \
  X(MEMORY, 65, "memory")                                                              \
  X(HOST_BIND, 52, "host.bind")                                                        \
  X(ARGUMENT, 54, "argument.get")                                                      \
  X(REST, 55, "argument.rest")                                                         \
  X(RENEW, 56, "cell.renew")                                                           \
  X(LINE, 61, "line")                                                                  \
  X(DEBUG_INFO, 62, "debug.info")                                                      \
  X(DEBUG_SCOPE, 63, "debug.scope")                                                    \
  X(ENV_CELL, 64, "env.cell")                                                          \
  X(JUMP, 80, "jump")                                                                  \
  X(BRANCH, 81, "branch")                                                              \
  X(RETURN, 82, "return")                                                              \
  X(THROW, 83, "throw")                                                                \
  X(TAIL_DYN, 86, "tail.dyn")                                                          \
  X(SCOPE_EXIT, 87, "scope.exit")

#define ZX03_ID(symbol, id, mnemonic) V3_##symbol = id,

enum { ZX03_TYPES(ZX03_ID) };

enum { ZX03_OPERATIONS(ZX03_ID) };

#undef ZX03_ID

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

static inline uint32_t zx03_load_type(uint32_t kind) {
  return kind == ZX_LOAD_I64     ? V3_I64
         : kind == ZX_LOAD_F32   ? V3_F32
         : kind == ZX_LOAD_F64   ? V3_F64
         : kind == ZX_LOAD_VALUE ? V3_DYN
                                 : V3_I32;
}

static inline uint32_t zx03_store_type(uint32_t kind) {
  return kind == ZX_STORE_I64     ? V3_I64
         : kind == ZX_STORE_F32   ? V3_F32
         : kind == ZX_STORE_F64   ? V3_F64
         : kind == ZX_STORE_VALUE ? V3_DYN
                                  : V3_I32;
}

/* Operand count, operand types and result type of a memory operation. */
static inline uint32_t zx03_memory_shape(uint32_t op, uint32_t *operands,
                                         uint32_t *result) {
  static const unsigned char counts[] = {1, 1, 2, 3, 3, 3, 2, 1, 1, 1, 1, 2, 1, 2, 2};
  for (int i = 0; i < 3; i++) {
    operands[i] = V3_I32;
  }
  *result =
      op == ZX_MEMORY_FREE || op == ZX_MEMORY_COPY || op == ZX_MEMORY_FILL ||
              op == ZX_MEMORY_LEAVE || op == ZX_MEMORY_DATA
          ? V3_VOID
      : op == ZX_MEMORY_TEXT || op == ZX_MEMORY_TEXT_BYTES || op == ZX_MEMORY_ARRAY
          ? V3_DYN
          : V3_I32;
  if (op == ZX_MEMORY_DATA) {
    operands[1] = V3_DYN;
  }
  if (op == ZX_MEMORY_UTF8) {
    operands[0] = V3_DYN;
  }
  return op < ZX_MEMORY_OPERATIONS ? counts[op] : 0;
}

/* Compiler IR functions tag a typed parameter or result as 0x80 | type,
   including a typed void result. Higher tags keep their dynamic meanings. */
#define ZX03_TYPED_TAG 0x80u

static inline int zx03_typed_tag(unsigned tag) {
  return tag >= ZX03_TYPED_TAG && tag < ZX03_TYPED_TAG + 32;
}

static inline int zx03_scalar(uint32_t type) {
  return type == V3_BOOL || type == V3_I32 || type == V3_I64 || type == V3_F32 ||
         type == V3_F64;
}

/* Exact successful result tags of closed semantic operations. Coercion and
 * allocation still execute; this proof only removes a later tag check. */
static inline uint32_t zx03_intrinsic_type(uint32_t op, uint32_t selector) {
  switch (op) {
  case ZX_OP_ARRAY:
    return V3_ARRAY;
  case ZX_OP_OBJECT:
    return V3_OBJECT;
  case ZX_OP_UNARY:
    return selector == 0 ? V3_BOOL : selector == 2 ? V3_F64 : 0;
  default:
    return 0;
  }
}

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
