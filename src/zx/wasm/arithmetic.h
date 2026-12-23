#ifndef ZIRAN_ZX_WASM_ARITHMETIC_H
#define ZIRAN_ZX_WASM_ARITHMETIC_H
#include "values.h"

/* Push a Number as the 32-bit word that bit operations use. */
static void push_bits(Work *w, uint32_t reg) {
  unsigned has = known(w, reg);
  if (has != ANY && wasm_type(has) == I32) {
    get_register(w, reg, has);
    return;
  }
  uint32_t value = scratch(w, F64);
  push(w, reg, FLOAT);
  tee(w, value);
  op(w, 0x99);
  number(w, 0x1p63);
  op(w, 0x63);
  op(w, 0x04);
  op(w, I32);
  get(w, value);
  op(w, 0xb0);
  op(w, 0xa7);
  op(w, 0x05);
  get(w, value);
  call(w, FUNCTION(zx_wasm_word), "d:i");
  op(w, 0x0b);
}

/* Two Numbers; leaves the result of the instruction's form. */
static void arithmetic(Work *w, uint32_t kind, uint32_t x, uint32_t y) {
  static const unsigned char floats[] = {0xa0, 0xa1, 0xa2, 0xa3};
  static const unsigned char compares[] = {0x61, 0x62, 0x63, 0x65, 0x64, 0x66};
  static const unsigned char words[] = {0x46, 0x47, 0x48, 0x4c, 0x4a, 0x4e};
  static const unsigned char bits[] = {0x71, 0x72, 0x73, 0x74, 0x75, 0x76};
  if (kind >= 12) {
    push_bits(w, x);
    push_bits(w, y);
    op(w, bits[kind - 12]);
    return;
  }
  unsigned a = known(w, x), b = known(w, y);
  if (kind >= 6 && (a == SIGNED || a == WORD) && (b == SIGNED || b == WORD)) {
    push(w, x, a);
    push(w, y, b);
    op(w, words[kind - 6]);
    return;
  }
  push(w, x, FLOAT);
  push(w, y, FLOAT);
  if (kind <= 3) {
    op(w, floats[kind]);
  } else if (kind == 4) {
    call(w, FUNCTION(zx_wasm_remainder), "dd:d");
  } else if (kind == 5) {
    call(w, FUNCTION(zx_wasm_power), "dd:d");
  } else {
    op(w, compares[kind - 6]);
  }
}

static void integer(Work *w, uint32_t type, uint32_t kind, uint32_t x, uint32_t y) {
  int wide = type == ZX01_I64;
  unsigned form = wide ? WIDE : UNSIGNED;
  if (kind == ZX01_NEG) {
    if (wide) {
      constant64(w, 0);
    } else {
      constant(w, 0);
    }
    push(w, x, form);
    op(w, wide ? 0x7d : 0x6b);
    return;
  }
  unsigned base = 0;
  switch (kind) {
  case ZX01_ADD:
    base = 0x6a;
    break;
  case ZX01_SUB:
    base = 0x6b;
    break;
  case ZX01_MUL:
    base = 0x6c;
    break;
  case ZX01_BAND:
    base = 0x71;
    break;
  case ZX01_BOR:
    base = 0x72;
    break;
  case ZX01_XOR:
    base = 0x73;
    break;
  case ZX01_SHL:
    base = 0x74;
    break;
  case ZX01_ASHR:
    base = 0x75;
    break;
  case ZX01_LSHR:
    base = 0x76;
    break;
  case ZX01_SDIV:
  case ZX01_UDIV:
  case ZX01_SREM:
  case ZX01_UREM:
    push(w, y, form);
    op(w, wide ? 0x50 : 0x45);
    op(w, 0x04);
    op(w, EMPTY);
    trap(w, wide ? 2 : 1);
    op(w, 0x0b);
    if (kind == ZX01_SDIV) {
      /* The lowest number divided by minus one stays that number. */
      push(w, y, form);
      if (wide) {
        constant64(w, UINT64_MAX);
      } else {
        constant(w, UINT32_MAX);
      }
      op(w, wide ? 0x51 : 0x46);
      op(w, 0x04);
      op(w, wide ? I64 : I32);
      if (wide) {
        constant64(w, 0);
      } else {
        constant(w, 0);
      }
      push(w, x, form);
      op(w, wide ? 0x7d : 0x6b);
      op(w, 0x05);
      push(w, x, form);
      push(w, y, form);
      op(w, wide ? 0x7f : 0x6d);
      op(w, 0x0b);
      return;
    }
    base = kind == ZX01_UDIV ? 0x6e : kind == ZX01_SREM ? 0x6f : 0x70;
    break;
  default:
    w->failed = 1;
    return;
  }
  push(w, x, form);
  push(w, y, form);
  op(w, wide ? base + 0x12 : base);
}

static void floating(Work *w, uint32_t type, uint32_t kind, uint32_t x, uint32_t y) {
  int single = type == ZX01_F32;
  unsigned form = single ? SINGLE : FLOAT;
  push(w, x, form);
  if (kind == ZX01_NEG || ZX01_FLOAT_UNARY(kind)) {
    unsigned code = kind == ZX01_NEG     ? 0x9a
                    : kind == ZX01_CEIL  ? 0x9b
                    : kind == ZX01_FLOOR ? 0x9c
                    : kind == ZX01_TRUNC ? 0x9d
                                         : 0x9f;
    op(w, single ? code - 0x0e : code);
    return;
  }
  push(w, y, form);
  if (kind == ZX01_FREM) {
    call(w, single ? FUNCTION(zx_wasm_fmodf) : FUNCTION(zx_wasm_fmod),
         single ? "ff:f" : "dd:d");
    return;
  }
  unsigned code = kind == ZX01_ADD   ? 0xa0
                  : kind == ZX01_SUB ? 0xa1
                  : kind == ZX01_MUL ? 0xa2
                                     : 0xa3;
  op(w, single ? code - 0x0e : code);
}

static void compare(Work *w, uint32_t type, uint32_t predicate, uint32_t x,
                    uint32_t y) {
  static const unsigned char words[] = {0x46, 0x47, 0x48, 0x4c, 0x4a,
                                        0x4e, 0x49, 0x4d, 0x4b, 0x4f};
  static const unsigned char wides[] = {0x51, 0x52, 0x53, 0x57, 0x55,
                                        0x59, 0x54, 0x58, 0x56, 0x5a};
  unsigned form = form_of(type);
  push(w, x, form);
  push(w, y, form);
  if (type == ZX01_F32 || type == ZX01_F64) {
    unsigned code = predicate == 0    ? 0x61
                    : predicate == 1  ? 0x62
                    : predicate == 10 ? 0x63
                    : predicate == 11 ? 0x65
                    : predicate == 12 ? 0x64
                                      : 0x66;
    op(w, type == ZX01_F32 ? code - 6 : code);
  } else {
    op(w, type == ZX01_I64 ? wides[predicate] : words[predicate]);
  }
}

static void typed_convert(Work *w, uint32_t mode, uint32_t from, uint32_t to,
                          uint32_t x, uint32_t code) {
  if (mode == 5 || mode == 6) {
    int wide = to == ZX01_I64, is_signed = mode == 5;
    uint32_t value = scratch(w, F64);
    push(w, x, FLOAT);
    op(w, 0x9d);
    tee(w, value);
    number(w, !is_signed ? 0 : wide ? -0x1p63 : -0x1p31);
    op(w, 0x66);
    get(w, value);
    number(w, wide ? (is_signed ? 0x1p63 : 0x1p64) : (is_signed ? 0x1p31 : 0x1p32));
    op(w, 0x63);
    op(w, 0x71);
    op(w, 0x45);
    op(w, 0x04);
    op(w, EMPTY);
    trap(w, code);
    op(w, 0x0b);
    get(w, value);
    op(w, wide ? (is_signed ? 0xb0 : 0xb1) : (is_signed ? 0xaa : 0xab));
    return;
  }
  if (mode == 10) {
    push_bits(w, x);
    return;
  }
  push(w, x, form_of(from));
  switch (mode) {
  case 0:
    op(w, 0xa7);
    break;
  case 1:
    op(w, from == ZX01_BOOL ? 0xad : 0xac);
    break;
  case 2:
    if (to == ZX01_I64) {
      op(w, 0xad);
    }
    break;
  case 3:
  case 4:
    if (from == ZX01_I64) {
      op(w, to == ZX01_F32 ? (mode == 3 ? 0xb4 : 0xb5) : (mode == 3 ? 0xb9 : 0xba));
    } else if (!(mode == 3 && to == ZX01_F64)) {
      op(w, to == ZX01_F32 ? (mode == 3 ? 0xb2 : 0xb3) : 0xb8);
    }
    break;
  case 7:
    op(w, 0xbb);
    break;
  case 8:
    op(w, 0xb6);
    break;
  case 9:
    op(w, from == ZX01_F64   ? 0xbd
          : from == ZX01_F32 ? 0xbc
          : from == ZX01_I64 ? 0xbf
                             : 0xbe);
    break;
  default:
    w->failed = 1;
  }
}

#endif
