#ifndef ZIRAN_ZX_SCALAR_TRACE_H
#define ZIRAN_ZX_SCALAR_TRACE_H

#include "opcodes.h"
#include "runtime.h"
#include <string.h>

/* Describe one acyclic path from a loop header to its backedge. Copies alias
   their source; each calculation gets a fresh name. Only carried numeric values
   change between iterations. An exit leaves the inputs of the last complete
   iteration in the frame. Replaying that pure iteration rebuilds every other
   register, including the callee and label needed by a failing guard. */
enum { ZX_TRACE_REGS = 96, ZX_TRACE_STEPS = 96, ZX_TRACE_BATCH = 4096 };

enum { ZX_TRACE_CONSTANT = 32, ZX_TRACE_TRUE, ZX_TRACE_FALSE };

typedef struct {
  unsigned char op, left, right;
  uint64_t bits;
} ZxTraceStep;

typedef struct {
  ZxTraceStep steps[ZX_TRACE_STEPS];
  unsigned char type[ZX_TRACE_REGS + ZX_TRACE_STEPS];
  unsigned char alias[ZX_TRACE_REGS], read[ZX_TRACE_REGS], carry[ZX_TRACE_REGS];
  unsigned count, carried, forks;
} ZxScalarTrace;

static inline int zx_trace_expect(ZxScalarTrace *t, unsigned id, unsigned type) {
  if (id < ZX_TRACE_REGS && !t->type[id]) {
    t->type[id] = type;
  }
  return t->type[id] == type;
}

static inline int zx_trace_plan(ZxScalarTrace *t, const ZxProgram *program,
                                const ZxFunction *f, unsigned top, unsigned tail,
                                int reverse) {
  unsigned regs = f->registers;
  if (f->result == ZX_RESULT_LUA || regs > ZX_TRACE_REGS || top >= tail ||
      tail - top > ZX_TRACE_STEPS) {
    return 0;
  }
  memset(t, 0, sizeof *t);
  for (unsigned i = 0; i < regs; ++i) {
    t->alias[i] = i;
  }
  int exit = 0;
  for (unsigned pc = top; pc < tail; ++pc) {
    const ZxInstruction *ins = &f->code[pc];
    const uint32_t *a = ins->args;
    if (!ins->count) {
      return 0;
    }
    unsigned dst = a[0], op, first, left = 0, right = 0, kind = ZX_NUMBER;
    if (ins->op == ZX_OP_JUMP) {
      if (dst <= pc || dst > tail) {
        return 0;
      }
      pc = dst - 1;
      continue;
    }
    if (dst >= regs) {
      return 0;
    }
    unsigned result = ZX_TRACE_REGS + t->count;
    ZxTraceStep *step = t->steps + t->count;
    switch (ins->op) {
    case ZX_OP_MOVE:
      if (a[1] >= regs) {
        return 0;
      }
      left = t->alias[a[1]];
      if (left < ZX_TRACE_REGS) {
        t->read[left] = 1;
      }
      t->alias[dst] = left;
      continue;
    case ZX_OP_STRING:
      if (a[1] >= program->string_count) {
        return 0;
      }
      t->alias[dst] = 255;
      continue;
    case ZX_OP_GLOBAL_GET:
      if (a[1] >= program->module_count || a[2] >= program->modules[a[1]].slots) {
        return 0;
      }
      t->alias[dst] = 255;
      continue;
    case ZX_OP_NUMBER:
      op = ZX_TRACE_CONSTANT;
      step->bits = (uint64_t)a[1] | ((uint64_t)a[2] << 32);
      break;
    case ZX_OP_BRANCH: {
      left = t->alias[dst];
      if (left == 255 || t->type[left] != ZX_BOOLEAN || a[1] <= pc) {
        return 0;
      }
      int inner = a[1] <= tail;
      t->forks += inner;
      exit |= !inner;
      op = ZX_TRACE_TRUE;
      if (inner && reverse) {
        pc = a[1] - 1;
        op = ZX_TRACE_FALSE;
      }
      break;
    }
    case ZX_OP_GUARDED:
    case ZX_OP_BINARY: {
      int guard = ins->op == ZX_OP_GUARDED;
      op = a[1];
      if (guard) {
        if (op > ZX_GUARD_INDEX || ins->count != (op == ZX_GUARD_TRUTH   ? 4
                                                  : op == ZX_GUARD_INDEX ? 5
                                                                         : 6)) {
          return 0;
        }
        first = op < ZX_GUARD_TRUTH ? 4 : 3;
      } else {
        if (op > ZX_GUARD_GE || op == 4 || op == 5) {
          return 0;
        }
        first = 2;
      }
      for (unsigned i = 2; i < ins->count; ++i) {
        if (a[i] >= regs) {
          return 0;
        }
        unsigned id = t->alias[a[i]];
        if (id < ZX_TRACE_REGS) {
          t->read[id] = 1;
        }
      }
      left = t->alias[a[first]];
      if (left == 255) {
        return 0;
      }
      if (op == ZX_GUARD_TRUTH) {
        if (t->type[left] != ZX_BOOLEAN) {
          return 0;
        }
        t->alias[dst] = left;
        continue;
      }
      right = t->alias[a[first + 1]];
      if (right == 255 || !zx_trace_expect(t, right, ZX_NUMBER)) {
        return 0;
      }
      if (op == ZX_GUARD_INDEX) {
        if (left >= ZX_TRACE_REGS || !zx_trace_expect(t, left, ZX_ARRAY)) {
          return 0;
        }
      } else {
        if (!zx_trace_expect(t, left, ZX_NUMBER)) {
          return 0;
        }
        if (op >= ZX_GUARD_EQ) {
          kind = ZX_BOOLEAN;
        }
        if (!guard && op < ZX_GUARD_EQ) {
          op += ZX_TRACE_PLAIN;
        }
      }
      break;
    }
    default:
      return 0;
    }
    step->op = op;
    step->left = left;
    step->right = right;
    ++t->count;
    if (ins->op != ZX_OP_BRANCH) {
      t->alias[dst] = result;
      t->type[result] = kind;
    }
  }
  if (!exit) {
    return 0;
  }
  for (unsigned i = 0; i < regs; ++i) {
    unsigned id = t->alias[i];
    if (t->read[i] && id != i) {
      if (id == 255 || t->type[i] != ZX_NUMBER || !zx_trace_expect(t, id, ZX_NUMBER)) {
        return 0;
      }
      t->carry[t->carried++] = i;
    }
  }
  return t->carried != 0;
}
#endif
