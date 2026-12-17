#include "c99.h"
#include "../emit.h"
#include "../../zx/numeric_views.h"
#include "../../zx/opcodes.h"
#include "../../zx/ops03.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Lowering for the portable C99 target. Narrow integers, doubles and floats
 * use canonical tagged numbers. Wide integers are pairs of unsigned 32-bit
 * words. Floats round to binary32 on every store. Memory is
 * ZX arrays of four-byte slots (little-endian integer bit patterns, rounded
 * float values, pointer pairs or function closures). Each memory block has
 * a separate identity so free can detach its slot array. Pointer values are
 * OBJECT {b, o} with a block reference and a byte offset. The same image runs
 * on the native interpreter and the browser engine; unsupported constructs
 * fail with exact locations instead of falling back to another backend. */

enum {
  BIN_ADD = 0,
  BIN_SUB = 1,
  BIN_MUL = 2,
  BIN_DIV = 3,
  BIN_MOD = 4,
  BIN_POW = 5,
  BIN_EQ = 6,
  BIN_NE = 7,
  BIN_LT = 8,
  BIN_LE = 9,
  BIN_GT = 10,
  BIN_GE = 11,
  BIN_BAND = 12,
  BIN_BOR = 13,
  BIN_BXOR = 14,
  BIN_SHL = 15,
  BIN_ASHR = 16,
  BIN_LSHR = 17
};

enum { UNARY_NOT = 0, UNARY_NEG = 1, UNARY_POS = 2, UNARY_COMPLEMENT = 3 };

/* Only images with escaped addresses or nonlocal jumps use the corresponding
 * shared slots. The linker removes unused slots. */
enum { SLOT_STATIC_BLOCK, SLOT_ADDRESSES, SLOT_JUMP, SLOT_HELPERS };

enum {
  HELPER_BLOCK_NEW,
  HELPER_BYTE_GET,
  HELPER_BYTE_SET,
  HELPER_MEMCPY,
  HELPER_MEMMOVE,
  HELPER_MEMSET,
  HELPER_STRLEN,
  HELPER_STRCMP,
  HELPER_STRNCMP,
  HELPER_ASSERT_FAIL,
  HELPER_MALLOC,
  HELPER_CALLOC,
  HELPER_REALLOC,
  HELPER_FREE,
  HELPER_HEAP_BLOCK,
  HELPER_HEAP_FAILURE,
  HELPER_VALUE_BIND,
  HELPER_VALUE_CALLBACK,
  HELPER_VALUE_PARTIAL,
  HELPER_VALUE_FORWARD,
  HELPER_STRING_COPY,
  HELPER_COPY_WORDS,
  HELPER_COPY_WORDS_BODY,
  HELPER_COUNT
};

static const char *const helper_names[HELPER_COUNT] = {
    "__c_block_new",   "__c_byte_at",        "__c_set_byte",       "__c_memcpy",
    "__c_memmove",     "__c_memset",         "__c_strlen",         "__c_strcmp",
    "__c_strncmp",     "__c_assert_fail",    "__c_malloc",         "__c_calloc",
    "__c_realloc",     "__c_free",           "__c_heap_block",     "__c_heap_failure",
    "__c_value_bind",  "__c_value_callback", "__c_value_partial",  "__c_value_forward",
    "__c_string_copy", "__c_copy_words",     "__c_copy_words_body"};

typedef struct {
  uint32_t *data;
  size_t count, capacity;
} CWords;

static void words_push(CWords *w, uint32_t value) {
  if (w->count == w->capacity) {
    w->capacity = w->capacity ? w->capacity * 2 : 8;
    w->data = realloc(w->data, w->capacity * sizeof *w->data);
    if (!w->data) {
      zx_error("out of memory");
    }
  }
  w->data[w->count++] = value;
}

static void words_free(CWords *w) {
  free(w->data);
  w->data = NULL;
  w->count = w->capacity = 0;
}

/* Static data entries: initialized variables and string literals laid out in
 * the shared block with C alignment. */
typedef struct CStatic CStatic;

struct CStatic {
  StaticInit range;
  CVar *var; /* NULL for string literals */
  CExpr *init;
  size_t offset;
  const char *text;
  size_t length;
  size_t unit;
  CStatic *next;
};

typedef struct {
  uint8_t args;     /* extra scalar arguments */
  uint8_t result;   /* write the upper word into the caller's array */
  uint8_t receives; /* reserve that array for calls in this function */
} CWideCall;

typedef struct {
  Frontend *frontend;
  SourceModule *module;
  C99 *c;
  ZxProgram *program;
  ZxModule *zm;
  CStatic *statics, *statics_tail;
  StaticInit *initializing;
  size_t static_bytes;
  uint32_t slots; /* one static slot plus helpers plus functions */
  uint32_t shared_module;
  int nonlocal_jumps;
  CFn *exit_handlers;
  CFn *scanning;
  CWideCall *wide;
  CVar *deferred; /* static locals found while lowering bodies */
  int linear;
} CModule;

typedef struct CLoopCtx CLoopCtx;

struct CLoopCtx {
  CLoopCtx *parent;
  CWords breaks, continues;
  uint64_t *case_values;
  CType *switch_type;
  uint32_t *case_positions, *case_jumps;
  size_t case_count, case_capacity;
  int has_default;
  uint32_t default_position;
  int is_switch;
};

typedef struct CLabelNode CLabelNode;

struct CLabelNode {
  const char *name;
  int block;
  uint32_t at;
  CLabelNode *next;
};

typedef struct Emit Emit;

struct Emit {
  CodeBuffer code;
  Frontend *frontend;
  SourceModule *module;
  CModule *m;
  CFn *fn;
  uint32_t index, registers, reserved, peak;
  uint32_t *wide_defs;
  size_t wide_capacity;
  int inlining;
  uint32_t result_slot, return_slot;
  size_t line;
  CLoopCtx *loops;
  CLoopCtx *switch_ctx;
  CLabelNode *labels, *gotos;
  uint32_t frame;
  CWords unwind, continuations;
  int *parents;
  int block, blocks, block_capacity;
  /* Lowering a scalar body: every C value lives in a typed register. A
     dynamic entry copy converts canonical Numbers on entry and return. */
  int typed, dynamic_entry;
  /* Linear memory: the static base and frame registers, the aggregate
     result address and the frame size, all defined by the prologue. */
  uint32_t static_reg, frame_reg, sret_reg;
  size_t frame_bytes;
  int static_used;
};

static ZxFunction *output(Emit *e) {
  return &e->m->program->functions[e->index];
}

static void *resize_array(void *p, size_t count, size_t size) {
  p = realloc(p, (count ? count : 1) * size);
  if (!p) {
    zx_error("out of memory");
  }
  return p;
}

static uint32_t emit_words(Emit *e, uint32_t op, const uint32_t *args, size_t count) {
  return append_instruction(&e->code, output(e), op, args, count, 0, 0);
}

#define EMIT(e, op, ...)                                                               \
  emit_words(e, ZX_OP_##op, (uint32_t[]){__VA_ARGS__},                                 \
             sizeof((uint32_t[]){__VA_ARGS__}) / sizeof(uint32_t))

static uint32_t fresh(Emit *e) {
  uint32_t reg = e->registers++;
  if (e->registers > e->peak) {
    e->peak = e->registers;
  }
  /* Automatic storage and temporaries reuse register numbers across scopes. */
  if (reg < e->wide_capacity) {
    e->wide_defs[reg] = 0;
  }
  return reg;
}

static uint32_t temporary(Emit *e, uint32_t op, const uint32_t *args, size_t count) {
  uint32_t reg = fresh(e);
  append_instruction(&e->code, output(e), op, args, count, 1, reg);
  return reg;
}

#define TEMP(e, op, ...)                                                               \
  temporary(e, ZX_OP_##op, (uint32_t[]){__VA_ARGS__},                                  \
            sizeof((uint32_t[]){__VA_ARGS__}) / sizeof(uint32_t))

static uint32_t here(Emit *e) {
  return output(e)->length;
}

static void patch(Emit *e, uint32_t instruction, uint32_t operand, uint32_t target) {
  output(e)->code[instruction].args[operand] = target;
}

static uint32_t jump(Emit *e) {
  return EMIT(e, JUMP, 0);
}

static void move(Emit *e, uint32_t target, uint32_t value) {
  EMIT(e, MOVE, target, value);
}

static uint32_t number(Emit *e, double value) {
  uint64_t bits;
  memcpy(&bits, &value, 8);
  return TEMP(e, NUMBER, (uint32_t)bits, (uint32_t)(bits >> 32));
}

static uint32_t undefined_value(Emit *e) {
  return TEMP(e, UNDEFINED);
}

static uint32_t string_index(Emit *e, const char *text, size_t length) {
  uint16_t *units = resize_array(NULL, length, sizeof *units);
  for (size_t i = 0; i < length; i++) {
    units[i] = (unsigned char)text[i];
  }
  uint32_t index = frontend_units(e->frontend, units, length);
  free(units);
  return index;
}

/* A NUL ends the C string even if the literal contains trailing bytes. */
static int ascii_literal(const char *text, size_t size, size_t *length) {
  size_t n = 0;
  while (n < size && text[n]) {
    if ((unsigned char)text[n] >= 128) {
      return 0;
    }
    n++;
  }
  *length = n;
  return 1;
}

/* Named static artwork and keys can use the same ZX string as a literal.
 * A const pointer can still point into mutable storage. Only fold the array
 * itself, with nonvolatile elements and a terminator inside its extent. */
static const char *constant_ascii(CExpr *arg, size_t *length) {
  CExpr *literal = arg;
  size_t capacity = SIZE_MAX;
  if (arg->kind == CX_NAME) {
    CVar *var = (CVar *)arg->cast;
    CType *type = var->type;
    if (var->storage != 1 || !var->init || type->kind != C_ARRAY ||
        type->base->qualifiers != C_QUAL_CONST) {
      return NULL;
    }
    literal = c99_string_initializer(type, var->init);
    capacity = type->count;
  }
  if (!literal || literal->kind != CX_STRING || c99_width(literal->type->base) != 1 ||
      !ascii_literal(literal->text, literal->length, length) || *length >= capacity) {
    return NULL;
  }
  return literal->text;
}

static uint32_t name_index(Emit *e, const char *text) {
  return string_index(e, text, strlen(text));
}

/* Keep C bytes distinct from UTF-8 decoding, including embedded zeroes. */
static uint32_t byte_string(Emit *e, const char *bytes, size_t length, size_t padding) {
  size_t count = length + padding;
  uint16_t *units = resize_array(NULL, count, sizeof *units);
  for (size_t i = 0; i < length; i++) {
    units[i] = (unsigned char)bytes[i];
  }
  for (size_t i = length; i < count; i++) {
    units[i] = 0;
  }
  uint32_t index = frontend_units(e->frontend, units, count);
  free(units);
  return TEMP(e, STRING, index);
}

/* Forward declarations for lowering helpers referenced before definition. */
static uint32_t truth_of(Emit *e, uint32_t v, CType *type);
static uint32_t branch_select(Emit *e, uint32_t condition);
static uint32_t null_pointer(Emit *e);
static uint32_t function_value(Emit *e, CVar *var);
static void init_aggregate(Emit *e, uint32_t base, CType *type, CExpr *init);

/* Blocks and labels, mirroring the Lua lowering. */

static int enter_block(Emit *e) {
  if (e->blocks == e->block_capacity) {
    e->block_capacity = e->block_capacity ? e->block_capacity * 2 : 16;
    e->parents =
        resize_array(e->parents, (size_t)e->block_capacity, sizeof *e->parents);
  }
  int previous = e->block;
  e->parents[e->blocks] = previous;
  e->block = e->blocks++;
  return previous;
}

static int block_visible(Emit *e, int label_block, int from) {
  for (int block = from; block >= 0; block = e->parents[block]) {
    if (block == label_block) {
      return 1;
    }
  }
  return 0;
}

static void resolve_gotos(Emit *e) {
  for (CLabelNode *g = e->gotos; g; g = g->next) {
    CLabelNode *target = NULL;
    for (CLabelNode *l = e->labels; l; l = l->next) {
      if (!strcmp(l->name, g->name) && block_visible(e, l->block, g->block)) {
        target = l;
        break;
      }
    }
    if (!target) {
      c99_error(e->m->c, 0, e->m->module->path, "no visible label '%s' for goto",
                g->name);
    }
    patch(e, g->at, 0, target->at);
  }
}

/* Canonical integer normalization on tagged doubles. */

static uint32_t const32(Emit *e, double value) {
  return number(e, value);
}

/* signed 32-bit canonical form via the bitwise-and truncation rule. */
static uint32_t norm_i32(Emit *e, uint32_t v) {
  return TEMP(e, BINARY, BIN_BAND, v, const32(e, 4294967295.0));
}

/* Logical right shift by zero exposes the unsigned 32-bit word. */
static uint32_t norm_u32(Emit *e, uint32_t v) {
  return TEMP(e, BINARY, BIN_LSHR, v, const32(e, 0.0));
}

/* IMUL returns the signed low word. Its bits also give the cross terms
 * of a wide product, since the high word is reduced modulo 2^32. */
static uint32_t mul_i32(Emit *e, uint32_t a, uint32_t b) {
  uint32_t imul = TEMP(e, BUILTIN, ZX_BUILTIN_IMUL);
  return TEMP(e, CALL, imul, a, b);
}

/* Zero-extends or sign-extends a canonical value to a narrower width. */
static uint32_t narrow(Emit *e, uint32_t v, CType *to) {
  size_t width = c99_width(to);
  if (width >= 4) {
    return to->is_unsigned ? norm_u32(e, v) : norm_i32(e, v);
  }
  double bits = width == 1 ? 256.0 : 65536.0;
  double half = bits * 0.5;
  uint32_t masked = TEMP(e, BINARY, BIN_BAND, v, const32(e, bits - 1.0));
  if (to->is_unsigned) {
    return masked;
  }
  uint32_t flipped = TEMP(e, BINARY, BIN_BXOR, masked, const32(e, half));
  return TEMP(e, BINARY, BIN_SUB, flipped, const32(e, half));
}

static uint32_t float_round(Emit *e, uint32_t v) {
  uint32_t fround = TEMP(e, BUILTIN, ZX_BUILTIN_FROUND);
  return TEMP(e, CALL, fround, v);
}

/* Wide values carry two unsigned words. Integer operations use only exact
 * word-sized arithmetic and write an immutable pair back to the ZX register. */
typedef struct {
  uint32_t lo, hi;
} Wide;

static uint32_t wide_value(Emit *e, Wide words) {
  uint32_t lo = name_index(e, "lo");
  uint32_t hi = name_index(e, "hi");
  uint32_t reg =
      temporary(e, ZX_OP_OBJECT, (uint32_t[]){lo, words.lo, hi, words.hi}, 4);
  /* A temporary pair is immutable. Keep its defining instruction so word reads
   * can use the original scalars. A call or return still takes the ABI object. */
  if (e->fn) {
    if (reg >= e->wide_capacity) {
      size_t size = 2 * ((size_t)reg + 1);
      e->wide_defs = resize_array(e->wide_defs, size, sizeof *e->wide_defs);
      memset(e->wide_defs + e->wide_capacity, 0,
             (size - e->wide_capacity) * sizeof *e->wide_defs);
      e->wide_capacity = size;
    }
    e->wide_defs[reg] = here(e);
  }
  return reg;
}

static const uint32_t *wide_definition(Emit *e, uint32_t value) {
  uint32_t end = value < e->wide_capacity ? e->wide_defs[value] : 0;
  return end ? output(e)->code[end - 1].args : NULL;
}

static uint32_t wide_low(Emit *e, uint32_t value) {
  const uint32_t *pair = wide_definition(e, value);
  if (pair) {
    return pair[2];
  }
  uint32_t key = TEMP(e, STRING, name_index(e, "lo"));
  return TEMP(e, GET, value, key);
}

static Wide wide_words(Emit *e, uint32_t value) {
  const uint32_t *pair = wide_definition(e, value);
  if (pair) {
    return (Wide){pair[2], pair[4]};
  }
  uint32_t lo = wide_low(e, value);
  uint32_t key = TEMP(e, STRING, name_index(e, "hi"));
  return (Wide){lo, TEMP(e, GET, value, key)};
}

static uint32_t integer_literal(Emit *e, uint64_t bits, CType *type) {
  uint32_t lo = (uint32_t)bits;
  if (c99_is_wide_integer(type)) {
    return wide_value(e, (Wide){const32(e, lo), const32(e, (uint32_t)(bits >> 32))});
  }
  return const32(e, type->is_unsigned ? (double)lo : (double)(int32_t)lo);
}

static Wide wide_add(Emit *e, Wide a, Wide b) {
  uint32_t sum = TEMP(e, BINARY, BIN_ADD, a.lo, b.lo);
  uint32_t lo = norm_u32(e, sum);
  uint32_t carry = branch_select(e, TEMP(e, BINARY, BIN_LT, lo, a.lo));
  uint32_t hi = TEMP(e, BINARY, BIN_ADD, a.hi, b.hi);
  return (Wide){lo, norm_u32(e, TEMP(e, BINARY, BIN_ADD, hi, carry))};
}

static Wide wide_subtract(Emit *e, Wide a, Wide b) {
  uint32_t lo = norm_u32(e, TEMP(e, BINARY, BIN_SUB, a.lo, b.lo));
  uint32_t borrow = branch_select(e, TEMP(e, BINARY, BIN_LT, a.lo, b.lo));
  uint32_t hi = TEMP(e, BINARY, BIN_SUB, a.hi, b.hi);
  return (Wide){lo, norm_u32(e, TEMP(e, BINARY, BIN_SUB, hi, borrow))};
}

static Wide wide_negate(Emit *e, Wide words) {
  uint32_t zero = const32(e, 0.0);
  return wide_subtract(e, (Wide){zero, zero}, words);
}

static void wide_move(Emit *e, Wide dst, Wide src) {
  move(e, dst.lo, src.lo);
  move(e, dst.hi, src.hi);
}

static Wide wide_negate_if(Emit *e, Wide words, uint32_t negative) {
  Wide result = {fresh(e), fresh(e)};
  wide_move(e, result, words);
  uint32_t skip = EMIT(e, BRANCH, negative, 0);
  wide_move(e, result, wide_negate(e, words));
  patch(e, skip, 1, here(e));
  return result;
}

static Wide wide_bitwise(Emit *e, unsigned op, Wide a, Wide b) {
  return (Wide){norm_u32(e, TEMP(e, BINARY, op, a.lo, b.lo)),
                norm_u32(e, TEMP(e, BINARY, op, a.hi, b.hi))};
}

static Wide wide_multiply(Emit *e, Wide a, Wide b) {
  uint32_t bits = const32(e, 16.0);
  uint32_t mask = const32(e, 65535.0);
  uint32_t a0 = TEMP(e, BINARY, BIN_BAND, a.lo, mask);
  uint32_t b0 = TEMP(e, BINARY, BIN_BAND, b.lo, mask);
  uint32_t a1 = TEMP(e, BINARY, BIN_LSHR, a.lo, bits);
  uint32_t b1 = TEMP(e, BINARY, BIN_LSHR, b.lo, bits);
  uint32_t bottom = TEMP(e, BINARY, BIN_MUL, a0, b0);
  uint32_t middle = TEMP(e, BINARY, BIN_ADD, TEMP(e, BINARY, BIN_MUL, a0, b1),
                         TEMP(e, BINARY, BIN_MUL, a1, b0));
  middle = TEMP(e, BINARY, BIN_ADD, middle, TEMP(e, BINARY, BIN_LSHR, bottom, bits));
  uint32_t lo =
      norm_u32(e, TEMP(e, BINARY, BIN_BOR, TEMP(e, BINARY, BIN_BAND, bottom, mask),
                       TEMP(e, BINARY, BIN_SHL, middle, bits)));
  /* The sum of the middle partial products can exceed a word. A power-of-two
   * division exposes its carry without truncating the sum before the shift. */
  uint32_t carry = norm_i32(e, TEMP(e, BINARY, BIN_DIV, middle, const32(e, 65536.0)));
  uint32_t hi = TEMP(e, BINARY, BIN_ADD, TEMP(e, BINARY, BIN_MUL, a1, b1), carry);
  hi = TEMP(e, BINARY, BIN_ADD, hi, mul_i32(e, a.hi, b.lo));
  hi = TEMP(e, BINARY, BIN_ADD, hi, mul_i32(e, a.lo, b.hi));
  return (Wide){lo, norm_u32(e, hi)};
}

static uint32_t wide_compare(Emit *e, Wide a, Wide b, unsigned op, int is_signed) {
  uint32_t result = fresh(e);
  uint32_t equal = TEMP(e, BINARY, BIN_EQ, a.hi, b.hi);
  uint32_t high_differs = EMIT(e, BRANCH, equal, 0);
  move(e, result, TEMP(e, BINARY, op, a.lo, b.lo));
  uint32_t done = jump(e);
  patch(e, high_differs, 1, here(e));
  uint32_t ah = is_signed ? norm_i32(e, a.hi) : a.hi;
  uint32_t bh = is_signed ? norm_i32(e, b.hi) : b.hi;
  move(e, result, TEMP(e, BINARY, op, ah, bh));
  patch(e, done, 0, here(e));
  return result;
}

static Wide wide_shift(Emit *e, Wide a, uint32_t count, int left, int is_signed) {
  Wide result = {fresh(e), fresh(e)};
  wide_move(e, result, a);
  uint32_t zero = const32(e, 0.0);
  uint32_t word = const32(e, 32.0);
  unsigned right = is_signed ? BIN_ASHR : BIN_LSHR;
  uint32_t nonzero = TEMP(e, BINARY, BIN_NE, count, zero);
  uint32_t no_shift = EMIT(e, BRANCH, nonzero, 0);
  uint32_t small = TEMP(e, BINARY, BIN_LT, count, word);
  uint32_t large_shift = EMIT(e, BRANCH, small, 0);
  uint32_t other = TEMP(e, BINARY, BIN_SUB, word, count);
  if (left) {
    uint32_t cross = TEMP(e, BINARY, BIN_LSHR, a.lo, other);
    uint32_t hi =
        TEMP(e, BINARY, BIN_BOR, TEMP(e, BINARY, BIN_SHL, a.hi, count), cross);
    wide_move(
        e, result,
        (Wide){norm_u32(e, TEMP(e, BINARY, BIN_SHL, a.lo, count)), norm_u32(e, hi)});
  } else {
    uint32_t cross = TEMP(e, BINARY, BIN_SHL, a.hi, other);
    uint32_t lo =
        TEMP(e, BINARY, BIN_BOR, TEMP(e, BINARY, BIN_LSHR, a.lo, count), cross);
    wide_move(
        e, result,
        (Wide){norm_u32(e, lo), norm_u32(e, TEMP(e, BINARY, right, a.hi, count))});
  }
  uint32_t done = jump(e);
  patch(e, large_shift, 1, here(e));
  uint32_t remaining = TEMP(e, BINARY, BIN_SUB, count, word);
  if (left) {
    wide_move(e, result,
              (Wide){zero, norm_u32(e, TEMP(e, BINARY, BIN_SHL, a.lo, remaining))});
  } else {
    uint32_t hi = is_signed
                      ? norm_u32(e, TEMP(e, BINARY, BIN_ASHR, a.hi, const32(e, 31.0)))
                      : zero;
    wide_move(e, result,
              (Wide){norm_u32(e, TEMP(e, BINARY, right, a.hi, remaining)), hi});
  }
  patch(e, done, 0, here(e));
  patch(e, no_shift, 1, here(e));
  return result;
}

static Wide wide_from_number(Emit *e, uint32_t v, CType *from) {
  uint32_t zero = const32(e, 0.0);
  if (c99_is_integer(from)) {
    uint32_t hi = from->is_unsigned
                      ? zero
                      : norm_u32(e, TEMP(e, BINARY, BIN_ASHR, v, const32(e, 31.0)));
    return (Wide){norm_u32(e, v), hi};
  }
  /* Split the magnitude at the word boundary and truncate the low word.
   * Negating the resulting integer rounds a negative input toward zero too. */
  uint32_t negative = TEMP(e, BINARY, BIN_LT, v, zero);
  uint32_t positive = fresh(e);
  move(e, positive, v);
  uint32_t skip = EMIT(e, BRANCH, negative, 0);
  move(e, positive, TEMP(e, UNARY, UNARY_NEG, v));
  patch(e, skip, 1, here(e));
  uint32_t base = const32(e, 4294967296.0);
  uint32_t low = TEMP(e, BINARY, BIN_MOD, positive, base);
  uint32_t high =
      TEMP(e, BINARY, BIN_DIV, TEMP(e, BINARY, BIN_SUB, positive, low), base);
  return wide_negate_if(e, (Wide){norm_u32(e, low), norm_u32(e, high)}, negative);
}

static uint32_t wide_to_double(Emit *e, Wide words, int is_unsigned) {
  uint32_t high = is_unsigned ? words.hi : norm_i32(e, words.hi);
  uint32_t scaled = TEMP(e, BINARY, BIN_MUL, high, const32(e, 4294967296.0));
  return TEMP(e, BINARY, BIN_ADD, scaled, words.lo);
}

static uint32_t wide_to_float(Emit *e, Wide words, int is_unsigned) {
  uint32_t negative = 0;
  if (!is_unsigned) {
    negative = TEMP(e, BINARY, BIN_LSHR, words.hi, const32(e, 31.0));
    words = wide_negate_if(e, words, negative);
  }
  /* Preserve a sticky bit when more than 53 bits are needed. Rounding the
   * exact intermediate to binary32 then avoids double rounding at ties. */
  uint32_t low = fresh(e);
  move(e, low, words.lo);
  uint32_t large = TEMP(e, BINARY, BIN_GE, words.hi, const32(e, 2097152.0));
  uint32_t small = EMIT(e, BRANCH, large, 0);
  uint32_t tail = TEMP(e, BINARY, BIN_BAND, words.lo, const32(e, 2047.0));
  uint32_t has_tail = TEMP(e, BINARY, BIN_NE, tail, const32(e, 0.0));
  uint32_t exact = EMIT(e, BRANCH, has_tail, 0);
  uint32_t cleared = TEMP(e, BINARY, BIN_BAND, words.lo, const32(e, 4294965248.0));
  move(e, low, norm_u32(e, TEMP(e, BINARY, BIN_BOR, cleared, const32(e, 2048.0))));
  patch(e, exact, 1, here(e));
  patch(e, small, 1, here(e));
  uint32_t result = float_round(e, wide_to_double(e, (Wide){low, words.hi}, 1));
  if (!is_unsigned) {
    uint32_t skip = EMIT(e, BRANCH, negative, 0);
    move(e, result, TEMP(e, UNARY, UNARY_NEG, result));
    patch(e, skip, 1, here(e));
  }
  return result;
}

static uint32_t make_object(Emit *e, uint32_t block, uint32_t offset) {
  uint32_t key_b = name_index(e, "b");
  uint32_t key_o = name_index(e, "o");
  return temporary(e, ZX_OP_OBJECT, (uint32_t[]){key_b, block, key_o, offset}, 4);
}

static uint32_t pointer_block(Emit *e, uint32_t pointer) {
  uint32_t key = TEMP(e, STRING, name_index(e, "b"));
  return TEMP(e, GET, pointer, key);
}

static uint32_t pointer_offset(Emit *e, uint32_t pointer) {
  uint32_t key = TEMP(e, STRING, name_index(e, "o"));
  return TEMP(e, GET, pointer, key);
}

/* Shared static block register for the current function context. */
static uint32_t static_block(Emit *e) {
  return TEMP(e, GLOBAL_GET, (uint32_t)e->m->module->index, SLOT_STATIC_BLOCK);
}

/* An earlier initializer can refer to another unit. The target publishes its
 * block before filling it, so mutually referential address constants work. */
static uint32_t ensure_static_block(Emit *e, C99 *unit) {
  uint32_t block =
      TEMP(e, GLOBAL_GET, (uint32_t)unit->module->index, SLOT_STATIC_BLOCK);
  uint32_t missing = TEMP(e, UNARY, UNARY_NOT, block);
  uint32_t present = EMIT(e, BRANCH, missing, 0);
  uint32_t init = TEMP(e, CLOSURE, unit->function_base + unit->function_count);
  move(e, block, TEMP(e, CALL, init));
  patch(e, present, 1, here(e));
  return block;
}

/* Byte-addressed memory access on slot arrays. */

static uint32_t slot_of(Emit *e, uint32_t offset) {
  return TEMP(e, BINARY, BIN_LSHR, offset, const32(e, 2.0));
}

static uint32_t lane_of(Emit *e, uint32_t offset) {
  return TEMP(e, BINARY, BIN_BAND, offset, const32(e, 3.0));
}

static uint32_t block_data(Emit *e, uint32_t block) {
  return TEMP(e, GET, block, const32(e, 0.0));
}

static uint32_t array_get(Emit *e, uint32_t block, uint32_t slot) {
  return TEMP(e, GET, block_data(e, block), slot);
}

static void array_set(Emit *e, uint32_t block, uint32_t slot, uint32_t value) {
  EMIT(e, SET, block_data(e, block), slot, value);
}

/* Reads one integer slot and applies the declared type's width and sign. */
static uint32_t load_integer(Emit *e, uint32_t block, uint32_t offset, CType *type) {
  size_t width = c99_width(type);
  uint32_t slot = slot_of(e, offset);
  uint32_t raw = array_get(e, block, slot);
  if (width == 8) {
    uint32_t next = TEMP(e, BINARY, BIN_ADD, slot, const32(e, 1.0));
    uint32_t high = array_get(e, block, next);
    return wide_value(e, (Wide){norm_u32(e, raw), norm_u32(e, high)});
  }
  if (width == 4) {
    return type->is_unsigned ? norm_u32(e, raw) : norm_i32(e, raw);
  }
  uint32_t lane = lane_of(e, offset);
  uint32_t shift = TEMP(e, BINARY, BIN_MUL, lane, const32(e, 8.0));
  uint32_t moved = TEMP(e, BINARY, BIN_LSHR, raw, shift);
  return narrow(e, moved, type);
}

/* Stores an integer canonical value; sub-int widths patch their byte lanes
 * with a read-modify-write. */
static void store_integer(Emit *e, uint32_t block, uint32_t offset, uint32_t v,
                          CType *type) {
  size_t width = c99_width(type);
  uint32_t slot = slot_of(e, offset);
  if (width == 8) {
    Wide words = wide_words(e, v);
    array_set(e, block, slot, words.lo);
    uint32_t next = TEMP(e, BINARY, BIN_ADD, slot, const32(e, 1.0));
    array_set(e, block, next, words.hi);
    return;
  }
  if (width == 4) {
    array_set(e, block, slot, norm_u32(e, v));
    return;
  }
  uint32_t lane = lane_of(e, offset);
  uint32_t shift = TEMP(e, BINARY, BIN_MUL, lane, const32(e, 8.0));
  double bits = width == 1 ? 255.0 : 65535.0;
  uint32_t value_bits = TEMP(e, BINARY, BIN_BAND, v, const32(e, bits));
  uint32_t shifted = TEMP(e, BINARY, BIN_SHL, value_bits, shift);
  uint32_t mask = TEMP(e, BINARY, BIN_SHL, const32(e, bits), shift);
  uint32_t raw = array_get(e, block, slot);
  uint32_t cleared =
      TEMP(e, BINARY, BIN_BAND, raw, TEMP(e, UNARY, UNARY_COMPLEMENT, mask));
  uint32_t updated = TEMP(e, BINARY, BIN_BOR, cleared, shifted);
  array_set(e, block, slot, norm_u32(e, updated));
}

/* Static layout: one shared block holding initialized statics and string
 * literals with C alignment. */

static CStatic *static_intern_string(CModule *m, CExpr *literal) {
  const char *text = literal->text;
  size_t length = literal->length, align = c99_width(literal->type->base);
  for (CStatic *s = m->statics; s; s = s->next) {
    if (!s->var && s->unit == align && s->length == length &&
        !memcmp(s->text, text, length)) {
      return s;
    }
  }
  CStatic *s = source_alloc(&m->frontend->arena, sizeof *s);
  s->text = text;
  s->length = length;
  s->unit = align;
  s->offset = (m->static_bytes + align - 1) / align * align;
  m->static_bytes = s->offset + length + align; /* trailing NUL */
  if (m->statics_tail) {
    m->statics_tail->next = s;
  } else {
    m->statics = s;
  }
  m->statics_tail = s;
  return s;
}

static size_t static_place_var(C99 *c, size_t bytes, CVar *var) {
  CType *element = var->type;
  while (element->kind == C_ARRAY) {
    element = element->base;
  }
  if (element->kind == C_RECORD && !element->record->complete) {
    c99_error(c, var->line, var->file, "object '%s' has incomplete type", var->name);
  }
  size_t size = c99_sizeof(c, var->type);
  size_t align = c99_align(var->type);
  size_t offset = (bytes + align - 1) / align * align;
  if (offset > INT_MAX || size > INT_MAX - offset) {
    c99_error(c, var->line, var->file,
              "static storage exceeds the portable address range");
  }
  var->slot = (int)offset;
  return offset + size;
}

static void static_register_var(CModule *m, CVar *var, CExpr *init) {
  for (CStatic *s = m->statics; s; s = s->next) {
    if (s->var == var) {
      s->init = init;
      return;
    }
  }
  if (var->slot < 0) {
    m->static_bytes = static_place_var(m->c, m->static_bytes, var);
  }
  CStatic *s = source_alloc(&m->frontend->arena, sizeof *s);
  s->var = var;
  s->init = init;
  s->offset = (size_t)var->slot;
  if (m->statics_tail) {
    m->statics_tail->next = s;
  } else {
    m->statics = s;
  }
  m->statics_tail = s;
}

/* Keep AST and linker lifetimes separate from the temporary emitter. */
static void use_static(Emit *e, StaticInit *range) {
  CModule *m = e->m;
  StaticUse **head =
      m->initializing ? &m->initializing->references : &m->module->static_uses;
  StaticUse *use = source_alloc(&m->frontend->arena, sizeof *use);
  *use = (StaticUse){e->index, range, *head};
  *head = use;
}

static void begin_static(Emit *e, StaticInit *range) {
  range->module = e->module->index;
  range->first = here(e);
  range->next = e->module->initializers;
  e->module->initializers = range;
  e->m->initializing = range;
}

static void end_static(Emit *e) {
  if (e->m->initializing) {
    e->m->initializing->end = here(e);
    e->m->initializing = NULL;
  }
}

/* Keep extensions with potential effects and externally visible objects. */
static int literal_initializer(CExpr *expr) {
  if (expr->kind != CX_INITIALIZER) {
    return expr->kind == CX_INT || expr->kind == CX_FLOAT || expr->kind == CX_STRING;
  }
  for (CExpr *item = expr->args; item; item = item->next) {
    if (!literal_initializer(item)) {
      return 0;
    }
  }
  return 1;
}

enum { WIDE_PARAMS = 4, WIDE_NODES = 64, WIDE_GROWTH = 512 };

static unsigned wide_call_cost(CFn *fn, CExpr *args);
static int small_wide_result(CExpr *expr, CFn *fn, unsigned *budget);

/* Only direct callers in this unit can agree on a private word convention.
 * Keep short scalar signatures, with no addressable or variadic parameters.
 * The prescan cancels this for every function also used as a value. */
static CWideCall private_wide_call(CFn *fn) {
  if (!fn->is_static || fn->type->variadic || fn->type->param_count > WIDE_PARAMS) {
    return (CWideCall){0};
  }
  unsigned wide = 0, count = 0;
  for (CVar *v = fn->params; v; v = v->next) {
    if (v->address_taken || !c99_is_integer(v->type) ||
        (v->type->qualifiers & C_QUAL_VOLATILE)) {
      return (CWideCall){0};
    }
    ++count;
    if (c99_is_wide_integer(v->type)) {
      ++wide;
    }
  }
  if (count != fn->type->param_count) {
    return (CWideCall){0};
  }
  /* A single return guarantees a write on every exit. Keep recursive and
   * complex expressions on the ordinary result convention. */
  CStmt *ret = fn->body && fn->body->kind == CS_BLOCK ? fn->body->list : NULL;
  unsigned left = WIDE_NODES;
  int result = c99_is_wide_integer(fn->type->base) && ret && ret->kind == CS_RETURN &&
               ret->expr && !ret->next && small_wide_result(ret->expr, fn, &left);
  return (CWideCall){.args = wide, .result = result};
}

/* Pre-scan literals and the total cost of expanding small helpers. Decide for
 * the entire caller so a large function cannot grow on just its first sites. */
static void prescan_expr(CModule *m, CExpr *e);

static void prescan_stmt(CModule *m, CStmt *s) {
  if (!s) {
    return;
  }
  switch (s->kind) {
  case CS_BLOCK:
    for (CStmt *n = s->list; n; n = n->next) {
      prescan_stmt(m, n);
    }
    break;
  case CS_DECL: {
    for (CStmt *n = s->list; n; n = n->next) {
      CVar *var = (CVar *)n->expr;
      if (var && var->storage == 1 && var->type->kind != C_FUNCTION) {
        static_register_var(m, var, var->init);
      }
      if (var) {
        prescan_expr(m, var->init);
      }
    }
    break;
  }
  case CS_EXPR:
  case CS_RETURN:
    prescan_expr(m, s->expr);
    break;
  case CS_IF:
  case CS_WHILE:
  case CS_DO:
  case CS_SWITCH:
    prescan_expr(m, s->expr);
    prescan_stmt(m, s->body);
    prescan_stmt(m, s->else_body);
    break;
  case CS_FOR:
    if (s->list) {
      prescan_stmt(m, s->list);
    }
    prescan_expr(m, s->expr);
    if (s->else_body) {
      prescan_expr(m, s->else_body->expr);
    }
    prescan_stmt(m, s->body);
    break;
  case CS_LABEL:
  case CS_CASE:
  case CS_DEFAULT:
    prescan_stmt(m, s->body);
    break;
  default:
    break;
  }
}

static void prescan_expr(CModule *m, CExpr *e) {
  if (!e) {
    return;
  }
  if (e->kind == CX_CALL && e->a && e->a->kind == CX_NAME) {
    CVar *var = (CVar *)e->a->cast;
    if (m->scanning && m->scanning->wide_cost <= WIDE_GROWTH) {
      unsigned cost = wide_call_cost(var->function, e->args);
      m->scanning->wide_cost += cost;
      if (!cost && var->function && var->function->defined &&
          m->wide[var->function->slot].result) {
        m->wide[m->scanning->slot].receives = 1;
      }
    }
    /* The name is the direct callee. Its arguments can still take addresses. */
    for (CExpr *arg = e->args; arg; arg = arg->next) {
      prescan_expr(m, arg);
    }
    return;
  }
  if (e->kind == CX_NAME) {
    CVar *var = (CVar *)e->cast;
    if (var->function && var->function->defined) {
      m->wide[var->function->slot].args = 0;
      m->wide[var->function->slot].result = 0;
    }
    return;
  }
  switch (e->kind) {
  case CX_STRING:
    static_intern_string(m, e);
    return;
  case CX_INT:
  case CX_FLOAT:
  case CX_SIZEOF_TYPE:
  case CX_ALIGNOF_TYPE:
    return;
  case CX_COMPOUND:
    prescan_expr(m, e->b);
    return;
  case CX_INITIALIZER:
    for (CExpr *item = e->args; item; item = item->next) {
      prescan_expr(m, item);
    }
    return;
  case CX_DESIGNATED:
    prescan_expr(m, e->c);
    return;
  case CX_MEMBER:
    prescan_expr(m, e->a);
    return;
  default:
    prescan_expr(m, e->a);
    prescan_expr(m, e->b);
    prescan_expr(m, e->c);
    for (CExpr *arg = e->args; arg; arg = arg->next) {
      prescan_expr(m, arg);
    }
    return;
  }
}

static uint32_t expression(Emit *e, CExpr *expr);
static void statement(Emit *e, CStmt *stmt);

static uint32_t helper_call(Emit *e, int helper, uint32_t *args, size_t count) {
  uint32_t closure = TEMP(e, GLOBAL_GET, (uint32_t)e->m->module->index,
                          SLOT_HELPERS + (uint32_t)helper);
  CWords all = {0};
  uint32_t result = fresh(e);
  words_push(&all, result);
  words_push(&all, closure);
  for (size_t i = 0; i < count; i++) {
    words_push(&all, args[i]);
  }
  uint32_t at = emit_words(e, ZX_OP_CALL, all.data, all.count);
  (void)at;
  words_free(&all);
  return result;
}

static uint32_t new_block(Emit *e, size_t slots) {
  uint32_t count = number(e, (double)slots);
  return helper_call(e, HELPER_BLOCK_NEW, &count, 1);
}

static int integer_storage(CType *type) {
  while (type->kind == C_ARRAY) {
    type = type->base;
  }
  if (type->kind != C_RECORD) {
    return c99_is_integer(type);
  }
  for (CMember *m = type->record->members; m; m = m->next) {
    if (!integer_storage(m->type)) {
      return 0;
    }
  }
  return 1;
}

/* Initializers that always run must be able to store every value. For
 * zero-filled objects and removable literal initializers, the linker keeps
 * tagged slots only if a live address needs them. Both representations use
 * the same offsets and only one constructor survives linking. */
static void new_static_block(Emit *e, uint32_t block) {
  CModule *mod = e->m;
  size_t slots = (mod->static_bytes + 3) / 4;
  StaticInit *tagged = NULL;
  for (CStatic *s = mod->statics; s; s = s->next) {
    if (!s->var || integer_storage(s->var->type)) {
      continue;
    }
    if (s->init && (s->var->storage != 1 || !literal_initializer(s->init))) {
      move(e, block, new_block(e, slots));
      return;
    }
    tagged = mod->module->tagged_block;
  }
  if (tagged) {
    uint32_t watermark = e->registers;
    begin_static(e, tagged);
    move(e, block, new_block(e, slots));
    end_static(e);
    e->registers = watermark;
  }
  uint32_t create = TEMP(e, BUILTIN, ZX_BUILTIN_NUMERIC_ARRAY);
  uint32_t kind = number(e, ZX_TA_U32);
  uint32_t operation = number(e, ZX_TA_NEW);
  uint32_t length = number(e, (double)slots);
  uint32_t words = TEMP(e, CALL, create, kind, operation, length);
  move(e, block, TEMP(e, ARRAY, words));
  if (tagged) {
    tagged->packed_end = here(e);
  }
}

static void block_copy(Emit *e, uint32_t dst, uint32_t src, size_t bytes) {
  uint32_t args[3] = {dst, src, number(e, (double)bytes)};
  helper_call(e, HELPER_MEMCPY, args, 3);
}

/* A copied block must retain tagged storage even when the source was an
 * integer-only static table backed by a typed array. */
static uint32_t tagged_slice(Emit *e, uint32_t data, uint32_t first, uint32_t end) {
  uint32_t copy = fresh(e);
  EMIT(e, METHOD, copy, data, name_index(e, "slice"), first, end);
  uint32_t is_array = TEMP(e, BUILTIN, 20);
  uint32_t regular = TEMP(e, CALL, is_array, copy);
  uint32_t typed = EMIT(e, BRANCH, TEMP(e, UNARY, UNARY_NOT, regular), 0);
  uint32_t from = TEMP(e, BUILTIN, ZX_BUILTIN_ARRAY_FROM);
  move(e, copy, TEMP(e, CALL, from, copy));
  patch(e, typed, 1, here(e));
  return copy;
}

/* Fresh block copy of an aggregate value; struct arguments and returns pass
 * through one of these so callee mutation cannot reach the caller. */
static uint32_t aggregate_copy(Emit *e, uint32_t src, CType *type) {
  size_t bytes = c99_sizeof(e->m->c, type);
  if (c99_align(type) >= 4 && bytes % 4 == 0) {
    uint32_t first = slot_of(e, pointer_offset(e, src));
    uint32_t end = TEMP(e, BINARY, BIN_ADD, first, const32(e, (double)(bytes / 4)));
    uint32_t copy = tagged_slice(e, block_data(e, pointer_block(e, src)), first, end);
    return make_object(e, TEMP(e, ARRAY, copy), const32(e, 0.0));
  }
  size_t slots = (bytes + 3) / 4;
  uint32_t dst = new_block(e, slots);
  uint32_t object = make_object(e, dst, const32(e, 0.0));
  block_copy(e, object, src, bytes);
  return object;
}

/* Small, naturally aligned records copy canonical slots directly. Preserve
 * every tag and load the source before storing, including self-assignment. */
static void record_copy(Emit *e, uint32_t dst, uint32_t src, CType *type) {
  size_t bytes = c99_sizeof(e->m->c, type);
  /* A four-byte record can land on a word boundary even when its type
   * requires less alignment. Check both addresses before copying a slot. */
  if (bytes == 4 && c99_align(type) < 4) {
    uint32_t source = pointer_offset(e, src);
    uint32_t target = pointer_offset(e, dst);
    uint32_t low = lane_of(e, TEMP(e, BINARY, BIN_BOR, source, target));
    uint32_t aligned = EMIT(e, BRANCH, low, 0);
    block_copy(e, dst, src, bytes);
    uint32_t done = jump(e);
    patch(e, aligned, 1, here(e));
    uint32_t value = array_get(e, pointer_block(e, src), slot_of(e, source));
    array_set(e, pointer_block(e, dst), slot_of(e, target), value);
    patch(e, done, 0, here(e));
    return;
  }

  enum { INLINE_SLOTS = 16 };

  if (c99_align(type) < 4 || bytes % 4 || bytes / 4 > INLINE_SLOTS) {
    block_copy(e, dst, src, bytes);
    return;
  }
  uint32_t from = block_data(e, pointer_block(e, src));
  uint32_t to = block_data(e, pointer_block(e, dst));
  uint32_t first = slot_of(e, pointer_offset(e, src));
  uint32_t target = slot_of(e, pointer_offset(e, dst));
  uint32_t values[INLINE_SLOTS];
  for (size_t i = 0; i < bytes / 4; i++) {
    uint32_t index = i ? TEMP(e, BINARY, BIN_ADD, first, const32(e, (double)i)) : first;
    values[i] = TEMP(e, GET, from, index);
  }
  for (size_t i = 0; i < bytes / 4; i++) {
    uint32_t index =
        i ? TEMP(e, BINARY, BIN_ADD, target, const32(e, (double)i)) : target;
    EMIT(e, SET, to, index, values[i]);
  }
}

/* Keep an lvalue's block and byte offset in separate registers until an
 * actual pointer value is needed. Accessing nested fields and array elements
 * then needs no temporary ZX objects. The pointer ABI stays unchanged. */
typedef struct {
  uint32_t block, offset;
} CAddress;

static CAddress unpack_address(Emit *e, uint32_t pointer) {
  uint32_t block = pointer_block(e, pointer);
  return (CAddress){block, pointer_offset(e, pointer)};
}

static uint32_t pack_address(Emit *e, CAddress addr) {
  return make_object(e, addr.block, addr.offset);
}

static CAddress lvalue_address(Emit *e, CExpr *expr);
static CAddress static_address(Emit *e, CVar *var);
static int function_pointer(CType *type);

static uint32_t address_of(Emit *e, CExpr *expr) {
  switch (expr->kind) {
  case CX_NAME: {
    CVar *var = (CVar *)expr->cast;
    if (var->type->kind == C_FUNCTION) {
      return function_value(e, var);
    }
    if (var->storage == 1 || (var->storage == 2 && var->is_global)) {
      return pack_address(e, static_address(e, var));
    }
    if (var->storage == 0) {
      return var->reg;
    }
    c99_error(e->m->c, expr->line, expr->file,
              "register class '%s' has no address in the portable target", var->name);
  }
  case CX_STRING: {
    CStatic *s = static_intern_string(e->m, expr);
    use_static(e, &s->range);
    uint32_t block = static_block(e);
    return make_object(e, block, number(e, (double)s->offset));
  }
  case CX_UNARY:
    if (expr->op != '*') {
      break;
    }
    return expression(e, expr->a);
  case CX_INDEX:
  case CX_MEMBER:
    return pack_address(e, lvalue_address(e, expr));
  case CX_COMPOUND: {
    size_t slots = (c99_sizeof(e->m->c, expr->cast) + 3) / 4;
    uint32_t block = new_block(e, slots);
    uint32_t object = make_object(e, block, const32(e, 0.0));
    init_aggregate(e, object, expr->cast, expr->b);
    return object;
  }
  default:
    break;
  }
  c99_error(e->m->c, expr->line, expr->file,
            "expression has no address in the portable target");
}

static CAddress read_pointer(Emit *e, CAddress addr) {
  uint32_t data = block_data(e, addr.block);
  uint32_t slot = slot_of(e, addr.offset);
  uint32_t block = TEMP(e, GET, data, slot);
  uint32_t next = TEMP(e, BINARY, BIN_ADD, slot, const32(e, 1.0));
  return (CAddress){block, TEMP(e, GET, data, next)};
}

/* Keep the allocation identity, never the backing array. A free through an
 * alias can detach block[0], so every dereference must still fetch it. */
static CAddress private_pointer(Emit *e, CVar *var) {
  uint32_t module = e->m->module->index;
  uint32_t block = TEMP(e, GLOBAL_GET, module, var->pointer_slot);
  return (CAddress){block, TEMP(e, GLOBAL_GET, module, var->pointer_slot + 1)};
}

/* Subscripts and -> can follow a pointer stored in another object. Array
 * decay changes the expression type, so consult the declared storage to
 * distinguish an inline array from a pointer that needs to be read. */
static CAddress pointer_address(Emit *e, CExpr *expr);

/* Both p[i] and *(p + i) can consume the offset directly. Scale before
 * applying an enclosing pointer cast, which may change the element size. */
static CAddress indexed_address(Emit *e, CExpr *pointer, CExpr *index, int subtract) {
  CAddress base = pointer_address(e, pointer);
  uint32_t delta = expression(e, index);
  if (c99_is_wide_integer(index->type)) {
    delta = wide_to_double(e, wide_words(e, delta), index->type->is_unsigned);
  }
  size_t stride = c99_sizeof(e->m->c, pointer->type->base);
  if (stride != 1) {
    delta = TEMP(e, BINARY, BIN_MUL, delta, number(e, (double)stride));
  }
  base.offset = TEMP(e, BINARY, subtract ? BIN_SUB : BIN_ADD, base.offset, delta);
  return base;
}

static CAddress pointer_address(Emit *e, CExpr *expr) {
  if (expr->kind == CX_CAST && expr->cast->kind == C_POINTER &&
      expr->a->type->kind == C_POINTER && !function_pointer(expr->cast) &&
      !function_pointer(expr->a->type)) {
    return pointer_address(e, expr->a);
  }
  if (expr->kind == CX_BINARY && expr->type->kind == C_POINTER &&
      (expr->op == '+' || expr->op == '-')) {
    if (expr->a->type->kind == C_POINTER) {
      return indexed_address(e, expr->a, expr->b, expr->op == '-');
    }
    return indexed_address(e, expr->b, expr->a, 0);
  }
  if (expr->kind == CX_NAME) {
    CVar *var = (CVar *)expr->cast;
    if (var->storage == 1 || (var->storage == 2 && var->is_global)) {
      if (var->type->kind == C_ARRAY) {
        return static_address(e, var);
      }
      if (var->type->kind == C_POINTER && !function_pointer(var->type)) {
        return var->pointer_slot ? private_pointer(e, var)
                                 : read_pointer(e, static_address(e, var));
      }
    }
  }
  if (expr->kind == CX_MEMBER || expr->kind == CX_INDEX) {
    CType *storage =
        expr->kind == CX_MEMBER ? ((CMember *)expr->b)->type : expr->a->type->base;
    CAddress addr = lvalue_address(e, expr);
    return storage->kind == C_ARRAY ? addr : read_pointer(e, addr);
  }
  return unpack_address(e, expression(e, expr));
}

static CAddress lvalue_address(Emit *e, CExpr *expr) {
  if (expr->kind == CX_INDEX) {
    return indexed_address(e, expr->a, expr->b, 0);
  }
  if (expr->kind == CX_UNARY && expr->op == '*') {
    return pointer_address(e, expr->a);
  }
  if (expr->kind == CX_MEMBER) {
    CExpr *parent = expr->a;
    CAddress base;
    if (expr->op) {
      base = pointer_address(e, parent);
    } else if (parent->kind == CX_NAME || parent->kind == CX_INDEX ||
               parent->kind == CX_MEMBER || parent->kind == CX_COMPOUND ||
               (parent->kind == CX_UNARY && parent->op == '*')) {
      base = lvalue_address(e, parent);
    } else {
      /* A member read on a returned struct owns a copy of the rvalue. */
      uint32_t value = expression(e, parent);
      base = unpack_address(e, aggregate_copy(e, value, parent->type));
    }
    CMember *member = (CMember *)expr->b;
    if (member->offset) {
      base.offset =
          TEMP(e, BINARY, BIN_ADD, base.offset, const32(e, (double)member->offset));
    }
    return base;
  }
  return unpack_address(e, address_of(e, expr));
}

static int function_pointer(CType *type) {
  return type->kind == C_FUNCTION ||
         (type->kind == C_POINTER && type->base->kind == C_FUNCTION);
}

/* Complex values are immutable register pairs. Addressable objects store
 * the two components in the same layout as an array of two real values. */
static uint32_t complex_value(Emit *e, CType *type, uint32_t real, uint32_t imag) {
  if (type->kind == C_FLOAT_COMPLEX) {
    real = float_round(e, real);
    imag = float_round(e, imag);
  }
  uint32_t parts[] = {name_index(e, "real"), real, name_index(e, "imag"), imag};
  return temporary(e, ZX_OP_OBJECT, parts, 4);
}

static uint32_t component(Emit *e, uint32_t value, const char *key) {
  return TEMP(e, GET, value, TEMP(e, STRING, name_index(e, key)));
}

static uint32_t load_at(Emit *e, CAddress addr, CType *type) {
  uint32_t block = addr.block, offset = addr.offset;
  if (c99_is_complex(type)) {
    uint32_t slot = slot_of(e, offset);
    uint32_t second = TEMP(e, BINARY, BIN_ADD, slot, const32(e, c99_width(type) / 8));
    uint32_t real = array_get(e, block, slot), imag = array_get(e, block, second);
    return complex_value(e, type, real, imag);
  }
  switch (type->kind) {
  case C_RECORD:
  case C_ARRAY:
    return pack_address(e, addr);
  case C_POINTER:
  case C_FUNCTION: {
    if (type->kind == C_FUNCTION) {
      c99_error(e->m->c, 0, e->m->module->path,
                "function values load through function pointers only");
    }
    if (function_pointer(type)) {
      return array_get(e, block, slot_of(e, offset));
    }
    return pack_address(e, read_pointer(e, addr));
  }
  case C_FLOAT:
  case C_VALUE:
  case C_DOUBLE: {
    return array_get(e, block, slot_of(e, offset));
  }
  default: {
    return load_integer(e, block, offset, type);
  }
  }
}

static void store_at(Emit *e, CAddress addr, uint32_t v, CType *type) {
  uint32_t block = addr.block, offset = addr.offset;
  if (c99_is_complex(type)) {
    uint32_t slot = slot_of(e, offset);
    uint32_t second = TEMP(e, BINARY, BIN_ADD, slot, const32(e, c99_width(type) / 8));
    array_set(e, block, slot, component(e, v, "real"));
    array_set(e, block, second, component(e, v, "imag"));
    return;
  }
  switch (type->kind) {
  case C_RECORD: {
    record_copy(e, pack_address(e, addr), v, type);
    return;
  }
  case C_ARRAY:
    c99_error(e->m->c, 0, e->m->module->path, "arrays are not assignable");
    return;
  case C_POINTER:
  case C_FUNCTION: {
    uint32_t slot = slot_of(e, offset);
    if (function_pointer(type)) {
      array_set(e, block, slot, v);
      array_set(e, block, TEMP(e, BINARY, BIN_ADD, slot, const32(e, 1.0)),
                const32(e, 0.0));
      return;
    }
    array_set(e, block, slot, pointer_block(e, v));
    array_set(e, block, TEMP(e, BINARY, BIN_ADD, slot, const32(e, 1.0)),
              pointer_offset(e, v));
    return;
  }
  case C_FLOAT: {
    array_set(e, block, slot_of(e, offset), float_round(e, v));
    return;
  }
  case C_VALUE:
  case C_DOUBLE: {
    array_set(e, block, slot_of(e, offset), v);
    return;
  }
  default: {
    store_integer(e, block, offset, v, type);
    return;
  }
  }
}

static uint32_t load_value(Emit *e, uint32_t addr, CType *type) {
  if (type->kind == C_ARRAY || type->kind == C_RECORD) {
    return addr;
  }
  return load_at(e, unpack_address(e, addr), type);
}

static void store_value(Emit *e, uint32_t addr, uint32_t v, CType *type) {
  if (type->kind == C_RECORD) {
    record_copy(e, addr, v, type);
    return;
  }
  store_at(e, unpack_address(e, addr), v, type);
}

/* Bit-fields share a little-endian storage unit. Keep loads and read/modify/
 * writes here so assignments, increments and initializers obey one rule. */
static CMember *bit_member(CExpr *expr) {
  return expr->kind == CX_MEMBER && ((CMember *)expr->b)->bit_field ? (CMember *)expr->b
                                                                    : NULL;
}

static CType *bit_storage(CMember *member) {
  size_t bytes = c99_width(member->type);
  return c99_int_type(bytes == 1 ? C_UCHAR : bytes == 2 ? C_USHORT : C_UINT);
}

static uint32_t bit_result(Emit *e, uint32_t value, CMember *member) {
  uint32_t mask = const32(e, (double)(UINT32_MAX >> (32 - member->bit_width)));
  value = norm_u32(e, TEMP(e, BINARY, BIN_BAND, value, mask));
  if (!member->type->is_unsigned && member->bit_width < 32) {
    uint32_t shift = const32(e, 32 - member->bit_width);
    value = TEMP(e, BINARY, BIN_ASHR, TEMP(e, BINARY, BIN_SHL, value, shift), shift);
  } else if (!member->type->is_unsigned) {
    value = norm_i32(e, value);
  }
  return value;
}

static uint32_t load_lvalue(Emit *e, CAddress addr, CExpr *expr) {
  CMember *member = bit_member(expr);
  if (!member) {
    return load_at(e, addr,
                   expr->kind == CX_MEMBER ? ((CMember *)expr->b)->type : expr->type);
  }
  uint32_t value = load_at(e, addr, bit_storage(member));
  value = TEMP(e, BINARY, BIN_LSHR, value, const32(e, member->bit_offset));
  return bit_result(e, value, member);
}

static uint32_t store_member(Emit *e, CAddress addr, uint32_t value, CMember *member) {
  uint32_t result = bit_result(e, value, member);
  uint32_t mask = (UINT32_MAX >> (32 - member->bit_width)) << member->bit_offset;
  uint32_t old = load_at(e, addr, bit_storage(member));
  old = TEMP(e, BINARY, BIN_BAND, old, const32(e, (double)(uint32_t)~mask));
  uint32_t shifted = TEMP(e, BINARY, BIN_SHL, value, const32(e, member->bit_offset));
  shifted = TEMP(e, BINARY, BIN_BAND, shifted, const32(e, (double)mask));
  store_at(e, addr, TEMP(e, BINARY, BIN_BOR, old, shifted), bit_storage(member));
  return result;
}

static uint32_t store_lvalue(Emit *e, CAddress addr, uint32_t value, CExpr *expr) {
  CMember *member = bit_member(expr);
  if (member) {
    return store_member(e, addr, value, member);
  }
  store_at(e, addr, value, expr->type);
  return value;
}

/* The high word identifies a memory block, the low word is its byte offset.
 * Only blocks explicitly converted to integers have to survive as handles.
 * The table is shared across the C translation units of the image. */
static uint32_t address_table(Emit *e) {
  uint32_t owner = e->m->shared_module;
  uint32_t table = TEMP(e, GLOBAL_GET, owner, SLOT_ADDRESSES);
  uint32_t ready = EMIT(e, BRANCH, TEMP(e, UNARY, UNARY_NOT, table), 0);
  move(e, table, TEMP(e, ARRAY, const32(e, 0)));
  EMIT(e, GLOBAL_SET, owner, SLOT_ADDRESSES, table);
  patch(e, ready, 1, here(e));
  return table;
}

static uint32_t pointer_bits(Emit *e, uint32_t pointer) {
  uint32_t block = pointer_block(e, pointer), table = address_table(e);
  uint32_t i = const32(e, 0);
  uint32_t length = component(e, table, "length");
  uint32_t loop = here(e);
  uint32_t append = EMIT(e, BRANCH, TEMP(e, BINARY, BIN_LT, i, length), 0);
  uint32_t same =
      EMIT(e, BRANCH, TEMP(e, BINARY, BIN_NE, TEMP(e, GET, table, i), block), 0);
  move(e, i, TEMP(e, BINARY, BIN_ADD, i, const32(e, 1)));
  EMIT(e, JUMP, loop);
  patch(e, append, 1, here(e));
  EMIT(e, SET, table, i, block);
  patch(e, same, 1, here(e));
  return wide_value(e, (Wide){pointer_offset(e, pointer), i});
}

static uint32_t bits_pointer(Emit *e, uint32_t value) {
  Wide words = wide_words(e, value);
  uint32_t table = address_table(e);
  uint32_t valid = EMIT(
      e, BRANCH, TEMP(e, BINARY, BIN_GE, words.hi, component(e, table, "length")), 0);
  EMIT(e, THROW, TEMP(e, STRING, name_index(e, "unknown C address")));
  patch(e, valid, 1, here(e));
  return make_object(e, TEMP(e, GET, table, words.hi), words.lo);
}

/* Assignment conversion with exact portable semantics. */
static uint32_t convert(Emit *e, uint32_t v, CType *from, CType *to) {
  if (from->kind == C_VALUE && to->kind == C_VALUE) {
    return v;
  }
  if (to->kind == C_BOOL) {
    return truth_of(e, v, from);
  }
  if (c99_is_wide_integer(to) && (from->kind == C_POINTER || from->kind == C_ARRAY)) {
    return pointer_bits(e, v);
  }
  if (to->kind == C_POINTER && !function_pointer(to) && c99_is_wide_integer(from)) {
    return bits_pointer(e, v);
  }
  if (c99_is_complex(to)) {
    if (from->kind == to->kind) {
      return v;
    }
    uint32_t real, imag;
    if (c99_is_complex(from)) {
      real = component(e, v, "real");
      imag = component(e, v, "imag");
    } else {
      real = convert(e, v, from, c99_int_type(C_DOUBLE));
      imag = const32(e, 0);
    }
    return complex_value(e, to, real, imag);
  }
  if (c99_is_complex(from)) {
    return convert(e, component(e, v, "real"), c99_int_type(C_DOUBLE), to);
  }
  if (c99_is_wide_integer(to)) {
    if (c99_is_wide_integer(from)) {
      return v;
    }
    if (c99_is_arithmetic(from)) {
      return wide_value(e, wide_from_number(e, v, from));
    }
  }
  if (to->kind == C_FLOAT || to->kind == C_DOUBLE) {
    if (c99_is_wide_integer(from)) {
      Wide words = wide_words(e, v);
      return to->kind == C_FLOAT ? wide_to_float(e, words, from->is_unsigned)
                                 : wide_to_double(e, words, from->is_unsigned);
    }
    if (c99_is_arithmetic(from)) {
      return to->kind == C_FLOAT ? float_round(e, v) : v;
    }
  }
  if (c99_is_arithmetic(from) && c99_is_integer(to)) {
    uint32_t low = c99_is_wide_integer(from) ? wide_low(e, v) : v;
    return narrow(e, low, to);
  }
  if ((from->kind == C_POINTER || from->kind == C_FUNCTION || from->kind == C_ARRAY) &&
      (to->kind == C_POINTER || to->kind == C_FUNCTION)) {
    if (function_pointer(from) == function_pointer(to)) {
      return v;
    }
    /* A null pointer constant such as (void *)0 crosses representations. */
    uint32_t at = EMIT(e, BRANCH, truth_of(e, v, from), 0);
    uint32_t message = TEMP(
        e, STRING,
        name_index(
            e, "cannot convert a non-null pointer between object and function types"));
    EMIT(e, THROW, message);
    patch(e, at, 1, here(e));
    return function_pointer(to) ? const32(e, 0.0) : null_pointer(e);
  }
  if (to->kind == C_POINTER && c99_is_integer(from)) {
    /* Only a null pointer constant can reach this conversion. */
    uint32_t nonzero = truth_of(e, v, from);
    uint32_t at = EMIT(e, BRANCH, nonzero, 0);
    uint32_t message =
        TEMP(e, STRING, name_index(e, "nonzero integer to pointer conversion"));
    EMIT(e, THROW, message);
    patch(e, at, 1, here(e));
    return function_pointer(to) ? const32(e, 0.0) : null_pointer(e);
  }
  c99_error(e->m->c, 0, e->m->module->path,
            "conversion from kind %d to kind %d is not supported yet", from->kind,
            to->kind);
}

/* ---------- truth values, null pointers and pointer arithmetic ---------- */

/* Materializes NUMBER 1 or 0 from a boolean-valued register. Comparisons and
 * branches never rely on zx_truth for numbers, so NaN cannot leak a wrong
 * condition value into C code. */
static uint32_t branch_select(Emit *e, uint32_t condition) {
  uint32_t result = fresh(e);
  move(e, result, const32(e, 0.0));
  uint32_t at = EMIT(e, BRANCH, condition, 0);
  move(e, result, const32(e, 1.0));
  patch(e, at, 1, here(e));
  return result;
}

static uint32_t number_truth(Emit *e, uint32_t v) {
  uint32_t ne = TEMP(e, BINARY, BIN_NE, v, const32(e, 0.0));
  return branch_select(e, ne);
}

/* Pointer truth: a pointer is true when its offset or block differs from the
 * null pointer's zero values. */
static uint32_t pointer_truth(Emit *e, uint32_t p) {
  uint32_t offset = pointer_offset(e, p);
  uint32_t offset_live =
      branch_select(e, TEMP(e, BINARY, BIN_NE, offset, const32(e, 0.0)));
  uint32_t block = pointer_block(e, p);
  uint32_t block_live =
      branch_select(e, TEMP(e, BINARY, BIN_NE, block, const32(e, 0.0)));
  return TEMP(e, BINARY, BIN_BOR, offset_live, block_live);
}

static uint32_t truth_of(Emit *e, uint32_t v, CType *type) {
  if (c99_is_complex(type)) {
    uint32_t real = number_truth(e, component(e, v, "real"));
    uint32_t imag = number_truth(e, component(e, v, "imag"));
    return TEMP(e, BINARY, BIN_BOR, real, imag);
  }
  if (type->kind == C_VALUE) {
    return branch_select(e, v);
  }
  if (function_pointer(type)) {
    return branch_select(e, v);
  }
  if (type->kind == C_POINTER || type->kind == C_FUNCTION) {
    return pointer_truth(e, v);
  }
  if (c99_is_wide_integer(type)) {
    Wide words = wide_words(e, v);
    v = TEMP(e, BINARY, BIN_BOR, words.lo, words.hi);
  }
  return number_truth(e, v);
}

/* The null pointer constant: OBJECT {b: 0, o: 0}. */
static uint32_t null_pointer(Emit *e) {
  uint32_t zero = const32(e, 0.0);
  return make_object(e, zero, zero);
}

/* Pointer equality including null literals; block references compare by
 * identity and offsets numerically. */
static uint32_t pointer_equal(Emit *e, uint32_t a, uint32_t b, int negated) {
  uint32_t left_block = pointer_block(e, a);
  uint32_t right_block = pointer_block(e, b);
  uint32_t same_block =
      branch_select(e, TEMP(e, BINARY, BIN_EQ, left_block, right_block));
  uint32_t left_offset = pointer_offset(e, a);
  uint32_t right_offset = pointer_offset(e, b);
  uint32_t same_offset =
      branch_select(e, TEMP(e, BINARY, BIN_EQ, left_offset, right_offset));
  uint32_t equal = TEMP(e, BINARY, BIN_BAND, same_block, same_offset);
  if (!negated) {
    return equal;
  }
  return branch_select(e, TEMP(e, BINARY, BIN_EQ, equal, const32(e, 0.0)));
}

/* Pointer relational comparison: offsets compare inside one block; across
 * blocks the portable ABI reports an error instead of a meaningless order. */
static uint32_t pointer_relation(Emit *e, uint32_t a, uint32_t b, unsigned op) {
  uint32_t left_block = pointer_block(e, a);
  uint32_t right_block = pointer_block(e, b);
  uint32_t same_block = TEMP(e, BINARY, BIN_EQ, left_block, right_block);
  uint32_t same = branch_select(e, same_block);
  uint32_t order = EMIT(e, BRANCH, same, 0); /* different blocks: throw */
  uint32_t ok = jump(e);                     /* same block: compare offsets */
  patch(e, order, 1, here(e));
  uint32_t message = TEMP(e, STRING, name_index(e, "pointer comparison across blocks"));
  EMIT(e, THROW, message);
  patch(e, ok, 0, here(e));
  uint32_t left_offset = pointer_offset(e, a);
  uint32_t right_offset = pointer_offset(e, b);
  uint32_t ordered = TEMP(e, BINARY, op, left_offset, right_offset);
  return branch_select(e, ordered);
}

static uint32_t pointer_offset_adjust(Emit *e, uint32_t p, uint32_t index,
                                      size_t stride, int subtract) {
  uint32_t scaled =
      stride == 1 ? index : TEMP(e, BINARY, BIN_MUL, index, const32(e, (double)stride));
  uint32_t offset = pointer_offset(e, p);
  uint32_t moved = TEMP(e, BINARY, subtract ? BIN_SUB : BIN_ADD, offset, scaled);
  return make_object(e, pointer_block(e, p), moved);
}

/* ---------- variables ---------- */

/* Static storage address for a file-scope variable or static local. */
static CAddress static_address(Emit *e, CVar *var) {
  CVar *def = var->definition ? var->definition : var;
  if (def->slot < 0) {
    c99_error(e->m->c, var->line, var->file,
              "undefined reference to data symbol '%s' in portable ZX image",
              var->name);
  }
  /* Zero-initialized objects have no stores to trace. Record the storage
   * requirement on the defining unit, even for a use through extern. */
  if (!integer_storage(def->type)) {
    SourceModule *owner = def->unit ? def->unit->module : e->module;
    use_static(e, owner->tagged_block);
  }
  if (def->storage == 1 && def->init) {
    for (CStatic *s = e->m->statics; s; s = s->next) {
      if (s->var == def) {
        use_static(e, &s->range);
        break;
      }
    }
  }
  uint32_t block = def->unit && def->unit != e->m->c ? ensure_static_block(e, def->unit)
                                                     : static_block(e);
  return (CAddress){block, const32(e, (double)def->slot)};
}

/* Memory-resident variables live in blocks so pointer writes stay coherent;
 * plain scalars keep their canonical value in a register. */
static int variable_memory(CVar *var) {
  return var->type->kind == C_RECORD || var->type->kind == C_ARRAY ||
         var->address_taken;
}

static uint32_t load_var(Emit *e, CVar *var) {
  if (var->pointer_slot) {
    return pack_address(e, private_pointer(e, var));
  }
  if (var->storage == 1 || (var->storage == 2 && var->is_global)) {
    return load_at(e, static_address(e, var), var->type);
  }
  if (var->storage == 0) {
    if (var->wide_hi) {
      /* Snapshot both words before a later subexpression can assign the local. */
      uint32_t lo = TEMP(e, MOVE, var->reg);
      uint32_t hi = TEMP(e, MOVE, var->wide_hi);
      return wide_value(e, (Wide){lo, hi});
    }
    if (!variable_memory(var)) {
      return var->reg;
    }
    return load_value(e, var->reg, var->type);
  }
  c99_error(
      e->m->c, 0, e->m->module->path,
      "block-scope extern declarations are not supported yet (documented limitation)");
}

static void store_var(Emit *e, CVar *var, uint32_t v) {
  if (var->pointer_slot) {
    uint32_t module = e->m->module->index;
    uint32_t block = pointer_block(e, v), offset = pointer_offset(e, v);
    EMIT(e, GLOBAL_SET, module, var->pointer_slot, block);
    EMIT(e, GLOBAL_SET, module, var->pointer_slot + 1, offset);
    return;
  }
  if (var->storage == 1 || (var->storage == 2 && var->is_global)) {
    store_at(e, static_address(e, var), v, var->type);
    return;
  }
  if (var->storage == 0) {
    if (var->wide_hi) {
      wide_move(e, (Wide){var->reg, var->wide_hi}, wide_words(e, v));
      return;
    }
    if (!variable_memory(var)) {
      move(e, var->reg, v);
      return;
    }
    store_value(e, var->reg, v, var->type);
    return;
  }
  c99_error(
      e->m->c, 0, e->m->module->path,
      "block-scope extern declarations are not supported yet (documented limitation)");
}

static void link_data(C99 *c, CVar *var) {
  CVar *definition = var->defined ? var : NULL;
  for (SourceModule *module = c->frontend->modules; module; module = module->next) {
    C99 *unit = module->c99;
    if (!unit || unit == c) {
      continue;
    }
    for (CVar *other = unit->file_scope->vars; other; other = other->next) {
      if (other->storage != 2 || strcmp(other->name, var->name)) {
        continue;
      }
      if (!c99_compatible_type(var->type, other->type, 0)) {
        c99_error(c, var->line, var->file, "incompatible declaration of '%s' in %s",
                  var->name, module->path);
      }
      if (other->defined) {
        /* Header declarations such as errno share one tentative object. A
         * definition with an initializer always wins, independent of order. */
        if (definition && definition->init && other->init) {
          c99_error(c, other->line, other->file,
                    "multiple definitions of '%s' (also defined in %s)", var->name,
                    definition->unit->module->path);
        }
        if (!definition || other->init ||
            (!definition->init && module->index < definition->unit->module->index)) {
          definition = other;
        }
      }
      break;
    }
  }
  var->definition = definition;
}

static CFn *linked_function(C99 *c, const char *name, CType *type,
                            SourceModule **owner) {
  CFn *found = NULL;
  for (SourceModule *module = c->frontend->modules; module; module = module->next) {
    C99 *unit = module->c99;
    if (!unit) {
      continue;
    }
    for (CFn *fn = unit->functions; fn; fn = fn->next) {
      if (!fn->defined || fn->is_static || strcmp(fn->name, name)) {
        continue;
      }
      if (found) {
        c99_error(c, fn->line, fn->file,
                  "multiple definitions of '%s' (also defined in %s)", name,
                  found->file);
      }
      if (!c99_compatible_type(type, fn->type, 0)) {
        c99_error(c, fn->line, fn->file, "incompatible declaration of '%s' in %s", name,
                  c->module->path);
      }
      found = fn;
      if (owner) {
        *owner = module;
      }
    }
  }
  return found;
}

static uint32_t function_value(Emit *e, CVar *var) {
  CFn *fn = var->function;
  SourceModule *owner = e->m->module;
  if (!fn && var->storage != 1) {
    fn = linked_function(e->m->c, var->name, var->type, &owner);
  }
  if (!fn) {
    c99_error(e->m->c, 0, e->m->module->path,
              "undefined reference to '%s' in portable ZX image", var->name);
  }
  if (owner != e->m->module) {
    ensure_static_block(e, owner->c99);
  }
  /* A unit publishes all its closures before evaluating static initializers.
   * Cross-unit references above already ensure publication, even in cycles. */
  return TEMP(e, GLOBAL_GET, (uint32_t)owner->index, (uint32_t)fn->slot);
}

/* ---------- operators ---------- */

static void division_guard(Emit *e, uint32_t b) {
  uint32_t zero = TEMP(e, BINARY, BIN_EQ, b, const32(e, 0.0));
  uint32_t at = EMIT(e, BRANCH, zero, 0);
  uint32_t message = TEMP(e, STRING, name_index(e, "integer division by zero"));
  EMIT(e, THROW, message);
  patch(e, at, 1, here(e));
}

static Wide wide_divide(Emit *e, Wide dividend, Wide divisor, int is_signed,
                        int remainder) {
  uint32_t a_negative = 0, b_negative = 0;
  uint32_t one = const32(e, 1.0);
  uint32_t sign_bit = const32(e, 31.0);
  uint32_t zero = const32(e, 0.0);
  division_guard(e, TEMP(e, BINARY, BIN_BOR, divisor.lo, divisor.hi));
  if (is_signed) {
    a_negative = TEMP(e, BINARY, BIN_LSHR, dividend.hi, sign_bit);
    b_negative = TEMP(e, BINARY, BIN_LSHR, divisor.hi, sign_bit);
    dividend = wide_negate_if(e, dividend, a_negative);
    divisor = wide_negate_if(e, divisor, b_negative);
  }

  /* Binary long division. Each turn moves the next dividend bit into the
   * remainder and appends one quotient bit in the vacated position. */
  Wide quotient = {fresh(e), fresh(e)};
  Wide residue = {fresh(e), fresh(e)};
  wide_move(e, quotient, dividend);
  wide_move(e, residue, (Wide){zero, zero});
  uint32_t left = fresh(e);
  move(e, left, const32(e, 64.0));
  uint32_t loop = here(e);
  uint32_t input = TEMP(e, BINARY, BIN_LSHR, quotient.hi, sign_bit);
  uint32_t overflow = TEMP(e, BINARY, BIN_LSHR, residue.hi, sign_bit);
  Wide next_q = wide_shift(e, quotient, one, 1, 0);
  Wide next_r = wide_shift(e, residue, one, 1, 0);
  wide_move(e, quotient, next_q);
  move(e, residue.hi, next_r.hi);
  move(e, residue.lo, norm_u32(e, TEMP(e, BINARY, BIN_BOR, next_r.lo, input)));
  uint32_t enough = branch_select(e, wide_compare(e, residue, divisor, BIN_GE, 0));
  uint32_t subtract = TEMP(e, BINARY, BIN_BOR, overflow, enough);
  uint32_t skip = EMIT(e, BRANCH, subtract, 0);
  wide_move(e, residue, wide_subtract(e, residue, divisor));
  move(e, quotient.lo, TEMP(e, BINARY, BIN_ADD, quotient.lo, one));
  patch(e, skip, 1, here(e));
  move(e, left, TEMP(e, BINARY, BIN_SUB, left, one));
  uint32_t done = EMIT(e, BRANCH, left, 0);
  EMIT(e, JUMP, loop);
  patch(e, done, 1, here(e));

  Wide result = remainder ? residue : quotient;
  if (is_signed) {
    uint32_t negative =
        remainder ? a_negative : TEMP(e, BINARY, BIN_BXOR, a_negative, b_negative);
    return wide_negate_if(e, result, negative);
  }
  return result;
}

static uint32_t wide_binary(Emit *e, int op, uint32_t a, uint32_t b, CType *type) {
  Wide left = wide_words(e, a);
  int is_signed = !type->is_unsigned;
  if (op == C_TOK_SHIFT_LEFT || op == C_TOK_SHIFT_RIGHT) {
    return wide_value(e, wide_shift(e, left, b, op == C_TOK_SHIFT_LEFT, is_signed));
  }
  Wide right = wide_words(e, b);
  switch (op) {
  case '+':
    return wide_value(e, wide_add(e, left, right));
  case '-':
    return wide_value(e, wide_subtract(e, left, right));
  case '*':
    return wide_value(e, wide_multiply(e, left, right));
  case '/':
  case '%':
    return wide_value(e, wide_divide(e, left, right, is_signed, op == '%'));
  case '&':
  case '|':
  case '^':
    return wide_value(e, wide_bitwise(e,
                                      op == '&'   ? BIN_BAND
                                      : op == '|' ? BIN_BOR
                                                  : BIN_BXOR,
                                      left, right));
  case C_TOK_EQUAL:
  case C_TOK_NOT_EQUAL:
  case '<':
  case '>':
  case C_TOK_LESS_EQUAL:
  case C_TOK_GREATER_EQUAL: {
    unsigned comparison = op == C_TOK_EQUAL        ? BIN_EQ
                          : op == C_TOK_NOT_EQUAL  ? BIN_NE
                          : op == '<'              ? BIN_LT
                          : op == '>'              ? BIN_GT
                          : op == C_TOK_LESS_EQUAL ? BIN_LE
                                                   : BIN_GE;
    return branch_select(e, wide_compare(e, left, right, comparison, is_signed));
  }
  default:
    c99_error(e->m->c, 0, e->m->module->path, "invalid wide integer operator %d", op);
  }
}

static uint32_t complex_binary(Emit *e, int op, uint32_t a, uint32_t b, CType *type) {
  uint32_t x = component(e, a, "real"), y = component(e, a, "imag");
  uint32_t u = component(e, b, "real"), v = component(e, b, "imag");
  uint32_t real, imag;
  if (op == C_TOK_EQUAL || op == C_TOK_NOT_EQUAL) {
    unsigned compare = op == C_TOK_EQUAL ? BIN_EQ : BIN_NE;
    real = branch_select(e, TEMP(e, BINARY, compare, x, u));
    imag = branch_select(e, TEMP(e, BINARY, compare, y, v));
    return TEMP(e, BINARY, op == C_TOK_EQUAL ? BIN_BAND : BIN_BOR, real, imag);
  }
  if (op == '+' || op == '-') {
    unsigned operation = op == '+' ? BIN_ADD : BIN_SUB;
    real = TEMP(e, BINARY, operation, x, u);
    imag = TEMP(e, BINARY, operation, y, v);
  } else if (op == '*' || op == '/') {
    if (op == '/') {
      v = TEMP(e, UNARY, UNARY_NEG, v);
    }
    uint32_t xu = TEMP(e, BINARY, BIN_MUL, x, u), yv = TEMP(e, BINARY, BIN_MUL, y, v);
    uint32_t xv = TEMP(e, BINARY, BIN_MUL, x, v), yu = TEMP(e, BINARY, BIN_MUL, y, u);
    real = TEMP(e, BINARY, BIN_SUB, xu, yv);
    imag = TEMP(e, BINARY, BIN_ADD, xv, yu);
    if (op == '/') {
      uint32_t uu = TEMP(e, BINARY, BIN_MUL, u, u), vv = TEMP(e, BINARY, BIN_MUL, v, v);
      uint32_t norm = TEMP(e, BINARY, BIN_ADD, uu, vv);
      real = TEMP(e, BINARY, BIN_DIV, real, norm);
      imag = TEMP(e, BINARY, BIN_DIV, imag, norm);
    }
  } else {
    c99_error(e->m->c, 0, e->m->module->path, "invalid complex operator");
  }
  return complex_value(e, type, real, imag);
}

/* One binary operation on evaluated operands with the parse-time result
 * type. Integer results renormalize to the canonical form of the result. */
static uint32_t binary_value(Emit *e, int op, uint32_t a, uint32_t b, CType *left,
                             CType *right, CType *result) {
  if (c99_is_complex(left)) {
    return complex_binary(e, op, a, b, left);
  }
  if (op == '-' && left->kind == C_POINTER && right->kind == C_POINTER) {
    uint32_t same = TEMP(e, BINARY, BIN_EQ, pointer_block(e, a), pointer_block(e, b));
    uint32_t invalid = EMIT(e, BRANCH, same, 0);
    uint32_t difference =
        TEMP(e, BINARY, BIN_SUB, pointer_offset(e, a), pointer_offset(e, b));
    uint32_t value = norm_i32(e, TEMP(e, BINARY, BIN_DIV, difference,
                                      const32(e, c99_sizeof(e->m->c, left->base))));
    uint32_t done = jump(e);
    patch(e, invalid, 1, here(e));
    uint32_t message =
        TEMP(e, STRING, name_index(e, "pointer subtraction across blocks"));
    EMIT(e, THROW, message);
    patch(e, done, 0, here(e));
    return value;
  }
  if ((op == '+' || op == '-') && result->kind == C_POINTER) {
    size_t stride = c99_sizeof(e->m->c, result->base);
    if (left->kind == C_POINTER) {
      if (c99_is_wide_integer(right)) {
        b = wide_to_double(e, wide_words(e, b), right->is_unsigned);
      }
      return pointer_offset_adjust(e, a, b, stride, op == '-');
    }
    if (c99_is_wide_integer(left)) {
      a = wide_to_double(e, wide_words(e, a), left->is_unsigned);
    }
    return pointer_offset_adjust(e, b, a, stride, 0);
  }
  if ((op == C_TOK_SHIFT_LEFT || op == C_TOK_SHIFT_RIGHT) &&
      c99_is_wide_integer(right)) {
    b = wide_low(e, b);
  }
  if (c99_is_wide_integer(left)) {
    return wide_binary(e, op, a, b, left);
  }
  int floating = left->kind == C_FLOAT || left->kind == C_DOUBLE;
  switch (op) {
  case '+':
  case '-': {
    uint32_t value = TEMP(e, BINARY, op == '+' ? BIN_ADD : BIN_SUB, a, b);
    if (floating) {
      return result->kind == C_FLOAT ? float_round(e, value) : value;
    }
    return result->is_unsigned ? norm_u32(e, value) : norm_i32(e, value);
  }
  case '*': {
    if (floating) {
      uint32_t value = TEMP(e, BINARY, BIN_MUL, a, b);
      return result->kind == C_FLOAT ? float_round(e, value) : value;
    }
    uint32_t value = mul_i32(e, a, b);
    return result->is_unsigned ? norm_u32(e, value) : value;
  }
  case '/':
  case '%': {
    unsigned raw = op == '/' ? BIN_DIV : BIN_MOD;
    if (floating) {
      uint32_t value = TEMP(e, BINARY, raw, a, b);
      return result->kind == C_FLOAT ? float_round(e, value) : value;
    }
    division_guard(e, b);
    uint32_t value = TEMP(e, BINARY, raw, a, b);
    /* Double division truncates toward zero through the canonical mask, so
     * the wrapped result matches C integer division exactly. */
    return result->is_unsigned ? norm_u32(e, value) : norm_i32(e, value);
  }
  case C_TOK_SHIFT_LEFT: {
    uint32_t value = TEMP(e, BINARY, BIN_SHL, a, b);
    return result->is_unsigned ? norm_u32(e, value) : value;
  }
  case C_TOK_SHIFT_RIGHT:
    if (result->is_unsigned) {
      uint32_t value = TEMP(e, BINARY, BIN_LSHR, a, b);
      return norm_u32(e, value);
    }
    return TEMP(e, BINARY, BIN_ASHR, a, b);
  case '&':
  case '|':
  case '^': {
    unsigned raw = op == '&' ? BIN_BAND : op == '|' ? BIN_BOR : BIN_BXOR;
    uint32_t value = TEMP(e, BINARY, raw, a, b);
    return result->is_unsigned ? norm_u32(e, value) : value;
  }
  case C_TOK_EQUAL:
  case C_TOK_NOT_EQUAL:
    if (left->kind == C_POINTER && right->kind == C_POINTER &&
        function_pointer(left) != function_pointer(right)) {
      if (function_pointer(left)) {
        b = convert(e, b, right, left);
      } else {
        a = convert(e, a, left, right);
      }
    } else if (left->kind == C_POINTER && !function_pointer(left)) {
      return pointer_equal(e, a, b, op == C_TOK_NOT_EQUAL);
    }
    return branch_select(e, TEMP(e, BINARY, op == C_TOK_EQUAL ? BIN_EQ : BIN_NE, a, b));
  case '<':
  case '>':
  case C_TOK_LESS_EQUAL:
  case C_TOK_GREATER_EQUAL: {
    if (left->kind == C_POINTER) {
      unsigned raw = op == '<'                ? BIN_LT
                     : op == '>'              ? BIN_GT
                     : op == C_TOK_LESS_EQUAL ? BIN_LE
                                              : BIN_GE;
      return pointer_relation(e, a, b, raw);
    }
    unsigned raw = op == '<'                ? BIN_LT
                   : op == '>'              ? BIN_GT
                   : op == C_TOK_LESS_EQUAL ? BIN_LE
                                            : BIN_GE;
    return branch_select(e, TEMP(e, BINARY, raw, a, b));
  }
  default:
    c99_error(e->m->c, 0, e->m->module->path, "binary operator %d is not supported yet",
              op);
  }
}

/* Adds or subtracts one from a canonical scalar for ++/-. */
static uint32_t increment_value(Emit *e, uint32_t v, CType *type, int up) {
  if (c99_is_complex(type)) {
    uint32_t real = component(e, v, "real"), imag = component(e, v, "imag");
    real = TEMP(e, BINARY, up ? BIN_ADD : BIN_SUB, real, const32(e, 1));
    return complex_value(e, type, real, imag);
  }
  if (type->kind == C_POINTER) {
    size_t stride = c99_sizeof(e->m->c, type->base);
    return pointer_offset_adjust(e, v, const32(e, 1.0), stride, !up);
  }
  if (type->kind == C_FLOAT || type->kind == C_DOUBLE) {
    uint32_t value = TEMP(e, BINARY, up ? BIN_ADD : BIN_SUB, v, const32(e, 1.0));
    return type->kind == C_FLOAT ? float_round(e, value) : value;
  }
  if (c99_is_wide_integer(type)) {
    return wide_binary(e, up ? '+' : '-', v, integer_literal(e, 1, type), type);
  }
  uint32_t value = TEMP(e, BINARY, up ? BIN_ADD : BIN_SUB, v, const32(e, 1.0));
  return type->kind == C_BOOL ? number_truth(e, value) : narrow(e, value, type);
}

/* ---------- expressions ---------- */

/* Declared library functions route to real in-image helpers or ZX builtins;
 * unknown externals fail with a precise diagnostic. */
enum {
  SPECIAL_NONE = -1,
  SPECIAL_FABS = HELPER_COUNT,
  SPECIAL_FMOD,
  SPECIAL_ZX_PRINT,
  SPECIAL_ZX_SERVICE,
  SPECIAL_ZX_VALUE,
  SPECIAL_MATH
};

static int builtin_special(const char *name) {
  if (!strncmp(name, "__zxv_", 6)) {
    return SPECIAL_ZX_VALUE;
  }

  static const struct {
    const char *name;
    int special;
  } table[] = {{"fabs", SPECIAL_FABS},
               {"fmod", SPECIAL_FMOD},
               {"memcpy", HELPER_MEMCPY},
               {"memmove", HELPER_MEMMOVE},
               {"memset", HELPER_MEMSET},
               {"strlen", HELPER_STRLEN},
               {"strcmp", HELPER_STRCMP},
               {"strncmp", HELPER_STRNCMP},
               {"__c_malloc", HELPER_MALLOC},
               {"__c_calloc", HELPER_CALLOC},
               {"__c_realloc", HELPER_REALLOC},
               {"__c_free", HELPER_FREE},
               {"zx_print", SPECIAL_ZX_PRINT},
               {"zx_service", SPECIAL_ZX_SERVICE},
               {"__c_assert_fail", HELPER_ASSERT_FAIL}};

  for (size_t i = 0; i < sizeof table / sizeof *table; i++) {
    if (!strcmp(table[i].name, name)) {
      return table[i].special;
    }
  }
  return SPECIAL_NONE;
}

static int math_builtin(const char *name) {
  static const struct {
    const char *name;
    int id;
  } table[] = {{"floor", 5},
               {"ceil", 6},
               {"sin", ZX_BUILTIN_SIN},
               {"cos", ZX_BUILTIN_COS},
               {"tan", ZX_BUILTIN_TAN},
               {"asin", ZX_BUILTIN_ASIN},
               {"acos", ZX_BUILTIN_ACOS},
               {"atan", ZX_BUILTIN_ATAN},
               {"atan2", ZX_BUILTIN_ATAN2},
               {"pow", ZX_BUILTIN_POW},
               {"exp", ZX_BUILTIN_EXP},
               {"log", ZX_BUILTIN_LOG},
               {"log2", ZX_BUILTIN_LOG2},
               {"log10", ZX_BUILTIN_LOG10},
               {"trunc", 7},
               {"sqrt", 9},
               {"acosh", ZX_BUILTIN_ACOSH},
               {"asinh", ZX_BUILTIN_ASINH},
               {"atanh", ZX_BUILTIN_ATANH},
               {"sinh", ZX_BUILTIN_SINH},
               {"cosh", ZX_BUILTIN_COSH},
               {"tanh", ZX_BUILTIN_TANH},
               {"log1p", ZX_BUILTIN_LOG1P},
               {"expm1", ZX_BUILTIN_EXPM1},

               {"cbrt", ZX_BUILTIN_CBRT},
               {"hypot", ZX_BUILTIN_HYPOT}};

  for (size_t i = 0; i < sizeof table / sizeof *table; i++) {
    if (!strcmp(table[i].name, name)) {
      return table[i].id;
    }
  }
  return -1;
}

static uint32_t call_closure(Emit *e, uint32_t fn, const CWords *args) {
  CWords all = {0};
  uint32_t result = fresh(e);
  words_push(&all, result);
  words_push(&all, fn);
  for (size_t i = 0; i < args->count; i++) {
    words_push(&all, args->data[i]);
  }
  emit_words(e, ZX_OP_CALL, all.data, all.count);
  words_free(&all);
  return result;
}

/* fabs needs a branchy form: -0.0 must map to +0.0 exactly. */
static uint32_t absolute_value(Emit *e, uint32_t v) {
  uint32_t result = fresh(e);
  move(e, result, v);
  uint32_t negative = TEMP(e, BINARY, BIN_LT, v, const32(e, 0.0));
  uint32_t skip_negate = EMIT(e, BRANCH, negative, 0);
  move(e, result, TEMP(e, UNARY, UNARY_NEG, v));
  uint32_t done = jump(e);
  patch(e, skip_negate, 1, here(e));
  uint32_t zero = TEMP(e, BINARY, BIN_EQ, v, const32(e, 0.0));
  uint32_t skip_zero = EMIT(e, BRANCH, zero, 0);
  move(e, result, const32(e, 0.0));
  patch(e, done, 0, here(e));
  patch(e, skip_zero, 1, here(e));
  return result;
}

static CExpr *argument_at(CExpr *args, size_t index) {
  CExpr *item = args;
  while (index-- && item) {
    item = item->next;
  }
  return item;
}

static size_t argument_count(CExpr *args) {
  size_t count = 0;
  for (CExpr *item = args; item; item = item->next) {
    count++;
  }
  return count;
}

/* A C function already lowers to a ZX closure. Only expose signatures that
 * take positional ZX arguments without C conversions or varargs. */
static uint32_t callback_value(Emit *e, CExpr *fn) {
  if (fn->kind != CX_NAME || !function_pointer(fn->type) ||
      ((CVar *)fn->cast)->type->kind != C_FUNCTION) {
    c99_error(e->m->c, fn->line, fn->file, "zxv_callback expects a function name");
  }
  CType *signature = fn->type->base;
  if (signature->variadic ||
      (signature->base->kind != C_VOID && signature->base->kind != C_VALUE &&
       signature->base->kind != C_DOUBLE)) {
    c99_error(e->m->c, fn->line, fn->file,
              "callback '%s' must be non-variadic and return void, double or zx_value",
              fn->text);
  }
  for (size_t i = 0; i < signature->param_count; i++) {
    CType *param = signature->params[i];
    if (param->kind != C_VALUE && param->kind != C_DOUBLE) {
      c99_error(e->m->c, fn->line, fn->file,
                "callback '%s' parameter %zu must be double or zx_value", fn->text,
                i + 1);
    }
  }
  return expression(e, fn);
}

/* Keep conversions local to <zx.h> calls. C assignments, other variadic
 * calls and the explicit <ziran_value.h> interface retain their types. */
static uint32_t linear_argument_value(Emit *e, CExpr *item);

static uint32_t value_argument(Emit *e, CExpr *item) {
  CType *type = item->type;
  if (e->m->linear) {
    return linear_argument_value(e, item);
  }
  if (type->kind == C_VALUE) {
    return expression(e, item);
  }
  if (c99_is_arithmetic(type) && !c99_is_complex(type)) {
    return convert(e, expression(e, item), type, c99_int_type(C_DOUBLE));
  }
  if (function_pointer(type)) {
    return callback_value(e, item);
  }
  if (type->kind == C_POINTER && type->base->kind == C_CHAR) {
    size_t length;
    const char *text = constant_ascii(item, &length);
    if (text) {
      return TEMP(e, STRING, frontend_string(e->frontend, text, length));
    }
    for (CFn *fn = e->m->c->functions; fn; fn = fn->next) {
      if (fn->defined && !strcmp(fn->name, "__zxv_decode_utf8")) {
        uint32_t decoder =
            TEMP(e, GLOBAL_GET, (uint32_t)e->m->module->index, (uint32_t)fn->slot);
        return TEMP(e, CALL, decoder, expression(e, item));
      }
    }
  }
  c99_error(e->m->c, item->line, item->file,
            "expected a ZX value, number, UTF-8 string or callback function");
}

/* These operations expose ZX values to portable C without a provider ABI.
 * The opcodes and builtins are shared by the native and browser runners. */
static uint32_t value_intrinsic(Emit *e, CExpr *expr, const char *name) {
  const char *op = name + 6;
  if (!strcmp(op, "export") || !strcmp(op, "types") || !strcmp(op, "type_source")) {
    if (!expr->integer || e->fn != e->m->c->initializer) {
      c99_error(e->m->c, expr->line, expr->file,
                "zxv_%s must be a direct statement in zx_module_init", op);
    }
    if (!strcmp(op, "export")) {
      uint32_t value = expression(e, expr->args->next);
      EMIT(e, GLOBAL_SET, (uint32_t)e->module->index, (uint32_t)expr->integer, value);
    }
    return undefined_value(e);
  }
  if (!strcmp(op, "callback")) {
    CExpr *label = expr->args;
    CExpr *fn = label ? label->next : NULL;
    if (!fn || fn->next || label->kind != CX_STRING) {
      c99_error(e->m->c, expr->line, expr->file,
                "zxv_callback expects a function name");
    }
    return callback_value(e, fn);
  }
  if (!strcmp(op, "box") || !strcmp(op, "join")) {
    CExpr *item = expr->args ? expr->args->next : NULL;
    int join = !strcmp(op, "join");
    if (!item || (!join && item->next)) {
      c99_error(e->m->c, expr->line, expr->file, "invalid argument count for '%s'", op);
    }
    if (!join) {
      return value_argument(e, item);
    }
    uint32_t result = TEMP(e, STRING, name_index(e, ""));
    for (; item; item = item->next) {
      result = TEMP(e, BINARY, BIN_ADD, result, value_argument(e, item));
    }
    return result;
  }
  if (expr->import) {
    if (!strcmp(op, "load")) {
      return undefined_value(e);
    }
    CExpr *key = expr->args->next;
    uint32_t id = string_index(e, key->text, key->length);
    ZxModule *module = &e->m->program->modules[expr->import->index];
    for (uint32_t i = 0; i < module->export_count; i++) {
      if (module->exports[i].name == id) {
        return TEMP(e, GLOBAL_GET, (uint32_t)expr->import->index,
                    module->exports[i].slot);
      }
    }
    c99_error(e->m->c, expr->line, expr->file, "module does not export '%.*s'",
              (int)key->length, key->text);
  }
  int items = !strcmp(op, "items");
  int automatic = items || !strcmp(op, "apply") || !strcmp(op, "props");
  int record = !strcmp(op, "record") || !strcmp(op, "props");
  int invoke = !strcmp(op, "invoke") || !strcmp(op, "apply");
  if (invoke || record || items || !strcmp(op, "list")) {
    CWords operands = {0};
    uint32_t result = fresh(e);
    words_push(&operands, result);
    CExpr *first = items && expr->args ? expr->args->next : expr->args;
    for (CExpr *item = first; item; item = item->next) {
      if (record) {
        if (item->kind != CX_STRING || !item->next) {
          c99_error(e->m->c, expr->line, expr->file,
                    "expected literal key and ZX value");
        }
        uint32_t key = automatic
                           ? frontend_string(e->frontend, item->text, item->length)
                           : string_index(e, item->text, item->length);
        words_push(&operands, key);
        item = item->next;
      }
      if (!automatic && item->type->kind != C_VALUE) {
        c99_error(e->m->c, item->line, item->file, "zxv_%s requires ZX values", op);
      }
      words_push(&operands, automatic ? value_argument(e, item) : expression(e, item));
    }
    emit_words(e,
               invoke   ? ZX_OP_CALL
               : record ? ZX_OP_OBJECT
                        : ZX_OP_ARRAY,
               operands.data, operands.count);
    words_free(&operands);
    return result;
  }

  static const struct {
    const char *name;
    size_t arity;
  } operations[] = {{"number", 1},
                    {"as_number", 1},
                    {"undefined", 0},
                    {"empty_string", 0},
                    {"literal_string", 1},
                    {"null", 0},
                    {"array", 0},
                    {"object", 0},
                    {"copy_words", 2},
                    {"get", 2},
                    {"set", 3},
                    {"length", 1},
                    {"concat", 2},
                    {"equal", 2},
                    {"truth", 1},
                    {"boolean", 1},
                    {"is_number", 1},
                    {"is_string", 1},
                    {"is_array", 1},
                    {"char", 1},
                    {"char_code", 2},
                    {"protect", 1},
                    {"promise_info", 1},
                    {"promise_resolve", 1},
                    {"promise_all", 1},
                    {"regexp", 2},
                    {"new_map", 1},
                    {"new_set", 1},
                    {"error", 1},
                    {"type_error", 1},
                    {"range_error", 1},
                    {"task_promise", 0},
                    {"delay", 1},
                    {"async_get", 1},
                    {"async_run", 4},
                    {"promise_with_resolvers", 0},
                    {"define_property", 3},
                    {"delete_property", 2},
                    {"new_bytes", 1},
                    {"new_data_view", 1},
                    {"get_prototype", 1},
                    {"set_prototype", 2},
                    {"throw", 1},
                    {"print", 1},
                    {"call0", 1},
                    {"call1", 2},
                    {"call2", 3},
                    {"call3", 4},
                    {"typeof", 1},
                    {"to_string", 1},
                    {"keys", 1},
                    {"service", 1},
                    {"method0", 2},
                    {"method1", 3},
                    {"method2", 4},
                    {"method3", 5},
                    {"less_equal", 2},
                    {"bind", 2},
                    {"partial", 2},
                    {"value_service", 1},
                    {"native", 1},
                    {"json_parse_safe", 1},
                    {"json_stringify", 1},
                    {"call", 2},
                    {"now", 0},
                    {"random_id", 0},
                    {"c_stream", 2},
                    {"c_clock", 0},
                    {"c_terminate", 2},
                    {"c_environment", 1},
                    {"c_system", 1},
                    {"c_setjmp", 1},
                    {"c_longjmp", 2},
                    {"complex", 2},
                    {"imag", 1},
                    {"local_time", 1},
                    {"host_locale", 0},
                    {"ui_capabilities", 0},
                    {"viewport", 0},
                    {"bounds", 1},
                    {"focus", 1},
                    {"focus_caret", 2},
                    {"mapping", 2}};

  size_t expected = (size_t)-1;
  for (size_t i = 0; i < sizeof operations / sizeof *operations; i++) {
    if (!strcmp(op, operations[i].name)) {
      expected = operations[i].arity;
      break;
    }
  }
  int method = !strcmp(op, "method");
  size_t count = argument_count(expr->args);
  if (method ? count < 2 : (expected == (size_t)-1 || count != expected)) {
    c99_error(e->m->c, expr->line, expr->file,
              "invalid ZX value operation '%s' or argument count", op);
  }
  /* These names are immediate string indices. Building a C pointer object
   * for the literal on every call would leave an unused allocation. */
  int service =
      !strcmp(op, "native") || !strcmp(op, "service") || !strcmp(op, "value_service");
  if (service || !strncmp(op, "method", 6)) {
    CExpr *name = argument_at(expr->args, service ? 0 : 1);
    if (name->kind != CX_STRING) {
      c99_error(e->m->c, expr->line, expr->file,
                "ZX native, service and method names require a string literal");
    }
    uint32_t index = string_index(e, name->text, name->length);
    if (service) {
      return !strcmp(op, "native")          ? TEMP(e, NATIVE, index)
             : !strcmp(op, "value_service") ? TEMP(e, VALUE_SERVICE, index)
                                            : TEMP(e, SERVICE, index);
    }
    CWords operands = {0};
    uint32_t result = fresh(e);
    words_push(&operands, result);
    words_push(&operands, expression(e, expr->args));
    words_push(&operands, index);
    for (CExpr *item = name->next; item; item = item->next) {
      words_push(&operands, method ? value_argument(e, item) : expression(e, item));
    }
    emit_words(e, ZX_OP_METHOD, operands.data, operands.count);
    words_free(&operands);
    return result;
  }
  CWords args = {0};
  for (CExpr *item = expr->args; item; item = item->next) {
    words_push(&args, expression(e, item));
  }
  uint32_t a = args.count ? args.data[0] : 0;
  uint32_t b = args.count > 1 ? args.data[1] : 0;
  uint32_t result = 0;
  if (!strcmp(op, "number")) {
    result = a;
  } else if (!strcmp(op, "as_number")) {
    result = TEMP(e, UNARY, UNARY_POS, a);
  } else if (!strcmp(op, "undefined")) {
    result = undefined_value(e);
  } else if (!strcmp(op, "literal_string")) {
    result = TEMP(e, GET, a, TEMP(e, STRING, name_index(e, "s")));
  } else if (!strcmp(op, "empty_string")) {
    result = TEMP(e, STRING, name_index(e, ""));
  } else if (!strcmp(op, "null")) {
    result = TEMP(e, NULL);
  } else if (!strcmp(op, "array")) {
    result = TEMP(e, ARRAY);
  } else if (!strcmp(op, "object")) {
    result = TEMP(e, OBJECT);
  } else if (!strcmp(op, "copy_words")) {
    CType *source = expr->args->type;
    if (source->kind != C_POINTER || !integer_storage(source->base)) {
      c99_error(e->m->c, expr->line, expr->file,
                "zxv_copy_words requires a pointer to integer-only storage");
    }
    result = helper_call(e, HELPER_COPY_WORDS, args.data, args.count);
  } else if (!strcmp(op, "get")) {
    result = TEMP(e, GET, a, b);
  } else if (!strcmp(op, "set")) {
    EMIT(e, SET, a, b, args.data[2]);
    result = undefined_value(e);
  } else if (!strcmp(op, "length")) {
    uint32_t key = TEMP(e, STRING, name_index(e, "length"));
    result = TEMP(e, UNARY, UNARY_POS, TEMP(e, GET, a, key));
  } else if (!strcmp(op, "concat")) {
    result = TEMP(e, BINARY, BIN_ADD, a, b);
  } else if (!strcmp(op, "truth")) {
    result = branch_select(e, a);
  } else if (!strcmp(op, "equal") || !strcmp(op, "less_equal")) {
    unsigned operation = !strcmp(op, "equal") ? BIN_EQ : BIN_LE;
    result = branch_select(e, TEMP(e, BINARY, operation, a, b));
  } else if (!strcmp(op, "boolean")) {
    result = fresh(e);
    move(e, result, TEMP(e, BOOLEAN, 0));
    uint32_t done = EMIT(e, BRANCH, a, 0);
    move(e, result, TEMP(e, BOOLEAN, 1));
    patch(e, done, 1, here(e));
  } else if (!strcmp(op, "is_number") || !strcmp(op, "is_string")) {
    uint32_t kind = call_closure(e, TEMP(e, BUILTIN, 19), &args);
    uint32_t expected = TEMP(e, STRING, name_index(e, op + 3));
    result = branch_select(e, TEMP(e, BINARY, BIN_EQ, kind, expected));
  } else if (!strcmp(op, "to_string") || !strcmp(op, "keys")) {
    result = call_closure(e, TEMP(e, BUILTIN, !strcmp(op, "keys") ? 21 : 2), &args);
  } else if (!strcmp(op, "regexp") || !strcmp(op, "new_map") ||
             !strcmp(op, "new_set")) {
    int regex = !strcmp(op, "regexp");
    unsigned id = regex                    ? ZX_BUILTIN_REGEXP
                  : !strcmp(op, "new_map") ? ZX_BUILTIN_MAP
                                           : ZX_BUILTIN_SET;
    uint32_t constructor = TEMP(e, BUILTIN, id);
    uint32_t parameters = regex ? TEMP(e, ARRAY, a, b) : TEMP(e, ARRAY, a);
    uint32_t construct = TEMP(e, BUILTIN, ZX_BUILTIN_REFLECT_CONSTRUCT);
    result = TEMP(e, CALL, construct, constructor, parameters);
  } else if (!strcmp(op, "promise_resolve") || !strcmp(op, "promise_all") ||
             !strcmp(op, "error") || !strcmp(op, "type_error") ||
             !strcmp(op, "range_error")) {
    unsigned id = !strcmp(op, "promise_resolve") ? ZX_BUILTIN_PROMISE_RESOLVE
                  : !strcmp(op, "promise_all")   ? ZX_BUILTIN_PROMISE_ALL
                  : !strcmp(op, "type_error")    ? ZX_BUILTIN_TYPE_ERROR
                  : !strcmp(op, "range_error")   ? ZX_BUILTIN_RANGE_ERROR
                                                 : ZX_BUILTIN_ERROR;
    result = call_closure(e, TEMP(e, BUILTIN, id), &args);
  } else if (!strcmp(op, "protect") || !strcmp(op, "promise_info") ||
             !strcmp(op, "task_promise") || !strcmp(op, "promise_with_resolvers")) {
    unsigned id = !strcmp(op, "protect")        ? ZX_BUILTIN_PROTECT
                  : !strcmp(op, "promise_info") ? ZX_BUILTIN_PROMISE_INFO
                  : !strcmp(op, "task_promise") ? ZX_BUILTIN_TASK_PROMISE
                                                : ZX_BUILTIN_PROMISE_WITH_RESOLVERS;
    result = call_closure(e, TEMP(e, BUILTIN, id), &args);
  } else if (!strcmp(op, "mapping")) {
    result = call_closure(e, TEMP(e, BUILTIN, ZX_BUILTIN_MAPPING), &args);
  } else if (!strcmp(op, "delay")) {
    result = call_closure(e, TEMP(e, BUILTIN, ZX_BUILTIN_DELAY), &args);
  } else if (!strcmp(op, "async_get") || !strcmp(op, "async_run")) {
    unsigned id =
        !strcmp(op, "async_get") ? ZX_BUILTIN_ASYNC_GET : ZX_BUILTIN_ASYNC_RUN;
    result = call_closure(e, TEMP(e, BUILTIN, id), &args);
  } else if (!strcmp(op, "define_property")) {
    result = call_closure(e, TEMP(e, BUILTIN, ZX_BUILTIN_REFLECT_DEFINE), &args);
  } else if (!strcmp(op, "delete_property")) {
    result = call_closure(e, TEMP(e, BUILTIN, ZX_BUILTIN_REFLECT_DELETE), &args);
  } else if (!strcmp(op, "get_prototype")) {
    result = call_closure(e, TEMP(e, BUILTIN, ZX_BUILTIN_REFLECT_PROTOTYPE), &args);
  } else if (!strcmp(op, "set_prototype")) {
    result = call_closure(e, TEMP(e, BUILTIN, ZX_BUILTIN_REFLECT_SET_PROTOTYPE), &args);
  } else if (!strcmp(op, "new_bytes") || !strcmp(op, "new_data_view")) {
    uint32_t constructor = TEMP(e, BUILTIN, ZX_BUILTIN_NUMERIC_ARRAY);
    unsigned kind = !strcmp(op, "new_bytes") ? ZX_TA_U8 : ZX_TA_DATA_VIEW;
    result = TEMP(e, CALL, constructor, number(e, kind), number(e, ZX_TA_NEW), a);
  } else if (!strcmp(op, "partial")) {
    result = helper_call(e, HELPER_VALUE_PARTIAL, args.data, args.count);
  } else if (!strcmp(op, "bind")) {
    result = helper_call(e, HELPER_VALUE_BIND, args.data, args.count);
  } else if (!strcmp(op, "json_parse_safe") || !strcmp(op, "json_stringify")) {
    result = call_closure(e, TEMP(e, BUILTIN, !strcmp(op, "json_parse_safe") ? 17 : 16),
                          &args);
  } else if (!strcmp(op, "complex")) {
    result = complex_value(e, expr->type, a, b);
  } else if (!strcmp(op, "imag")) {
    result = component(e, a, "imag");
  } else if (!strcmp(op, "c_setjmp")) {
    uint32_t site = const32(e, e->continuations.count / 2);
    uint32_t saved = TEMP(e, ARRAY, e->frame, site);
    array_set(e, pointer_block(e, a), slot_of(e, pointer_offset(e, a)), saved);
    result = const32(e, 0);
    words_push(&e->continuations, here(e));
    words_push(&e->continuations, result);
  } else if (!strcmp(op, "c_longjmp")) {
    uint32_t saved =
        array_get(e, pointer_block(e, a), slot_of(e, pointer_offset(e, a)));
    uint32_t pending = TEMP(e, ARRAY, saved, b);
    EMIT(e, GLOBAL_SET, e->m->shared_module, SLOT_JUMP, pending);
    words_push(&e->unwind, jump(e));
    result = undefined_value(e);
  } else if (!strcmp(op, "c_terminate") || !strcmp(op, "c_environment") ||
             !strcmp(op, "c_system")) {
    unsigned id = !strcmp(op, "c_terminate")     ? ZX_BUILTIN_C_TERMINATE
                  : !strcmp(op, "c_environment") ? ZX_BUILTIN_C_ENVIRONMENT
                                                 : ZX_BUILTIN_C_SYSTEM;
    result = call_closure(e, TEMP(e, BUILTIN, id), &args);
  } else if (!strcmp(op, "c_clock")) {
    result = call_closure(e, TEMP(e, BUILTIN, ZX_BUILTIN_C_CLOCK), &args);
  } else if (!strcmp(op, "c_stream")) {
    result = call_closure(e, TEMP(e, BUILTIN, ZX_BUILTIN_C_STREAM), &args);
  } else if (!strcmp(op, "random_id")) {
    result = call_closure(e, TEMP(e, BUILTIN, 26), &args);
  } else if (!strcmp(op, "now") || !strcmp(op, "local_time") ||
             !strcmp(op, "host_locale") || !strcmp(op, "ui_capabilities") ||
             !strcmp(op, "viewport") || !strcmp(op, "bounds") || !strcmp(op, "focus") ||
             !strcmp(op, "focus_caret")) {
    unsigned builtin = !strcmp(op, "host_locale")       ? ZX_BUILTIN_HOST_LOCALE
                       : !strcmp(op, "now")             ? 18
                       : !strcmp(op, "local_time")      ? 25
                       : !strcmp(op, "ui_capabilities") ? ZX_BUILTIN_UI_CAPABILITIES
                       : !strcmp(op, "viewport")        ? 27
                       : !strcmp(op, "bounds")          ? 28
                                                        : ZX_BUILTIN_FOCUS;
    result = call_closure(e, TEMP(e, BUILTIN, builtin), &args);
  } else if (!strcmp(op, "typeof")) {
    result = call_closure(e, TEMP(e, BUILTIN, 19), &args);
  } else if (!strcmp(op, "is_array")) {
    result = branch_select(e, call_closure(e, TEMP(e, BUILTIN, 20), &args));
  } else if (!strcmp(op, "char")) {
    result = call_closure(e, TEMP(e, BUILTIN, 22), &args);
  } else if (!strcmp(op, "char_code")) {
    result = fresh(e);
    EMIT(e, METHOD, result, a, name_index(e, "charCodeAt"), b);
  } else if (!strcmp(op, "throw")) {
    EMIT(e, THROW, a);
    result = undefined_value(e);
  } else if (!strcmp(op, "print")) {
    result = call_closure(e, TEMP(e, BUILTIN, 0), &args);
  } else if (!strcmp(op, "call")) {
    result = TEMP(e, CALL_SPREAD, a, b, TEMP(e, BOOLEAN, 1));
  } else if (!strncmp(op, "call", 4) && strlen(op) == 5 && op[4] >= '0' &&
             op[4] <= '3') {
    CWords call_args = {.data = args.data + 1, .count = args.count - 1};
    result = call_closure(e, a, &call_args);
  } else {
    c99_error(e->m->c, expr->line, expr->file, "unknown ZX value operation '%s'", op);
  }
  words_free(&args);
  return result;
}

/* A condition consumes truth directly. Only a comparison used as a C value
 * must materialize a numeric 0 or 1. Floating conditions still compare with
 * zero explicitly because C treats NaN as true. */
static uint32_t typed_condition(Emit *e, CExpr *expr);

static uint32_t branch_condition(Emit *e, CExpr *expr) {
  if (e->typed) {
    return typed_condition(e, expr);
  }
  if (expr->kind == CX_BINARY && c99_is_arithmetic(expr->a->type) &&
      c99_is_arithmetic(expr->b->type) && !c99_is_wide_integer(expr->a->type) &&
      !c99_is_wide_integer(expr->b->type) && !c99_is_complex(expr->a->type) &&
      !c99_is_complex(expr->b->type)) {
    int op = expr->op;
    int raw = op == C_TOK_EQUAL           ? BIN_EQ
              : op == C_TOK_NOT_EQUAL     ? BIN_NE
              : op == '<'                 ? BIN_LT
              : op == '>'                 ? BIN_GT
              : op == C_TOK_LESS_EQUAL    ? BIN_LE
              : op == C_TOK_GREATER_EQUAL ? BIN_GE
                                          : -1;
    if (raw >= 0) {
      uint32_t left = expression(e, expr->a);
      uint32_t right = expression(e, expr->b);
      return TEMP(e, BINARY, (uint32_t)raw, left, right);
    }
  }
  uint32_t value = expression(e, expr);
  if (c99_is_integer(expr->type) && !c99_is_wide_integer(expr->type)) {
    return value;
  }
  if (expr->type->kind == C_FLOAT || expr->type->kind == C_DOUBLE) {
    return TEMP(e, BINARY, BIN_NE, value, const32(e, 0.0));
  }
  return truth_of(e, value, expr->type);
}

/* Count expression nodes, not the declarations referenced by names or members.
 * Bound both individual expansions and total growth in the calling function. */
static int small_wide_result(CExpr *expr, CFn *fn, unsigned *budget) {
  if (!expr) {
    return 1;
  }
  if (!*budget) {
    return 0;
  }
  --*budget;
  switch (expr->kind) {
  case CX_INT:
  case CX_FLOAT:
    return 1;
  case CX_NAME:
    return ((CVar *)expr->cast)->function != fn;
  case CX_CAST:
  case CX_MEMBER:
  case CX_UNARY:
    return small_wide_result(expr->a, fn, budget);
  case CX_CALL:
    if (expr->a->kind != CX_NAME || !((CVar *)expr->a->cast)->function) {
      return 0;
    }
    for (CExpr *arg = expr->args; arg; arg = arg->next) {
      if (!small_wide_result(arg, fn, budget)) {
        return 0;
      }
    }
    return small_wide_result(expr->a, fn, budget);
  case CX_BINARY:
    if (expr->op == '/' || expr->op == '%') {
      return 0;
    }
    /* fall through */
  case CX_LOGICAL:
  case CX_CONDITIONAL:
  case CX_INDEX:
    return small_wide_result(expr->a, fn, budget) &&
           small_wide_result(expr->b, fn, budget) &&
           small_wide_result(expr->c, fn, budget);
  default:
    return 0;
  }
}

static unsigned wide_call_cost(CFn *fn, CExpr *args) {
  if (!fn || !fn->is_static || !c99_is_wide_integer(fn->type->base) ||
      fn->type->variadic || fn->type->param_count > WIDE_PARAMS || !fn->body ||
      fn->body->kind != CS_BLOCK) {
    return 0;
  }
  CStmt *ret = fn->body->list;
  if (!ret || ret->kind != CS_RETURN || !ret->expr || ret->next) {
    return 0;
  }
  size_t n = 0;
  for (CVar *v = fn->params; v; v = v->next) {
    if (v->address_taken || !c99_is_integer(v->type) || c99_is_wide_integer(v->type)) {
      return 0;
    }
    ++n;
  }
  unsigned left = WIDE_NODES;
  if (n != fn->type->param_count || n != argument_count(args) ||
      !small_wide_result(ret->expr, fn, &left)) {
    return 0;
  }
  return WIDE_NODES - left + (unsigned)n;
}

/* A small static helper can build its integer pair in the caller. Word reads
 * then use the original scalars, while a result that escapes still gets the
 * ordinary ABI object. Leave the callable definition intact for indirect calls. */
static int inline_wide_call(Emit *e, CFn *fn, CExpr *args, uint32_t *result) {
  if (!e->fn || e->fn == fn || e->inlining || e->m->nonlocal_jumps ||
      !e->fn->wide_cost || e->fn->wide_cost > WIDE_GROWTH ||
      !wide_call_cost(fn, args)) {
    return 0;
  }
  e->inlining = 1;
  /* The parser has already converted arguments to their parameter types.
   * Evaluate once into fresh registers before rebinding any formal. */
  uint32_t saved[WIDE_PARAMS], inputs[WIDE_PARAMS];
  size_t i = 0;
  for (CExpr *arg = args; arg; arg = arg->next) {
    uint32_t value = expression(e, arg);
    inputs[i++] = TEMP(e, MOVE, value);
  }
  i = 0;
  for (CVar *v = fn->params; v; v = v->next) {
    saved[i] = v->reg;
    v->reg = inputs[i++];
  }
  CStmt *ret = fn->body->list;
  uint32_t value = expression(e, ret->expr);
  *result = convert(e, value, ret->expr->type, fn->type->base);
  i = 0;
  for (CVar *v = fn->params; v; v = v->next) {
    v->reg = saved[i++];
  }
  e->inlining = 0;
  return 1;
}

/* ---------- typed scalar lowering ---------- */

/* A C arithmetic value in a typed register. Integers narrower than a word
 * keep their canonical sign- or zero-extended value in an i32. */
static uint32_t typed_kind(CType *t) {
  switch (t->kind) {
  case C_LONG:
  case C_ULONG:
  case C_LLONG:
  case C_ULLONG:
    return V3_I64;
  case C_FLOAT:
    return V3_F32;
  case C_DOUBLE:
    return V3_F64;
  default:
    return V3_I32;
  }
}

static int typed_float(CType *t) {
  return t->kind == C_FLOAT || t->kind == C_DOUBLE;
}

static int typed_signed(CType *t) {
  return !t->is_unsigned && t->kind != C_BOOL;
}

static uint32_t typed_const(Emit *e, uint32_t type, uint64_t bits) {
  return TEMP(e, TYPED_CONST, type, (uint32_t)bits, (uint32_t)(bits >> 32));
}

static uint32_t typed_integer(Emit *e, CType *t, uint64_t bits) {
  size_t width = c99_width(t);
  if (t->kind == C_BOOL) {
    bits = bits != 0;
  } else if (width < 8) {
    uint64_t mask = (UINT64_C(1) << (width * 8)) - 1;
    bits &= mask;
    if (typed_signed(t) && ((bits >> (width * 8 - 1)) & 1)) {
      bits |= ~mask;
    }
    bits = (uint32_t)bits;
  }
  return typed_const(e, typed_kind(t), bits);
}

static uint32_t typed_number(Emit *e, CType *t, double value) {
  if (t->kind == C_FLOAT) {
    float f = (float)value;
    uint32_t bits;
    memcpy(&bits, &f, sizeof bits);
    return typed_const(e, V3_F32, bits);
  }
  if (t->kind == C_DOUBLE) {
    uint64_t bits;
    memcpy(&bits, &value, sizeof bits);
    return typed_const(e, V3_F64, bits);
  }
  return typed_integer(e, t, (uint64_t)(int64_t)value);
}

static uint32_t typed_zero(Emit *e, CType *t) {
  return typed_const(e, typed_kind(t), 0);
}

static uint32_t typed_op(Emit *e, uint32_t type, uint32_t op, uint32_t a, uint32_t b) {
  return TEMP(e, TYPED, type, op, a, b);
}

static uint32_t typed_compare(Emit *e, uint32_t type, uint32_t predicate, uint32_t a,
                              uint32_t b) {
  return TEMP(e, TYPED_COMPARE, type, predicate, a, b);
}

static uint32_t typed_convert(Emit *e, uint32_t mode, uint32_t from, uint32_t to,
                              uint32_t v) {
  return TEMP(e, TYPED_CONVERT, mode, from, to, v);
}

/* A comparison or truth value as the C int 0 or 1. */
static uint32_t typed_truth(Emit *e, uint32_t condition) {
  return TEMP(e, TYPED_SELECT, condition, typed_const(e, V3_I32, 1),
              typed_const(e, V3_I32, 0));
}

static uint32_t typed_nonzero(Emit *e, uint32_t v, CType *t) {
  uint32_t type = typed_kind(t);
  return typed_compare(e, type, 1, v, typed_const(e, type, 0));
}

static uint32_t typed_narrow(Emit *e, uint32_t v, CType *to) {
  if (to->kind == C_BOOL) {
    return typed_truth(e, typed_compare(e, V3_I32, 1, v, typed_const(e, V3_I32, 0)));
  }
  size_t width = c99_width(to);
  if (width >= 4) {
    return v;
  }
  uint32_t bits = (uint32_t)width * 8;
  if (to->is_unsigned) {
    return typed_op(e, V3_I32, V3_BAND, v,
                    typed_const(e, V3_I32, (UINT32_C(1) << bits) - 1));
  }
  uint32_t shift = typed_const(e, V3_I32, 32 - bits);
  return typed_op(e, V3_I32, V3_ASHR, typed_op(e, V3_I32, V3_SHL, v, shift), shift);
}

/* C conversions between arithmetic types. Out-of-range floating conversions
 * trap where C leaves them undefined. */
static int linear_cast(Emit *e, uint32_t v, CType *from, CType *to, uint32_t *out);

static uint32_t typed_cast(Emit *e, uint32_t v, CType *from, CType *to) {
  uint32_t linear;
  if (e->m->linear && linear_cast(e, v, from, to, &linear)) {
    return linear;
  }
  if (to->kind == C_BOOL) {
    return from->kind == C_BOOL ? v : typed_truth(e, typed_nonzero(e, v, from));
  }
  uint32_t source = typed_kind(from), target = typed_kind(to);
  if (typed_float(from)) {
    if (typed_float(to)) {
      return source == target
                 ? v
                 : typed_convert(e, target == V3_F64 ? 7 : 8, source, target, v);
    }
    if (target == V3_I64) {
      return typed_convert(e, to->is_unsigned ? 6 : 5, source, V3_I64, v);
    }
    int word = to->is_unsigned && c99_width(to) == 4;
    return typed_narrow(e, typed_convert(e, word ? 6 : 5, source, V3_I32, v), to);
  }
  if (typed_float(to)) {
    return typed_convert(e, typed_signed(from) ? 3 : 4, source, target, v);
  }
  if (target == V3_I64) {
    return source == V3_I64
               ? v
               : typed_convert(e, typed_signed(from) ? 1 : 2, V3_I32, V3_I64, v);
  }
  if (source == V3_I64) {
    return typed_narrow(e, typed_convert(e, 0, V3_I64, V3_I32, v), to);
  }
  if (c99_width(to) < c99_width(from) || to->is_unsigned != from->is_unsigned) {
    return typed_narrow(e, v, to);
  }
  return v;
}

static int typed_comparison(int op) {
  return op == C_TOK_EQUAL || op == C_TOK_NOT_EQUAL || op == '<' || op == '>' ||
         op == C_TOK_LESS_EQUAL || op == C_TOK_GREATER_EQUAL;
}

/* Operands already share the usual arithmetic type. A comparison yields a
 * bool register; every other operator yields a value of that type. */
static uint32_t typed_binary(Emit *e, int op, uint32_t a, uint32_t b, CType *type) {
  uint32_t kind = typed_kind(type);
  int floating = typed_float(type), u = type->is_unsigned;
  uint32_t code;
  switch (op) {
  case '+':
    code = V3_ADD;
    break;
  case '-':
    code = V3_SUB;
    break;
  case '*':
    code = V3_MUL;
    break;
  case '/':
    code = floating ? V3_DIV : u ? V3_UDIV : V3_SDIV;
    break;
  case '%':
    code = u ? V3_UREM : V3_SREM;
    break;
  case '&':
    code = V3_BAND;
    break;
  case '|':
    code = V3_BOR;
    break;
  case '^':
    code = V3_XOR;
    break;
  case C_TOK_SHIFT_LEFT:
    code = V3_SHL;
    break;
  case C_TOK_SHIFT_RIGHT:
    code = u ? V3_LSHR : V3_ASHR;
    break;
  default: {
    uint32_t base = floating ? 10 : u ? 6 : 2;
    uint32_t predicate = op == C_TOK_EQUAL           ? 0
                         : op == C_TOK_NOT_EQUAL     ? 1
                         : op == '<'                 ? base
                         : op == C_TOK_LESS_EQUAL    ? base + 1
                         : op == '>'                 ? base + 2
                         : op == C_TOK_GREATER_EQUAL ? base + 3
                                                     : UINT32_MAX;
    if (predicate == UINT32_MAX) {
      c99_error(e->m->c, 0, e->m->module->path, "binary operator %d is not typed", op);
    }
    return typed_compare(e, kind, predicate, a, b);
  }
  }
  return typed_op(e, kind, code, a, b);
}

static uint32_t typed_increment(Emit *e, uint32_t v, CType *type, int up) {
  uint32_t kind = typed_kind(type);
  uint32_t one =
      typed_float(type) ? typed_number(e, type, 1.0) : typed_const(e, kind, 1);
  uint32_t value = typed_op(e, kind, up ? V3_ADD : V3_SUB, v, one);
  return kind == V3_I32 ? typed_narrow(e, value, type) : value;
}

static uint32_t typed_value(Emit *e, CExpr *expr);
static int linear_special(Emit *e, CExpr *x, uint32_t *out);
static int linear_dynamic(CType *t);
static int linear_pointer_operands(CExpr *x);
static uint32_t linear_compare(Emit *e, CExpr *x);
static uint32_t linear_dynamic_truth(Emit *e, uint32_t v);

static uint32_t typed_condition(Emit *e, CExpr *expr) {
  if (e->m->linear && c99_is_complex(expr->type)) {
    uint32_t truth = typed_cast(e, typed_value(e, expr), expr->type, c99_int_type(C_BOOL));
    return typed_compare(e, V3_I32, 1, truth, typed_const(e, V3_I32, 0));
  }
  if (e->m->linear && linear_dynamic(expr->type)) {
    uint32_t truth = linear_dynamic_truth(e, typed_value(e, expr));
    return typed_compare(e, V3_I32, 1, truth, typed_const(e, V3_I32, 0));
  }
  if (e->m->linear && expr->kind == CX_BINARY && typed_comparison(expr->op) &&
      (c99_is_complex(expr->a->type) || c99_is_complex(expr->b->type))) {
    return typed_nonzero(e, typed_value(e, expr), expr->type);
  }
  if (e->m->linear && expr->kind == CX_BINARY && typed_comparison(expr->op) &&
      linear_pointer_operands(expr)) {
    return linear_compare(e, expr);
  }
  if (expr->kind == CX_BINARY && typed_comparison(expr->op)) {
    uint32_t a = typed_value(e, expr->a);
    uint32_t b = typed_value(e, expr->b);
    return typed_binary(e, expr->op, a, b, expr->a->type);
  }
  return typed_nonzero(e, typed_value(e, expr), expr->type);
}

static uint32_t typed_value(Emit *e, CExpr *expr) {
  uint32_t linear;
  if (e->m->linear && linear_special(e, expr, &linear)) {
    return linear;
  }
  switch (expr->kind) {
  case CX_INT:
    return typed_integer(e, expr->type, expr->integer);
  case CX_FLOAT:
    return typed_number(e, expr->type, expr->number);
  case CX_NAME: {
    CVar *var = (CVar *)expr->cast;
    if (var->storage == 4) {
      return typed_integer(e, expr->type, (uint64_t)var->enum_value);
    }
    return var->reg;
  }
  case CX_UNARY: {
    if (expr->op == '!') {
      return typed_truth(e, typed_compare(e, typed_kind(expr->a->type), 0,
                                          typed_value(e, expr->a),
                                          typed_zero(e, expr->a->type)));
    }
    if (expr->op == C_TOK_INCREMENT || expr->op == C_TOK_DECREMENT) {
      CVar *var = (CVar *)expr->a->cast;
      uint32_t updated =
          typed_increment(e, var->reg, expr->type, expr->op == C_TOK_INCREMENT);
      move(e, var->reg, updated);
      return updated;
    }
    uint32_t v = typed_cast(e, typed_value(e, expr->a), expr->a->type, expr->type);
    uint32_t kind = typed_kind(expr->type);
    if (expr->op == '-') {
      return typed_op(e, kind, V3_NEG, v, v);
    }
    if (expr->op == '~') {
      uint32_t ones = typed_const(e, kind, kind == V3_I64 ? UINT64_MAX : UINT32_MAX);
      return typed_narrow(e, typed_op(e, kind, V3_XOR, v, ones), expr->type);
    }
    return v;
  }
  case CX_POSTFIX: {
    CVar *var = (CVar *)expr->a->cast;
    uint32_t old = fresh(e);
    move(e, old, var->reg);
    move(e, var->reg, typed_increment(e, old, expr->type, expr->op == C_TOK_INCREMENT));
    return old;
  }
  case CX_BINARY: {
    uint32_t a = typed_value(e, expr->a);
    uint32_t b = typed_value(e, expr->b);
    if (typed_comparison(expr->op)) {
      return typed_truth(e, typed_binary(e, expr->op, a, b, expr->a->type));
    }
    if (expr->op == C_TOK_SHIFT_LEFT || expr->op == C_TOK_SHIFT_RIGHT) {
      b = typed_cast(e, b, expr->b->type, expr->a->type);
    }
    return typed_binary(e, expr->op, a, b, expr->type);
  }
  case CX_LOGICAL: {
    int is_and = expr->op == C_TOK_LOGICAL_AND;
    uint32_t result = fresh(e);
    move(e, result, typed_const(e, V3_I32, is_and ? 0 : 1));
    uint32_t left = typed_condition(e, expr->a);
    uint32_t left_decides = EMIT(e, BRANCH, left, 0);
    uint32_t done = 0;
    if (!is_and) {
      done = jump(e);
      patch(e, left_decides, 1, here(e));
    }
    move(e, result, typed_truth(e, typed_condition(e, expr->b)));
    if (is_and) {
      patch(e, left_decides, 1, here(e));
    } else {
      patch(e, done, 0, here(e));
    }
    return result;
  }
  case CX_CONDITIONAL: {
    uint32_t condition = typed_condition(e, expr->a);
    uint32_t result = fresh(e);
    uint32_t skip_then = EMIT(e, BRANCH, condition, 0);
    if (expr->type->kind == C_VOID) {
      typed_value(e, expr->b);
      uint32_t done = jump(e);
      patch(e, skip_then, 1, here(e));
      typed_value(e, expr->c);
      patch(e, done, 0, here(e));
      return result;
    }
    move(e, result, typed_value(e, expr->b));
    uint32_t done = jump(e);
    patch(e, skip_then, 1, here(e));
    move(e, result, typed_value(e, expr->c));
    patch(e, done, 0, here(e));
    return result;
  }
  case CX_ASSIGN: {
    CVar *var = (CVar *)expr->a->cast;
    CType *target = expr->a->type;
    if (expr->op == '=') {
      move(e, var->reg, typed_cast(e, typed_value(e, expr->b), expr->b->type, target));
      return var->reg;
    }
    int shift = expr->op == C_TOK_SHIFT_LEFT || expr->op == C_TOK_SHIFT_RIGHT;
    CType *operation = shift ? c99_promote(e->m->c, target) : expr->b->type;
    uint32_t old = typed_cast(e, var->reg, target, operation);
    uint32_t right = typed_value(e, expr->b);
    if (shift) {
      right = typed_cast(e, right, expr->b->type, operation);
    }
    uint32_t updated = typed_binary(e, expr->op, old, right, operation);
    move(e, var->reg, typed_cast(e, updated, operation, target));
    return var->reg;
  }
  case CX_CAST:
    if (expr->cast->kind == C_VOID) {
      typed_value(e, expr->a);
      return undefined_value(e);
    }
    return typed_cast(e, typed_value(e, expr->a), expr->a->type, expr->cast);
  case CX_COMMA:
    typed_value(e, expr->a);
    return typed_value(e, expr->b);
  case CX_CALL: {
    CFn *callee = ((CVar *)expr->a->cast)->function;
    CWords args = {0};
    words_push(&args, callee->typed_index);
    size_t i = 0;
    for (CExpr *item = expr->args; item; item = item->next, ++i) {
      uint32_t v = typed_value(e, item);
      words_push(&args, typed_cast(e, v, item->type, callee->type->params[i]));
    }
    uint32_t value = temporary(e, ZX_OP_DIRECT, args.data, args.count);
    words_free(&args);
    return value;
  }
  default:
    c99_error(e->m->c, expr->line, expr->file, "internal: untyped expression kind %d",
              expr->kind);
  }
}

static int typed_unit_function(C99 *c, CFn *fn) {
  for (CFn *other = c->functions; other; other = other->next) {
    if (other == fn) {
      return 1;
    }
  }
  return 0;
}

/* A caller in this unit enters a typed body directly. Each argument converts
 * from its canonical Number exactly as the entry adapter would. */
static uint32_t typed_direct(Emit *e, CFn *fn, CExpr *args) {
  CType *real = c99_int_type(C_DOUBLE);
  CWords words = {0};
  words_push(&words, fn->typed_index);
  size_t i = 0;
  for (CExpr *item = args; item; item = item->next, ++i) {
    CType *parameter = fn->type->params[i];
    uint32_t v = convert(e, expression(e, item), item->type, parameter);
    uint32_t number = TEMP(e, TYPED_UNBOX, V3_F64, v);
    words_push(&words, typed_cast(e, number, real, parameter));
  }
  uint32_t value = temporary(e, ZX_OP_DIRECT, words.data, words.count);
  words_free(&words);
  CType *result = fn->type->base;
  return result->kind == C_VOID ? undefined_value(e)
                                : typed_cast(e, value, result, real);
}

/* ---------- linear C memory ---------- */

/* In linear mode every C function has a typed body over the runtime's linear
   memory. A pointer is an i32 byte offset and an aggregate value is the
   address of its first byte. Only zx_value and function values stay
   dynamic; a null function pointer is the Number 0. */

static uint32_t linear_value(Emit *e, CExpr *x);
static uint32_t linear_address(Emit *e, CExpr *x);
static void linear_init(Emit *e, uint32_t base, CType *type, CExpr *init);
static void normal_termination(Emit *e);
static void clear_above(Emit *e, uint32_t watermark);
static void emit_unwind(Emit *e);

static _Noreturn void linear_unsupported(Emit *e, CExpr *x, const char *what) {
  c99_error(e->m->c, x ? x->line : e->line, x ? x->file : e->m->module->path,
            "%s is not supported in linear C memory yet", what);
}

static int linear_dynamic(CType *t) {
  return t->kind == C_VALUE || function_pointer(t);
}

static int linear_aggregate(CType *t) {
  return t->kind == C_RECORD || t->kind == C_ARRAY;
}

static int linear_address_type(CType *t) {
  return (t->kind == C_POINTER && !function_pointer(t)) || linear_aggregate(t);
}

static CType *linear_word(void) {
  return c99_int_type(C_UINT);
}

/* A complex value is an immutable {real, imag} object, as in scalar code. */
static uint32_t linear_kind(Emit *e, CType *t) {
  (void)e;
  if (linear_dynamic(t) || c99_is_complex(t)) {
    return V3_DYN;
  }
  return linear_address_type(t) ? V3_I32 : typed_kind(t);
}

static uint32_t linear_word_const(Emit *e, uint32_t value) {
  return typed_const(e, V3_I32, value);
}

static uint32_t linear_offset(Emit *e, uint32_t address, size_t offset) {
  return offset ? typed_op(e, V3_I32, V3_ADD, address,
                           linear_word_const(e, (uint32_t)offset))
                : address;
}

static uint32_t linear_memory(Emit *e, unsigned op, uint32_t a, uint32_t b,
                              uint32_t c) {
  return TEMP(e, TYPED_MEMORY, op, a, b, c);
}

static uint32_t linear_zero(Emit *e, CType *t) {
  if (linear_dynamic(t)) {
    return number(e, 0.0);
  }
  if (c99_is_complex(t)) {
    return complex_value(e, t, number(e, 0.0), number(e, 0.0));
  }
  return typed_zero(e, linear_address_type(t) ? linear_word() : t);
}

/* Automatic objects in memory live in the function's shadow stack frame. */
static uint32_t linear_frame(Emit *e, CType *type) {
  if (!e->frame_reg) {
    linear_unsupported(e, NULL, "an object with automatic storage here");
  }
  size_t bytes = c99_sizeof(e->m->c, type), align = c99_align(type);
  if (align > 16) {
    align = 16;
  }
  size_t offset = (e->frame_bytes + align - 1) / align * align;
  e->frame_bytes = offset + (bytes ? bytes : 1);
  return linear_offset(e, e->frame_reg, offset);
}

/* Another unit's static area exists once its initializer has run. */
static uint32_t linear_unit_base(Emit *e, C99 *unit) {
  if (!unit || unit == e->m->c) {
    e->static_used = 1;
    return e->static_reg;
  }
  return TEMP(e, DIRECT, unit->function_base + unit->function_count + 1);
}

static uint32_t linear_static(Emit *e, CVar *var) {
  CVar *def = var->definition ? var->definition : var;
  if (def->slot < 0) {
    c99_error(e->m->c, var->line, var->file,
              "undefined reference to data symbol '%s' in portable ZX image",
              var->name);
  }
  return linear_offset(e, linear_unit_base(e, def->unit), (size_t)def->slot);
}

static uint32_t linear_load_kind(Emit *e, CType *t) {
  if (linear_dynamic(t)) {
    return ZX_LOAD_VALUE;
  }
  if (c99_is_complex(t)) {
    linear_unsupported(e, NULL, "a complex value");
  }
  if (t->kind == C_POINTER) {
    return ZX_LOAD_POINTER;
  }
  if (t->kind == C_FLOAT || t->kind == C_DOUBLE) {
    return t->kind == C_FLOAT ? ZX_LOAD_F32 : ZX_LOAD_F64;
  }
  size_t width = c99_width(t);
  int u = t->is_unsigned || t->kind == C_BOOL;
  return width == 1   ? (u ? ZX_LOAD_U8 : ZX_LOAD_S8)
         : width == 2 ? (u ? ZX_LOAD_U16 : ZX_LOAD_S16)
         : width == 8 ? ZX_LOAD_I64
                      : ZX_LOAD_I32;
}

static uint32_t linear_store_kind(Emit *e, CType *t) {
  if (linear_dynamic(t)) {
    return ZX_STORE_VALUE;
  }
  if (c99_is_complex(t)) {
    linear_unsupported(e, NULL, "a complex value");
  }
  if (t->kind == C_POINTER) {
    return ZX_STORE_POINTER;
  }
  if (t->kind == C_FLOAT || t->kind == C_DOUBLE) {
    return t->kind == C_FLOAT ? ZX_STORE_F32 : ZX_STORE_F64;
  }
  size_t width = c99_width(t);
  return width == 1   ? ZX_STORE_I8
         : width == 2 ? ZX_STORE_I16
         : width == 8 ? ZX_STORE_I64
                      : ZX_STORE_I32;
}

/* The real and imaginary parts as f64 from a complex value. */
static uint32_t linear_part(Emit *e, uint32_t v, const char *key) {
  return TEMP(e, TYPED_UNBOX, V3_F64, component(e, v, key));
}

static uint32_t linear_load(Emit *e, uint32_t address, CType *t) {
  if (linear_aggregate(t)) {
    return address;
  }
  if (c99_is_complex(t)) {
    CType *part = c99_int_type(t->kind == C_FLOAT_COMPLEX ? C_FLOAT : C_DOUBLE);
    CType *real = c99_int_type(C_DOUBLE);
    size_t width = c99_width(part);
    uint32_t x = TEMP(e, TYPED_LOAD, linear_load_kind(e, part), address);
    uint32_t y = TEMP(e, TYPED_LOAD, linear_load_kind(e, part), linear_offset(e, address, width));
    return complex_value(e, t, typed_cast(e, x, part, real), typed_cast(e, y, part, real));
  }
  if (t->kind == C_FUNCTION || t->kind == C_VOID) {
    linear_unsupported(e, NULL, "loading a function or void object");
  }
  return TEMP(e, TYPED_LOAD, linear_load_kind(e, t), address);
}

/* Dynamic values carry their side-table entries to the destination. */
static void linear_copy(Emit *e, uint32_t to, uint32_t from, size_t bytes) {
  uint32_t size = linear_word_const(e, (uint32_t)bytes);
  linear_memory(e, ZX_MEMORY_COPY, to, from, size);
}

static void linear_store(Emit *e, uint32_t address, uint32_t v, CType *t) {
  if (c99_is_complex(t)) {
    CType *part = c99_int_type(t->kind == C_FLOAT_COMPLEX ? C_FLOAT : C_DOUBLE);
    CType *real = c99_int_type(C_DOUBLE);
    uint32_t x = typed_cast(e, linear_part(e, v, "real"), real, part);
    uint32_t y = typed_cast(e, linear_part(e, v, "imag"), real, part);
    EMIT(e, TYPED_STORE, linear_store_kind(e, part), address, x);
    EMIT(e, TYPED_STORE, linear_store_kind(e, part),
         linear_offset(e, address, c99_width(part)), y);
    return;
  }
  if (t->kind == C_RECORD) {
    linear_copy(e, address, v, c99_sizeof(e->m->c, t));
    return;
  }
  if (t->kind == C_ARRAY) {
    c99_error(e->m->c, 0, e->m->module->path, "arrays are not assignable");
  }
  EMIT(e, TYPED_STORE, linear_store_kind(e, t), address, v);
}

/* An int 0 or 1 from the truth of a dynamic value. */
static uint32_t linear_dynamic_truth(Emit *e, uint32_t v) {
  uint32_t result = fresh(e);
  move(e, result, linear_word_const(e, 0));
  uint32_t at = EMIT(e, BRANCH, v, 0);
  move(e, result, linear_word_const(e, 1));
  patch(e, at, 1, here(e));
  return result;
}

/* Conversions involving addresses and dynamic values. Arithmetic
   conversions return 0 and use the scalar rules. */
static int linear_cast(Emit *e, uint32_t v, CType *from, CType *to, uint32_t *out) {
  if (to->kind == C_VOID) {
    *out = v;
    return 1;
  }
  if (c99_is_complex(from) || c99_is_complex(to)) {
    CType *real = c99_int_type(C_DOUBLE);
    if (!c99_is_complex(from)) {
      uint32_t x = typed_cast(e, v, from, real);
      *out = complex_value(e, to, x, number(e, 0.0));
    } else if (!c99_is_complex(to)) {
      uint32_t x = linear_part(e, v, "real");
      if (to->kind == C_BOOL) {
        uint32_t y = linear_part(e, v, "imag");
        uint32_t zero = typed_const(e, V3_F64, 0);
        uint32_t either = typed_op(e, V3_I32, V3_BOR,
                                   typed_truth(e, typed_compare(e, V3_F64, 1, x, zero)),
                                   typed_truth(e, typed_compare(e, V3_F64, 1, y, zero)));
        *out = either;
      } else {
        *out = typed_cast(e, x, real, to);
      }
    } else {
      *out = from->kind == to->kind
                 ? v
                 : complex_value(e, to, linear_part(e, v, "real"), linear_part(e, v, "imag"));
    }
    return 1;
  }
  int fd = linear_dynamic(from), td = linear_dynamic(to);
  if (fd || td) {
    if (fd && td) {
      *out = v;
    } else if (td) {
      *out = number(e, 0.0);
    } else if (to->kind == C_BOOL) {
      *out = linear_dynamic_truth(e, v);
    } else {
      linear_unsupported(e, NULL, "converting a function or zx_value to an object");
    }
    return 1;
  }
  int fa = linear_address_type(from), ta = linear_address_type(to);
  if (!fa && !ta) {
    return 0;
  }
  if (fa && ta) {
    *out = v;
  } else if (fa) {
    *out = typed_cast(e, v, linear_word(), to);
  } else {
    *out = typed_cast(e, v, from, linear_word());
  }
  return 1;
}

/* A C value as a dynamic operand: numbers and addresses become f64. */
static uint32_t linear_box(Emit *e, uint32_t v, CType *t) {
  if (t->kind == C_VOID || linear_dynamic(t) || c99_is_complex(t)) {
    return v;
  }
  CType *source = linear_address_type(t) ? linear_word() : t;
  return typed_cast(e, v, source, c99_int_type(C_DOUBLE));
}

static uint32_t linear_unbox(Emit *e, uint32_t v, CType *t) {
  if (t->kind == C_VOID || linear_dynamic(t) || c99_is_complex(t)) {
    return v;
  }
  uint32_t real = TEMP(e, TYPED_UNBOX, V3_F64, v);
  CType *target = linear_address_type(t) ? linear_word() : t;
  return typed_cast(e, real, c99_int_type(C_DOUBLE), target);
}

/* Dynamic calls pass 64-bit integers as {lo, hi} words, as declared. */
static uint32_t linear_abi_box(Emit *e, uint32_t v, CType *t) {
  if (!c99_is_wide_integer(t)) {
    return linear_box(e, v, t);
  }
  CType *real = c99_int_type(C_DOUBLE);
  uint32_t shift = typed_const(e, V3_I64, 32);
  uint32_t lo = typed_convert(e, 0, V3_I64, V3_I32, v);
  uint32_t hi =
      typed_convert(e, 0, V3_I64, V3_I32, typed_op(e, V3_I64, V3_LSHR, v, shift));
  uint32_t parts[] = {name_index(e, "lo"), typed_cast(e, lo, linear_word(), real),
                      name_index(e, "hi"), typed_cast(e, hi, linear_word(), real)};
  return temporary(e, ZX_OP_OBJECT, parts, 4);
}

static uint32_t linear_abi_unbox(Emit *e, uint32_t v, CType *t) {
  if (!c99_is_wide_integer(t)) {
    return linear_unbox(e, v, t);
  }
  CType *real = c99_int_type(C_DOUBLE), *word = c99_int_type(C_ULLONG);
  uint32_t lo = typed_cast(e, TEMP(e, TYPED_UNBOX, V3_F64, component(e, v, "lo")), real,
                           word);
  uint32_t hi = typed_cast(e, TEMP(e, TYPED_UNBOX, V3_F64, component(e, v, "hi")), real,
                           word);
  uint32_t shift = typed_const(e, V3_I64, 32);
  return typed_op(e, V3_I64, V3_BOR, lo, typed_op(e, V3_I64, V3_SHL, hi, shift));
}

static uint32_t linear_text(Emit *e, CExpr *arg) {
  size_t length;
  const char *text = constant_ascii(arg, &length);
  if (text) {
    return TEMP(e, STRING, frontend_string(e->frontend, text, length));
  }
  uint32_t address = linear_value(e, arg);
  return linear_memory(e, ZX_MEMORY_TEXT, address, address, address);
}

/* A <zx.h> argument converted by its C type. */
static uint32_t linear_argument_value(Emit *e, CExpr *item) {
  CType *type = item->type;
  if (type->kind == C_VALUE) {
    return linear_value(e, item);
  }
  if (c99_is_arithmetic(type) && !c99_is_complex(type)) {
    return linear_box(e, linear_value(e, item), type);
  }
  if (function_pointer(type)) {
    return callback_value(e, item);
  }
  if (type->kind == C_POINTER && type->base->kind == C_CHAR) {
    return linear_text(e, item);
  }
  c99_error(e->m->c, item->line, item->file,
            "expected a ZX value, number, UTF-8 string or callback function");
}

static uint32_t linear_function(Emit *e, CVar *var) {
  CFn *fn = var->function;
  SourceModule *owner = e->m->module;
  if (!fn && var->storage != 1) {
    fn = linked_function(e->m->c, var->name, var->type, &owner);
  }
  if (!fn) {
    c99_error(e->m->c, 0, e->m->module->path,
              "undefined reference to '%s' in portable ZX image", var->name);
  }
  if (owner != e->m->module) {
    linear_unit_base(e, owner->c99);
  }
  return TEMP(e, GLOBAL_GET, (uint32_t)owner->index, (uint32_t)fn->slot);
}

/* A static scalar whose address is never taken lives in a typed module
   slot instead of memory, so native code can keep it in a register. */
static int linear_promotable(CVar *var) {
  CType *t = var->type;
  return var->storage == 1 && !var->address_taken && !(t->qualifiers & C_QUAL_VOLATILE) &&
         (!var->definition || var->definition == var) && (c99_is_arithmetic(t) || t->kind == C_POINTER || t->kind == C_ENUM ||
                              t->kind == C_VALUE) &&
         !c99_is_complex(t);
}

static uint32_t linear_slot(CVar *var) {
  CVar *def = var->definition ? var->definition : var;
  return def->storage == 1 ? def->pointer_slot : 0;
}

static uint32_t linear_variable(Emit *e, CVar *var) {
  if (var->storage == 0) {
    return var->reg;
  }
  if (var->storage == 1 || var->storage == 2) {
    return linear_static(e, var);
  }
  c99_error(e->m->c, var->line, var->file, "'%s' has no storage", var->name);
}

/* Bit-fields share a little-endian storage unit. */
static uint32_t linear_bits(Emit *e, uint32_t bits, CMember *member) {
  unsigned width = member->bit_width;
  if (width < 32) {
    bits = typed_op(e, V3_I32, V3_BAND, bits,
                    linear_word_const(e, UINT32_MAX >> (32 - width)));
    if (typed_signed(member->type)) {
      uint32_t shift = linear_word_const(e, 32 - width);
      bits = typed_op(e, V3_I32, V3_ASHR, typed_op(e, V3_I32, V3_SHL, bits, shift), shift);
    }
  }
  CType *source = typed_signed(member->type) ? c99_int_type(C_INT) : linear_word();
  return typed_cast(e, bits, source, member->type);
}

static uint32_t linear_bit_load(Emit *e, uint32_t address, CMember *member) {
  uint32_t raw = linear_load(e, address, bit_storage(member));
  uint32_t shift = linear_word_const(e, member->bit_offset);
  return linear_bits(e, typed_op(e, V3_I32, V3_LSHR, raw, shift), member);
}

static uint32_t linear_bit_store(Emit *e, uint32_t address, uint32_t value,
                                 CMember *member) {
  CType *storage = bit_storage(member);
  uint32_t bits = typed_cast(e, value, member->type, linear_word());
  uint32_t mask = (UINT32_MAX >> (32 - member->bit_width)) << member->bit_offset;
  uint32_t old = typed_op(e, V3_I32, V3_BAND, linear_load(e, address, storage),
                          linear_word_const(e, ~mask));
  uint32_t shifted = typed_op(e, V3_I32, V3_SHL, bits,
                              linear_word_const(e, member->bit_offset));
  shifted = typed_op(e, V3_I32, V3_BAND, shifted, linear_word_const(e, mask));
  linear_store(e, address, typed_op(e, V3_I32, V3_BOR, old, shifted), storage);
  return linear_bits(e, bits, member);
}

static uint32_t linear_scale(Emit *e, uint32_t index, CType *from, size_t stride) {
  index = typed_cast(e, index, from, linear_word());
  return stride == 1 ? index
                     : typed_op(e, V3_I32, V3_MUL, index,
                                linear_word_const(e, (uint32_t)stride));
}

static size_t linear_stride(Emit *e, CType *pointer) {
  size_t stride = c99_sizeof(e->m->c, pointer->base);
  return stride ? stride : 1;
}

/* Array decay changes an expression's type. The object itself has the
   declared member type or the element type of the indexed operand. */
static CExpr *linear_indexed(CExpr *x, CExpr **index) {
  int swap = !linear_address_type(x->a->type);
  *index = swap ? x->a : x->b;
  return swap ? x->b : x->a;
}

static CType *linear_object(CExpr *x) {
  CExpr *index;
  switch (x->kind) {
  case CX_MEMBER:
    return ((CMember *)x->b)->type;
  case CX_INDEX:
    return linear_indexed(x, &index)->type->base;
  case CX_UNARY:
    return x->op == '*' && (x->a->type->kind == C_POINTER || x->a->type->kind == C_ARRAY)
               ? x->a->type->base
               : x->type;
  default:
    return x->type;
  }
}

static uint32_t linear_address(Emit *e, CExpr *x) {
  switch (x->kind) {
  case CX_NAME: {
    CVar *var = (CVar *)x->cast;
    if (var->type->kind == C_FUNCTION) {
      break;
    }
    if (var->storage == 0 && !variable_memory(var)) {
      break;
    }
    return linear_variable(e, var);
  }
  case CX_STRING:
    return linear_value(e, x);
  case CX_UNARY:
    if (x->op != '*') {
      break;
    }
    return linear_value(e, x->a);
  case CX_INDEX: {
    CExpr *index, *pointer = linear_indexed(x, &index);
    uint32_t base = linear_value(e, pointer);
    uint32_t delta = linear_value(e, index);
    return typed_op(e, V3_I32, V3_ADD, base,
                    linear_scale(e, delta, index->type, linear_stride(e, pointer->type)));
  }
  case CX_MEMBER: {
    CMember *member = (CMember *)x->b;
    return linear_offset(e, linear_value(e, x->a), member->offset);
  }
  case CX_COMPOUND: {
    uint32_t address = linear_frame(e, x->cast);
    uint32_t zero = linear_word_const(e, 0);
    uint32_t size = linear_word_const(e, (uint32_t)c99_sizeof(e->m->c, x->cast));
    linear_memory(e, ZX_MEMORY_FILL, address, zero, size);
    linear_init(e, address, x->cast, x->b);
    return address;
  }
  default:
    if (linear_aggregate(x->type)) {
      return linear_value(e, x);
    }
    break;
  }
  c99_error(e->m->c, x->line, x->file, "expression has no address in linear C memory");
}

/* Pointer and function comparisons as a bool register. */
static uint32_t linear_compare(Emit *e, CExpr *x) {
  if (linear_dynamic(x->a->type) || linear_dynamic(x->b->type)) {
    if (x->op != C_TOK_EQUAL && x->op != C_TOK_NOT_EQUAL) {
      linear_unsupported(e, x, "ordering function pointers");
    }
    uint32_t a = linear_value(e, x->a), b = linear_value(e, x->b);
    a = linear_dynamic(x->a->type) ? a : number(e, 0.0);
    b = linear_dynamic(x->b->type) ? b : number(e, 0.0);
    uint32_t equal = TEMP(e, BINARY, BIN_EQ, a, b);
    uint32_t truth = linear_dynamic_truth(e, equal);
    return typed_compare(e, V3_I32, x->op == C_TOK_EQUAL ? 1 : 0, truth,
                         linear_word_const(e, 0));
  }
  uint32_t a = typed_cast(e, linear_value(e, x->a), x->a->type, linear_word());
  uint32_t b = typed_cast(e, linear_value(e, x->b), x->b->type, linear_word());
  return typed_binary(e, x->op, a, b, linear_word());
}

static int linear_pointer_operands(CExpr *x) {
  return linear_address_type(x->a->type) || linear_address_type(x->b->type) ||
         linear_dynamic(x->a->type) || linear_dynamic(x->b->type);
}

static uint32_t linear_binary(Emit *e, CExpr *x) {
  if (typed_comparison(x->op)) {
    return typed_truth(e, linear_compare(e, x));
  }
  int pa = linear_address_type(x->a->type), pb = linear_address_type(x->b->type);
  if (x->op == '-' && pa && pb) {
    uint32_t a = linear_value(e, x->a), b = linear_value(e, x->b);
    uint32_t difference = typed_op(e, V3_I32, V3_SUB, a, b);
    size_t stride = linear_stride(e, x->a->type);
    if (stride != 1) {
      difference = typed_op(e, V3_I32, V3_SDIV, difference,
                            linear_word_const(e, (uint32_t)stride));
    }
    return typed_cast(e, difference, c99_int_type(C_INT), x->type);
  }
  if ((x->op == '+' || x->op == '-') && (pa || pb)) {
    CExpr *pointer = pa ? x->a : x->b, *index = pa ? x->b : x->a;
    uint32_t base = linear_value(e, pointer);
    uint32_t delta = linear_scale(e, linear_value(e, index), index->type,
                                  linear_stride(e, x->type));
    return typed_op(e, V3_I32, x->op == '-' ? V3_SUB : V3_ADD, base, delta);
  }
  linear_unsupported(e, x, "this pointer operation");
}

/* The value after a compound assignment, from the old value. */
static uint32_t linear_combine(Emit *e, CExpr *x, uint32_t old, CType *type) {
  if (x->op == '=') {
    return typed_cast(e, linear_value(e, x->b), x->b->type, type);
  }
  if (linear_address_type(type)) {
    uint32_t delta = linear_scale(e, linear_value(e, x->b), x->b->type,
                                  linear_stride(e, type));
    return typed_op(e, V3_I32, x->op == '-' ? V3_SUB : V3_ADD, old, delta);
  }
  if (c99_is_complex(type) || c99_is_complex(x->b->type)) {
    CType *operation = c99_is_complex(x->b->type) ? x->b->type : type;
    uint32_t left = typed_cast(e, old, type, operation);
    uint32_t right = typed_cast(e, linear_value(e, x->b), x->b->type, operation);
    return typed_cast(e, complex_binary(e, x->op, left, right, operation), operation, type);
  }
  int shift = x->op == C_TOK_SHIFT_LEFT || x->op == C_TOK_SHIFT_RIGHT;
  CType *operation = shift ? c99_promote(e->m->c, type) : x->b->type;
  uint32_t left = typed_cast(e, old, type, operation);
  uint32_t right = linear_value(e, x->b);
  if (shift) {
    right = typed_cast(e, right, x->b->type, operation);
  }
  return typed_cast(e, typed_binary(e, x->op, left, right, operation), operation, type);
}

static uint32_t linear_assign(Emit *e, CExpr *x) {
  CExpr *target = x->a;
  CType *type = target->type;
  if (target->kind == CX_NAME && linear_slot((CVar *)target->cast)) {
    uint32_t module = (uint32_t)e->m->module->index, slot = linear_slot((CVar *)target->cast);
    uint32_t old = x->op == '=' ? 0 : TEMP(e, GLOBAL_GET, module, slot);
    uint32_t updated = linear_combine(e, x, old, type);
    EMIT(e, GLOBAL_SET, module, slot, updated);
    return updated;
  }
  if (target->kind == CX_NAME) {
    CVar *var = (CVar *)target->cast;
    if (var->storage == 0 && !variable_memory(var)) {
      uint32_t updated = linear_combine(e, x, var->reg, type);
      move(e, var->reg, updated);
      return var->reg;
    }
  }
  CMember *member = bit_member(target);
  uint32_t address = linear_address(e, target);
  if (member) {
    uint32_t old = x->op == '=' ? 0 : linear_bit_load(e, address, member);
    return linear_bit_store(e, address, linear_combine(e, x, old, member->type), member);
  }
  if (type->kind == C_RECORD) {
    linear_copy(e, address, linear_value(e, x->b), c99_sizeof(e->m->c, type));
    return address;
  }
  uint32_t old = x->op == '=' ? 0 : linear_load(e, address, type);
  uint32_t updated = linear_combine(e, x, old, type);
  linear_store(e, address, updated, type);
  return updated;
}

static uint32_t linear_step(Emit *e, uint32_t v, CType *type, int up) {
  if (c99_is_complex(type)) {
    return increment_value(e, v, type, up);
  }
  if (linear_address_type(type)) {
    return typed_op(e, V3_I32, up ? V3_ADD : V3_SUB, v,
                    linear_word_const(e, (uint32_t)linear_stride(e, type)));
  }
  return typed_increment(e, v, type, up);
}

static uint32_t linear_update(Emit *e, CExpr *target, int up, int postfix) {
  CType *type = target->type;
  if (target->kind == CX_NAME && linear_slot((CVar *)target->cast)) {
    uint32_t module = (uint32_t)e->m->module->index, slot = linear_slot((CVar *)target->cast);
    uint32_t old = TEMP(e, GLOBAL_GET, module, slot);
    uint32_t updated = linear_step(e, old, type, up);
    EMIT(e, GLOBAL_SET, module, slot, updated);
    return postfix ? old : updated;
  }
  if (target->kind == CX_NAME) {
    CVar *var = (CVar *)target->cast;
    if (var->storage == 0 && !variable_memory(var)) {
      if (!postfix) {
        move(e, var->reg, linear_step(e, var->reg, type, up));
        return var->reg;
      }
      uint32_t old = fresh(e);
      move(e, old, var->reg);
      move(e, var->reg, linear_step(e, old, type, up));
      return old;
    }
  }
  CMember *member = bit_member(target);
  uint32_t address = linear_address(e, target);
  if (member) {
    uint32_t old = linear_bit_load(e, address, member);
    uint32_t updated = linear_bit_store(e, address, linear_step(e, old, type, up), member);
    return postfix ? old : updated;
  }
  uint32_t old = linear_load(e, address, type);
  uint32_t updated = linear_step(e, old, type, up);
  linear_store(e, address, updated, type);
  return postfix ? old : updated;
}

/* strcmp and strncmp compare unsigned bytes up to the first difference. */
static uint32_t linear_string_compare(Emit *e, uint32_t a, uint32_t b, uint32_t limit) {
  uint32_t result = fresh(e), i = fresh(e);
  move(e, result, linear_word_const(e, 0));
  move(e, i, linear_word_const(e, 0));
  uint32_t top = here(e);
  uint32_t bounded = 0;
  if (limit) {
    bounded = EMIT(e, BRANCH, typed_compare(e, V3_I32, 6, i, limit), 0);
  }
  uint32_t ca = TEMP(e, TYPED_LOAD, ZX_LOAD_U8, typed_op(e, V3_I32, V3_ADD, a, i));
  uint32_t cb = TEMP(e, TYPED_LOAD, ZX_LOAD_U8, typed_op(e, V3_I32, V3_ADD, b, i));
  uint32_t differ = EMIT(e, BRANCH, typed_compare(e, V3_I32, 0, ca, cb), 0);
  uint32_t end = EMIT(e, BRANCH, typed_compare(e, V3_I32, 1, ca, linear_word_const(e, 0)), 0);
  move(e, i, typed_op(e, V3_I32, V3_ADD, i, linear_word_const(e, 1)));
  EMIT(e, JUMP, top);
  patch(e, differ, 1, here(e));
  uint32_t less = typed_compare(e, V3_I32, 6, ca, cb);
  move(e, result, TEMP(e, TYPED_SELECT, less, linear_word_const(e, UINT32_MAX),
                       linear_word_const(e, 1)));
  patch(e, end, 1, here(e));
  if (bounded) {
    patch(e, bounded, 1, here(e));
  }
  return result;
}

static uint32_t linear_argument(Emit *e, CExpr *args, size_t index, CType *type) {
  CExpr *arg = argument_at(args, index);
  if (!arg) {
    c99_error(e->m->c, e->line, e->m->module->path, "missing builtin argument");
  }
  return typed_cast(e, linear_value(e, arg), arg->type, type);
}

/* setjmp saves this activation's frame token and site in the jmp_buf as a
   dynamic value. longjmp unwinds through ordinary returns to that frame. */
static uint32_t linear_setjmp(Emit *e, CExpr *x) {
  uint32_t buffer = linear_value(e, x->args);
  uint32_t site = number(e, (double)(e->continuations.count / 2));
  EMIT(e, TYPED_STORE, ZX_STORE_VALUE, buffer, TEMP(e, ARRAY, e->frame, site));
  uint32_t result = fresh(e);
  move(e, result, linear_word_const(e, 0));
  words_push(&e->continuations, here(e));
  words_push(&e->continuations, result);
  return result;
}

static uint32_t linear_longjmp(Emit *e, CExpr *x) {
  uint32_t buffer = linear_value(e, x->args);
  CExpr *arg = x->args->next;
  CType *integer = c99_int_type(C_INT);
  uint32_t value = linear_box(e, typed_cast(e, linear_value(e, arg), arg->type, integer),
                              integer);
  uint32_t saved = TEMP(e, TYPED_LOAD, ZX_LOAD_VALUE, buffer);
  EMIT(e, GLOBAL_SET, e->m->shared_module, SLOT_JUMP, TEMP(e, ARRAY, saved, value));
  words_push(&e->unwind, jump(e));
  return undefined_value(e);
}

static uint32_t linear_intrinsic(Emit *e, CExpr *x, const char *name) {
  const char *op = name + 6;
  if (!strcmp(op, "literal_string")) {
    return linear_text(e, x->args);
  }
  if (!strcmp(op, "copy_words")) {
    linear_unsupported(e, x, name);
  }
  if (!strcmp(op, "c_setjmp")) {
    return linear_setjmp(e, x);
  }
  if (!strcmp(op, "c_longjmp")) {
    return linear_longjmp(e, x);
  }
  uint32_t v = value_intrinsic(e, x, name);
  if (x->type->kind != C_VALUE) {
    return linear_unbox(e, v, x->type);
  }
  CExpr *boxed = !strcmp(op, "number") ? x->args
                 : !strcmp(op, "box")  ? (x->args ? x->args->next : NULL)
                                       : NULL;
  if (boxed && c99_is_arithmetic(boxed->type)) {
    v = TEMP(e, UNARY, UNARY_POS, v);
  }
  return v;
}

/* Library and ZX value builtins. Returns 0 for an ordinary C function. */
static int linear_builtin(Emit *e, CExpr *x, CVar *var, uint32_t *out) {
  const char *name = var->name;
  if (var->function && !strcmp(name, "__zxv_decode_utf8") && x->args && !x->args->next) {
    *out = linear_text(e, x->args);
    return 1;
  }
  if (var->function ||
      !(var->storage == 1 || !linked_function(e->m->c, name, var->type, NULL))) {
    return 0;
  }
  int special = builtin_special(name);
  int math = special == SPECIAL_NONE ? math_builtin(name) : -1;
  CType *word = linear_word(), *real = c99_int_type(C_DOUBLE);
  CExpr *args = x->args;
  switch (special) {
  case SPECIAL_NONE: {
    if (math < 0) {
      c99_error(e->m->c, x->line, x->file,
                "undefined reference to '%s' in portable ZX image", name);
    }
    CWords values = {0};
    for (CExpr *item = args; item; item = item->next) {
      words_push(&values, linear_box(e, linear_value(e, item), item->type));
    }
    uint32_t v = call_closure(e, TEMP(e, BUILTIN, (uint32_t)math), &values);
    words_free(&values);
    *out = linear_unbox(e, v, x->type);
    return 1;
  }
  case SPECIAL_ZX_VALUE:
    *out = linear_intrinsic(e, x, name);
    return 1;
  case SPECIAL_FABS: {
    uint32_t bits =
        typed_convert(e, 9, V3_F64, V3_I64, linear_argument(e, args, 0, real));
    uint32_t mask = typed_const(e, V3_I64, UINT64_MAX >> 1);
    *out = typed_convert(e, 9, V3_I64, V3_F64, typed_op(e, V3_I64, V3_BAND, bits, mask));
    return 1;
  }
  case SPECIAL_FMOD:
    *out = typed_op(e, V3_F64, V3_FREM, linear_argument(e, args, 0, real),
                    linear_argument(e, args, 1, real));
    return 1;
  case HELPER_MEMCPY:
  case HELPER_MEMMOVE:
  case HELPER_MEMSET: {
    uint32_t to = linear_argument(e, args, 0, word);
    uint32_t from = linear_argument(e, args, 1, word);
    uint32_t bytes = linear_argument(e, args, 2, word);
    linear_memory(e, special == HELPER_MEMSET ? ZX_MEMORY_FILL : ZX_MEMORY_COPY, to, from,
                  bytes);
    *out = to;
    return 1;
  }
  case HELPER_STRLEN: {
    uint32_t text = linear_argument(e, args, 0, word);
    uint32_t length = linear_memory(e, ZX_MEMORY_LENGTH, text, text, text);
    *out = typed_cast(e, length, word, x->type);
    return 1;
  }
  case HELPER_STRCMP:
  case HELPER_STRNCMP: {
    uint32_t a = linear_argument(e, args, 0, word);
    uint32_t b = linear_argument(e, args, 1, word);
    uint32_t limit = special == HELPER_STRNCMP ? linear_argument(e, args, 2, word) : 0;
    *out = linear_string_compare(e, a, b, limit);
    return 1;
  }
  case HELPER_ASSERT_FAIL:
    EMIT(e, THROW, TEMP(e, STRING, name_index(e, "assertion failed")));
    *out = undefined_value(e);
    return 1;
  case HELPER_MALLOC: {
    uint32_t bytes = linear_argument(e, args, 0, word);
    *out = linear_memory(e, ZX_MEMORY_ALLOC, bytes, bytes, bytes);
    return 1;
  }
  case HELPER_CALLOC: {
    uint32_t count = linear_argument(e, args, 0, word);
    uint32_t size = linear_argument(e, args, 1, word);
    *out = linear_memory(e, ZX_MEMORY_ZEROED, count, size, size);
    return 1;
  }
  case HELPER_REALLOC: {
    uint32_t pointer = linear_argument(e, args, 0, word);
    uint32_t bytes = linear_argument(e, args, 1, word);
    *out = linear_memory(e, ZX_MEMORY_RESIZE, pointer, bytes, bytes);
    return 1;
  }
  case HELPER_FREE: {
    uint32_t pointer = linear_argument(e, args, 0, word);
    linear_memory(e, ZX_MEMORY_FREE, pointer, pointer, pointer);
    *out = undefined_value(e);
    return 1;
  }
  case SPECIAL_ZX_PRINT:
  case SPECIAL_ZX_SERVICE: {
    CExpr *item = argument_at(args, 0);
    if (!item || argument_count(args) != 1 || item->kind != CX_STRING) {
      c99_error(e->m->c, x->line, x->file, "%s takes one string literal", name);
    }
    uint32_t text = string_index(e, item->text, item->length);
    uint32_t v;
    if (special == SPECIAL_ZX_SERVICE) {
      v = TEMP(e, SERVICE, text);
    } else {
      CWords values = {0};
      words_push(&values, TEMP(e, STRING, text));
      v = call_closure(e, TEMP(e, BUILTIN, 0), &values);
      words_free(&values);
    }
    *out = linear_unbox(e, v, x->type);
    return 1;
  }
  default:
    linear_unsupported(e, x, name);
  }
}

static uint32_t linear_call(Emit *e, CExpr *x) {
  CExpr *callee = x->a;
  CType *signature = callee->type->kind == C_POINTER ? callee->type->base : callee->type;
  CFn *direct = NULL;
  SourceModule *owner = e->m->module;
  if (callee->kind == CX_NAME && ((CVar *)callee->cast)->type->kind == C_FUNCTION) {
    CVar *var = (CVar *)callee->cast;
    uint32_t result;
    if (linear_builtin(e, x, var, &result)) {
      return result;
    }
    direct = var->function;
    if (!direct) {
      direct = linked_function(e->m->c, var->name, var->type, &owner);
    }
    if (!direct) {
      c99_error(e->m->c, x->line, x->file,
                "undefined reference to '%s' in portable ZX image", var->name);
    }
  }
  CType *result = signature->base;
  int sret = result->kind == C_RECORD;
  uint32_t destination = sret ? linear_frame(e, result) : 0;
  uint32_t function = 0;
  CWords words = {0};
  if (direct) {
    if (owner != e->m->module) {
      linear_unit_base(e, owner->c99);
    }
    words_push(&words, direct->typed_index);
  } else {
    function = linear_value(e, callee);
  }
  if (sret) {
    words_push(&words, direct ? destination : linear_box(e, destination, linear_word()));
  }
  CExpr *item = x->args;
  for (size_t i = 0; item && i < signature->param_count; ++i, item = item->next) {
    CType *parameter = signature->params[i];
    uint32_t v = linear_value(e, item);
    if (parameter->kind == C_RECORD) {
      uint32_t copy = linear_frame(e, parameter);
      linear_copy(e, copy, v, c99_sizeof(e->m->c, parameter));
      v = copy;
    } else {
      v = typed_cast(e, v, item->type, parameter);
    }
    words_push(&words, direct ? v : linear_abi_box(e, v, parameter));
  }
  if (signature->variadic) {
    /* Each argument starts at an eight-byte boundary, as stdarg.h expects. */
    size_t bytes = 0;
    for (CExpr *arg = item; arg; arg = arg->next) {
      bytes += (c99_sizeof(e->m->c, arg->type) + 7) & ~(size_t)7;
    }
    CType *buffer = c99_new_type(e->m->c, C_ARRAY);
    buffer->base = c99_int_type(C_ULLONG);
    buffer->count = bytes ? bytes / 8 : 1;
    uint32_t base = linear_frame(e, buffer);
    size_t offset = 0;
    for (; item; item = item->next) {
      linear_store(e, linear_offset(e, base, offset), linear_value(e, item), item->type);
      offset += (c99_sizeof(e->m->c, item->type) + 7) & ~(size_t)7;
    }
    words_push(&words, direct ? base : linear_box(e, base, linear_word()));
  }
  uint32_t value;
  if (direct) {
    value = temporary(e, ZX_OP_DIRECT, words.data, words.count);
  } else {
    value = call_closure(e, function, &words);
    if (!sret) {
      value = linear_abi_unbox(e, value, result);
    }
  }
  words_free(&words);
  if (e->m->nonlocal_jumps && e->fn->body) {
    uint32_t pending = TEMP(e, GLOBAL_GET, e->m->shared_module, SLOT_JUMP);
    uint32_t normal = EMIT(e, BRANCH, pending, 0);
    words_push(&e->unwind, jump(e));
    patch(e, normal, 1, here(e));
  }
  return sret ? destination : value;
}

static uint32_t linear_name(Emit *e, CVar *var) {
  if (var->type->kind == C_FUNCTION) {
    return linear_function(e, var);
  }
  if (linear_slot(var)) {
    return TEMP(e, GLOBAL_GET, (uint32_t)e->m->module->index, linear_slot(var));
  }
  if (var->storage == 0 && !variable_memory(var)) {
    return var->reg;
  }
  return linear_load(e, linear_variable(e, var), var->type);
}

/* Expression kinds whose linear lowering differs from scalar typed code.
   Returns 0 when the scalar rules apply unchanged. */
static int linear_special(Emit *e, CExpr *x, uint32_t *out) {
  switch (x->kind) {
  case CX_NAME: {
    CVar *var = (CVar *)x->cast;
    if (var->storage == 4) {
      return 0;
    }
    *out = linear_name(e, var);
    return 1;
  }
  case CX_STRING: {
    CStatic *s = static_intern_string(e->m, x);
    *out = linear_offset(e, linear_unit_base(e, NULL), s->offset);
    return 1;
  }
  case CX_CALL:
    *out = linear_call(e, x);
    return 1;
  case CX_INDEX:
  case CX_MEMBER: {
    CMember *member = bit_member(x);
    uint32_t address = linear_address(e, x);
    *out = member ? linear_bit_load(e, address, member)
                  : linear_load(e, address, linear_object(x));
    return 1;
  }
  case CX_COMPOUND: {
    uint32_t address = linear_address(e, x);
    *out = linear_load(e, address, x->cast);
    return 1;
  }
  case CX_ASSIGN:
    *out = linear_assign(e, x);
    return 1;
  case CX_POSTFIX:
    *out = linear_update(e, x->a, x->op == C_TOK_INCREMENT, 1);
    return 1;
  case CX_UNARY:
    if (x->op == C_TOK_INCREMENT || x->op == C_TOK_DECREMENT) {
      *out = linear_update(e, x->a, x->op == C_TOK_INCREMENT, 0);
      return 1;
    }
    if (x->op == '&') {
      *out = x->a->type->kind == C_FUNCTION ? linear_value(e, x->a)
                                            : linear_address(e, x->a);
      return 1;
    }
    if (x->op == '*') {
      uint32_t pointer = linear_value(e, x->a);
      CType *object = linear_object(x);
      *out = object->kind == C_FUNCTION ? pointer : linear_load(e, pointer, object);
      return 1;
    }
    if (c99_is_complex(x->a->type) && (x->op == '-' || x->op == '+' || x->op == '!')) {
      uint32_t v = linear_value(e, x->a);
      if (x->op == '!') {
        uint32_t truth = typed_cast(e, v, x->a->type, c99_int_type(C_BOOL));
        *out = typed_op(e, V3_I32, V3_XOR, truth, linear_word_const(e, 1));
      } else if (x->op == '-') {
        uint32_t real = TEMP(e, UNARY, UNARY_NEG, component(e, v, "real"));
        uint32_t imag = TEMP(e, UNARY, UNARY_NEG, component(e, v, "imag"));
        *out = complex_value(e, x->type, real, imag);
      } else {
        *out = v;
      }
      return 1;
    }
    if (x->op == '!' && linear_dynamic(x->a->type)) {
      uint32_t truth = linear_dynamic_truth(e, linear_value(e, x->a));
      *out = typed_op(e, V3_I32, V3_XOR, truth, linear_word_const(e, 1));
      return 1;
    }
    return 0;
  case CX_BINARY:
    if (c99_is_complex(x->a->type) || c99_is_complex(x->b->type)) {
      CType *type = c99_is_complex(x->a->type) ? x->a->type : x->b->type;
      uint32_t a = typed_cast(e, linear_value(e, x->a), x->a->type, type);
      uint32_t b = typed_cast(e, linear_value(e, x->b), x->b->type, type);
      uint32_t v = complex_binary(e, x->op, a, b, type);
      *out = typed_comparison(x->op) ? linear_unbox(e, v, c99_int_type(C_INT)) : v;
      return 1;
    }
    if (!linear_pointer_operands(x)) {
      return 0;
    }
    *out = linear_binary(e, x);
    return 1;
  case CX_SIZEOF_TYPE:
  case CX_ALIGNOF_TYPE: {
    size_t value = x->kind == CX_SIZEOF_TYPE ? c99_sizeof(e->m->c, x->cast)
                                             : c99_align(x->cast);
    *out = typed_integer(e, x->type, value);
    return 1;
  }
  default:
    return 0;
  }
}

static uint32_t linear_value(Emit *e, CExpr *x) {
  return typed_value(e, x);
}

static void linear_init(Emit *e, uint32_t base, CType *type, CExpr *init) {
  if (!init) {
    return;
  }
  CExpr *string = c99_string_initializer(type, init);
  if (string) {
    size_t unit = c99_width(type->base);
    size_t bytes = type->count * unit;
    if (string->length > bytes) {
      c99_error(e->m->c, string->line, string->file, "string initializer exceeds the array");
    }
    uint32_t data = byte_string(e, string->text, string->length,
                                string->length < bytes ? unit : 0);
    linear_memory(e, ZX_MEMORY_DATA, base, data, base);
    return;
  }
  if (!linear_aggregate(type)) {
    while (init->kind == CX_INITIALIZER) {
      if (!init->args || init->args->next || init->args->kind == CX_DESIGNATED) {
        c99_error(e->m->c, init->line, init->file, "scalar requires a single initializer");
      }
      init = init->args;
    }
    linear_store(e, base, typed_cast(e, linear_value(e, init), init->type, type), type);
    return;
  }
  if (init->kind != CX_INITIALIZER) {
    if (type->kind == C_RECORD) {
      linear_copy(e, base, linear_value(e, init), c99_sizeof(e->m->c, type));
      return;
    }
    c99_error(e->m->c, init->line, init->file,
              "aggregate initializers require a brace list (documented limitation)");
  }
  size_t position = 0;
  uint32_t watermark = e->registers;
  for (CExpr *item = init->args; item; item = item->next) {
    CExpr *value = item;
    CMember *member = NULL;
    if (item->kind == CX_DESIGNATED && item->a == (CExpr *)1) {
      if (type->kind != C_ARRAY) {
        c99_error(e->m->c, item->line, item->file, "array designator requires an array");
      }
      position = (size_t)item->b;
      value = item->c;
      if (position >= type->count && type->count) {
        c99_error(e->m->c, item->line, item->file,
                  "array designator index %zu exceeds the array", position);
      }
    } else if (item->kind == CX_DESIGNATED) {
      if (type->kind != C_RECORD) {
        c99_error(e->m->c, item->line, item->file, "member designator requires a struct");
      }
      for (CMember *scan = type->record->members; scan; scan = scan->next) {
        if (scan->name && !strcmp(scan->name, item->text)) {
          member = scan;
          break;
        }
      }
      if (!member) {
        c99_error(e->m->c, item->line, item->file, "no member named %s", item->text);
      }
      value = item->c;
    } else if (type->kind == C_RECORD) {
      member = type->record->members;
      size_t skip = position;
      while (member && (!member->name || skip)) {
        if (member->name) {
          skip--;
        }
        member = member->next;
      }
      if (!member) {
        c99_error(e->m->c, item->line, item->file, "too many initializers");
      }
    }
    if (member) {
      uint32_t at = linear_offset(e, base, member->offset);
      if (member->bit_field) {
        linear_bit_store(e, at, typed_cast(e, linear_value(e, value), value->type,
                                           member->type),
                         member);
      } else {
        linear_init(e, at, member->type, value);
      }
    } else {
      if (type->count && position >= type->count) {
        c99_error(e->m->c, item->line, item->file, "too many initializers");
      }
      size_t stride = c99_sizeof(e->m->c, type->base);
      linear_init(e, linear_offset(e, base, position * stride), type->base, value);
    }
    clear_above(e, watermark);
    if (item->kind != CX_DESIGNATED || item->a == (CExpr *)1) {
      position++;
    }
  }
}

static void linear_declare(Emit *e, CVar *var) {
  var->reg = fresh(e);
  if (!variable_memory(var)) {
    move(e, var->reg,
         var->init ? typed_cast(e, linear_value(e, var->init), var->init->type, var->type)
                   : linear_zero(e, var->type));
    return;
  }
  if (linear_aggregate(var->type) && !var->type->count && var->type->kind == C_ARRAY) {
    linear_unsupported(e, var->init, "a variable-length array");
  }
  move(e, var->reg, linear_frame(e, var->type));
  if (!var->init) {
    return;
  }
  if (linear_aggregate(var->type)) {
    uint32_t zero = linear_word_const(e, 0);
    uint32_t size = linear_word_const(e, (uint32_t)c99_sizeof(e->m->c, var->type));
    linear_memory(e, ZX_MEMORY_FILL, var->reg, zero, size);
  }
  linear_init(e, var->reg, var->type, var->init);
}

static void linear_return(Emit *e, CExpr *expr) {
  CType *result = e->fn->type->base;
  uint32_t v;
  if (expr && result->kind != C_VOID) {
    v = linear_value(e, expr);
    if (result->kind == C_RECORD) {
      linear_copy(e, e->sret_reg, v, c99_sizeof(e->m->c, result));
      v = e->sret_reg;
    } else {
      v = typed_cast(e, v, expr->type, result);
    }
  } else {
    if (expr) {
      linear_value(e, expr);
    }
    v = result->kind == C_VOID     ? undefined_value(e)
        : result->kind == C_RECORD ? e->sret_reg
                                   : linear_zero(e, result);
  }
  normal_termination(e);
  EMIT(e, RETURN, v);
}

/* Enter the frame and read the static base once per call, then leave the
   frame before every return. Branch targets shift past the prologue. */
static void linear_prologue(Emit *e) {
  if (!e->static_used && !e->frame_bytes) {
    return;
  }
  ZxFunction *out = output(e);
  ZxInstruction *body = out->code;
  uint32_t length = out->length;
  out->code = NULL;
  out->length = 0;
  e->code = (CodeBuffer){0};
  e->registers = e->peak;
  if (e->static_used) {
    EMIT(e, GLOBAL_GET, e->static_reg, (uint32_t)e->m->module->index, SLOT_STATIC_BLOCK);
  }
  uint32_t size = 0, left = 0;
  if (e->frame_bytes) {
    size = linear_word_const(e, (uint32_t)((e->frame_bytes + 15) & ~(size_t)15));
    EMIT(e, TYPED_MEMORY, e->frame_reg, ZX_MEMORY_ENTER, size, size, size);
    left = fresh(e);
  }
  uint32_t *map = resize_array(NULL, (size_t)length + 1, sizeof *map);
  uint32_t at = here(e);
  for (uint32_t i = 0; i < length; i++) {
    map[i] = at;
    at += body[i].op == ZX_OP_RETURN && size ? 2 : 1;
  }
  map[length] = at;
  for (uint32_t i = 0; i < length; i++) {
    ZxInstruction *op = &body[i];
    if (op->op == ZX_OP_RETURN && size) {
      EMIT(e, TYPED_MEMORY, left, ZX_MEMORY_LEAVE, size, size, size);
    }
    if (op->op == ZX_OP_JUMP) {
      EMIT(e, JUMP, map[op->args[0]]);
    } else if (op->op == ZX_OP_BRANCH) {
      EMIT(e, BRANCH, op->args[0], map[op->args[1]]);
    } else {
      emit_words(e, op->op, op->args, op->count);
    }
  }
  free(map);
  free(body);
}

static void linear_emitter(Emit *e, CModule *m, CFn *fn, uint32_t index) {
  *e = (Emit){0};
  e->frontend = m->frontend;
  e->module = m->module;
  e->m = m;
  e->fn = fn;
  e->index = index;
  e->block = -1;
  e->typed = 1;
  enter_block(e);
}

static unsigned char linear_tag(Emit *e, CType *t) {
  if (t->kind == C_VOID) {
    return ZX03_TYPED_TAG | V3_VOID;
  }
  uint32_t kind = linear_kind(e, t);
  return kind == V3_DYN ? 255 : (unsigned char)(ZX03_TYPED_TAG | kind);
}

static size_t linear_arity(CFn *fn) {
  size_t count = fn->type->base->kind == C_RECORD;
  for (CVar *v = fn->params; v; v = v->next) {
    count++;
  }
  return count;
}

/* The typed body: an aggregate result goes to the caller's address, passed
   first, and variadic arguments arrive as the address of their buffer. */
static void emit_linear_body(CModule *m, CFn *fn) {
  Emit e;
  linear_emitter(&e, m, fn, fn->typed_index);
  ZxFunction *out = &m->program->functions[e.index];
  CType *result = fn->type->base;
  *out = (ZxFunction){.name = frontend_name(m->frontend, fn->name),
                      .module = (uint32_t)m->module->index,
                      .source_line = (uint32_t)fn->line,
                      .result = linear_tag(&e, result)};
  e.static_reg = fresh(&e);
  e.frame_reg = fresh(&e);
  size_t arity = linear_arity(fn);
  out->arity = out->locals = (uint32_t)arity;
  out->parameters = resize_array(NULL, arity ? arity : 1, 1);
  uint32_t position = 0;
  if (result->kind == C_RECORD) {
    out->parameters[position] = ZX03_TYPED_TAG | V3_I32;
    e.sret_reg = fresh(&e);
    move(&e, e.sret_reg, TEMP(&e, LOCAL_GET, position++));
  }
  for (CVar *v = fn->params; v; v = v->next, position++) {
    out->parameters[position] = linear_tag(&e, v->type);
    uint32_t incoming = TEMP(&e, LOCAL_GET, position);
    v->reg = fresh(&e);
    if (v->type->kind != C_RECORD && variable_memory(v)) {
      move(&e, v->reg, linear_frame(&e, v->type));
      linear_store(&e, v->reg, incoming, v->type);
    } else {
      move(&e, v->reg, incoming);
    }
  }
  if (m->nonlocal_jumps) {
    e.frame = TEMP(&e, ARRAY);
  }
  e.reserved = e.registers;
  statement(&e, fn->body);
  linear_return(&e, NULL);
  emit_unwind(&e);
  resolve_gotos(&e);
  linear_prologue(&e);
  out->registers = e.peak;
  free(e.wide_defs);
  free(e.parents);
}

/* Closures, exports and calls through function pointers enter here with
   dynamic values, which convert to and from the typed body's ABI. */
static void emit_linear_entry(CModule *m, CFn *fn) {
  Emit e;
  linear_emitter(&e, m, fn, (uint32_t)fn->index);
  ZxFunction *out = &m->program->functions[e.index];
  CType *result = fn->type->base;
  *out = (ZxFunction){.name = frontend_name(m->frontend, fn->name),
                      .module = (uint32_t)m->module->index,
                      .source_line = (uint32_t)fn->line,
                      .result = 255};
  size_t arity = linear_arity(fn);
  out->arity = out->locals = (uint32_t)arity;
  out->parameters = resize_array(NULL, arity ? arity : 1, 1);
  CWords words = {0};
  words_push(&words, fn->typed_index);
  uint32_t position = 0;
  if (result->kind == C_RECORD) {
    out->parameters[position] = ZX_NUMBER;
    uint32_t incoming = TEMP(&e, LOCAL_GET, position++);
    words_push(&words, linear_unbox(&e, incoming, linear_word()));
  }
  for (CVar *v = fn->params; v; v = v->next, position++) {
    out->parameters[position] = linear_dynamic(v->type)          ? 255
                                : c99_is_wide_integer(v->type) ? ZX_OBJECT
                                                               : ZX_NUMBER;
    uint32_t incoming = TEMP(&e, LOCAL_GET, position);
    words_push(&words, linear_abi_unbox(&e, incoming, v->type));
  }
  uint32_t value = temporary(&e, ZX_OP_DIRECT, words.data, words.count);
  words_free(&words);
  value = result->kind == C_VOID     ? undefined_value(&e)
          : result->kind == C_RECORD ? linear_box(&e, value, linear_word())
                                     : linear_abi_box(&e, value, result);
  EMIT(&e, RETURN, value);
  out->registers = e.peak;
  free(e.wide_defs);
  free(e.parents);
}

/* The unit's static base, running its initializer first when needed. */
static void emit_linear_static(CModule *m, CFn *base, uint32_t index, uint32_t init) {
  Emit e;
  linear_emitter(&e, m, base, index);
  ZxFunction *out = &m->program->functions[index];
  *out = (ZxFunction){.name = frontend_name(m->frontend, "__c_static"),
                      .module = (uint32_t)m->module->index,
                      .source_line = 1,
                      .result = ZX03_TYPED_TAG | V3_I32};
  out->parameters = resize_array(NULL, 1, 1);
  out->parameters[0] = ZX_VOID;
  uint32_t module = (uint32_t)m->module->index;
  uint32_t value = fresh(&e);
  EMIT(&e, GLOBAL_GET, value, module, SLOT_STATIC_BLOCK);
  uint32_t missing = typed_compare(&e, V3_I32, 0, value, linear_word_const(&e, 0));
  uint32_t ready = EMIT(&e, BRANCH, missing, 0);
  TEMP(&e, DIRECT, init);
  EMIT(&e, GLOBAL_GET, value, module, SLOT_STATIC_BLOCK);
  patch(&e, ready, 1, here(&e));
  EMIT(&e, RETURN, value);
  out->registers = e.peak;
  free(e.wide_defs);
  free(e.parents);
}

/* Publish closures, then allocate and fill the static area once. */
static void emit_linear_init(CModule *m, CFn *init, uint32_t index) {
  C99 *c = m->c;
  Emit e;
  linear_emitter(&e, m, init, index);
  ZxFunction *out = &m->program->functions[index];
  *out = (ZxFunction){.name = frontend_name(m->frontend, "__c_init"),
                      .module = (uint32_t)m->module->index,
                      .source_line = 1,
                      .result = 255};
  out->parameters = resize_array(NULL, 1, 1);
  out->parameters[0] = ZX_VOID;
  uint32_t module = (uint32_t)m->module->index;
  uint32_t current = TEMP(&e, GLOBAL_GET, module, SLOT_STATIC_BLOCK);
  uint32_t missing = typed_compare(&e, V3_I32, 0, current, linear_word_const(&e, 0));
  uint32_t ready = EMIT(&e, BRANCH, missing, 0);
  static const int helpers[] = {HELPER_VALUE_BIND, HELPER_VALUE_PARTIAL};
  for (size_t i = 0; i < sizeof helpers / sizeof *helpers; i++) {
    uint32_t closure = TEMP(&e, CLOSURE, c->function_base + (uint32_t)helpers[i]);
    EMIT(&e, GLOBAL_SET, module, SLOT_HELPERS + (uint32_t)helpers[i], closure);
  }
  for (CFn *fn = c->functions; fn; fn = fn->next) {
    if (fn->defined) {
      uint32_t closure = TEMP(&e, CLOSURE, (uint32_t)fn->index);
      EMIT(&e, GLOBAL_SET, module, (uint32_t)fn->slot, closure);
    }
  }
  uint32_t one = linear_word_const(&e, 1);
  uint32_t bytes = linear_word_const(&e, (uint32_t)m->static_bytes);
  e.static_reg = fresh(&e);
  EMIT(&e, TYPED_MEMORY, e.static_reg, ZX_MEMORY_ZEROED, one, bytes, one);
  EMIT(&e, GLOBAL_SET, module, SLOT_STATIC_BLOCK, e.static_reg);
  e.reserved = e.registers;
  for (CStatic *s = m->statics; s; s = s->next) {
    if (s->var && s->var->pointer_slot) {
      CExpr *init = s->init;
      while (init && init->kind == CX_INITIALIZER && init->args) {
        init = init->args;
      }
      uint32_t value = init ? typed_cast(&e, linear_value(&e, init), init->type, s->var->type)
                            : linear_zero(&e, s->var->type);
      EMIT(&e, GLOBAL_SET, module, s->var->pointer_slot, value);
      clear_above(&e, e.reserved);
      continue;
    }
    uint32_t at = linear_offset(&e, e.static_reg, s->offset);
    if (!s->var) {
      uint32_t data = byte_string(&e, s->text, s->length, s->unit);
      linear_memory(&e, ZX_MEMORY_DATA, at, data, at);
    } else if (s->init) {
      linear_init(&e, at, s->var->type, s->init);
    }
    clear_above(&e, e.reserved);
  }
  if (c->initializer) {
    TEMP(&e, DIRECT, c->initializer->typed_index);
  }
  patch(&e, ready, 1, here(&e));
  EMIT(&e, RETURN, undefined_value(&e));
  out->registers = e.peak;
  free(e.wide_defs);
  free(e.parents);
}

static uint32_t expression(Emit *e, CExpr *expr) {
  if (e->typed && e->m->linear) {
    return linear_box(e, linear_value(e, expr), expr->type);
  }
  if (e->typed) {
    return typed_value(e, expr);
  }
  switch (expr->kind) {
  case CX_INT:
    return integer_literal(e, expr->integer, expr->type);
  case CX_FLOAT:
    return number(e, expr->number);
  case CX_STRING: {
    CStatic *s = static_intern_string(e->m, expr);
    use_static(e, &s->range);
    uint32_t block = static_block(e), offset = const32(e, (double)s->offset);
    /* Preserve the decoded value of common immutable UI keys through pointer
     * arguments. Arithmetic and loads from mutable memory construct ordinary
     * pointers. Non-ASCII C bytes still use the full UTF-8 decoder. */
    size_t length;
    if (s->unit == 1 && ascii_literal(s->text, s->length, &length)) {
      uint32_t text = TEMP(e, STRING, frontend_string(e->frontend, s->text, length));
      return temporary(e, ZX_OP_OBJECT,
                       (uint32_t[]){name_index(e, "b"), block, name_index(e, "o"),
                                    offset, name_index(e, "s"), text},
                       6);
    }
    return make_object(e, block, offset);
  }
  case CX_NAME: {
    CVar *var = (CVar *)expr->cast;
    if (var->type->kind == C_FUNCTION) {
      return function_value(e, var);
    }
    return load_var(e, var);
  }
  case CX_INDEX:
    return load_at(e, lvalue_address(e, expr), expr->a->type->base);
  case CX_MEMBER:
    return load_lvalue(e, lvalue_address(e, expr), expr);
  case CX_UNARY:
    switch (expr->op) {
    case '&':
      return address_of(e, expr->a);
    case '*':
      if (function_pointer(expr->a->type)) {
        return expression(e, expr->a);
      }
      return load_at(e, pointer_address(e, expr->a), expr->a->type->base);
    case '!': {
      uint32_t v = truth_of(e, expression(e, expr->a), expr->a->type);
      uint32_t eq = TEMP(e, BINARY, BIN_EQ, v, const32(e, 0.0));
      return branch_select(e, eq);
    }
    case '-': {
      uint32_t v = expression(e, expr->a);
      if (c99_is_complex(expr->type)) {
        uint32_t real = TEMP(e, UNARY, UNARY_NEG, component(e, v, "real"));
        uint32_t imag = TEMP(e, UNARY, UNARY_NEG, component(e, v, "imag"));
        return complex_value(e, expr->type, real, imag);
      }
      if (c99_is_wide_integer(expr->type)) {
        return wide_value(e, wide_negate(e, wide_words(e, v)));
      }
      uint32_t value = TEMP(e, UNARY, UNARY_NEG, v);
      if (expr->type->kind == C_FLOAT || expr->type->kind == C_DOUBLE) {
        return value;
      }
      return expr->type->is_unsigned ? norm_u32(e, value) : norm_i32(e, value);
    }
    case '~': {
      uint32_t v = expression(e, expr->a);
      if (c99_is_wide_integer(expr->type)) {
        Wide words = wide_words(e, v);
        uint32_t mask = const32(e, 4294967295.0);
        return wide_value(e, wide_bitwise(e, BIN_BXOR, words, (Wide){mask, mask}));
      }
      uint32_t value = TEMP(e, UNARY, UNARY_COMPLEMENT, v);
      return expr->type->is_unsigned ? norm_u32(e, value) : value;
    }
    case '+':
      return expression(e, expr->a);
    case C_TOK_INCREMENT:
    case C_TOK_DECREMENT: {
      int up = expr->op == C_TOK_INCREMENT;
      CVar *var = expr->a->kind == CX_NAME ? (CVar *)expr->a->cast : NULL;
      if (var) {
        uint32_t old = load_var(e, var);
        uint32_t updated = increment_value(e, old, expr->type, up);
        store_var(e, var, updated);
        return updated;
      }
      CAddress at = lvalue_address(e, expr->a);
      uint32_t old = load_lvalue(e, at, expr->a);
      uint32_t updated = increment_value(e, old, expr->type, up);
      return store_lvalue(e, at, updated, expr->a);
    }
    default:
      c99_error(e->m->c, expr->line, expr->file,
                "unary operator %d is not supported yet", expr->op);
    }
  case CX_POSTFIX: {
    int up = expr->op == C_TOK_INCREMENT;
    CVar *var = expr->a->kind == CX_NAME ? (CVar *)expr->a->cast : NULL;
    uint32_t old;
    if (var) {
      old = fresh(e);
      move(e, old, load_var(e, var));
      store_var(e, var, increment_value(e, old, expr->type, up));
    } else {
      CAddress at = lvalue_address(e, expr->a);
      old = load_lvalue(e, at, expr->a);
      store_lvalue(e, at, increment_value(e, old, expr->type, up), expr->a);
    }
    return old;
  }
  case CX_BINARY:
    if (expr->op == C_TOK_LOGICAL_AND || expr->op == C_TOK_LOGICAL_OR) {
      c99_error(e->m->c, expr->line, expr->file, "internal: logical operator");
    }
    /* A shift by one full word needs no count branches or cross-word OR.
     * Snapshot the input once. Signed right shift replicates the sign bit. */
    if ((expr->op == C_TOK_SHIFT_LEFT || expr->op == C_TOK_SHIFT_RIGHT) &&
        c99_is_wide_integer(expr->a->type) && expr->b->kind == CX_INT &&
        expr->b->integer == 32) {
      Wide words = wide_words(e, expression(e, expr->a));
      if (expr->op == C_TOK_SHIFT_LEFT) {
        return wide_value(e, (Wide){const32(e, 0), words.lo});
      }
      uint32_t high =
          expr->a->type->is_unsigned
              ? const32(e, 0)
              : norm_u32(e, TEMP(e, BINARY, BIN_ASHR, words.hi, const32(e, 31)));
      return wide_value(e, (Wide){words.hi, high});
    }
    return binary_value(e, expr->op, expression(e, expr->a), expression(e, expr->b),
                        expr->a->type, expr->b->type, expr->type);
  case CX_LOGICAL: {
    uint32_t left = branch_condition(e, expr->a);
    uint32_t result = fresh(e);
    int is_and = expr->op == C_TOK_LOGICAL_AND;
    move(e, result, const32(e, is_and ? 0.0 : 1.0));
    uint32_t left_decides = EMIT(e, BRANCH, left, 0);
    if (is_and) {
      /* &&: a falsy left short-circuits to 0 without the right side. */
      uint32_t right = truth_of(e, expression(e, expr->b), expr->b->type);
      move(e, result, right);
      patch(e, left_decides, 1, here(e));
      return result;
    }
    /* ||: a truthy left short-circuits to 1; a falsy left evaluates the
     * right side and adopts its truth value. */
    uint32_t done = jump(e);
    patch(e, left_decides, 1, here(e));
    uint32_t right = truth_of(e, expression(e, expr->b), expr->b->type);
    move(e, result, right);
    patch(e, done, 0, here(e));
    return result;
  }
  case CX_CONDITIONAL: {
    uint32_t condition = branch_condition(e, expr->a);
    uint32_t result = fresh(e);
    uint32_t skip_then = EMIT(e, BRANCH, condition, 0);
    move(e, result, expression(e, expr->b));
    uint32_t done = jump(e);
    patch(e, skip_then, 1, here(e));
    move(e, result, expression(e, expr->c));
    patch(e, done, 0, here(e));
    return result;
  }
  case CX_ASSIGN: {
    CExpr *target = expr->a;
    CVar *var = target->kind == CX_NAME ? (CVar *)target->cast : NULL;
    if (expr->op == '=') {
      uint32_t v = expression(e, expr->b);
      if (function_pointer(expr->b->type) != function_pointer(target->type)) {
        v = convert(e, v, expr->b->type, target->type);
      }
      if (var) {
        store_var(e, var, v);
      } else {
        v = store_lvalue(e, lvalue_address(e, target), v, target);
      }
      return v;
    }
    CAddress addr = var ? (CAddress){0} : lvalue_address(e, target);
    uint32_t old = var ? load_var(e, var) : load_lvalue(e, addr, target);
    CType *right = expr->b->type;
    CType *operation_type = target->type;
    if (c99_is_arithmetic(operation_type)) {
      operation_type = expr->op == C_TOK_SHIFT_LEFT || expr->op == C_TOK_SHIFT_RIGHT
                           ? c99_promote(e->m->c, operation_type)
                           : right;
      old = convert(e, old, target->type, operation_type);
    }
    uint32_t updated = binary_value(e, expr->op, old, expression(e, expr->b),
                                    operation_type, right, operation_type);
    updated = convert(e, updated, operation_type, target->type);
    if (var) {
      store_var(e, var, updated);
    } else {
      updated = store_lvalue(e, addr, updated, target);
    }
    return updated;
  }
  case CX_CAST:
    if (!expr->cast) {
      c99_error(e->m->c, expr->line, expr->file,
                "internal: cast expression without a target type");
    }
    /* A cast to void evaluates its operand and discards the value (C99
     * 6.5.4); assert.h relies on the ((void)0) form. */
    if (expr->cast->kind == C_VOID) {
      return expression(e, expr->a);
    }
    return convert(e, expression(e, expr->a), expr->a->type, expr->cast);
  case CX_COMMA:
    expression(e, expr->a);
    return expression(e, expr->b);
  case CX_COMPOUND: {
    size_t slots = (c99_sizeof(e->m->c, expr->cast) + 3) / 4;
    uint32_t block = new_block(e, slots);
    uint32_t object = make_object(e, block, const32(e, 0.0));
    init_aggregate(e, object, expr->cast, expr->b);
    return object;
  }
  case CX_CALL: {
    CExpr *callee = expr->a;
    if (callee->kind == CX_NAME) {
      CVar *var = (CVar *)callee->cast;
      uint32_t result;
      if (inline_wide_call(e, var->function, expr->args, &result)) {
        return result;
      }
      const char *name = var->name;
      CExpr *arg = expr->args;
      if (var->function && !strcmp(name, "__zxv_decode_utf8") && arg && !arg->next) {
        size_t length;
        const char *text = constant_ascii(arg, &length);
        if (text) {
          return TEMP(e, STRING, frontend_string(e->frontend, text, length));
        }
      }
      if (!var->function && var->type->kind == C_FUNCTION &&
          (var->storage == 1 ||
           !linked_function(e->m->c, var->name, var->type, NULL))) {
        int special = builtin_special(name);
        int math = special == SPECIAL_NONE ? math_builtin(name) : -1;
        if (special == SPECIAL_NONE && math >= 0) {
          special = SPECIAL_MATH;
        }
        switch (special) {
        case SPECIAL_ZX_VALUE:
          return value_intrinsic(e, expr, name);
        case SPECIAL_NONE:
          c99_error(e->m->c, expr->line, expr->file,
                    "undefined reference to '%s' in portable ZX image", name);
        case SPECIAL_FABS:
          return absolute_value(e, expression(e, argument_at(expr->args, 0)));
        case SPECIAL_FMOD: {
          uint32_t a = expression(e, argument_at(expr->args, 0));
          uint32_t b = expression(e, argument_at(expr->args, 1));
          return TEMP(e, BINARY, BIN_MOD, a, b);
        }
        case HELPER_MEMCPY:
        case HELPER_MEMMOVE:
        case HELPER_MEMSET:
        case HELPER_STRLEN:
        case HELPER_STRCMP:
        case HELPER_STRNCMP:
        case HELPER_ASSERT_FAIL:
        case HELPER_MALLOC:
        case HELPER_CALLOC:
        case HELPER_REALLOC:
        case HELPER_FREE: {
          CWords args = {0};
          for (CExpr *item = expr->args; item; item = item->next) {
            words_push(&args, expression(e, item));
          }
          uint32_t value = helper_call(e, special, args.data, args.count);
          words_free(&args);
          return value;
        }
        case SPECIAL_ZX_PRINT: {
          CExpr *item = argument_at(expr->args, 0);
          if (!item || argument_count(expr->args) != 1 || item->kind != CX_STRING) {
            c99_error(e->m->c, expr->line, expr->file,
                      "zx_print takes one string literal in the portable target "
                      "(documented limitation)");
          }
          uint32_t text = TEMP(e, STRING, string_index(e, item->text, item->length));
          uint32_t print_fn = TEMP(e, BUILTIN, 0);
          CWords args = {0};
          words_push(&args, text);
          return call_closure(e, print_fn, &args);
        }
        case SPECIAL_ZX_SERVICE: {
          CExpr *item = argument_at(expr->args, 0);
          if (!item || argument_count(expr->args) != 1 || item->kind != CX_STRING) {
            c99_error(e->m->c, expr->line, expr->file,
                      "zx_service takes one string literal in the portable target "
                      "(documented limitation)");
          }
          return TEMP(e, SERVICE, string_index(e, item->text, item->length));
        }
        case SPECIAL_MATH: {
          uint32_t math_fn = TEMP(e, BUILTIN, (uint32_t)math);
          CWords args = {0};
          for (CExpr *item = expr->args; item; item = item->next) {
            words_push(&args, expression(e, item));
          }
          uint32_t value = call_closure(e, math_fn, &args);
          words_free(&args);
          return value;
        }
        }
      }
      int callable = var->type->kind == C_FUNCTION ||
                     (var->type->kind == C_POINTER && var->type->base &&
                      var->type->base->kind == C_FUNCTION);
      if (!callable) {
        c99_error(e->m->c, expr->line, expr->file, "'%s' is not a function", name);
      }
    }
    CFn *typed = callee->kind == CX_NAME ? ((CVar *)callee->cast)->function : NULL;
    if (typed && typed->typed && typed_unit_function(e->m->c, typed)) {
      return typed_direct(e, typed, expr->args);
    }
    uint32_t fn = expression(e, callee);
    CType *signature =
        callee->type->kind == C_POINTER ? callee->type->base : callee->type;
    CWords args = {0};
    CExpr *item = expr->args;
    CFn *direct = callee->kind == CX_NAME ? ((CVar *)callee->cast)->function : NULL;
    CWideCall wide =
        direct && direct->defined ? e->m->wide[direct->slot] : (CWideCall){0};
    for (size_t i = 0; item && i < signature->param_count; ++i, item = item->next) {
      uint32_t v = expression(e, item);
      CType *parameter = signature->params[i];
      if (wide.args && c99_is_wide_integer(parameter)) {
        Wide words = wide_words(e, v);
        words_push(&args, words.lo);
        words_push(&args, words.hi);
        continue;
      }
      if (item->type->kind == C_RECORD) {
        v = aggregate_copy(e, v, item->type);
      } else if (function_pointer(item->type) != function_pointer(parameter)) {
        v = convert(e, v, item->type, parameter);
      }
      words_push(&args, v);
    }
    if (signature->variadic) {
      /* Each argument starts at an eight-byte boundary, including records
       * that occupy more than one slot. Keep this in sync with stdarg.h. */
      size_t bytes = 0;
      for (CExpr *arg = item; arg; arg = arg->next) {
        bytes += (c99_sizeof(e->m->c, arg->type) + 7) & ~(size_t)7;
      }
      uint32_t block = new_block(e, bytes / 4);
      size_t offset = 0;
      for (; item; item = item->next) {
        uint32_t addr = make_object(e, block, const32(e, (double)offset));
        store_value(e, addr, expression(e, item), item->type);
        offset += (c99_sizeof(e->m->c, item->type) + 7) & ~(size_t)7;
      }
      words_push(&args, make_object(e, block, const32(e, 0.0)));
    }
    uint32_t slot = e->result_slot;
    if (wide.result) {
      /* Initializers and calls introduced by expansion lack a caller slot. */
      if (!slot) {
        slot = TEMP(e, ARRAY, const32(e, 0));
      }
      words_push(&args, slot);
    }
    uint32_t value = call_closure(e, fn, &args);
    words_free(&args);
    if (wide.result) {
      /* Read before any sibling call can reuse this frame's slot. */
      uint32_t high = TEMP(e, GET, slot, const32(e, 0));
      return wide_value(e, (Wide){value, high});
    }
    if (e->m->nonlocal_jumps && e->fn->body) {
      uint32_t pending = TEMP(e, GLOBAL_GET, e->m->shared_module, SLOT_JUMP);
      uint32_t normal = EMIT(e, BRANCH, pending, 0);
      words_push(&e->unwind, jump(e));
      patch(e, normal, 1, here(e));
    }
    return value;
  }
  default:
    break;
  }
  c99_error(e->m->c, expr->line, expr->file,
            "expression kind %d is not lowered yet (documented limitation)",
            expr->kind);
}

/* ---------- statements ---------- */

static void clear_above(Emit *e, uint32_t watermark) {
  if (e->registers > watermark) {
    EMIT(e, CLEAR, watermark, e->registers - watermark);
    e->registers = watermark;
  }
}

/* Drops temporaries above the reserved watermark after a statement. */
static void clear_temps(Emit *e) {
  clear_above(e, e->reserved);
}

static void declare_variable(Emit *e, CVar *var) {
  if (var->storage == 3) {
    return; /* typedef: no runtime object */
  }
  if (var->storage == 1 || var->storage == 2) {
    return; /* static storage initializes in the module init function */
  }
  if (e->m->linear) {
    linear_declare(e, var);
    return;
  }
  int aggregate = var->type->kind == C_RECORD || var->type->kind == C_ARRAY;
  var->reg = fresh(e);
  if (e->typed) {
    move(e, var->reg,
         var->init
             ? typed_cast(e, typed_value(e, var->init), var->init->type, var->type)
             : typed_zero(e, var->type));
    return;
  }
  if (aggregate || var->address_taken) {
    size_t slots = (c99_sizeof(e->m->c, var->type) + 3) / 4;
    uint32_t block = new_block(e, slots);
    move(e, var->reg, make_object(e, block, const32(e, 0.0)));
    init_aggregate(e, var->reg, var->type, var->init);
  } else if (c99_is_wide_integer(var->type)) {
    var->wide_hi = fresh(e);
    if (var->init) {
      store_var(e, var, expression(e, var->init));
    }
  } else if (var->init) {
    uint32_t value = expression(e, var->init);
    if (function_pointer(var->init->type) != function_pointer(var->type)) {
      value = convert(e, value, var->init->type, var->type);
    }
    move(e, var->reg, value);
  }
}

static uint64_t switch_case_bits(CLoopCtx *ctx, uint64_t value) {
  return c99_is_wide_integer(ctx->switch_type) ? value : (uint32_t)value;
}

/* Collects case labels for the innermost switch, stopping at nested
 * switches. Duplicate values fail the same way C requires. */
static void collect_cases(Emit *e, CStmt *stmt, CLoopCtx *ctx) {
  if (!stmt) {
    return;
  }
  switch (stmt->kind) {
  case CS_CASE: {
    uint64_t bits = switch_case_bits(ctx, stmt->case_value);
    for (size_t i = 0; i < ctx->case_count; i++) {
      if (ctx->case_values[i] == bits) {
        c99_error(e->m->c, stmt->line, stmt->file, "duplicate case value 0x%llx",
                  (unsigned long long)stmt->case_value);
      }
    }
    if (ctx->case_count == ctx->case_capacity) {
      ctx->case_capacity = ctx->case_capacity ? ctx->case_capacity * 2 : 8;
      ctx->case_values =
          resize_array(ctx->case_values, ctx->case_capacity, sizeof *ctx->case_values);
      ctx->case_positions = resize_array(ctx->case_positions, ctx->case_capacity,
                                         sizeof *ctx->case_positions);
      ctx->case_jumps =
          resize_array(ctx->case_jumps, ctx->case_capacity, sizeof *ctx->case_jumps);
    }
    ctx->case_values[ctx->case_count++] = bits;
    collect_cases(e, stmt->body, ctx);
    return;
  }
  case CS_DEFAULT:
    if (ctx->has_default) {
      c99_error(e->m->c, stmt->line, stmt->file, "multiple default labels");
    }
    ctx->has_default = 1;
    collect_cases(e, stmt->body, ctx);
    return;
  case CS_SWITCH:
    return; /* nested switches own their labels */
  case CS_BLOCK:
    for (CStmt *n = stmt->list; n; n = n->next) {
      collect_cases(e, n, ctx);
    }
    return;
  case CS_IF:
    collect_cases(e, stmt->body, ctx);
    collect_cases(e, stmt->else_body, ctx);
    return;
  case CS_WHILE:
  case CS_DO:
  case CS_FOR:
    collect_cases(e, stmt->body, ctx);
    return;
  case CS_LABEL:
    collect_cases(e, stmt->body, ctx);
    return;
  default:
    return;
  }
}

static void normal_termination(Emit *e) {
  if (e->m->exit_handlers && e->module == e->frontend->entry &&
      !strcmp(e->fn->name, "main")) {
    uint32_t callback = TEMP(e, CLOSURE, (uint32_t)e->m->exit_handlers->index);
    TEMP(e, CALL, callback);
  }
}

static void statement(Emit *e, CStmt *stmt) {
  if (stmt && stmt->line) {
    EMIT(e, LINE, (uint32_t)stmt->line);
  }
  switch (stmt ? stmt->kind : CS_EMPTY) {
  case CS_BLOCK: {
    uint32_t reserved = e->reserved;
    int previous = enter_block(e);
    for (CStmt *n = stmt->list; n; n = n->next) {
      statement(e, n);
    }
    if (e->registers > e->reserved) {
      EMIT(e, CLEAR, e->reserved, e->registers - e->reserved);
    }
    e->registers = e->reserved;
    e->reserved = reserved;
    e->block = previous;
    break;
  }
  case CS_DECL: {
    for (CStmt *n = stmt->list; n; n = n->next) {
      CVar *var = (CVar *)n->expr;
      if (var) {
        declare_variable(e, var);
      }
    }
    e->reserved = e->registers;
    break;
  }
  case CS_EXPR:
    if (stmt->expr) {
      e->typed ? typed_value(e, stmt->expr) : expression(e, stmt->expr);
    }
    break;
  case CS_IF: {
    uint32_t condition = branch_condition(e, stmt->expr);
    uint32_t at = EMIT(e, BRANCH, condition, 0);
    statement(e, stmt->body);
    if (stmt->else_body) {
      uint32_t done = jump(e);
      patch(e, at, 1, here(e));
      statement(e, stmt->else_body);
      patch(e, done, 0, here(e));
    } else {
      patch(e, at, 1, here(e));
    }
    break;
  }
  case CS_WHILE: {
    uint32_t top = here(e);
    uint32_t condition = branch_condition(e, stmt->expr);
    uint32_t at = EMIT(e, BRANCH, condition, 0);
    CLoopCtx ctx = {0};
    ctx.parent = e->loops;
    e->loops = &ctx;
    statement(e, stmt->body);
    EMIT(e, JUMP, top);
    patch(e, at, 1, here(e));
    for (size_t i = 0; i < ctx.breaks.count; i++) {
      patch(e, ctx.breaks.data[i], 0, here(e));
    }
    for (size_t i = 0; i < ctx.continues.count; i++) {
      patch(e, ctx.continues.data[i], 0, top);
    }
    words_free(&ctx.breaks);
    words_free(&ctx.continues);
    e->loops = ctx.parent;
    break;
  }
  case CS_DO: {
    uint32_t top = here(e);
    CLoopCtx ctx = {0};
    ctx.parent = e->loops;
    e->loops = &ctx;
    statement(e, stmt->body);
    uint32_t condition_at = here(e);
    uint32_t condition = branch_condition(e, stmt->expr);
    uint32_t at = EMIT(e, BRANCH, condition, 0);
    EMIT(e, JUMP, top);
    patch(e, at, 1, here(e));
    for (size_t i = 0; i < ctx.breaks.count; i++) {
      patch(e, ctx.breaks.data[i], 0, here(e));
    }
    for (size_t i = 0; i < ctx.continues.count; i++) {
      patch(e, ctx.continues.data[i], 0, condition_at);
    }
    words_free(&ctx.breaks);
    words_free(&ctx.continues);
    e->loops = ctx.parent;
    break;
  }
  case CS_FOR: {
    if (stmt->list) {
      statement(e, stmt->list);
    }
    uint32_t top = here(e);
    uint32_t exit_patch = 0;
    if (stmt->expr) {
      uint32_t condition = branch_condition(e, stmt->expr);
      exit_patch = EMIT(e, BRANCH, condition, 0);
    }
    CLoopCtx ctx = {0};
    ctx.parent = e->loops;
    e->loops = &ctx;
    statement(e, stmt->body);
    uint32_t step = here(e);
    if (stmt->else_body && stmt->else_body->expr) {
      e->typed ? typed_value(e, stmt->else_body->expr)
               : expression(e, stmt->else_body->expr);
    }
    EMIT(e, JUMP, top);
    if (exit_patch) {
      patch(e, exit_patch, 1, here(e));
    }
    for (size_t i = 0; i < ctx.breaks.count; i++) {
      patch(e, ctx.breaks.data[i], 0, here(e));
    }
    for (size_t i = 0; i < ctx.continues.count; i++) {
      patch(e, ctx.continues.data[i], 0, step);
    }
    words_free(&ctx.breaks);
    words_free(&ctx.continues);
    e->loops = ctx.parent;
    break;
  }
  case CS_SWITCH: {
    uint32_t value = e->typed ? typed_value(e, stmt->expr) : expression(e, stmt->expr);
    CLoopCtx ctx = {0};
    ctx.parent = e->loops;
    ctx.is_switch = 1;
    ctx.switch_type = stmt->expr->type;
    collect_cases(e, stmt->body, &ctx);
    e->loops = &ctx;
    CLoopCtx *previous_switch = e->switch_ctx;
    e->switch_ctx = &ctx;
    for (size_t i = 0; i < ctx.case_count; i++) {
      if (e->typed) {
        uint32_t label = typed_integer(e, ctx.switch_type, ctx.case_values[i]);
        uint32_t eq = typed_compare(e, typed_kind(ctx.switch_type), 0, value, label);
        uint32_t at = EMIT(e, BRANCH, eq, 0);
        ctx.case_jumps[i] = jump(e);
        patch(e, at, 1, here(e));
        continue;
      }
      uint32_t label = integer_literal(e, ctx.case_values[i], ctx.switch_type);
      uint32_t eq =
          c99_is_wide_integer(ctx.switch_type)
              ? wide_compare(e, wide_words(e, value), wide_words(e, label), BIN_EQ, 0)
              : TEMP(e, BINARY, BIN_EQ, value, label);
      uint32_t at = EMIT(e, BRANCH, eq, 0);
      ctx.case_jumps[i] = jump(e);
      patch(e, at, 1, here(e));
    }
    uint32_t default_jump = jump(e);
    statement(e, stmt->body);
    uint32_t end = here(e);
    for (size_t i = 0; i < ctx.case_count; i++) {
      patch(e, ctx.case_jumps[i], 0, ctx.case_positions[i]);
    }
    patch(e, default_jump, 0, ctx.has_default ? ctx.default_position : end);
    for (size_t i = 0; i < ctx.breaks.count; i++) {
      patch(e, ctx.breaks.data[i], 0, end);
    }
    free(ctx.case_values);
    free(ctx.case_positions);
    free(ctx.case_jumps);
    words_free(&ctx.breaks);
    words_free(&ctx.continues);
    e->loops = ctx.parent;
    e->switch_ctx = previous_switch;
    break;
  }
  case CS_CASE: {
    CLoopCtx *ctx = e->switch_ctx;
    if (!ctx) {
      c99_error(e->m->c, stmt->line, stmt->file, "case label not within a switch");
    }
    uint64_t bits = switch_case_bits(ctx, stmt->case_value);
    for (size_t i = 0; i < ctx->case_count; i++) {
      if (ctx->case_values[i] == bits) {
        ctx->case_positions[i] = here(e);
        return;
      }
    }
    c99_error(e->m->c, stmt->line, stmt->file, "unregistered case value");
  }
  case CS_DEFAULT: {
    CLoopCtx *ctx = e->switch_ctx;
    if (!ctx) {
      c99_error(e->m->c, stmt->line, stmt->file, "default label not within a switch");
    }
    ctx->default_position = here(e);
    break;
  }
  case CS_BREAK: {
    CLoopCtx *ctx = e->loops;
    if (!ctx) {
      c99_error(e->m->c, stmt->line, stmt->file, "break outside a loop or switch");
    }
    words_push(&ctx->breaks, jump(e));
    break;
  }
  case CS_CONTINUE: {
    CLoopCtx *ctx = e->loops;
    while (ctx && ctx->is_switch) {
      ctx = ctx->parent;
    }
    if (!ctx) {
      c99_error(e->m->c, stmt->line, stmt->file, "continue outside a loop");
    }
    words_push(&ctx->continues, jump(e));
    break;
  }
  case CS_RETURN: {
    CType *result = e->fn->type->base;
    if (e->m->linear) {
      linear_return(e, stmt->expr);
      break;
    }
    if (e->typed) {
      uint32_t v;
      if (stmt->expr && result->kind != C_VOID) {
        v = typed_cast(e, typed_value(e, stmt->expr), stmt->expr->type, result);
      } else {
        if (stmt->expr) {
          typed_value(e, stmt->expr);
        }
        v = result->kind == C_VOID ? undefined_value(e) : typed_zero(e, result);
      }
      if (e->dynamic_entry && result->kind != C_VOID) {
        v = typed_cast(e, v, result, c99_int_type(C_DOUBLE));
      }
      EMIT(e, RETURN, v);
      break;
    }
    if (!stmt->expr) {
      normal_termination(e);
      if (c99_is_integer(result)) {
        EMIT(e, RETURN, integer_literal(e, 0, result));
      } else if (result->kind == C_POINTER || result->kind == C_ARRAY) {
        EMIT(e, RETURN, null_pointer(e));
      } else if (result->kind == C_FLOAT || result->kind == C_DOUBLE) {
        EMIT(e, RETURN, const32(e, 0.0));
      } else if (result->kind != C_VOID) {
        EMIT(e, RETURN, const32(e, 0.0));
      } else {
        EMIT(e, RETURN, undefined_value(e));
      }
      break;
    }
    uint32_t v = expression(e, stmt->expr);
    if (result->kind == C_RECORD) {
      v = aggregate_copy(e, v, result);
    } else if (result->kind != C_VOID) {
      v = convert(e, v, stmt->expr->type, result);
    }
    normal_termination(e);
    if (e->m->wide[e->fn->slot].result) {
      Wide words = wide_words(e, v);
      EMIT(e, SET, e->return_slot, const32(e, 0), words.hi);
      v = words.lo;
    }
    EMIT(e, RETURN, v);
    break;
  }
  case CS_GOTO: {
    CLabelNode *node = resize_array(NULL, 1, sizeof *node);
    *node = (CLabelNode){.name = stmt->text, .block = e->block, .at = jump(e)};
    node->next = e->gotos;
    e->gotos = node;
    break;
  }
  case CS_LABEL: {
    for (CLabelNode *l = e->labels; l; l = l->next) {
      if (!strcmp(l->name, stmt->text)) {
        c99_error(e->m->c, stmt->line, stmt->file, "duplicate label '%s'", stmt->text);
      }
    }
    CLabelNode *node = resize_array(NULL, 1, sizeof *node);
    *node = (CLabelNode){.name = stmt->text, .block = e->block, .at = here(e)};
    node->next = e->labels;
    e->labels = node;
    break;
  }
  case CS_EMPTY:
  default:
    break;
  }
  clear_temps(e);
}

/* ---------- function emission ---------- */

/* The portable ABI passes wide integer pairs, pointers and aggregates as
 * objects. Narrow arithmetic uses canonical numbers. */
static unsigned char parameter_byte(CType *type) {
  if (type->kind == C_VALUE || function_pointer(type)) {
    /* C callbacks may be a ZX function or the numeric null pointer. */
    return 255;
  }
  if (c99_is_arithmetic(type) && !c99_is_wide_integer(type) && !c99_is_complex(type)) {
    return ZX_NUMBER;
  }
  return ZX_OBJECT;
}

/* Unwind ordinary C calls by returning through their dispatchers. No native
 * stack address escapes. A unique frame token distinguishes recursive calls
 * to the same setjmp site, and only the matching frame resumes execution. */
static void emit_unwind(Emit *e) {
  if (e->unwind.count) {
    for (size_t i = 0; i < e->unwind.count; i++) {
      patch(e, e->unwind.data[i], 0, here(e));
    }
    e->registers = e->peak;
    if (e->continuations.count) {
      uint32_t pending = TEMP(e, GLOBAL_GET, e->m->shared_module, SLOT_JUMP);
      uint32_t saved = TEMP(e, GET, pending, const32(e, 0));
      uint32_t owner = TEMP(e, GET, saved, const32(e, 0));
      uint32_t outer = EMIT(e, BRANCH, TEMP(e, BINARY, BIN_EQ, owner, e->frame), 0);
      uint32_t site = TEMP(e, GET, saved, const32(e, 1));
      uint32_t value = TEMP(e, GET, pending, const32(e, 1));
      EMIT(e, GLOBAL_SET, e->m->shared_module, SLOT_JUMP, undefined_value(e));
      for (size_t i = 0; i < e->continuations.count; i += 2) {
        uint32_t next =
            EMIT(e, BRANCH, TEMP(e, BINARY, BIN_EQ, site, const32(e, i / 2)), 0);
        move(e, e->continuations.data[i + 1],
             e->m->linear ? linear_unbox(e, value, c99_int_type(C_INT)) : value);
        EMIT(e, JUMP, e->continuations.data[i]);
        patch(e, next, 1, here(e));
      }
      patch(e, outer, 1, here(e));
    }
    if (!strcmp(e->fn->name, "main")) {
      EMIT(e, THROW, TEMP(e, STRING, name_index(e, "invalid longjmp target")));
    } else if (e->m->linear) {
      CType *result = e->fn->type->base;
      EMIT(e, RETURN, result->kind == C_VOID     ? undefined_value(e)
                      : result->kind == C_RECORD ? e->sret_reg
                                                 : linear_zero(e, result));
    } else {
      EMIT(e, RETURN, undefined_value(e));
    }
  }
  words_free(&e->unwind);
  words_free(&e->continuations);
}

/* Only the unit initializer writes this private handle, publishing it before
 * user initializers or callbacks can enter a C function. Its contents remain
 * mutable: retain every data load, pointer update and cross-unit ensure call.
 * Inspect actual lowered uses so functions without static storage pay nothing.
 * A register above the completed body's peak survives every scoped CLEAR, and
 * the entry definition dominates branches, loops, gotos and longjmp resumes. */
static void reuse_static_block(Emit *e) {
  ZxFunction *out = output(e);
  uint32_t module = (uint32_t)e->m->module->index;
  int used = 0;
  for (uint32_t i = 0; i < out->length; i++) {
    ZxInstruction *op = &out->code[i];
    if (op->op == ZX_OP_GLOBAL_GET && op->args[1] == module &&
        op->args[2] == SLOT_STATIC_BLOCK) {
      used = 1;
      break;
    }
  }
  if (!used) {
    return;
  }
  ZxInstruction *body = out->code;
  uint32_t length = out->length;
  out->code = NULL;
  out->length = 0;
  e->code = (CodeBuffer){0};
  e->registers = e->peak;
  uint32_t block = TEMP(e, GLOBAL_GET, module, SLOT_STATIC_BLOCK);
  for (uint32_t i = 0; i < length; i++) {
    ZxInstruction *op = &body[i];
    if (op->op == ZX_OP_GLOBAL_GET && op->args[1] == module &&
        op->args[2] == SLOT_STATIC_BLOCK) {
      EMIT(e, MOVE, op->args[0], block);
    } else if (op->op == ZX_OP_JUMP) {
      EMIT(e, JUMP, op->args[0] + 1);
    } else if (op->op == ZX_OP_BRANCH) {
      EMIT(e, BRANCH, op->args[0], op->args[1] + 1);
    } else {
      emit_words(e, op->op, op->args, op->count);
    }
  }
  free(body);
}

static void emit_function(CModule *m, CFn *fn, uint32_t index) {
  Emit e = {0};
  e.frontend = m->frontend;
  e.module = m->module;
  e.m = m;
  e.fn = fn;
  e.index = index;
  e.block = -1;
  enter_block(&e);
  ZxFunction *out = &m->program->functions[index];
  *out = (ZxFunction){.name = frontend_name(m->frontend, fn->name),
                      .module = (uint32_t)m->module->index,
                      .source_line = (uint32_t)fn->line,
                      .result = 255,
                      .captures = 0};
  CWideCall wide = m->wide[fn->slot];
  size_t arity = fn->type->param_count + fn->type->variadic + wide.args + wide.result;
  out->arity = (uint32_t)arity;
  out->locals = (uint32_t)arity;
  out->parameters = resize_array(NULL, arity ? arity : 1, 1);
  uint32_t position = 0;
  for (CVar *v = fn->params; v; v = v->next, position++) {
    if (wide.args && c99_is_wide_integer(v->type)) {
      out->parameters[position] = ZX_NUMBER;
      v->reg = TEMP(&e, LOCAL_GET, position);
      ++position;
      out->parameters[position] = ZX_NUMBER;
      v->wide_hi = TEMP(&e, LOCAL_GET, position);
      continue;
    }
    out->parameters[position] = parameter_byte(v->type);
    int aggregate = v->type->kind == C_RECORD || v->type->kind == C_ARRAY;
    v->reg = fresh(&e);
    uint32_t incoming = TEMP(&e, LOCAL_GET, position);
    if (aggregate) {
      move(&e, v->reg, aggregate_copy(&e, incoming, v->type));
    } else if (v->address_taken) {
      /* Addressable parameters own fresh storage initialized by value. */
      size_t slots = (c99_sizeof(m->c, v->type) + 3) / 4;
      uint32_t block = new_block(&e, slots);
      move(&e, v->reg, make_object(&e, block, const32(&e, 0.0)));
      store_value(&e, v->reg, incoming, v->type);
    } else {
      move(&e, v->reg, incoming);
    }
  }
  if (wide.result) {
    out->parameters[position] = ZX_ARRAY;
    e.return_slot = TEMP(&e, LOCAL_GET, position);
  }
  /* Helpers above the growth budget stay out of line. Reuse one high
   * word per activation, including calls inside loops and recursion. */
  if (!m->nonlocal_jumps && (fn->wide_cost > WIDE_GROWTH || wide.receives)) {
    e.result_slot = TEMP(&e, ARRAY, const32(&e, 0));
  }
  if (m->nonlocal_jumps) {
    e.frame = TEMP(&e, ARRAY);
  }
  e.reserved = e.registers;
  statement(&e, fn->body);
  CType *result = fn->type->base;
  uint32_t fallback;
  if (result->kind == C_POINTER) {
    fallback = null_pointer(&e);
  } else if (c99_is_integer(result)) {
    fallback = integer_literal(&e, 0, result);
  } else if (result->kind == C_VOID) {
    fallback = undefined_value(&e);
  } else {
    fallback = const32(&e, 0.0);
  }
  normal_termination(&e);
  EMIT(&e, RETURN, fallback);
  emit_unwind(&e);
  resolve_gotos(&e);
  reuse_static_block(&e);
  out->registers = e.peak;
  free(e.wide_defs);
  free(e.parents);
}

/* ---------- helper functions lowered as real ZX code ---------- */

typedef struct {
  CModule *m;
  Emit e;
} Helper;

static uint32_t h_local(Helper *h, uint32_t index) {
  return TEMP(&h->e, LOCAL_GET, index);
}

static uint32_t h_get_field(Helper *h, uint32_t value, const char *field) {
  uint32_t key = TEMP(&h->e, STRING, name_index(&h->e, field));
  return TEMP(&h->e, GET, value, key);
}

static uint32_t h_pointer(Helper *h, uint32_t base, uint32_t offset) {
  return make_object(&h->e, base, offset);
}

static uint32_t h_offset(Helper *h, uint32_t p, uint32_t add) {
  return h_pointer(h, h_get_field(h, p, "b"),
                   TEMP(&h->e, BINARY, BIN_ADD, h_get_field(h, p, "o"), add));
}

static uint32_t h_call_helper(Helper *h, int helper, uint32_t *args, size_t count) {
  return helper_call(&h->e, helper, args, count);
}

static void helper_begin(Helper *h, CModule *m, uint32_t index, int helper,
                         size_t arity, const unsigned char *parameters) {
  h->m = m;
  Emit *e = &h->e;
  *e = (Emit){0};
  e->frontend = m->frontend;
  e->module = m->module;
  e->m = m;
  e->index = index;
  e->block = -1;
  enter_block(e);
  ZxFunction *out = &m->program->functions[index];
  *out = (ZxFunction){.name = frontend_name(m->frontend, helper_names[helper]),
                      .module = (uint32_t)m->module->index,
                      .result = 255,
                      .captures = 0};
  out->arity = (uint32_t)arity;
  out->locals = (uint32_t)arity;
  out->parameters = resize_array(NULL, arity ? arity : 1, 1);
  for (size_t i = 0; i < arity; i++) {
    out->parameters[i] = parameters[i];
  }
}

static void helper_end(Helper *h) {
  ZxFunction *out = &h->m->program->functions[h->e.index];
  out->registers = h->e.registers;
  free(h->e.parents);
}

/* Keep storage separate from block identity so all copies of a C pointer
 * refer to the same allocation and can release its backing array. */
static uint32_t zeroed_block(Emit *e, uint32_t n) {
  uint32_t constructor = TEMP(e, BUILTIN, ZX_BUILTIN_ARRAY);
  uint32_t arr = TEMP(e, CALL, constructor, n);
  uint32_t ignored = fresh(e);
  EMIT(e, METHOD, ignored, arr, name_index(e, "fill"), const32(e, 0.0));
  return TEMP(e, ARRAY, arr);
}

static void emit_block_new(Helper *h) {
  EMIT(&h->e, RETURN, zeroed_block(&h->e, h_local(h, 0)));
}

static void emit_heap_block(Helper *h) {
  Emit *e = &h->e;
  uint32_t bytes = TEMP(e, CAPTURE_GET, 0);
  uint32_t rounded = TEMP(e, BINARY, BIN_ADD, bytes, const32(e, 3.0));
  uint32_t slots = norm_u32(e, TEMP(e, BINARY, BIN_DIV, rounded, const32(e, 4.0)));
  uint32_t block = zeroed_block(e, slots);
  EMIT(e, RETURN, h_pointer(h, block, const32(e, 0.0)));
}

/* A snapshot owns its buffer. Only the selected words are retained, even
 * when the caller supplies an interior pointer into a much larger block. */
static void emit_copy_words(Helper *h) {
  Emit *e = &h->e;
  uint32_t src = TEMP(e, CAPTURE_GET, 0);
  uint32_t count = TEMP(e, CAPTURE_GET, 1);
  uint32_t zero = const32(e, 0.0);
  uint32_t missing = EMIT(e, BRANCH, pointer_truth(e, src), 0);
  uint32_t empty = EMIT(e, BRANCH, count, 0);
  uint32_t offset = pointer_offset(e, src);
  uint32_t unaligned =
      EMIT(e, BRANCH, TEMP(e, BINARY, BIN_EQ, lane_of(e, offset), zero), 0);
  uint32_t data = block_data(e, pointer_block(e, src));
  uint32_t length = TEMP(e, GET, data, TEMP(e, STRING, name_index(e, "length")));
  uint32_t first = slot_of(e, offset);
  uint32_t end = TEMP(e, BINARY, BIN_ADD, first, count);
  uint32_t outside = EMIT(e, BRANCH, TEMP(e, BINARY, BIN_LE, end, length), 0);
  /* Construct directly from a complete array. Slicing first would allocate
   * and trace another full row of tagged values just to discard it. */
  uint32_t whole = EMIT(e, BRANCH, TEMP(e, BINARY, BIN_NE, length, count), 0);
  EMIT(e, METHOD, data, data, name_index(e, "slice"), first, end);
  patch(e, whole, 1, here(e));
  uint32_t create = TEMP(e, BUILTIN, ZX_BUILTIN_NUMERIC_ARRAY);
  uint32_t words =
      TEMP(e, CALL, create, number(e, ZX_TA_U32), number(e, ZX_TA_NEW), data);
  EMIT(e, RETURN, h_pointer(h, TEMP(e, ARRAY, words), zero));
  patch(e, missing, 1, here(e));
  patch(e, empty, 1, here(e));
  patch(e, unaligned, 1, here(e));
  patch(e, outside, 1, here(e));
  EMIT(e, RETURN, null_pointer(e));
}

static void emit_allocation(Helper *h, int copy_words) {
  Emit *e = &h->e;
  uint32_t base = (uint32_t)e->m->c->function_base;
  uint32_t first = TEMP(e, CELL_LOCAL, 0);
  uint32_t body;
  if (copy_words) {
    uint32_t count = TEMP(e, CELL_LOCAL, 1);
    body = TEMP(e, CLOSURE, base + HELPER_COPY_WORDS_BODY, first, count);
  } else {
    body = TEMP(e, CLOSURE, base + HELPER_HEAP_BLOCK, first);
  }
  uint32_t failure = TEMP(e, GLOBAL_GET, (uint32_t)e->m->module->index,
                          SLOT_HELPERS + HELPER_HEAP_FAILURE);
  uint32_t result = TEMP(e, TRY, body, failure, undefined_value(e));
  EMIT(e, RETURN, TEMP(e, GET, result, const32(e, 1.0)));
}

static void emit_calloc(Helper *h) {
  Emit *e = &h->e;
  uint32_t bytes = TEMP(e, BINARY, BIN_MUL, h_local(h, 0), h_local(h, 1));
  /* Every product that fits in portable size_t is exact as a ZX number. */
  uint32_t overflow = TEMP(e, BINARY, BIN_GT, bytes, const32(e, UINT32_MAX));
  uint32_t fits = EMIT(e, BRANCH, overflow, 0);
  EMIT(e, RETURN, null_pointer(e));
  patch(e, fits, 1, here(e));
  EMIT(e, RETURN, h_call_helper(h, HELPER_MALLOC, &bytes, 1));
}

static void emit_free(Helper *h) {
  Emit *e = &h->e;
  uint32_t pointer = h_local(h, 0);
  uint32_t absent = EMIT(e, BRANCH, pointer_truth(e, pointer), 0);
  uint32_t block = pointer_block(e, pointer);
  EMIT(e, SET, block, const32(e, 0.0), undefined_value(e));
  patch(e, absent, 1, here(e));
  EMIT(e, RETURN, undefined_value(e));
}

static void emit_realloc(Helper *h) {
  Emit *e = &h->e;
  uint32_t pointer = h_local(h, 0);
  uint32_t bytes = h_local(h, 1);
  uint32_t live = pointer_truth(e, pointer);
  uint32_t empty = branch_select(e, TEMP(e, BINARY, BIN_EQ, bytes, const32(e, 0.0)));
  uint32_t release = TEMP(e, BINARY, BIN_BAND, live, empty);
  uint32_t allocate = EMIT(e, BRANCH, release, 0);
  h_call_helper(h, HELPER_FREE, &pointer, 1);
  EMIT(e, RETURN, null_pointer(e));
  patch(e, allocate, 1, here(e));

  uint32_t replacement = h_call_helper(h, HELPER_MALLOC, &bytes, 1);
  uint32_t copy = TEMP(e, BINARY, BIN_BAND, live, pointer_truth(e, replacement));
  uint32_t skip_copy = EMIT(e, BRANCH, copy, 0);
  uint32_t from = block_data(e, pointer_block(e, pointer));
  uint32_t to = block_data(e, pointer_block(e, replacement));
  uint32_t length_key = TEMP(e, STRING, name_index(e, "length"));
  uint32_t from_length = TEMP(e, GET, from, length_key);
  uint32_t to_length = TEMP(e, GET, to, length_key);
  uint32_t limit = fresh(e);
  move(e, limit, from_length);
  uint32_t shorter = TEMP(e, BINARY, BIN_LT, to_length, from_length);
  uint32_t keep_limit = EMIT(e, BRANCH, shorter, 0);
  move(e, limit, to_length);
  patch(e, keep_limit, 1, here(e));

  /* Raw slots preserve tagged pointer and floating-point values as well as
   * packed integers. A partial final slot contains the remaining bytes. */
  uint32_t index = fresh(e);
  move(e, index, const32(e, 0.0));
  uint32_t loop = here(e);
  uint32_t more = TEMP(e, BINARY, BIN_LT, index, limit);
  uint32_t copied = EMIT(e, BRANCH, more, 0);
  EMIT(e, SET, to, index, TEMP(e, GET, from, index));
  move(e, index, TEMP(e, BINARY, BIN_ADD, index, const32(e, 1.0)));
  EMIT(e, JUMP, loop);
  patch(e, copied, 1, here(e));
  h_call_helper(h, HELPER_FREE, &pointer, 1);
  patch(e, skip_copy, 1, here(e));
  EMIT(e, RETURN, replacement);
}

/* __c_byte_at(p): one memory byte as a number. */
static void emit_byte_get(Helper *h) {
  Emit *e = &h->e;
  uint32_t p = h_local(h, 0);
  uint32_t base = h_get_field(h, p, "b");
  uint32_t offset = norm_u32(e, h_get_field(h, p, "o"));
  uint32_t slot = TEMP(e, BINARY, BIN_LSHR, offset, const32(e, 2.0));
  uint32_t lane = TEMP(e, BINARY, BIN_BAND, offset, const32(e, 3.0));
  uint32_t shift = TEMP(e, BINARY, BIN_MUL, lane, const32(e, 8.0));
  uint32_t raw = array_get(e, base, slot);
  uint32_t moved = TEMP(e, BINARY, BIN_LSHR, raw, shift);
  EMIT(e, RETURN, TEMP(e, BINARY, BIN_BAND, moved, const32(e, 255.0)));
}

/* __c_set_byte(p, v): one read-modify-write byte lane. */
static void emit_byte_set(Helper *h) {
  Emit *e = &h->e;
  uint32_t p = h_local(h, 0);
  uint32_t v = h_local(h, 1);
  uint32_t base = h_get_field(h, p, "b");
  uint32_t offset = norm_u32(e, h_get_field(h, p, "o"));
  uint32_t slot = TEMP(e, BINARY, BIN_LSHR, offset, const32(e, 2.0));
  uint32_t lane = TEMP(e, BINARY, BIN_BAND, offset, const32(e, 3.0));
  uint32_t shift = TEMP(e, BINARY, BIN_MUL, lane, const32(e, 8.0));
  uint32_t raw = array_get(e, base, slot);
  uint32_t shifted =
      norm_u32(e, TEMP(e, BINARY, BIN_SHL,
                       TEMP(e, BINARY, BIN_BAND, v, const32(e, 255.0)), shift));
  uint32_t mask = norm_u32(e, TEMP(e, BINARY, BIN_SHL, const32(e, 255.0), shift));
  uint32_t cleared =
      TEMP(e, BINARY, BIN_BAND, raw, TEMP(e, UNARY, UNARY_COMPLEMENT, mask));
  uint32_t updated = norm_u32(e, TEMP(e, BINARY, BIN_BOR, cleared, shifted));
  array_set(e, base, slot, updated);
  EMIT(e, RETURN, undefined_value(e));
}

/* Copies byte i of src into dst through the byte helpers. */
static void copy_index(Helper *h, uint32_t dst, uint32_t src, uint32_t i) {
  uint32_t sp = h_offset(h, src, i);
  uint32_t byte_args[1] = {sp};
  uint32_t byte = h_call_helper(h, HELPER_BYTE_GET, byte_args, 1);
  uint32_t dp = h_offset(h, dst, i);
  uint32_t set_args[2] = {dp, byte};
  h_call_helper(h, HELPER_BYTE_SET, set_args, 2);
}

/* Complete aligned slots preserve tagged values as well as integer bytes.
 * Partial and unaligned copies retain the byte-oriented C memory behavior. */
static void copy_step(Helper *h, uint32_t dst, uint32_t src, uint32_t i, uint32_t n,
                      int backward) {
  Emit *e = &h->e;
  uint32_t four = const32(e, 4.0);
  uint32_t offset = backward ? TEMP(e, BINARY, BIN_SUB, i, const32(e, 3.0)) : i;
  uint32_t fits = backward
                      ? TEMP(e, BINARY, BIN_GE, i, const32(e, 3.0))
                      : TEMP(e, BINARY, BIN_LE, TEMP(e, BINARY, BIN_ADD, i, four), n);
  uint32_t src_offset = TEMP(e, BINARY, BIN_ADD, h_get_field(h, src, "o"), offset);
  uint32_t dst_offset = TEMP(e, BINARY, BIN_ADD, h_get_field(h, dst, "o"), offset);
  uint32_t src_aligned = TEMP(
      e, BINARY, BIN_EQ, TEMP(e, BINARY, BIN_MOD, src_offset, four), const32(e, 0.0));
  uint32_t dst_aligned = TEMP(
      e, BINARY, BIN_EQ, TEMP(e, BINARY, BIN_MOD, dst_offset, four), const32(e, 0.0));
  uint32_t aligned = TEMP(e, BINARY, BIN_BAND, branch_select(e, src_aligned),
                          branch_select(e, dst_aligned));
  uint32_t whole = TEMP(e, BINARY, BIN_BAND, branch_select(e, fits), aligned);
  uint32_t partial = EMIT(e, BRANCH, whole, 0);
  uint32_t value = array_get(e, h_get_field(h, src, "b"), slot_of(e, src_offset));
  array_set(e, h_get_field(h, dst, "b"), slot_of(e, dst_offset), value);
  move(e, i, TEMP(e, BINARY, backward ? BIN_SUB : BIN_ADD, i, four));
  uint32_t done = jump(e);
  patch(e, partial, 1, here(e));
  copy_index(h, dst, src, i);
  move(e, i, TEMP(e, BINARY, backward ? BIN_SUB : BIN_ADD, i, const32(e, 1.0)));
  patch(e, done, 0, here(e));
}

/* Copy tagged slots directly when the span is word-aligned. Both C helpers
 * can use the same overlap-safe operation for copies within a block. */
static void emit_memory_copy(Helper *h) {
  Emit *e = &h->e;
  uint32_t dst = h_local(h, 0), src = h_local(h, 1), n = h_local(h, 2);
  uint32_t zero = const32(e, 0.0);
  uint32_t nonempty = EMIT(e, BRANCH, TEMP(e, BINARY, BIN_EQ, n, zero), 0);
  EMIT(e, RETURN, dst);
  patch(e, nonempty, 1, here(e));

  uint32_t dst_base = h_get_field(h, dst, "b");
  uint32_t src_base = h_get_field(h, src, "b");
  uint32_t dst_offset = h_get_field(h, dst, "o");
  uint32_t src_offset = h_get_field(h, src, "o");
  uint32_t same = branch_select(e, TEMP(e, BINARY, BIN_EQ, dst_base, src_base));
  uint32_t offsets = TEMP(e, BINARY, BIN_BOR, dst_offset, src_offset);
  uint32_t span = TEMP(e, BINARY, BIN_BOR, offsets, n);
  uint32_t aligned = TEMP(e, BINARY, BIN_EQ, lane_of(e, span), zero);
  uint32_t unaligned = EMIT(e, BRANCH, aligned, 0);
  uint32_t data = block_data(e, dst_base);
  uint32_t target = slot_of(e, dst_offset);
  uint32_t first = slot_of(e, src_offset);
  uint32_t count = slot_of(e, n);
  uint32_t end = TEMP(e, BINARY, BIN_ADD, first, count);
  uint32_t distinct = EMIT(e, BRANCH, same, 0);
  uint32_t ignored = fresh(e);
  EMIT(e, METHOD, ignored, data, name_index(e, "copyWithin"), target, first, end);
  EMIT(e, RETURN, dst);
  patch(e, distinct, 1, here(e));

  /* Replace a complete destination in one operation. Preserve surrounding
   * slots in a partial destination, including any pointer or function tags. */
  uint32_t source = block_data(e, src_base);
  uint32_t length = TEMP(e, GET, data, TEMP(e, STRING, name_index(e, "length")));
  uint32_t whole = branch_select(e, TEMP(e, BINARY, BIN_EQ, count, length));
  uint32_t start = branch_select(e, TEMP(e, BINARY, BIN_EQ, target, zero));
  uint32_t partial = EMIT(e, BRANCH, TEMP(e, BINARY, BIN_BAND, whole, start), 0);
  uint32_t replacement = tagged_slice(e, source, first, end);
  EMIT(e, SET, dst_base, zero, replacement);
  EMIT(e, RETURN, dst);
  patch(e, partial, 1, here(e));
  uint32_t one = const32(e, 1.0);
  uint32_t slot_top = here(e);
  uint32_t more = EMIT(e, BRANCH, TEMP(e, BINARY, BIN_LT, first, end), 0);
  uint32_t value = TEMP(e, GET, source, first);
  EMIT(e, SET, data, target, value);
  move(e, first, TEMP(e, BINARY, BIN_ADD, first, one));
  move(e, target, TEMP(e, BINARY, BIN_ADD, target, one));
  EMIT(e, JUMP, slot_top);
  patch(e, more, 1, here(e));
  EMIT(e, RETURN, dst);

  patch(e, unaligned, 1, here(e));
  uint32_t higher = branch_select(e, TEMP(e, BINARY, BIN_GT, dst_offset, src_offset));
  uint32_t backward = TEMP(e, BINARY, BIN_BAND, same, higher);
  uint32_t branch_forward = EMIT(e, BRANCH, backward, 0);
  /* Backward loop for overlapping moves toward higher addresses. */
  uint32_t back = fresh(e);
  move(e, back, TEMP(e, BINARY, BIN_SUB, n, const32(e, 1.0)));
  uint32_t back_top = here(e);
  uint32_t back_again = TEMP(e, BINARY, BIN_GE, back, const32(e, 0.0));
  uint32_t back_at = EMIT(e, BRANCH, back_again, 0);
  copy_step(h, dst, src, back, n, 1);
  EMIT(e, JUMP, back_top);
  patch(e, back_at, 1, here(e));
  uint32_t done = jump(e);
  patch(e, branch_forward, 1, here(e));
  /* Forward loop. */
  uint32_t i = fresh(e);
  move(e, i, const32(e, 0.0));
  uint32_t top = here(e);
  uint32_t again = TEMP(e, BINARY, BIN_LT, i, n);
  uint32_t at = EMIT(e, BRANCH, again, 0);
  copy_step(h, dst, src, i, n, 0);
  EMIT(e, JUMP, top);
  patch(e, at, 1, here(e));
  patch(e, done, 0, here(e));
  EMIT(e, RETURN, dst);
}

/* __c_memset(dst, v, n): replace complete slots without reading tagged values. */
static void emit_memset(Helper *h) {
  Emit *e = &h->e;
  uint32_t dst = h_local(h, 0), v = h_local(h, 1), n = h_local(h, 2);
  uint32_t byte = TEMP(e, BINARY, BIN_BAND, v, const32(e, 255.0));
  uint32_t word = TEMP(e, BINARY, BIN_MUL, byte, const32(e, 16843009.0));
  uint32_t four = const32(e, 4.0);
  uint32_t base = h_get_field(h, dst, "b");
  uint32_t start = h_get_field(h, dst, "o");
  uint32_t span = TEMP(e, BINARY, BIN_BOR, start, n);
  uint32_t span_aligned =
      TEMP(e, BINARY, BIN_EQ, TEMP(e, BINARY, BIN_BAND, span, const32(e, 3.0)),
           const32(e, 0.0));
  uint32_t nonempty = branch_select(e, TEMP(e, BINARY, BIN_GT, n, const32(e, 0.0)));
  uint32_t small =
      EMIT(e, BRANCH,
           TEMP(e, BINARY, BIN_BAND, branch_select(e, span_aligned), nonempty), 0);
  uint32_t data = block_data(e, base);
  uint32_t first = TEMP(e, BINARY, BIN_DIV, start, four);
  uint32_t end = TEMP(e, BINARY, BIN_DIV, TEMP(e, BINARY, BIN_ADD, start, n), four);
  uint32_t ignored = fresh(e);
  EMIT(e, METHOD, ignored, data, name_index(e, "fill"), word, first, end);
  EMIT(e, RETURN, dst);
  patch(e, small, 1, here(e));
  uint32_t i = fresh(e);
  move(e, i, const32(e, 0.0));
  uint32_t top = here(e);
  uint32_t again = TEMP(e, BINARY, BIN_LT, i, n);
  uint32_t at = EMIT(e, BRANCH, again, 0);
  uint32_t offset = TEMP(e, BINARY, BIN_ADD, start, i);
  uint32_t fits = TEMP(e, BINARY, BIN_LE, TEMP(e, BINARY, BIN_ADD, i, four), n);
  uint32_t bulk_aligned =
      TEMP(e, BINARY, BIN_EQ, TEMP(e, BINARY, BIN_MOD, offset, four), const32(e, 0.0));
  uint32_t whole =
      TEMP(e, BINARY, BIN_BAND, branch_select(e, fits), branch_select(e, bulk_aligned));
  uint32_t partial = EMIT(e, BRANCH, whole, 0);
  array_set(e, base, slot_of(e, offset), word);
  move(e, i, TEMP(e, BINARY, BIN_ADD, i, four));
  uint32_t done = jump(e);
  patch(e, partial, 1, here(e));
  uint32_t dp = h_offset(h, dst, i);
  uint32_t set_args[2] = {dp, byte};
  h_call_helper(h, HELPER_BYTE_SET, set_args, 2);
  move(e, i, TEMP(e, BINARY, BIN_ADD, i, const32(e, 1.0)));
  patch(e, done, 0, here(e));
  EMIT(e, JUMP, top);
  patch(e, at, 1, here(e));
  EMIT(e, RETURN, dst);
}

/* __c_strlen(p): bytes until a zero byte. */
static void emit_strlen(Helper *h) {
  Emit *e = &h->e;
  uint32_t p = h_local(h, 0);
  uint32_t i = fresh(e);
  move(e, i, const32(e, 0.0));
  uint32_t top = here(e);
  uint32_t sp = h_offset(h, p, i);
  uint32_t get_args[1] = {sp};
  uint32_t byte = h_call_helper(h, HELPER_BYTE_GET, get_args, 1);
  uint32_t zero = TEMP(e, BINARY, BIN_EQ, byte, const32(e, 0.0));
  uint32_t at = EMIT(e, BRANCH, zero, 0);
  EMIT(e, RETURN, i);
  patch(e, at, 1, here(e));
  move(e, i, TEMP(e, BINARY, BIN_ADD, i, const32(e, 1.0)));
  EMIT(e, JUMP, top);
}

/* Shared compare body for strcmp/strncmp; returns the result register. */
static uint32_t compare_loop(Helper *h, uint32_t a, uint32_t b, uint32_t bound,
                             int bounded) {
  Emit *e = &h->e;
  uint32_t i = fresh(e);
  move(e, i, const32(e, 0.0));
  uint32_t result = fresh(e);
  uint32_t top = here(e);
  uint32_t exit_patch = 0;
  if (bounded) {
    uint32_t again = TEMP(e, BINARY, BIN_LT, i, bound);
    exit_patch = EMIT(e, BRANCH, again, 0);
  }
  uint32_t pa = h_offset(h, a, i);
  uint32_t get_a[1] = {pa};
  uint32_t ca = h_call_helper(h, HELPER_BYTE_GET, get_a, 1);
  uint32_t pb = h_offset(h, b, i);
  uint32_t get_b[1] = {pb};
  uint32_t cb = h_call_helper(h, HELPER_BYTE_GET, get_b, 1);
  uint32_t differ = TEMP(e, BINARY, BIN_NE, ca, cb);
  uint32_t same_branch = EMIT(e, BRANCH, differ, 0);
  uint32_t less = TEMP(e, BINARY, BIN_LT, ca, cb);
  uint32_t less_branch = EMIT(e, BRANCH, less, 0);
  move(e, result, const32(e, -1.0)); /* a < b */
  uint32_t done1 = jump(e);
  patch(e, less_branch, 1, here(e));
  move(e, result, const32(e, 1.0)); /* a > b */
  uint32_t done2 = jump(e);
  patch(e, same_branch, 1, here(e));
  uint32_t zero = TEMP(e, BINARY, BIN_EQ, ca, const32(e, 0.0));
  uint32_t zero_branch = EMIT(e, BRANCH, zero, 0);
  move(e, result, const32(e, 0.0));
  uint32_t done3 = jump(e);
  patch(e, zero_branch, 1, here(e));
  move(e, i, TEMP(e, BINARY, BIN_ADD, i, const32(e, 1.0)));
  EMIT(e, JUMP, top);
  if (bounded) {
    patch(e, exit_patch, 1, here(e));
    move(e, result, const32(e, 0.0));
  }
  /* Difference results skip the exhaustion default above. */
  patch(e, done1, 0, here(e));
  patch(e, done2, 0, here(e));
  patch(e, done3, 0, here(e));
  return result;
}

static void emit_strcmp(Helper *h) {
  EMIT(&h->e, RETURN, compare_loop(h, h_local(h, 0), h_local(h, 1), 0, 0));
}

static void emit_strncmp(Helper *h) {
  EMIT(&h->e, RETURN, compare_loop(h, h_local(h, 0), h_local(h, 1), h_local(h, 2), 1));
}

/* __c_assert_fail: assertions abort with a runtime error. */
static void emit_assert_fail(Helper *h) {
  uint32_t message = TEMP(&h->e, STRING, name_index(&h->e, "assertion failed"));
  EMIT(&h->e, THROW, message);
}

static void emit_helper(CModule *m, int helper, uint32_t index) {
  Helper h;
  static const unsigned char one_object[] = {ZX_OBJECT};
  static const unsigned char object_number[] = {ZX_OBJECT, ZX_NUMBER};
  static const unsigned char two_objects[] = {ZX_OBJECT, ZX_OBJECT};
  static const unsigned char number_one[] = {ZX_NUMBER};
  static const unsigned char two_numbers[] = {ZX_NUMBER, ZX_NUMBER};
  static const unsigned char any_one[] = {255};
  static const unsigned char object_object_number[] = {ZX_OBJECT, ZX_OBJECT, ZX_NUMBER};
  static const unsigned char object_number_number[] = {ZX_OBJECT, ZX_NUMBER, ZX_NUMBER};
  switch (helper) {
  case HELPER_BLOCK_NEW:
    helper_begin(&h, m, index, helper, 1, number_one);
    emit_block_new(&h);
    break;
  case HELPER_BYTE_GET:
    helper_begin(&h, m, index, helper, 1, one_object);
    emit_byte_get(&h);
    break;
  case HELPER_BYTE_SET:
    helper_begin(&h, m, index, helper, 2, object_number);
    emit_byte_set(&h);
    break;
  case HELPER_MEMCPY:
  case HELPER_MEMMOVE:
    helper_begin(&h, m, index, helper, 3, object_object_number);
    emit_memory_copy(&h);
    break;
  case HELPER_MEMSET:
    helper_begin(&h, m, index, helper, 3, object_number_number);
    emit_memset(&h);
    break;
  case HELPER_STRLEN:
    helper_begin(&h, m, index, helper, 1, one_object);
    emit_strlen(&h);
    break;
  case HELPER_STRCMP:
    helper_begin(&h, m, index, helper, 2, two_objects);
    emit_strcmp(&h);
    break;
  case HELPER_STRNCMP:
    helper_begin(&h, m, index, helper, 3, object_object_number);
    emit_strncmp(&h);
    break;
  case HELPER_ASSERT_FAIL:
    helper_begin(&h, m, index, helper, 3, object_object_number);
    emit_assert_fail(&h);
    break;
  case HELPER_MALLOC:
    helper_begin(&h, m, index, helper, 1, number_one);
    emit_allocation(&h, 0);
    break;
  case HELPER_CALLOC:
    helper_begin(&h, m, index, helper, 2, two_numbers);
    emit_calloc(&h);
    break;
  case HELPER_REALLOC:
    helper_begin(&h, m, index, helper, 2, object_number);
    emit_realloc(&h);
    break;
  case HELPER_FREE:
    helper_begin(&h, m, index, helper, 1, one_object);
    emit_free(&h);
    break;
  case HELPER_HEAP_BLOCK:
    helper_begin(&h, m, index, helper, 0, NULL);
    output(&h.e)->captures = 1;
    emit_heap_block(&h);
    break;
  case HELPER_COPY_WORDS:
    helper_begin(&h, m, index, helper, 2, object_number);
    emit_allocation(&h, 1);
    break;
  case HELPER_COPY_WORDS_BODY:
    helper_begin(&h, m, index, helper, 0, NULL);
    output(&h.e)->captures = 2;
    emit_copy_words(&h);
    break;
  case HELPER_HEAP_FAILURE:
    helper_begin(&h, m, index, helper, 1, any_one);
    EMIT(&h.e, RETURN, null_pointer(&h.e));
    break;
  case HELPER_VALUE_BIND:
  case HELPER_VALUE_PARTIAL: {
    static const unsigned char any_two[] = {255, 255};
    helper_begin(&h, m, index, helper, 2, any_two);
    uint32_t function = TEMP(&h.e, CELL_LOCAL, 0);
    uint32_t context = TEMP(&h.e, CELL_LOCAL, 1);
    unsigned body =
        helper == HELPER_VALUE_BIND ? HELPER_VALUE_CALLBACK : HELPER_VALUE_FORWARD;
    uint32_t callback =
        TEMP(&h.e, CLOSURE, m->c->function_base + body, function, context);
    EMIT(&h.e, RETURN, callback);
    break;
  }
  case HELPER_VALUE_FORWARD:
  case HELPER_VALUE_CALLBACK: {
    helper_begin(&h, m, index, helper, 0, NULL);
    output(&h.e)->captures = 2;
    uint32_t function = TEMP(&h.e, CAPTURE_GET, 0);
    uint32_t context = TEMP(&h.e, CAPTURE_GET, 1);
    uint32_t arguments = TEMP(&h.e, VARARGS, 0);
    if (helper == HELPER_VALUE_FORWARD) {
      /* Pass the context as one argument, even when it is itself an array. */
      uint32_t single = TEMP(&h.e, BOOLEAN, 0);
      uint32_t spread = TEMP(&h.e, BOOLEAN, 1);
      EMIT(&h.e, RETURN,
           TEMP(&h.e, CALL_SPREAD, function, context, single, arguments, spread));
      break;
    }
    /* VARARGS carries Lua's multiple-return marker in the native runtime.
     * A C callback exposes an ordinary ZX array, including when returned. */
    uint32_t values = TEMP(&h.e, SPREAD_ARRAY, arguments, TEMP(&h.e, BOOLEAN, 1));
    EMIT(&h.e, RETURN, TEMP(&h.e, CALL, function, context, values));
    break;
  }
  case HELPER_STRING_COPY: {
    static const unsigned char object_string[] = {ZX_OBJECT, ZX_STRING};
    helper_begin(&h, m, index, helper, 2, object_string);
    Emit *e = &h.e;
    uint32_t destination = h_local(&h, 0), text = h_local(&h, 1);
    uint32_t block = pointer_block(e, destination);
    uint32_t offset = pointer_offset(e, destination);
    uint32_t length = h_get_field(&h, text, "length");
    uint32_t i = fresh(e);
    move(e, i, const32(e, 0));
    uint32_t top = here(e);
    uint32_t end = EMIT(e, BRANCH, TEMP(e, BINARY, BIN_LT, i, length), 0);
    uint32_t byte = fresh(e);
    EMIT(e, METHOD, byte, text, name_index(e, "charCodeAt"), i);
    store_integer(e, block, TEMP(e, BINARY, BIN_ADD, offset, i), byte,
                  c99_int_type(C_CHAR));
    move(e, i, TEMP(e, BINARY, BIN_ADD, i, const32(e, 1)));
    EMIT(e, JUMP, top);
    patch(e, end, 1, here(e));
    EMIT(e, RETURN, destination);
    break;
  }
  default:
    break;
  }
  helper_end(&h);
}

/* strncmp takes (pointers, size_t number). */

/* ---------- aggregate initializers ---------- */

static void init_aggregate(Emit *e, uint32_t base, CType *type, CExpr *init);

/* Stores one scalar initializer with the assignment conversion. */
static void init_scalar(Emit *e, uint32_t base, CType *type, CExpr *init) {
  uint32_t v = expression(e, init);
  v = convert(e, v, init->type, type);
  store_value(e, base, v, type);
}

static void init_char_string(Emit *e, uint32_t base, CType *type, CExpr *init) {
  size_t unit = c99_width(type->base);
  size_t bytes = type->count * unit;
  if (init->length > bytes) {
    c99_error(e->m->c, init->line, init->file, "string initializer exceeds the array");
  }
  uint32_t arguments[] = {
      base, byte_string(e, init->text, init->length, init->length < bytes ? unit : 0)};
  helper_call(e, HELPER_STRING_COPY, arguments, 2);
}

/* Dense literal tables can be encoded once, including nested arrays and
 * structs such as Unicode interval pairs. Use the target layout and byte
 * order. A first pass with no output rejects unsupported or nonliteral tables
 * before allocating storage or emitting any instructions. */
static int pack_integer_initializer(C99 *c, CType *type, CExpr *init,
                                    unsigned char *bytes) {
  if (type->kind >= C_CHAR && type->kind <= C_ULONG) {
    uint64_t value;
    if (init->kind == CX_INT) {
      value = init->integer;
    } else if (init->kind == CX_UNARY && init->op == '-' && init->a->kind == CX_INT &&
               init->a->integer <= INT32_MAX && init->type->kind == C_INT) {
      value = 0 - (uint64_t)init->a->integer;
    } else {
      return 0;
    }
    if (bytes) {
      for (size_t i = 0; i < c99_width(type); i++) {
        bytes[i] = (unsigned char)(value >> (8 * i));
      }
    }
    return 1;
  }
  if (init->kind != CX_INITIALIZER) {
    return 0;
  }
  CExpr *item = init->args;
  if (type->kind == C_ARRAY && type->count) {
    size_t stride = c99_sizeof(c, type->base);
    for (size_t i = 0; i < type->count && item; i++) {
      if (!pack_integer_initializer(c, type->base, item,
                                    bytes ? bytes + i * stride : NULL)) {
        return 0;
      }
      item = item->next;
    }
  } else if (type->kind == C_RECORD && !type->record->is_union) {
    /* Omitted members and array tails retain their static zero fill.
     * Only accept designators in declaration order. This excludes overrides
     * and leaves all other layouts to the normal initializer emitter. */
    CMember *m = type->record->members;
    for (; item; item = item->next) {
      CExpr *value = item;
      if (item->kind == CX_DESIGNATED) {
        if (item->a == (CExpr *)1) {
          return 0;
        }
        while (m && (!m->name || strcmp(m->name, item->text))) {
          m = m->next;
        }
        value = item->c;
      }
      if (!m || !m->name || m->bit_field ||
          !pack_integer_initializer(c, m->type, value,
                                    bytes ? bytes + m->offset : NULL)) {
        return 0;
      }
      m = m->next;
    }
  } else {
    return 0;
  }
  return !item;
}

static int init_integer_table(Emit *e, uint32_t base, CType *type, CExpr *init) {
  C99 *c = e->m->c;
  if (type->kind != C_ARRAY || !type->count ||
      (type->count < 8 && type->base->kind != C_ARRAY) ||
      c99_sizeof(c, type) > 1048576 || !pack_integer_initializer(c, type, init, NULL)) {
    return 0;
  }
  size_t size = c99_sizeof(c, type);
  unsigned char *bytes = resize_array(NULL, size, 1);
  memset(bytes, 0, size);
  pack_integer_initializer(c, type, init, bytes);
  uint32_t arguments[] = {base, byte_string(e, (const char *)bytes, size, 0)};
  free(bytes);
  helper_call(e, HELPER_STRING_COPY, arguments, 2);
  return 1;
}

/* A static string pointer is a pair of slots in the module's own block.
 * Use the known destination and source offsets directly for tables such as
 * the locale list. Keep each literal visible to static-data liveness. */
static int init_string_table(Emit *e, uint32_t block, CStatic *table) {
  CType *type = table->var->type;
  if (type->kind != C_ARRAY || type->count < 8 || type->base->kind != C_RECORD ||
      type->base->record->is_union || table->init->kind != CX_INITIALIZER) {
    return 0;
  }
  CMember *members = type->base->record->members;
  size_t rows = 0;
  for (CExpr *row = table->init->args; row; row = row->next) {
    if (row->kind != CX_INITIALIZER || ++rows > type->count) {
      return 0;
    }
    CExpr *item = row->args;
    for (CMember *m = members; m; m = m->next) {
      if (!item || !m->name || m->bit_field || m->type->kind != C_POINTER ||
          m->type->base->kind != C_CHAR || item->kind != CX_STRING ||
          c99_width(item->type->base) != 1) {
        return 0;
      }
      item = item->next;
    }
    if (item) {
      return 0;
    }
  }
  size_t offset = table->offset, stride = c99_sizeof(e->m->c, type->base);
  uint32_t data = block_data(e, block), watermark = e->registers;
  for (CExpr *row = table->init->args; row; row = row->next) {
    CExpr *item = row->args;
    for (CMember *m = members; m; m = m->next) {
      CStatic *source = static_intern_string(e->m, item);
      use_static(e, &source->range);
      size_t slot = (offset + m->offset) / 4;
      uint32_t first = const32(e, (double)slot);
      EMIT(e, SET, data, first, block);
      uint32_t second = const32(e, (double)(slot + 1));
      uint32_t position = const32(e, (double)source->offset);
      EMIT(e, SET, data, second, position);
      clear_above(e, watermark);
      item = item->next;
    }
    offset += stride;
  }
  return 1;
}

/* Walks a brace initializer or expression into storage at base. Handles
 * positional and designated items; nested brace elision is a documented
 * limitation, so sub-aggregates use explicit braces. */
static void init_aggregate(Emit *e, uint32_t base, CType *type, CExpr *init) {
  if (!init) {
    return; /* block_new zero-fills, matching static default initialization */
  }
  CExpr *string = c99_string_initializer(type, init);
  if (string) {
    init_char_string(e, base, type, string);
    return;
  }
  if (type->kind != C_ARRAY && type->kind != C_RECORD) {
    while (init->kind == CX_INITIALIZER) {
      if (!init->args || init->args->next || init->args->kind == CX_DESIGNATED) {
        c99_error(e->m->c, init->line, init->file,
                  "scalar requires a single initializer");
      }
      init = init->args;
    }
    init_scalar(e, base, type, init);
    return;
  }
  if (init->kind != CX_INITIALIZER) {
    if (type->kind == C_RECORD) {
      /* A record initialized from an expression (C99 6.7.8): evaluate the
       * source object and copy its bytes into the declared storage so the
       * variable keeps independent value semantics. */
      uint32_t value = expression(e, init);
      block_copy(e, base, value, c99_sizeof(e->m->c, type));
      return;
    }
    c99_error(e->m->c, init->line, init->file,
              "aggregate initializers require a brace list (documented limitation)");
  }
  if (init->args && !init->args->next && init->args->kind == CX_INT &&
      init->args->integer == 0) {
    uint32_t arguments[] = {base, const32(e, 0),
                            const32(e, (double)c99_sizeof(e->m->c, type))};
    helper_call(e, HELPER_MEMSET, arguments, 3);
    return;
  }
  size_t position = 0;
  uint32_t watermark = e->registers;
  for (CExpr *item = init->args; item; item = item->next) {
    CExpr *value = item;
    if (item->kind == CX_DESIGNATED && item->a == (CExpr *)1) {
      if (type->kind != C_ARRAY) {
        c99_error(e->m->c, item->line, item->file,
                  "array designator requires an array");
      }
      position = (size_t)item->b;
      value = item->c;
      if (position >= type->count && type->count) {
        c99_error(e->m->c, item->line, item->file,
                  "array designator index %zu exceeds the array", position);
      }
    } else if (item->kind == CX_DESIGNATED) {
      if (type->kind != C_RECORD) {
        c99_error(e->m->c, item->line, item->file,
                  "member designator requires a struct");
      }
      CMember *member = NULL;
      for (CMember *scan = type->record->members; scan; scan = scan->next) {
        if (scan->name && !strcmp(scan->name, item->text)) {
          member = scan;
          break;
        }
      }
      if (!member) {
        c99_error(e->m->c, item->line, item->file, "no member named %s", item->text);
      }
      uint32_t offset = TEMP(e, BINARY, BIN_ADD, pointer_offset(e, base),
                             const32(e, (double)member->offset));
      CAddress at = {pointer_block(e, base), offset};
      if (member->bit_field) {
        store_member(e, at,
                     convert(e, expression(e, item->c), item->c->type, member->type),
                     member);
      } else {
        init_aggregate(e, pack_address(e, at), member->type, item->c);
      }
      clear_above(e, watermark);
      continue;
    }
    if (type->kind == C_ARRAY) {
      if (type->count && position >= type->count) {
        c99_error(e->m->c, item->line, item->file, "too many initializers");
      }
      size_t stride = c99_sizeof(e->m->c, type->base);
      uint32_t offset = TEMP(e, BINARY, BIN_ADD, pointer_offset(e, base),
                             const32(e, (double)(position * stride)));
      uint32_t at = make_object(e, pointer_block(e, base), offset);
      init_aggregate(e, at, type->base, value);
    } else {
      CMember *member = type->record->members;
      size_t skip = position;
      while (member && (!member->name || skip)) {
        if (member->name) {
          skip--;
        }
        member = member->next;
      }
      if (!member) {
        c99_error(e->m->c, item->line, item->file, "too many initializers");
      }
      uint32_t offset = TEMP(e, BINARY, BIN_ADD, pointer_offset(e, base),
                             const32(e, (double)member->offset));
      CAddress at = {pointer_block(e, base), offset};
      if (member->bit_field) {
        store_member(e, at, convert(e, expression(e, item), item->type, member->type),
                     member);
      } else {
        init_aggregate(e, pack_address(e, at), member->type, item);
      }
    }
    clear_above(e, watermark);
    position++;
  }
}

/* ---------- module driver ---------- */

/* Maps a C type onto the TS-visible Type used by imports and declarations.
 * Arithmetic widens to number, pointer-to-function narrows to a ZX function,
 * aggregates stay objects and void functions return undefined. */
Type *c99_host_type(Frontend *f, CType *t) {
  if (t->kind == C_VALUE) {
    return frontend_primitive(f, TYPE_UNKNOWN);
  }
  if (c99_is_complex(t)) {
    return frontend_primitive(f, ZX_OBJECT);
  }
  if (c99_is_wide_integer(t)) {
    Type *host = frontend_primitive(f, ZX_OBJECT);
    Symbol *lo = source_alloc(&f->arena, sizeof *lo);
    Symbol *hi = source_alloc(&f->arena, sizeof *hi);
    *lo = (Symbol){.name = "lo", .type = frontend_primitive(f, ZX_NUMBER), .next = hi};
    *hi = (Symbol){.name = "hi", .type = frontend_primitive(f, ZX_NUMBER)};
    host->properties = lo;
    return host;
  }
  if (c99_is_arithmetic(t) || t->kind == C_ENUM) {
    return frontend_primitive(f, ZX_NUMBER);
  }
  if (t->kind == C_BOOL) {
    return frontend_primitive(f, ZX_BOOLEAN);
  }
  if (t->kind == C_POINTER && t->base->kind == C_FUNCTION) {
    return c99_host_type(f, t->base);
  }
  if (t->kind == C_FUNCTION) {
    CType *fn = t;
    Type *host = frontend_primitive(f, ZX_FUNCTION);
    host->arity = fn->param_count;
    host->required = fn->param_count;
    host->parameters = source_alloc(&f->arena, (fn->param_count ? fn->param_count : 1) *
                                                   sizeof *host->parameters);
    for (size_t i = 0; i < fn->param_count; i++) {
      host->parameters[i] = c99_host_type(f, fn->params[i]);
    }
    host->result = fn->base->kind == C_VOID ? frontend_primitive(f, TYPE_UNKNOWN)
                                            : c99_host_type(f, fn->base);
    return host;
  }
  if (t->kind == C_POINTER) {
    return frontend_primitive(f, ZX_OBJECT);
  }
  if (t->kind == C_ARRAY) {
    return frontend_primitive(f, ZX_OBJECT);
  }
  if (t->kind == C_VOID) {
    return frontend_primitive(f, TYPE_UNKNOWN);
  }
  return frontend_primitive(f, ZX_OBJECT);
}

static void declaration_type(C99 *c, FILE *out, CType *type) {
  if (c99_is_complex(type)) {
    fputs("{ real: number; imag: number }", out);
  } else if (c99_is_wide_integer(type)) {
    fputs("{ lo: number; hi: number }", out);
  } else if (c99_is_arithmetic(type) || type->kind == C_ENUM) {
    fputs("number", out);
  } else if (function_pointer(type)) {
    CType *fn = type->kind == C_FUNCTION ? type : type->base;
    fputc('(', out);
    for (size_t i = 0; i < fn->param_count; i++) {
      if (i) {
        fputs(", ", out);
      }
      fprintf(out, "arg%zu: ", i);
      declaration_type(c, out, fn->params[i]);
    }
    fputs(") => ", out);
    declaration_type(c, out, fn->base);
  } else {
    fputs(type->kind == C_VOID ? "void" : "unknown", out);
  }
}

/* Every non-static defined C function has a typed import declaration. */
void c99_declarations(C99 *c, FILE *out) {
  if (c->exports) {
    frontend_type_declarations(c->frontend, c->module, out);
    return;
  }
  c99_function_declarations(c, out);
}

void c99_function_declarations(C99 *c, FILE *out) {
  for (CFn *fn = c->functions; fn; fn = fn->next) {
    if (!fn->defined || fn->is_static) {
      continue;
    }
    fprintf(out, "export declare function %s(", fn->name);
    CVar *param = fn->params;
    for (size_t i = 0; param && i < fn->type->param_count; param = param->next, i++) {
      if (i) {
        fprintf(out, ", ");
      }
      fprintf(out, "%s: ", param->name ? param->name : "arg");
      declaration_type(c, out, param->type);
    }
    fputs("): ", out);
    declaration_type(c, out, fn->type->base);
    fputs(";\n", out);
  }
}

/* Builds a synthetic CFn for the module initializer so expression() and
 * statement() work on it without touching a user function. */
typedef struct {
  CFn base;
  CVar param_storage;
} InitFn;

static void emit_static_strings(Emit *e) {
  uint32_t watermark = e->registers;
  for (CStatic *s = e->m->statics; s; s = s->next) {
    if (!s->var) {
      begin_static(e, &s->range);
      uint32_t block = static_block(e);
      uint32_t base = make_object(e, block, const32(e, (double)s->offset));
      uint32_t arguments[] = {base, byte_string(e, s->text, s->length, s->unit)};
      helper_call(e, HELPER_STRING_COPY, arguments, 2);
      clear_above(e, watermark);
      end_static(e);
    }
  }
}

/* Reserve image-wide indices before any unit emits references to another. */
/* ---------- typed scalar functions ---------- */

/* A body qualifies when every value it touches is a C arithmetic scalar held
 * in an automatic variable, and every call reaches another qualifying body in
 * this unit. Signatures exclude wide integers, whose portable ABI differs. */
static int typed_scalar(CType *t) {
  return t && c99_is_arithmetic(t) && !c99_is_complex(t);
}

static int typed_local(CVar *var) {
  return var->storage == 0 && !var->is_global && !var->address_taken &&
         typed_scalar(var->type);
}

static int typed_expr_ok(C99 *c, CExpr *x);

static int typed_assignable(CExpr *x) {
  return x->kind == CX_NAME && typed_local((CVar *)x->cast);
}

static int typed_call_ok(C99 *c, CExpr *x) {
  if (x->a->kind != CX_NAME) {
    return 0;
  }
  CFn *fn = ((CVar *)x->a->cast)->function;
  if (!fn || !typed_unit_function(c, fn) || !fn->typed || fn->type->variadic) {
    return 0;
  }
  size_t count = 0;
  for (CExpr *arg = x->args; arg; arg = arg->next, ++count) {
    if (count >= fn->type->param_count || !typed_scalar(arg->type) ||
        !typed_expr_ok(c, arg)) {
      return 0;
    }
  }
  return count == fn->type->param_count;
}

static int typed_expr_ok(C99 *c, CExpr *x) {
  if (!x || !x->type) {
    return 0;
  }
  int value = typed_scalar(x->type);
  switch (x->kind) {
  case CX_INT:
  case CX_FLOAT:
    return value;
  case CX_NAME: {
    CVar *var = (CVar *)x->cast;
    return value && var && (var->storage == 4 || typed_local(var));
  }
  case CX_UNARY:
    if (x->op == C_TOK_INCREMENT || x->op == C_TOK_DECREMENT) {
      return value && typed_assignable(x->a);
    }
    return value && (x->op == '-' || x->op == '+' || x->op == '~' || x->op == '!') &&
           typed_scalar(x->a->type) && typed_expr_ok(c, x->a);
  case CX_POSTFIX:
    return value && typed_assignable(x->a);
  case CX_BINARY:
    return value && typed_scalar(x->a->type) && typed_scalar(x->b->type) &&
           (x->op != '%' || !typed_float(x->type)) && typed_expr_ok(c, x->a) &&
           typed_expr_ok(c, x->b);
  case CX_LOGICAL:
    return value && typed_scalar(x->a->type) && typed_scalar(x->b->type) &&
           typed_expr_ok(c, x->a) && typed_expr_ok(c, x->b);
  case CX_CONDITIONAL:
    return (value || x->type->kind == C_VOID) && typed_scalar(x->a->type) &&
           typed_expr_ok(c, x->a) && typed_expr_ok(c, x->b) && typed_expr_ok(c, x->c);
  case CX_ASSIGN:
    return value && typed_assignable(x->a) && typed_scalar(x->b->type) &&
           (x->op != '%' || !typed_float(x->a->type)) && typed_expr_ok(c, x->b);
  case CX_CAST:
    return x->cast && (x->cast->kind == C_VOID || typed_scalar(x->cast)) &&
           typed_scalar(x->a->type) && typed_expr_ok(c, x->a);
  case CX_COMMA:
    return typed_expr_ok(c, x->a) && typed_expr_ok(c, x->b);
  case CX_CALL:
    return (value || x->type->kind == C_VOID) && typed_call_ok(c, x);
  default:
    return 0;
  }
}

static int typed_stmt_ok(C99 *c, CStmt *s) {
  if (!s) {
    return 1;
  }
  switch (s->kind) {
  case CS_BLOCK:
    for (CStmt *n = s->list; n; n = n->next) {
      if (!typed_stmt_ok(c, n)) {
        return 0;
      }
    }
    return 1;
  case CS_DECL:
    for (CStmt *n = s->list; n; n = n->next) {
      CVar *var = (CVar *)n->expr;
      if (var && var->storage != 3 &&
          !(typed_local(var) && (!var->init || (typed_scalar(var->init->type) &&
                                                typed_expr_ok(c, var->init))))) {
        return 0;
      }
    }
    return 1;
  case CS_EXPR:
    return !s->expr || typed_expr_ok(c, s->expr);
  case CS_IF:
  case CS_WHILE:
  case CS_DO:
    return typed_scalar(s->expr->type) && typed_expr_ok(c, s->expr) &&
           typed_stmt_ok(c, s->body) && typed_stmt_ok(c, s->else_body);
  case CS_FOR:
    return (!s->list || typed_stmt_ok(c, s->list)) &&
           (!s->expr || (typed_scalar(s->expr->type) && typed_expr_ok(c, s->expr))) &&
           (!s->else_body || !s->else_body->expr ||
            typed_expr_ok(c, s->else_body->expr)) &&
           typed_stmt_ok(c, s->body);
  case CS_SWITCH:
    return typed_scalar(s->expr->type) && !typed_float(s->expr->type) &&
           typed_expr_ok(c, s->expr) && typed_stmt_ok(c, s->body);
  case CS_RETURN:
    return !s->expr || typed_expr_ok(c, s->expr);
  case CS_LABEL:
  case CS_CASE:
  case CS_DEFAULT:
    return typed_stmt_ok(c, s->body);
  case CS_BREAK:
  case CS_CONTINUE:
  case CS_GOTO:
  case CS_EMPTY:
    return 1;
  default:
    return 0;
  }
}

static int typed_signature(CFn *fn) {
  CType *t = fn->type, *result = t->base;
  if (t->variadic || !fn->body || !strcmp(fn->name, "main") ||
      (result->kind != C_VOID &&
       (!typed_scalar(result) || c99_is_wide_integer(result)))) {
    return 0;
  }
  size_t count = 0;
  for (CVar *v = fn->params; v; v = v->next, ++count) {
    if (!typed_scalar(v->type) || c99_is_wide_integer(v->type) || v->address_taken) {
      return 0;
    }
  }
  return count == t->param_count;
}

/* Assume every eligible signature qualifies, then drop bodies that fail or
 * call one that failed until nothing changes. */
static uint32_t typed_functions(C99 *c, uint32_t first) {
  for (CFn *fn = c->functions; fn; fn = fn->next) {
    fn->typed = fn->defined && (c->linear ? fn->body != NULL : typed_signature(fn));
  }
  for (int changed = 1; changed;) {
    changed = 0;
    for (CFn *fn = c->functions; fn; fn = fn->next) {
      if (fn->typed && !c->linear && !typed_stmt_ok(c, fn->body)) {
        fn->typed = 0;
        changed = 1;
      }
    }
  }
  uint32_t count = 0;
  for (CFn *fn = c->functions; fn; fn = fn->next) {
    if (fn->typed) {
      fn->typed_index = first + count++;
    }
  }
  return count;
}

void c99_prepare(C99 *c) {
  const char *linear = getenv("ZIRAN_C99_LINEAR");
  c->linear = linear && !strcmp(linear, "1");
  c->module->tagged_block = source_alloc(&c->frontend->arena, sizeof(StaticInit));
  ZxProgram *p = &c->frontend->runtime->program;
  for (CVar *var = c->file_scope->vars; var; var = var->next) {
    if (var->type->kind == C_FUNCTION || (var->storage != 1 && var->storage != 2)) {
      continue;
    }
    if (var->storage == 2) {
      link_data(c, var);
    }
    if (var->defined && (!var->definition || var->definition == var)) {
      c->file_static_bytes = static_place_var(c, c->file_static_bytes, var);
    }
  }
  c->function_base = p->function_count;
  c->function_count = HELPER_COUNT;
  for (CFn *fn = c->functions; fn; fn = fn->next) {
    if (fn->defined) {
      fn->slot = SLOT_HELPERS + (int)c->function_count;
      fn->index = (int)(c->function_base + c->function_count++);
      if (!fn->is_static) {
        linked_function(c, fn->name, fn->type, NULL);
      }
    }
  }
  /* The initializer follows the functions, then the linear static base. */
  uint32_t first = c->function_base + c->function_count + 1 + (uint32_t)c->linear;
  p->function_count +=
      c->function_count + 1 + (uint32_t)c->linear + typed_functions(c, first);
  p->functions = resize_array(p->functions, p->function_count, sizeof *p->functions);
}

/* A typed body receives and returns typed registers and is entered by direct
 * typed calls. Dynamic callers, closures and exports enter a second copy at
 * the original index, which keeps the canonical Number ABI: it checks each
 * Number, converts it as C does, and returns the result as a Number. */
static void emit_typed_body(CModule *m, CFn *fn, int dynamic_entry) {
  Emit e = {0};
  e.frontend = m->frontend;
  e.module = m->module;
  e.m = m;
  e.fn = fn;
  e.index = dynamic_entry ? (uint32_t)fn->index : fn->typed_index;
  e.block = -1;
  e.typed = 1;
  e.dynamic_entry = dynamic_entry;
  enter_block(&e);
  ZxFunction *out = &m->program->functions[e.index];
  CType *result = fn->type->base, *real = c99_int_type(C_DOUBLE);
  unsigned char tag =
      (unsigned char)(ZX03_TYPED_TAG |
                      (result->kind == C_VOID ? V3_VOID : typed_kind(result)));
  *out = (ZxFunction){.name = frontend_name(m->frontend, fn->name),
                      .module = (uint32_t)m->module->index,
                      .source_line = (uint32_t)fn->line,
                      .result = dynamic_entry ? 255 : tag};
  size_t arity = fn->type->param_count;
  out->arity = out->locals = (uint32_t)arity;
  out->parameters = resize_array(NULL, arity ? arity : 1, 1);
  uint32_t position = 0;
  for (CVar *v = fn->params; v; v = v->next, position++) {
    v->reg = fresh(&e);
    uint32_t incoming = TEMP(&e, LOCAL_GET, position);
    if (dynamic_entry) {
      out->parameters[position] = ZX_NUMBER;
      incoming = typed_cast(&e, TEMP(&e, TYPED_UNBOX, V3_F64, incoming), real, v->type);
    } else {
      out->parameters[position] = (unsigned char)(ZX03_TYPED_TAG | typed_kind(v->type));
    }
    move(&e, v->reg, incoming);
  }
  e.reserved = e.registers;
  statement(&e, fn->body);
  uint32_t fallback =
      result->kind == C_VOID ? undefined_value(&e) : typed_zero(&e, result);
  if (dynamic_entry && result->kind != C_VOID) {
    fallback = typed_cast(&e, fallback, result, real);
  }
  EMIT(&e, RETURN, fallback);
  resolve_gotos(&e);
  out->registers = e.peak;
  free(e.wide_defs);
  free(e.parents);
}

static void c99_exports(C99 *c, CModule *mod);

void c99_lower(C99 *c) {
  Frontend *f = c->frontend;
  SourceModule *m = c->module;
  ZxProgram *p = &f->runtime->program;
  ZxModule *zm = &p->modules[m->index];
  CModule cm = {.frontend = f,
                .module = m,
                .c = c,
                .program = p,
                .zm = zm,
                .static_bytes = c->file_static_bytes};
  CModule *mod = &cm;
  mod->linear = c->linear;
  mod->shared_module = (uint32_t)m->index;
  for (SourceModule *unit = f->modules; unit; unit = unit->next) {
    if (!unit->c99) {
      continue;
    }
    if ((uint32_t)unit->index < mod->shared_module) {
      mod->shared_module = (uint32_t)unit->index;
    }
    C99 *parsed = unit->c99;
    for (CVar *v = parsed->file_scope->vars; v; v = v->next) {
      if (!strcmp(v->name, "__c_run_exit_handlers") && v->function) {
        mod->exit_handlers = v->function;
      }
      if (!strcmp(v->name, "__zxv_c_setjmp")) {
        mod->nonlocal_jumps = 1;
      }
    }
  }
  mod->wide =
      source_alloc(&f->arena, (SLOT_HELPERS + c->function_count) * sizeof *mod->wide);
  for (CFn *fn = c->functions; fn; fn = fn->next) {
    if (fn->defined && !mod->nonlocal_jumps) {
      mod->wide[fn->slot] = private_wide_call(fn);
    }
  }
  /* Statics first: file-scope storage and every string literal in bodies. */
  for (CVar *var = c->file_scope->vars; var; var = var->next) {
    if (var->slot >= 0) {
      static_register_var(mod, var, var->init);
      prescan_expr(mod, var->init);
    }
  }
  for (CFn *fn = c->functions; fn; fn = fn->next) {
    if (fn->body) {
      mod->scanning = fn;
      fn->wide_cost = 0;
      prescan_stmt(mod, fn->body);
      mod->scanning = NULL;
    }
  }
  uint32_t function_base = c->function_base;
  uint32_t function_count = c->function_count;
  /* Slots: static block + helpers + one per defined function. */
  mod->slots = SLOT_HELPERS + HELPER_COUNT + (uint32_t)(function_count - HELPER_COUNT);
  for (CExport *binding = c->exports; binding; binding = binding->next) {
    Symbol *s = frontend_find(m->scope, binding->name, 0);
    binding->call->integer = mod->slots++;
    s->slot = (int)binding->call->integer;
  }
  /* A private zero-initialized pointer whose own address never escapes can
   * keep its two components in module slots. Keep the static layout intact
   * for every addressable neighbour, including integer/pointer round trips. */
  for (CVar *var = c->file_scope->vars; var && !mod->linear; var = var->next) {
    if (var->storage == 1 && var->defined && !var->init && !var->address_taken &&
        var->type->kind == C_POINTER && !function_pointer(var->type) &&
        !(var->type->qualifiers & C_QUAL_VOLATILE)) {
      var->pointer_slot = mod->slots;
      mod->slots += 2;
    }
  }
  for (CStatic *s = mod->statics; s && mod->linear; s = s->next) {
    if (s->var && linear_promotable(s->var)) {
      s->var->pointer_slot = mod->slots++;
    }
  }
  /* The linker reserved the complete function table before lowering. */
  uint32_t index = function_base;
  for (int helper = 0; helper < HELPER_COUNT; helper++, index++) {
    emit_helper(mod, helper, index);
  }
  for (CFn *fn = c->functions; fn; fn = fn->next) {
    if (fn->typed && mod->linear) {
      emit_linear_body(mod, fn);
      emit_linear_entry(mod, fn);
    } else if (fn->typed) {
      emit_typed_body(mod, fn, 0);
      emit_typed_body(mod, fn, 1);
    } else if (fn->defined) {
      emit_function(mod, fn, (uint32_t)fn->index);
    }
  }
  uint32_t init_index = function_base + (uint32_t)function_count;
  /* The initializer can be entered early by another C unit or normally by
   * the loader. Both paths share the same globals and run this body once. */
  InitFn init;
  init.base.name = "__c_init";
  init.base.type = c99_new_type(c, C_FUNCTION);
  init.base.type->base = c99_int_type(C_VOID);
  init.base.params = NULL;
  init.base.body = NULL;
  init.base.line = 1;
  init.base.file = m->path;
  init.base.slot = 0;
  init.base.is_static = 1;
  init.base.defined = 1;
  init.base.index = (int)init_index;
  init.base.next = NULL;
  if (mod->linear) {
    emit_linear_init(mod, &init.base, init_index);
    emit_linear_static(mod, &init.base, init_index + 1, init_index);
    zm->init = init_index;
    zm->slots = mod->slots;
    zm->types = resize_array(NULL, zm->slots, 1);
    memset(zm->types, 0, zm->slots);
    zm->types[SLOT_STATIC_BLOCK] = V3_I32;
    for (CStatic *s = mod->statics; s; s = s->next) {
      if (s->var && s->var->pointer_slot) {
        uint32_t kind = linear_kind(&(Emit){.m = mod}, s->var->type);
        zm->types[s->var->pointer_slot] = kind == V3_DYN ? 0 : (unsigned char)kind;
      }
    }
    c99_exports(c, mod);
    return;
  }
  Emit e = {0};
  e.frontend = f;
  e.module = m;
  e.m = mod;
  e.fn = &init.base;
  e.index = init_index;
  e.block = -1;
  enter_block(&e);
  ZxFunction *out = &p->functions[init_index];
  *out = (ZxFunction){.name = frontend_name(f, "__c_init"),
                      .module = (uint32_t)m->index,
                      .source_line = 1,
                      .result = 255,
                      .captures = 0};
  out->arity = 0;
  out->locals = 0;
  out->parameters = resize_array(NULL, 1, 1);
  out->parameters[0] = ZX_VOID;
  uint32_t block = static_block(&e);
  uint32_t missing = TEMP(&e, UNARY, UNARY_NOT, block);
  uint32_t ready = EMIT(&e, BRANCH, missing, 0);
  /* Helper and function closures must be published before the static block
   * allocator runs, because __c_block_new lives in a helper slot. */
  for (int helper = 0; helper < HELPER_COUNT; helper++) {
    if (helper == HELPER_HEAP_BLOCK || helper == HELPER_COPY_WORDS_BODY ||
        helper == HELPER_VALUE_CALLBACK || helper == HELPER_VALUE_FORWARD) {
      continue;
    }
    uint32_t closure = TEMP(&e, CLOSURE, function_base + (uint32_t)helper);
    EMIT(&e, GLOBAL_SET, (uint32_t)m->index, SLOT_HELPERS + (uint32_t)helper, closure);
  }
  for (CFn *fn = c->functions; fn; fn = fn->next) {
    if (fn->defined) {
      uint32_t closure = TEMP(&e, CLOSURE, (uint32_t)fn->index);
      EMIT(&e, GLOBAL_SET, (uint32_t)m->index, (uint32_t)fn->slot, closure);
    }
  }
  for (CVar *var = c->file_scope->vars; var; var = var->next) {
    if (var->pointer_slot) {
      uint32_t zero = const32(&e, 0);
      EMIT(&e, GLOBAL_SET, (uint32_t)m->index, var->pointer_slot, zero);
      EMIT(&e, GLOBAL_SET, (uint32_t)m->index, var->pointer_slot + 1, zero);
    }
  }
  new_static_block(&e, block);
  EMIT(&e, GLOBAL_SET, (uint32_t)m->index, SLOT_STATIC_BLOCK, block);
  clear_above(&e, block + 1);
  emit_static_strings(&e);
  for (CStatic *s = mod->statics; s; s = s->next) {
    if (s->var && s->init) {
      if (s->var->storage == 1 && literal_initializer(s->init)) {
        begin_static(&e, &s->range);
      }
      uint32_t base = make_object(&e, block, const32(&e, (double)s->offset));
      if (!init_integer_table(&e, base, s->var->type, s->init) &&
          !init_string_table(&e, block, s)) {
        init_aggregate(&e, base, s->var->type, s->init);
      }
      clear_above(&e, block + 1);
      end_static(&e);
    }
  }
  if (c->initializer) {
    uint32_t initializer =
        TEMP(&e, GLOBAL_GET, (uint32_t)m->index, (uint32_t)c->initializer->slot);
    TEMP(&e, CALL, initializer);
  }
  patch(&e, ready, 1, here(&e));
  EMIT(&e, RETURN, block);
  out->registers = e.peak;
  free(e.wide_defs);
  free(e.parents);
  zm->init = init_index;
  zm->slots = mod->slots;
  c99_exports(c, mod);
}

static void c99_exports(C99 *c, CModule *mod) {
  Frontend *f = c->frontend;
  SourceModule *m = c->module;
  ZxModule *zm = mod->zm;
  if (c->exports) {
    for (CFn *fn = c->functions; fn; fn = fn->next) {
      if (fn->defined && !fn->is_static) {
        frontend_find(m->scope, fn->name, 0)->slot = fn->slot;
      }
    }
    frontend_exports(f, m);
    return;
  }
  /* Exports: non-static defined functions. */
  size_t exports = 0;
  for (CFn *fn = c->functions; fn; fn = fn->next) {
    if (fn->defined && !fn->is_static) {
      exports++;
    }
  }
  zm->exports = resize_array(NULL, exports ? exports : 1, sizeof *zm->exports);
  zm->export_count = 0;
  for (CFn *fn = c->functions; fn; fn = fn->next) {
    if (fn->defined && !fn->is_static) {
      zm->exports[zm->export_count++] =
          (ZxExport){frontend_name(f, fn->name), (uint32_t)fn->slot, ZX_FUNCTION};
    }
  }
}
