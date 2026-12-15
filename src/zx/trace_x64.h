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
  double *items;
  uint32_t capacity, count, previous;
  const ZxValue *input, *end;
} ZxLoopOutput;

/* SysV leaf function. RDI points to the unboxed trace slots, RSI to the
   previous iteration's carried values. EAX counts complete iterations.
   No program pointer, VM address or external jump is encoded in the page.
   Every guard exits before any carried value of this iteration is written. */
typedef unsigned (*ZxLoopEntry)(double *, double *, ZxLoopOutput *);

/* Keep the aligned entry inside the page. An instrumented caller can read
   the type metadata prefix before an indirect function address. */
enum { ZX_JIT_PREFIX = 16 };

static inline ZxLoopEntry loop_entry(const ZxLoopCode *code) {
  return (ZxLoopEntry)((unsigned char *)code->page + ZX_JIT_PREFIX);
}

typedef struct {
  unsigned char data[ZX_JIT_BYTES];
  unsigned used, exits, fixups[4 * ZX_TRACE_STEPS + 2];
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
  ZX_EMIT(0x66, 0x48, 0x0f, 0x6e, 0xc2 + reg * 8); /* movq xmm, rdx */
}

/* Scalar SSE2 operation with a fixed displacement into the local slots. */
static void loop_memory(ZxLoopBuffer *b, unsigned op, unsigned reg, unsigned slot) {
  uint32_t offset = slot * 8;
  ZX_EMIT(0xf2, 0x0f, op, 0x87 + reg * 8);
  loop_bytes(b, &offset, 4);
}

static void loop_exit(ZxLoopBuffer *b, unsigned condition) {
  ZX_EMIT(0x0f, condition);
  b->fixups[b->exits++] = b->used;
  ZX_EMIT(0, 0, 0, 0);
}

/* UCOMISD sets ZF for unordered operands too. Compare masks distinguish
   NaN from signed zero for division and branch guards. */
static void loop_zero_guard(ZxLoopBuffer *b, unsigned slot, int exit_on_zero) {
  loop_memory(b, 0x10, 0, slot);
  ZX_EMIT(0x66, 0x0f, 0x57, 0xc9);                /* xorpd xmm1, xmm1 */
  ZX_EMIT(0xf2, 0x0f, 0xc2, 0xc1, 0);             /* cmpeqsd xmm0, xmm1 */
  ZX_EMIT(0x66, 0x0f, 0x50, 0xc8, 0xf6, 0xc1, 1); /* test low mask bit */
  loop_exit(b, exit_on_zero ? 0x85 : 0x84);
}

static void loop_boolean(ZxLoopBuffer *b) {
  loop_immediate(b, 1, UINT64_C(0x3ff0000000000000));
  ZX_EMIT(0x66, 0x0f, 0x54, 0xc1); /* andpd mask, 1.0 */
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
    static const unsigned char predicates[] = {0, 4, 1, 2, 1, 2};
    int swap = op == ZX_GUARD_GT || op == ZX_GUARD_GE;
    loop_memory(b, 0x10, 0, swap ? y : x);
    loop_memory(b, 0xc2, 0, swap ? x : y);
    ZX_EMIT(predicates[op - ZX_GUARD_EQ]);
    loop_boolean(b);
  } else if (op == ZX_TRACE_NOT || op == ZX_GUARD_TRUTH) {
    loop_memory(b, 0x10, 0, x);
    ZX_EMIT(0x66, 0x0f, 0x57, 0xc9);
    if (op == ZX_GUARD_TRUTH) {
      ZX_EMIT(0xf2, 0x0f, 0xc2, 0xc1, 4); /* nonzero or unordered */
      loop_memory(b, 0x10, 1, x);
      ZX_EMIT(0xf2, 0x0f, 0xc2, 0xc9, 7); /* ordered */
      ZX_EMIT(0x66, 0x0f, 0x54, 0xc1);
    } else {
      ZX_EMIT(0xf2, 0x0f, 0xc2, 0xc1, 0);
    }
    loop_boolean(b);
  } else if (op == ZX_TRACE_FLOOR || op == ZX_GUARD_FLOOR_DIV ||
             op == ZX_GUARD_FLOOR_MOD) {
    if (op != ZX_TRACE_FLOOR) {
      loop_zero_guard(b, y, 1);
    }
    loop_memory(b, 0x10, 0, x);
    if (op != ZX_TRACE_FLOOR) {
      loop_memory(b, 0x5e, 0, y);
    }
    ZX_EMIT(0x66, 0x0f, 0x3a, 0x0b, 0xc0, 1); /* roundsd toward -infinity */
    if (op == ZX_GUARD_FLOOR_MOD) {
      loop_memory(b, 0x59, 0, y);
      loop_memory(b, 0x10, 1, x);
      ZX_EMIT(0xf2, 0x0f, 0x5c, 0xc8, 0xf2, 0x0f, 0x10, 0xc1); /* x - floor(x/y)*y */
    }
  } else if (op <= ZX_GUARD_DIV || (op >= ZX_TRACE_PLAIN && op < ZX_TRACE_PLAIN + 4)) {
    static const unsigned char arithmetic[] = {0x58, 0x5c, 0x59, 0x5e};
    if (op == ZX_GUARD_DIV) {
      loop_zero_guard(b, y, 1);
    }
    loop_memory(b, 0x10, 0, x);
    loop_memory(b, arithmetic[op >= ZX_TRACE_PLAIN ? op - ZX_TRACE_PLAIN : op], 0, y);
    if (op < ZX_GUARD_DIV) {
      /* Both endpoints of the exact integer range are allowed. Reject
         unordered results on the same edge as overflow. */
      loop_immediate(b, 1, UINT64_C(0x433fffffffffffff));
      ZX_EMIT(0x66, 0x0f, 0x2e, 0xc8);
      loop_exit(b, 0x82);
      loop_immediate(b, 1, UINT64_C(0xc33fffffffffffff));
      ZX_EMIT(0x66, 0x0f, 0x2e, 0xc1);
      loop_exit(b, 0x82);
    }
  } else {
    return 0;
  }
  loop_memory(b, 0x11, 0, result);
  return 1;
}

static int loop_path(ZxLoopBuffer *b, const ZxScalarTrace *t, unsigned first,
                     unsigned *header, unsigned fork, unsigned *alternate) {
  if ((!t->carried && !t->iterator) || t->carried > 6 || t->count > ZX_TRACE_STEPS ||
      t->invariant >= t->count || (t->iterator && t->commit) || t->store ||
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
    if (s->op == ZX_TRACE_NEXT) {
      if (!t->iterator || pulled || i < t->invariant || i >= fork) {
        return 0;
      }
      pulled = 1;
    }
    unsigned result = ZX_TRACE_REGS + i;
    if (s->left >= result || s->right >= result || !loop_step(b, s, result)) {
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
      if (t->element >= ZX_TRACE_REGS + t->count) {
        return 0;
      }
      loop_memory(b, 0x10, 0, t->element);
      ZX_EMIT(0xf2, 0x41, 0x0f, 0x11, 0x04, 0xc9); /* movsd [r9 + rcx*8], xmm0 */
      ZX_EMIT(0xff, 0xc1, 0x41, 0x89, 0x48, offsetof(ZxLoopOutput, count));
    }
  }
  /* Load every outgoing value before the first store, including swaps. */
  for (unsigned j = 0; j < t->carried; j++) {
    unsigned id = t->carry[j];
    if (id >= ZX_TRACE_REGS || t->alias[id] >= ZX_TRACE_REGS + t->count) {
      return 0;
    }
    loop_memory(b, 0x10, j + 2, t->alias[id]);
  }
  for (unsigned j = 0; j < t->carried; j++) {
    if (!t->commit) {
      loop_memory(b, 0x10, 0, t->carry[j]);
      ZX_EMIT(0xf2, 0x0f, 0x11, 0x46, j * 8); /* previous[j] */
    }
    loop_memory(b, 0x11, j + 2, t->carry[j]);
  }
  uint32_t limit = ZX_TRACE_BATCH;
  ZX_EMIT(0xff, 0xc0, 0x3d); /* inc eax; cmp eax, limit */
  loop_bytes(b, &limit, 4);
  ZX_EMIT(0x0f, 0x82); /* jb header */
  int32_t back = (int32_t)*header - (int32_t)b->used - 4;
  loop_bytes(b, &back, 4);
  ZX_EMIT(0xc3);
  return b->used < ZX_JIT_BYTES;
}

static int loop_emit(ZxLoopBuffer *b, const ZxScalarTrace *t,
                     const ZxScalarTrace *other, unsigned fork) {
  ZX_EMIT(0xf3, 0x0f, 0x1e, 0xfa, 0x31, 0xc0); /* endbr64; xor eax, eax */
  if (t->append) {
    ZX_EMIT(0x49, 0x89, 0xd0, 0x4d, 0x8b, 0x08); /* r8 = output, r9 = output->items */
  }
  if (t->iterator) {
    ZX_EMIT(0x4c, 0x8b, 0x52, offsetof(ZxLoopOutput, input));
    ZX_EMIT(0x4c, 0x8b, 0x5a, offsetof(ZxLoopOutput, end));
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
  unsigned end = b->used - 1;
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
  ZxLoopBuffer buffer = {.used = ZX_JIT_PREFIX};
  if (loop_emit(&buffer, t, other, fork)) {
    if (t->append && !compiler->output) {
      compiler->output = malloc(ZX_TRACE_BATCH * sizeof(double));
      if (!compiler->output) {
        zx_error("cannot allocate ZX03 loop output");
      }
    }
    void *page = mmap(NULL, ZX_JIT_BYTES, PROT_READ | PROT_WRITE,
                      MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (page == MAP_FAILED) {
      zx_error("cannot allocate ZX03 loop code");
    }
    memcpy(page, buffer.data, buffer.used);
    if (mprotect(page, ZX_JIT_BYTES, PROT_READ | PROT_EXEC)) {
      munmap(page, ZX_JIT_BYTES);
      zx_error("cannot make ZX03 loop code executable");
    }
    compiler->compiled++;
    compiler->bytes += buffer.used - ZX_JIT_PREFIX;
    code->page = page;
  }
  compiler->compile_ns += zx_profile_now() - start;
}
#endif
#endif
