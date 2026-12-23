#ifndef ZIRAN_ZX_WASM_FORMS_H
#define ZIRAN_ZX_WASM_FORMS_H
#include "zx/ops01.h"

/* What a register holds. WORD is an i32 known to be below 2^31, so it reads
   the same as a signed Number, an unsigned Number and an i32. ANY is a value
   in the frame. NAMED is a constant text that needs no register: it only says
   that later code still uses it. */
enum { NONE, WORD, SIGNED, UNSIGNED, FLOAT, SINGLE, WIDE, TRUTH, ANY, FORMS };

enum { NAMED = FORMS };

#define BIT(form) (1u << (form))

enum { I32 = 0x7f, I64 = 0x7e, F32 = 0x7d, F64 = 0x7c, EMPTY = 0x40 };

static int numeric(unsigned form) {
  return form >= WORD && form <= SINGLE;
}

static unsigned wasm_type(unsigned form) {
  return form == FLOAT ? F64 : form == SINGLE ? F32 : form == WIDE ? I64 : I32;
}

static unsigned join(unsigned a, unsigned b) {
  if (a == b || b == NONE) {
    return a;
  }
  if (a == NONE) {
    return b;
  }
  if (a == WORD && (b == SIGNED || b == UNSIGNED)) {
    return b;
  }
  if (b == WORD && (a == SIGNED || a == UNSIGNED)) {
    return a;
  }
  return numeric(a) && numeric(b) ? FLOAT : ANY;
}

static unsigned form_of(uint32_t type) {
  return type == ZX01_BOOL  ? TRUTH
         : type == ZX01_I32 ? UNSIGNED
         : type == ZX01_I64 ? WIDE
         : type == ZX01_F32 ? SINGLE
         : type == ZX01_F64 ? FLOAT
                            : ANY;
}

#endif
