#ifndef ZIRAN_ZX_TRACE_X64_H
#define ZIRAN_ZX_TRACE_X64_H
#include "trace_compiler.h"
#ifdef ZX_TRACE_X64
#include "execution_profile.h"
#include <stddef.h>
#include <stdlib.h>

/* A batch can append one number per iteration. Keep only values preceding
   the last completed iteration when resuming for replay. */
typedef struct {
  union {
    double *items;
    ZxValue **slots;
  };

  uint32_t capacity, count, previous;
  const ZxValue *input, *end;
  double overwritten;
  ZxAccumulator total;
  int64_t term;
} ZxLoopOutput;

/* SysV leaf function. RDI points to the unboxed trace slots, RSI to the
   previous iteration's carried values. EAX counts complete iterations.
   No program pointer, VM address or external jump is encoded in the page.
   Every guard exits before any carried value of this iteration is written. */
typedef unsigned (*ZxLoopEntry)(double *, double *, ZxLoopOutput *);

/* Keep the aligned entry inside the page. An instrumented caller can read
   the type metadata prefix before an indirect function address. */
enum { ZX_JIT_PREFIX = 16 };

static inline ZxLoopEntry loop_entry(const ZxLoopCode *code, unsigned offset) {
  return (ZxLoopEntry)((unsigned char *)code->page + offset);
}

typedef struct {
  unsigned char data[ZX_JIT_BYTES];
  unsigned used, exits, fixups[ZX_JIT_BYTES / 6 + 2];
  unsigned char location[ZX_TRACE_FIRST_LIST], last[ZX_TRACE_FIRST_LIST];
  int checked;
  unsigned wide;
} ZxLoopBuffer;

static void loop_bytes(ZxLoopBuffer *b, const void *data, unsigned n) {
  if (n > ZX_JIT_BYTES - b->used) {
    b->used = ZX_JIT_BYTES;
    return;
  }
  memcpy(b->data + b->used, data, n);
  b->used += n;
}

#define ZX_EMIT(...)                                                                   \
  do {                                                                                 \
    const unsigned char bytes[] = {__VA_ARGS__};                                       \
    loop_bytes(b, bytes, sizeof bytes);                                                \
  } while (0)

static void loop_immediate(ZxLoopBuffer *b, unsigned reg, uint64_t bits) {
  ZX_EMIT(0x48, 0xba); /* movabs rdx, bits */
  loop_bytes(b, &bits, 8);
  ZX_EMIT(0x66, reg >= 8 ? 0x4c : 0x48, 0x0f, 0x6e,
          0xc2 + (reg & 7) * 8); /* movq xmm, rdx */
}

/* XMM0 and XMM1 are scratch. XMM2 onward stage the simultaneous
   assignments, and XMM8 onward hold the last completed iteration. Allocate
   the remaining registers to non-overlapping scalar temporaries. Both arms
   share a layout so their common prefix is valid on either successor. */
static int loop_lifetimes(ZxLoopBuffer *b, const ZxScalarTrace *t) {
  unsigned char *last = b->last;
  if (t->count > ZX_TRACE_STEPS || t->carried > 6) {
    return 0;
  }
  for (unsigned i = 0; i < t->count; ++i) {
    const ZxTraceStep *s = t->steps + i;
    b->checked |= s->op < ZX_GUARD_DIV || zx_guard_bits(s->op) || s->op == ZX_GUARD_ABS;
    unsigned limit = ZX_TRACE_REGS + i;
    if (s->left >= limit || s->right >= limit) {
      return 0;
    }
    if (last[s->left] < i + 1) {
      last[s->left] = i + 1;
    }
    if (last[s->right] < i + 1) {
      last[s->right] = i + 1;
    }
  }
  for (unsigned j = 0; j < t->carried; ++j) {
    unsigned id = t->carry[j];
    if (id >= ZX_TRACE_REGS || t->alias[id] >= ZX_TRACE_REGS + t->count) {
      return 0;
    }
    last[t->alias[id]] = ZX_TRACE_STEPS + 1;
  }
  if (t->store || (t->append && t->element != 255)) {
    if (t->element >= ZX_TRACE_REGS + t->count) {
      return 0;
    }
    last[t->element] = ZX_TRACE_STEPS + 1;
  }
  return 1;
}

static int loop_allocate(ZxLoopBuffer *b, const ZxScalarTrace *t,
                         const ZxScalarTrace *other) {
  unsigned until[16] = {0};
  const unsigned char *last = b->last;
  if (!loop_lifetimes(b, t) || (other && !loop_lifetimes(b, other))) {
    return 0;
  }
  if (b->checked) {
    /* Keep the magnitude mask and maximum exact integer outside the loop. */
    loop_immediate(b, 14, UINT64_C(0x7fffffffffffffff));
    loop_immediate(b, 15, UINT64_C(0x433fffffffffffff));
    until[14] = until[15] = ZX_TRACE_STEPS + 1;
  }
  unsigned n = other && other->count > t->count ? other->count : t->count;
  for (unsigned i = 0; i < n; ++i) {
    unsigned id = ZX_TRACE_REGS + i;
    if (!last[id]) {
      continue;
    }
    for (unsigned reg = 2 + t->carried; reg < 16; ++reg) {
      if ((reg >= 8 && reg < 8 + t->carried) || until[reg] > i) {
        continue;
      }
      b->location[id] = reg;
      /* A hoisted definition can be read on every trip around the loop. */
      until[reg] =
          i < t->invariant && last[id] > t->invariant ? ZX_TRACE_STEPS + 1 : last[id];
      break;
    }
  }
  return 1;
}

/* A fixed unboxed slot backs each value that did not receive a register.
   Full register moves avoid a dependency on the destination's upper bits. */
static void loop_operand(ZxLoopBuffer *b, unsigned op, unsigned reg, unsigned slot) {
  unsigned src = b->location[slot];
  if (src) {
    int move = op == 0x10 || op == 0x11;
    ZX_EMIT(move ? 0x66 : 0xf2);
    if (reg >= 8 || src >= 8) {
      ZX_EMIT(0x40 | (reg >= 8 ? 4 : 0) | (src >= 8));
    }
    ZX_EMIT(0x0f, move ? op + 0x18 : op, 0xc0 | ((reg & 7) << 3) | (src & 7));
    return;
  }
  uint32_t offset = slot * 8;
  ZX_EMIT(0xf2);
  if (reg >= 8) {
    ZX_EMIT(0x44);
  }
  ZX_EMIT(0x0f, op, 0x87 + (reg & 7) * 8);
  loop_bytes(b, &offset, 4);
}

static void loop_exit(ZxLoopBuffer *b, unsigned condition) {
  /* Each conditional fixup consumes six bytes. Stop recording exits if
     an oversized plan has filled the page and will be rejected. */
  if (b->used >= ZX_JIT_BYTES) {
    return;
  }
  ZX_EMIT(0x0f, condition);
  b->fixups[b->exits++] = b->used;
  ZX_EMIT(0, 0, 0, 0);
}

/* UCOMISD sets ZF for unordered operands too. Compare masks distinguish
   NaN from signed zero for division and branch guards. */
static void loop_zero_guard(ZxLoopBuffer *b, unsigned slot, int exit_on_zero) {
  loop_operand(b, 0x10, 0, slot);
  ZX_EMIT(0x66, 0x0f, 0x57, 0xc9);                /* xorpd xmm1, xmm1 */
  ZX_EMIT(0xf2, 0x0f, 0xc2, 0xc1, 0);             /* cmpeqsd xmm0, xmm1 */
  ZX_EMIT(0x66, 0x0f, 0x50, 0xc8, 0xf6, 0xc1, 1); /* test low mask bit */
  loop_exit(b, exit_on_zero ? 0x85 : 0x84);
}

/* For signed 32-bit integers the distance from a nonintegral quotient to
   the nearest integer is at least 1/abs(y), larger than its rounding error.
   Truncation therefore yields the exact quotient. The product fits exactly
   in a double too. Reject nonintegers, unordered values and zero divisors
   before changing any live state. */
static void loop_integer_operand(ZxLoopBuffer *b, unsigned slot, int divisor) {
  loop_operand(b, 0x10, 0, slot);
  ZX_EMIT(0xf2, 0x0f, 0x2c, 0xc8); /* cvttsd2si ecx,xmm0 */
  if (divisor) {
    ZX_EMIT(0x85, 0xc9); /* test ecx,ecx */
    loop_exit(b, 0x84);
  }
  ZX_EMIT(0xf2, 0x0f, 0x2a, 0xc9);    /* cvtsi2sd xmm1,ecx */
  ZX_EMIT(0xf2, 0x0f, 0xc2, 0xc8, 0); /* cmpeqsd xmm1,xmm0 */
  ZX_EMIT(0x66, 0x0f, 0x50, 0xc9, 0xf6, 0xc1, 1);
  loop_exit(b, 0x84);
}

static void loop_exact_range(ZxLoopBuffer *b) {
  /* Both endpoints of the exact integer range are allowed. Reject
     unordered results on the same edge as overflow. */
  ZX_EMIT(0x66, 0x0f, 0x28, 0xc8);       /* movapd xmm1,xmm0 */
  ZX_EMIT(0x66, 0x41, 0x0f, 0x54, 0xce); /* andpd xmm1,xmm14 */
  ZX_EMIT(0x66, 0x44, 0x0f, 0x2e, 0xf9); /* ucomisd xmm15,xmm1 */
  loop_exit(b, 0x82);
}

/* Preserve both operands until all guards have passed. The range check
   excludes unordered values so the round trip only needs a single JNE. */
static void loop_exact_operand(ZxLoopBuffer *b, unsigned slot) {
  loop_operand(b, 0x10, 0, slot);
  loop_exact_range(b);
  ZX_EMIT(0xf2, 0x48, 0x0f, 0x2c, 0xc8); /* cvttsd2si rcx,xmm0 */
  ZX_EMIT(0xf2, 0x48, 0x0f, 0x2a, 0xc9); /* cvtsi2sd xmm1,rcx */
  ZX_EMIT(0x66, 0x0f, 0x2e, 0xc1);       /* ucomisd xmm0,xmm1 */
  loop_exit(b, 0x85);
}

static void loop_bits(ZxLoopBuffer *b, unsigned op, unsigned x, unsigned y) {
  loop_exact_operand(b, x);
  ZX_EMIT(0x48, 0x89, 0xca); /* mov rdx,rcx */
  loop_exact_operand(b, y);
  if (op <= ZX_GUARD_BIT_XOR) {
    static const unsigned char bits[] = {0x21, 0x09, 0x31};
    ZX_EMIT(0x48, bits[op - ZX_GUARD_BIT_AND], 0xca);
  } else {
    ZX_EMIT(0x48, 0x83, 0xf9, 52); /* cmp rcx,52 */
    loop_exit(b, 0x87);            /* unsigned comparison rejects negative counts */
    ZX_EMIT(0x48, 0xd3, op == ZX_GUARD_LEFT_SHIFT ? 0xe2 : 0xfa);
  }
  ZX_EMIT(0xf2, 0x48, 0x0f, 0x2a, 0xc2); /* cvtsi2sd xmm0,rdx */
  if (op == ZX_GUARD_LEFT_SHIFT) {
    /* A wrapped machine shift can look like a small valid result. Check
       reversibility before accepting the magnitude of the output. */
    ZX_EMIT(0x48, 0xd3, 0xfa);             /* sar rdx,cl */
    ZX_EMIT(0xf2, 0x48, 0x0f, 0x2a, 0xca); /* cvtsi2sd xmm1,rdx */
    loop_operand(b, 0xc2, 1, x);
    ZX_EMIT(0); /* cmpeqsd */
    ZX_EMIT(0x66, 0x0f, 0x50, 0xc9, 0xf6, 0xc1, 1);
    loop_exit(b, 0x84);
  }
  loop_exact_range(b);
}

static void loop_boolean(ZxLoopBuffer *b) {
  loop_immediate(b, 1, UINT64_C(0x3ff0000000000000));
  ZX_EMIT(0x66, 0x0f, 0x54, 0xc1); /* andpd mask, 1.0 */
}

static void loop_compare(ZxLoopBuffer *b, const ZxTraceStep *s) {
  static const unsigned char predicates[] = {0, 4, 1, 2, 1, 2};
  int swap = s->op == ZX_GUARD_GT || s->op == ZX_GUARD_GE;
  loop_operand(b, 0x10, 0, swap ? s->right : s->left);
  loop_operand(b, 0xc2, 0, swap ? s->left : s->right);
  ZX_EMIT(predicates[s->op - ZX_GUARD_EQ]);
}

static int loop_step(ZxLoopBuffer *b, const ZxTraceStep *s, unsigned result) {
  unsigned op = s->op, x = s->left, y = s->right;
  if (op == ZX_TRACE_CONSTANT) {
    loop_immediate(b, 0, s->bits);
  } else if (op == ZX_TRACE_NEXT) {
    /* R10 advances privately. The caller commits the cursor only for
       retired iterations, even when a later guard rejects this item. */
    ZX_EMIT(0x4d, 0x39, 0xda); /* cmp r10, r11 */
    loop_exit(b, 0x83);
    ZX_EMIT(0x41, 0x83, 0x7a, offsetof(ZxValue, type), ZX_NUMBER);
    loop_exit(b, 0x85);
    ZX_EMIT(0xf2, 0x41, 0x0f, 0x10, 0x42, offsetof(ZxValue, number));
    ZX_EMIT(0x49, 0x83, 0xc2, sizeof(ZxValue));
  } else if (op == ZX_TRACE_TRUE || op == ZX_TRACE_FALSE) {
    loop_zero_guard(b, x, op == ZX_TRACE_TRUE);
    return 1;
  } else if (op >= ZX_GUARD_EQ && op <= ZX_GUARD_GE) {
    loop_compare(b, s);
    loop_boolean(b);
  } else if (zx_guard_unary(op)) {
    loop_operand(b, 0x10, 0, x);
    if (op == ZX_GUARD_ABS) {
      ZX_EMIT(0x66, 0x41, 0x0f, 0x54, 0xc6); /* andpd xmm0,xmm14 */
    } else if (op == ZX_GUARD_INT) {
      /* An all-ones exponent must raise through the original conversion. */
      ZX_EMIT(0x66, 0x48, 0x0f, 0x7e, 0xc1); /* movq rcx,xmm0 */
      ZX_EMIT(0x48, 0xc1, 0xe9, 52);         /* shr rcx,52 */
      ZX_EMIT(0x81, 0xe1, 0xff, 7, 0, 0);    /* and ecx,2047 */
      ZX_EMIT(0x81, 0xf9, 0xff, 7, 0, 0);    /* cmp ecx,2047 */
      loop_exit(b, 0x84);
      ZX_EMIT(0x66, 0x0f, 0x3a, 0x0b, 0xc0, 3); /* roundsd toward zero */
      /* Python int() has one zero, including truncated negative fractions. */
      ZX_EMIT(0x66, 0x0f, 0xef, 0xc9); /* pxor xmm1,xmm1 */
      ZX_EMIT(0xf2, 0x0f, 0x58, 0xc1); /* addsd xmm0,xmm1 */
    }
  } else if (op == ZX_TRACE_NOT || op == ZX_GUARD_TRUTH) {
    loop_operand(b, 0x10, 0, x);
    ZX_EMIT(0x66, 0x0f, 0x57, 0xc9);
    if (op == ZX_GUARD_TRUTH) {
      ZX_EMIT(0xf2, 0x0f, 0xc2, 0xc1, 4); /* nonzero or unordered */
      loop_operand(b, 0x10, 1, x);
      ZX_EMIT(0xf2, 0x0f, 0xc2, 0xc9, 7); /* ordered */
      ZX_EMIT(0x66, 0x0f, 0x54, 0xc1);
    } else {
      ZX_EMIT(0xf2, 0x0f, 0xc2, 0xc1, 0);
    }
    loop_boolean(b);
  } else if (zx_guard_bits(op)) {
    loop_bits(b, op, x, y);
  } else if (op == ZX_TRACE_REMAINDER) {
    loop_integer_operand(b, y, 1);
    loop_integer_operand(b, x, 0);
    /* Preserve the sign of the dividend, even for an exact multiple. */
    ZX_EMIT(0x66, 0x0f, 0x50, 0xd0, 0x48, 0xc1, 0xe2, 63);
    loop_operand(b, 0x5e, 0, y);
    ZX_EMIT(0x66, 0x0f, 0x3a, 0x0b, 0xc0, 3); /* roundsd toward zero */
    loop_operand(b, 0x59, 0, y);
    loop_operand(b, 0x10, 1, x);
    ZX_EMIT(0xf2, 0x0f, 0x5c, 0xc8);       /* subsd xmm1,xmm0 */
    ZX_EMIT(0x66, 0x48, 0x0f, 0x6e, 0xc2); /* movq xmm0,rdx */
    ZX_EMIT(0x66, 0x0f, 0x56, 0xc1);       /* orpd xmm0,xmm1 */
  } else if (op == ZX_TRACE_FLOOR || op == ZX_GUARD_FLOOR_DIV ||
             op == ZX_GUARD_FLOOR_MOD) {
    if (op != ZX_TRACE_FLOOR) {
      loop_zero_guard(b, y, 1);
    }
    loop_operand(b, 0x10, 0, x);
    if (op != ZX_TRACE_FLOOR) {
      loop_operand(b, 0x5e, 0, y);
    }
    ZX_EMIT(0x66, 0x0f, 0x3a, 0x0b, 0xc0, 1); /* roundsd toward -infinity */
    if (op == ZX_GUARD_FLOOR_MOD) {
      loop_operand(b, 0x59, 0, y);
      loop_operand(b, 0x10, 1, x);
      ZX_EMIT(0xf2, 0x0f, 0x5c, 0xc8, 0xf2, 0x0f, 0x10, 0xc1); /* x - floor(x/y)*y */
    }
  } else if (op <= ZX_GUARD_DIV || (op >= ZX_TRACE_PLAIN && op < ZX_TRACE_PLAIN + 4)) {
    static const unsigned char arithmetic[] = {0x58, 0x5c, 0x59, 0x5e};
    if (op == ZX_GUARD_DIV) {
      loop_zero_guard(b, y, 1);
    }
    loop_operand(b, 0x10, 0, x);
    loop_operand(b, arithmetic[op >= ZX_TRACE_PLAIN ? op - ZX_TRACE_PLAIN : op], 0, y);
    if (op < ZX_GUARD_DIV) {
      loop_exact_range(b);
    }
  } else {
    return 0;
  }
  loop_operand(b, 0x11, 0, result);
  return 1;
}

static int loop_path(ZxLoopBuffer *b, const ZxScalarTrace *t, unsigned first,
                     unsigned *header, unsigned fork, unsigned *alternate) {
  if ((!t->carried && !t->iterator) || t->carried > 6 || t->count > ZX_TRACE_STEPS ||
      t->invariant >= t->count || (t->iterator && t->commit) ||
      (t->store &&
       (!t->iterator || t->append || first || fork < ZX_TRACE_STEPS ||
        t->store > t->slots || t->type[t->store - 1] != ZX_TRACE_INDEXABLE)) ||
      (t->append && (t->commit || t->reads_array))) {
    return 0;
  }
  /* A fork consumes the same item in its common prefix. Never hoist
     a pull or issue another one after choosing an arm. */
  int pulled = first && t->iterator;
  for (unsigned i = first; i < t->count; i++) {
    if (i == t->invariant) {
      *header = b->used;
    }
    const ZxTraceStep *s = t->steps + i;
    if (s->op == ZX_TRACE_ROW) {
      if (!t->row || pulled || i < t->invariant || !t->iterator ||
          fork < ZX_TRACE_STEPS || t->append) {
        return 0;
      }
      pulled = 1;
      /* The scratch buffer contains slots followed by parsed numbers.
         Only the validated prefix can be consumed by generated code. */
      ZX_EMIT(0x44, 0x39, 0xd8); /* cmp eax, r11d */
      loop_exit(b, 0x83);
      if (t->store) {
        ZX_EMIT(0x4d, 0x8b, 0x0c, 0xc2); /* mov r9, [r10 + rax*8] */
      }
      ZX_EMIT(0xf2, 0x41, 0x0f, 0x10, 0x84, 0xc2);
      uint32_t offset = ZX_TRACE_BATCH * sizeof(ZxValue *);
      loop_bytes(b, &offset, 4);
      loop_operand(b, 0x11, 0, ZX_TRACE_REGS + i);
      continue;
    }
    if (s->op == ZX_TRACE_ROW_GET) {
      if (!t->row || !t->store || !pulled) {
        return 0;
      }
      ZX_EMIT(0xf2, 0x41, 0x0f, 0x10, 0x41, offsetof(ZxValue, number));
      loop_operand(b, 0x11, 0, ZX_TRACE_REGS + i);
      continue;
    }
    if (s->op == ZX_TRACE_KEY_NEXT) {
      /* The caller resolves a prefix of existing numeric map entries.
         R9 points at this iteration's slot. Never retain a value across
         iterations, since consecutive keys can name the same entry. */
      if (!t->store || pulled || i < t->invariant || t->key != ZX_TRACE_REGS + i) {
        return 0;
      }
      pulled = 1;
      ZX_EMIT(0x44, 0x39, 0xd8); /* cmp eax, r11d */
      loop_exit(b, 0x83);
      ZX_EMIT(0x4d, 0x8b, 0x0c, 0xc2); /* mov r9, [r10 + rax*8] */
      continue;
    }
    if (s->op == ZX_GUARD_INDEX || s->op == ZX_GUARD_MAP_GET ||
        s->op == ZX_GUARD_MAP_GET_DEFAULT) {
      if (!t->store || !pulled || s->left + 1u != t->store || s->right != t->key) {
        return 0;
      }
      ZX_EMIT(0xf2, 0x41, 0x0f, 0x10, 0x41, offsetof(ZxValue, number));
      loop_operand(b, 0x11, 0, ZX_TRACE_REGS + i);
      continue;
    }
    if (s->op == ZX_TRACE_NEXT) {
      if (!t->iterator || t->store || pulled || i < t->invariant || i >= fork) {
        return 0;
      }
      pulled = 1;
    }
    unsigned result = ZX_TRACE_REGS + i;
    /* A comparison consumed only by its following guard can branch
       directly on the low predicate bit. Never fuse across the header. */
    if (s->op >= ZX_GUARD_EQ && s->op <= ZX_GUARD_GE && i >= t->invariant &&
        i + 1 < t->count && b->last[result] == i + 2 && s[1].left == result &&
        (s[1].op == ZX_TRACE_TRUE || s[1].op == ZX_TRACE_FALSE)) {
      loop_compare(b, s);
      ++s;
      ++i;
      ZX_EMIT(0x66, 0x0f, 0x50, 0xc8, 0xf6, 0xc1, 1);
      loop_exit(b, s->op == ZX_TRACE_TRUE ? 0x84 : 0x85);
    } else if (!loop_step(b, s, result)) {
      return 0;
    }
    if (b->used >= ZX_JIT_BYTES) {
      return 0;
    }
    if (i == fork) {
      if (s->op != ZX_TRACE_TRUE && s->op != ZX_TRACE_FALSE) {
        return 0;
      }
      /* Redirect this one guard to the second path, leaving all other
         failures as exits to the same unmodified iteration. */
      *alternate = b->fixups[--b->exits];
    }
  }
  if (t->iterator && !pulled) {
    return 0;
  }
  if (t->append) {
    /* ECX = output->count. Record this boundary even on a filtered arm,
       so replay cannot lose a value produced by the preceding iteration. */
    ZX_EMIT(0x41, 0x8b, 0x48, offsetof(ZxLoopOutput, count));
    ZX_EMIT(0x41, 0x3b, 0x48, offsetof(ZxLoopOutput, capacity));
    loop_exit(b, 0x83); /* jae */
    ZX_EMIT(0x41, 0x89, 0x48, offsetof(ZxLoopOutput, previous));
    if (t->element != 255) {
      loop_operand(b, 0x10, 0, t->element);
      ZX_EMIT(0xf2, 0x41, 0x0f, 0x11, 0x04, 0xc9); /* movsd [r9 + rcx*8], xmm0 */
      ZX_EMIT(0xff, 0xc1, 0x41, 0x89, 0x48, offsetof(ZxLoopOutput, count));
    }
  }
  if (t->store) {
    /* All guards passed. Preserve exactly the last write for replay. */
    ZX_EMIT(0xf2, 0x41, 0x0f, 0x10, 0x49, offsetof(ZxValue, number));
    ZX_EMIT(0xf2, 0x41, 0x0f, 0x11, 0x48, offsetof(ZxLoopOutput, overwritten));
    loop_operand(b, 0x10, 0, t->element);
    ZX_EMIT(0xf2, 0x41, 0x0f, 0x11, 0x41, offsetof(ZxValue, number));
  }
  if (b->wide != ZX_TRACE_REGS) {
    /* The carried XMM value stays zero. The update produces just the
       signed term. Validate it before changing either word or replay data. */
    loop_exact_operand(b, t->alias[b->wide]);
    if (!t->commit) {
      ZX_EMIT(0x49, 0x89, 0x48, offsetof(ZxLoopOutput, term)); /* save rcx */
    }
    ZX_EMIT(0x48, 0x89, 0xca, 0x48, 0xc1, 0xfa, 63); /* sign extend rcx into rdx */
    ZX_EMIT(0x49, 0x01, 0x48, offsetof(ZxLoopOutput, total.lo)); /* add lo,rcx */
    ZX_EMIT(0x49, 0x11, 0x50, offsetof(ZxLoopOutput, total.hi)); /* adc hi,rdx */
  }
  /* Load every outgoing value before the first store, including swaps. */
  for (unsigned j = 0; j < t->carried; j++) {
    unsigned id = t->carry[j];
    if (id != b->wide) {
      loop_operand(b, 0x10, j + 2, t->alias[id]);
    }
  }
  for (unsigned j = 0; j < t->carried; j++) {
    if (t->carry[j] == b->wide) {
      continue;
    }
    if (!t->commit) {
      loop_operand(b, 0x10, 0, t->carry[j]);
      ZX_EMIT(0xf2, 0x0f, 0x11, 0x46, j * 8); /* previous[j] */
    }
    loop_operand(b, 0x11, j + 2, t->carry[j]);
  }
  uint32_t limit = zx_trace_limit(t);
  ZX_EMIT(0xff, 0xc0, 0x3d); /* inc eax; cmp eax, limit */
  loop_bytes(b, &limit, 4);
  ZX_EMIT(0x0f, 0x82); /* jb header */
  int32_t back = (int32_t)*header - (int32_t)b->used - 4;
  loop_bytes(b, &back, 4);
  if (fork < ZX_TRACE_STEPS) {
    /* The first arm reaches the shared exit on batch exhaustion. */
    ZX_EMIT(0xe9);
    b->fixups[b->exits++] = b->used;
    ZX_EMIT(0, 0, 0, 0);
  }
  return b->used < ZX_JIT_BYTES;
}

static int loop_emit(ZxLoopBuffer *b, const ZxScalarTrace *t,
                     const ZxScalarTrace *other, unsigned fork) {
  ZX_EMIT(0xf3, 0x0f, 0x1e, 0xfa, 0x31, 0xc0); /* endbr64; xor eax, eax */
  if (b->wide != ZX_TRACE_REGS) {
    ZX_EMIT(0x49, 0x89, 0xd0); /* r8 = output */
  }
  if (t->append) {
    ZX_EMIT(0x49, 0x89, 0xd0, 0x4d, 0x8b, 0x08); /* r8 = output, r9 = output->items */
  }
  if (t->store || t->row) {
    ZX_EMIT(0x49, 0x89, 0xd0); /* r8 = output */
    ZX_EMIT(0x4c, 0x8b, 0x52, offsetof(ZxLoopOutput, slots));
    ZX_EMIT(0x44, 0x8b, 0x5a, offsetof(ZxLoopOutput, capacity));
  } else if (t->iterator) {
    ZX_EMIT(0x4c, 0x8b, 0x52, offsetof(ZxLoopOutput, input));
    ZX_EMIT(0x4c, 0x8b, 0x5a, offsetof(ZxLoopOutput, end));
  }
  if ((fork < ZX_TRACE_STEPS && !other) ||
      !loop_allocate(b, t, fork < ZX_TRACE_STEPS ? other : NULL)) {
    return 0;
  }
  for (unsigned j = 0; j < t->carried; ++j) {
    unsigned id = t->carry[j];
    loop_operand(b, 0x10, 8 + j, id);
    b->location[id] = 8 + j;
  }
  unsigned header = 0, alternate = 0;
  if (!loop_path(b, t, 0, &header, fork, &alternate)) {
    return 0;
  }
  if (fork < ZX_TRACE_STEPS) {
    if (!alternate || other->iterator != t->iterator || other->append != t->append ||
        fork < t->invariant || fork >= other->count ||
        other->invariant != t->invariant || other->commit != t->commit ||
        other->carried != t->carried || memcmp(t->carry, other->carry, t->carried)) {
      return 0;
    }
    uint32_t displacement = b->used - alternate - 4;
    memcpy(b->data + alternate, &displacement, 4);
    if (!loop_path(b, other, fork + 1, &header, ZX_TRACE_STEPS, &alternate)) {
      return 0;
    }
  }
  /* A guard can branch here before the first commit. The carried
     registers always describe the most recent complete iteration. */
  unsigned end = b->used;
  for (unsigned j = 0; j < t->carried; ++j) {
    unsigned id = t->carry[j];
    b->location[id] = 0;
    loop_operand(b, 0x11, 8 + j, id);
  }
  ZX_EMIT(0xc3);
  if (b->used >= ZX_JIT_BYTES) {
    return 0;
  }
  for (unsigned i = 0; i < b->exits; i++) {
    uint32_t displacement = end - b->fixups[i] - 4;
    memcpy(b->data + b->fixups[i], &displacement, 4);
  }
  return 1;
}

#undef ZX_EMIT

static __attribute__((noinline)) void
zx_jit_compile(ZxLoopCompiler *compiler, ZxLoopCode *code, const ZxScalarTrace *t,
               const ZxScalarTrace *other, unsigned fork) {
  uint64_t start = zx_profile_now();
  compiler->attempts++;
  ZxLoopBuffer buffer = {.used = ZX_JIT_PREFIX, .wide = ZX_TRACE_REGS};
  if (loop_emit(&buffer, t, other, fork)) {
    /* A second leaf shares the same immutable page, lifetime and budget.
       Keep an aligned prefix for the indirect entry. If the second body
       does not fit, publish only the already complete ordinary entry. */
    unsigned ordinary = buffer.used;
    unsigned offset = (ordinary + 2 * ZX_JIT_PREFIX - 1) & ~(ZX_JIT_PREFIX - 1u);
    for (unsigned j = 0; j < t->carried && offset < ZX_JIT_BYTES; ++j) {
      unsigned id = t->carry[j];
      if (t->type[id] != ZX_NUMBER || !zx_trace_reduction(t, id) ||
          (fork < ZX_TRACE_STEPS && !zx_trace_reduction(other, id))) {
        continue;
      }
      memset(buffer.location, 0, sizeof buffer.location);
      memset(buffer.last, 0, sizeof buffer.last);
      buffer.checked = 1;
      buffer.exits = 0;
      buffer.used = offset;
      buffer.wide = id;
      if (loop_emit(&buffer, t, other, fork)) {
        code->wide_slot = id;
        code->wide_entry = offset;
      } else {
        buffer.used = ordinary;
      }
      break;
    }
    if ((t->append || t->store || t->row) && !compiler->output) {
      compiler->output = malloc(ZX_TRACE_BATCH * (sizeof(ZxValue *) + sizeof(double)));
      if (!compiler->output) {
        zx_error("cannot allocate ZX04 loop output");
      }
    }
    void *page = mmap(NULL, ZX_JIT_BYTES, PROT_READ | PROT_WRITE,
                      MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (page == MAP_FAILED) {
      zx_error("cannot allocate ZX04 loop code");
    }
    memcpy(page, buffer.data, buffer.used);
    if (mprotect(page, ZX_JIT_BYTES, PROT_READ | PROT_EXEC)) {
      munmap(page, ZX_JIT_BYTES);
      zx_error("cannot make ZX04 loop code executable");
    }
    compiler->compiled++;
    compiler->bytes += buffer.used - ZX_JIT_PREFIX;
    if (t->store || t->row) {
      code->lookahead = ZX_TRACE_BATCH;
      for (unsigned i = 0; i < t->count; ++i) {
        unsigned op = t->steps[i].op;
        code->map_only |= op == ZX_GUARD_MAP_GET || op == ZX_GUARD_MAP_GET_DEFAULT;
      }
    }
    code->page = page;
  }
  compiler->compile_ns += zx_profile_now() - start;
}
#endif
#endif
