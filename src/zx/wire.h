#ifndef ZIRAN_ZX_WIRE_H
#define ZIRAN_ZX_WIRE_H

/* Current ZX01 wire declarations. This header is C99-only and has no
 * compiler, execution-IR, runtime, provider or instruction-body dependency.
 * docs/zx/image.md is the evolving specification; these definitions are
 * shared by its current producers and consumers. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define ZX_IMAGE_MAGIC "ZX01"

/* ZX_IMAGE_REV_TYPES marks images that carry public type descriptors beside
   their exports; rev-1 images stay exactly as before. */
enum { ZX_IMAGE_HEADER_SIZE = 16, ZX_IMAGE_VERSION = 1, ZX_IMAGE_REV_TYPES = 2 };

/* Public type descriptor tags: the low 16 bits of a tag word. Scalars name
   a runtime value kind; BYTES and UNKNOWN are descriptor-space extensions
   beyond ZX_PROMISE. The high 16 bits are reserved and must be zero. */
enum {
  ZX_TYPE_SCALAR = 0,
  ZX_TYPE_ARRAY = 1,
  ZX_TYPE_OBJECT = 2,
  ZX_TYPE_FUNCTION = 3,
  ZX_TYPE_UNION = 4,
  ZX_TYPE_NAMED = 5,
  /* An alias names another entry: [tag, name, target]. A literal carries a
     literal value: [tag, kind, value], where kind is 1 (number) or 3
     (string) and value is the string pool index of its exact text. */
  ZX_TYPE_ALIAS = 6,
  ZX_TYPE_LITERAL = 7
};

#define ZX_TYPE_BYTES 12
#define ZX_TYPE_UNKNOWN 13
/* Declared public types also write the undefined scalar, so an optional
   member reads back as undefined rather than void, and the TypeScript top
   type `unknown`, distinct from the dynamic boundary 13. */
#define ZX_TYPE_UNDEFINED 14
#define ZX_TYPE_TOP 15

/* Function descriptor flags bit 4: a word of per-parameter optional bits
   (one bit per parameter, set for optional, trailing parameters first)
   follows the flags word. Readers reject unsupported flags. */
#define ZX_TYPE_FN_PARAM_FLAGS 0x10u

/* Bit 5 appends one earlier OBJECT descriptor reference after any optional
   parameter mask, preserving both the callable signature and its fields. */
#define ZX_TYPE_FN_PROPERTIES 0x20u

/* The common instruction fits in one word. Extended counts retain the full
   operand range, with one canonical encoding for each size. */
static inline uint32_t zx_instruction_header(uint32_t op, uint32_t type, uint32_t n) {
  return op | (type << 8) | ((n < UINT16_MAX ? n : UINT16_MAX) << 16);
}

#define ZX01_TYPES(X)                                                                  \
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

#define ZX01_OPERATIONS(X)                                                             \
  X(CONST, 1, "const")                                                                 \
  X(STRING, 2, "text.const")                                                           \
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
  X(SCOPE_EXIT, 87, "scope.exit")

#define ZX01_ID(symbol, id, mnemonic) ZX01_##symbol = id,

enum { ZX01_TYPES(ZX01_ID) };

enum { ZX01_OPERATIONS(ZX01_ID) };

#undef ZX01_ID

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

static inline int zx01_scalar(uint32_t type) {
  return type == ZX01_BOOL || type == ZX01_I32 || type == ZX01_I64 ||
         type == ZX01_F32 || type == ZX01_F64;
}

static inline uint32_t zx_image_word(const unsigned char *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
         ((uint32_t)p[3] << 24);
}

static inline int zx_image_has_magic(const void *bytes, size_t size) {
  return size >= ZX_IMAGE_HEADER_SIZE && !memcmp(bytes, ZX_IMAGE_MAGIC, 4);
}

static inline int zx_image_is_current(const void *bytes, size_t size) {
  const unsigned char *p = bytes;
  if (!zx_image_has_magic(bytes, size)) {
    return 0;
  }
  uint32_t rev = zx_image_word(p + 4);
  return (rev == ZX_IMAGE_VERSION || rev == ZX_IMAGE_REV_TYPES) &&
         zx_image_word(p + 8) == size && zx_image_word(p + 12) == 0;
}

#endif
