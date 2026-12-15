#ifndef ZIRAN_ZX_SCALAR_TRACE_H
#define ZIRAN_ZX_SCALAR_TRACE_H

#include "opcodes.h"
#include "packed_leaf.h"
#include "runtime.h"
#include "trace_lua.h"
#include <string.h>

/* Describe one acyclic path from a loop header to its backedge. Copies alias
   their source; each calculation gets a fresh name. Only carried numeric values
   change between iterations. An exit leaves the inputs of the last complete
   iteration in the frame. Replaying that iteration rebuilds every other
   register, including the callee and label needed by a failing guard. A single
   append is allowed only when the trace cannot read back any array contents.
   The final append is left to the replay, even on overflow or early exit. */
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
  ZxTraceBinding bindings[ZX_TRACE_BINDINGS];
  unsigned count, carried, forks, binding_count;
  unsigned callee, module, slot; /* one plus the guarded function ID */
  uint64_t captures;
  unsigned append, element; /* one plus the array register, numeric value */
} ZxScalarTrace;

static inline int zx_trace_expect(ZxScalarTrace *t, unsigned id, unsigned type) {
  if (id < ZX_TRACE_REGS && !t->type[id]) {
    t->type[id] = type;
  }
  return t->type[id] == type;
}

/* A loaded image has live globals. During AOT compilation nominate a body
   only when its module and positional arity identify a unique scalar plan.
   In both cases the binding is checked again on every entry to the batch. */
static inline int zx_trace_inline(ZxScalarTrace *t, const ZxProgram *p,
                                  const uint32_t *global, const ZxInstruction *call,
                                  unsigned regs) {
  unsigned module = global[1], slot = global[2];
  if (t->callee || call->count < 3 || call->count > 2 + ZX_PACK_ARGS) {
    return 0;
  }
  unsigned arity = call->count - 2, id = UINT32_MAX;
  const ZxValue *globals = p->modules[module].globals;
  ZxValue fn = globals ? globals[slot] : (ZxValue){0};
  ZxPackedLeaf leaf;
  if (fn.type == ZX_FUNCTION && fn.heap->builtin == ZX_HEAP_NATIVE &&
      fn.heap->length == 4 && fn.heap->items[0].type == ZX_FUNCTION &&
      fn.heap->items[0].heap->builtin == ZX_HEAP_CLOSURE) {
    id = fn.heap->items[0].heap->function;
  } else if (fn.type == ZX_VOID && p->function_count <= 2048) {
    for (unsigned i = 0; i < p->function_count; ++i) {
      const ZxFunction *f = p->functions + i;
      if (f->module == module && zx_analyze_pack(p, f, &leaf) && !leaf.conditional &&
          leaf.arity == arity) {
        if (id != UINT32_MAX) {
          return 0;
        }
        id = i;
      }
    }
  }
  if (id >= p->function_count || !zx_analyze_pack(p, p->functions + id, &leaf) ||
      leaf.conditional || leaf.arity != arity ||
      t->count + leaf.count > ZX_TRACE_STEPS) {
    return 0;
  }
  unsigned char map[ZX_PACK_ARGS + ZX_PACK_STEPS] = {0};
  for (unsigned i = 0; i < arity; ++i) {
    unsigned reg = call->args[2 + i];
    if (reg >= regs || t->alias[reg] == 255 ||
        !zx_trace_expect(t, t->alias[reg], ZX_NUMBER)) {
      return 0;
    }
    map[i] = t->alias[reg];
    if (map[i] < ZX_TRACE_REGS) {
      t->read[map[i]] = 1;
    }
  }
  for (unsigned i = 0; i < leaf.count; ++i) {
    const ZxPackStep *s = leaf.steps + i;
    unsigned dst = ZX_TRACE_REGS + t->count;
    map[ZX_PACK_ARGS + i] = dst;
    t->steps[t->count++] =
        (ZxTraceStep){s->op == ZX_PACK_CONST ? ZX_TRACE_CONSTANT : s->op, map[s->left],
                      map[s->right], s->bits};
    t->type[dst] =
        s->op >= ZX_GUARD_EQ && s->op != ZX_PACK_CONST ? ZX_BOOLEAN : ZX_NUMBER;
  }
  t->alias[call->args[0]] = map[leaf.result];
  t->callee = id + 1;
  t->module = module;
  t->slot = slot;
  t->captures = leaf.captures;
  return 1;
}

static inline int zx_trace_plan(ZxScalarTrace *t, const ZxProgram *program,
                                const ZxFunction *f, unsigned top, unsigned tail,
                                unsigned reverse) {
  unsigned regs = f->registers;
  if (regs > ZX_TRACE_REGS || top >= tail || tail - top > ZX_TRACE_STEPS) {
    return 0;
  }
  memset(t, 0, sizeof *t);
  for (unsigned i = 0; i < regs; ++i) {
    t->alias[i] = i;
  }
  unsigned char path[ZX_TRACE_REGS] = {0};
  int exit = 0, reads_array = 0;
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
    if (ins->op == ZX_OP_LUA_DEBUG_SCOPE || ins->op == ZX_OP_LINE) {
      continue;
    }
    if (ins->op == ZX_OP_CLEAR) {
      if (dst > regs || a[1] > regs - dst) {
        return 0;
      }
      memset(t->alias + dst, 255, a[1]);
      memset(path + dst, 0, a[1]);
      continue;
    }
    if (dst >= regs || t->count >= ZX_TRACE_STEPS) {
      return 0;
    }
    unsigned result = ZX_TRACE_REGS + t->count;
    ZxTraceStep *step = t->steps + t->count;
    switch (ins->op) {
    case ZX_OP_LUA_TEST:
      if (a[1] >= regs || t->alias[a[1]] == 255 ||
          t->type[t->alias[a[1]]] != ZX_BOOLEAN) {
        return 0;
      }
      /* A Boolean is its own Lua truth value. */
      /* fall through */
    case ZX_OP_MOVE:
      if (a[1] >= regs) {
        return 0;
      }
      left = t->alias[a[1]];
      if (left < ZX_TRACE_REGS) {
        t->read[left] = 1;
      }
      path[dst] = path[a[1]];
      t->alias[dst] = left;
      continue;
    case ZX_OP_CAPTURE_GET:
    case ZX_OP_LUA_INDEX:
    case ZX_OP_STRING:
      if (ins->op == ZX_OP_STRING && a[1] >= program->string_count) {
        return 0;
      }
      if (f->result == ZX_RESULT_LUA) {
        if (t->binding_count >= ZX_TRACE_BINDINGS) {
          return 0;
        }
        ZxTraceBinding *binding = t->bindings + t->binding_count;
        if (ins->op == ZX_OP_LUA_INDEX) {
          if (a[1] >= regs || a[2] >= regs || !path[a[1]] || !path[a[2]] ||
              t->bindings[path[a[2]] - 1].source != ZX_TRACE_TEXT) {
            return 0;
          }
          binding->source = path[a[1]];
          binding->key = path[a[2]];
        } else {
          binding->source = ins->op == ZX_OP_STRING ? ZX_TRACE_TEXT : ZX_TRACE_CAP;
          binding->key = a[1];
        }
        path[dst] = ++t->binding_count;
      } else if (ins->op == ZX_OP_STRING) {
        path[dst] = zx_append_name(program->strings[a[1]]) ? 255 : 0;
      } else {
        return 0;
      }
      t->alias[dst] = 255;
      continue;
    case ZX_OP_LUA_CALL: {
      if (f->result != ZX_RESULT_LUA || (ins->count != 4 && ins->count != 5) ||
          a[2] >= regs || !path[a[2]]) {
        return 0;
      }
      ZxTraceBinding *callee = t->bindings + path[a[2]] - 1;
      if (callee->source == ZX_TRACE_TEXT || callee->source == ZX_TRACE_CAP) {
        return 0;
      }
      const ZxHeap *key = program->strings[t->bindings[callee->key - 1].key].heap;
      /* The key proposes a specialization. Only native identity authorizes it. */
      int byte = key->length == 4 && key->text[0] == 'b' && key->text[1] == 'y' &&
                 key->text[2] == 't' && key->text[3] == 'e';
      op = ins->count == 4 ? ZX_TRACE_FLOOR : byte ? ZX_TRACE_BYTE : ZX_TRACE_XOR;
      if (callee->intrinsic && callee->intrinsic != op) {
        return 0;
      }
      callee->intrinsic = op;
      for (unsigned k = 3; k < ins->count; ++k) {
        if (a[k] >= regs || t->alias[a[k]] == 255) {
          return 0;
        }
        unsigned id = t->alias[a[k]];
        if (id < ZX_TRACE_REGS) {
          t->read[id] = 1;
        }
        if (!zx_trace_expect(t, id,
                             k == 3 && op == ZX_TRACE_BYTE ? ZX_STRING : ZX_NUMBER)) {
          return 0;
        }
      }
      left = t->alias[a[3]];
      if (ins->count == 5) {
        right = t->alias[a[4]];
      }
      break;
    }
    case ZX_OP_CALL:
      if (f->result == ZX_RESULT_LUA || ins->count < 3 || a[1] >= regs || !path[a[1]] ||
          path[a[1]] == 255 ||
          !zx_trace_inline(t, program, f->code[top + path[a[1]] - 1].args, ins, regs)) {
        return 0;
      }
      path[dst] = 0;
      continue;
    case ZX_OP_GLOBAL_GET:
      path[dst] = f->result == ZX_RESULT_LUA ? 0 : pc - top + 1;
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
      if (left == 255 || !zx_trace_expect(t, left, ZX_BOOLEAN) || a[1] <= pc) {
        return 0;
      }
      if (left < ZX_TRACE_REGS) {
        t->read[left] = 1;
      }
      int inner = a[1] <= tail;
      if (inner) {
        t->forks++;
      }
      exit |= !inner;
      op = ZX_TRACE_TRUE;
      if (inner && (reverse & 1)) {
        pc = a[1] - 1;
        op = ZX_TRACE_FALSE;
      }
      if (inner) {
        reverse >>= 1;
      }
      break;
    }
    case ZX_OP_LUA_ARITH:
    case ZX_OP_LUA_COMPARE:
    case ZX_OP_GUARDED:
    case ZX_OP_BINARY: {
      int guard = ins->op == ZX_OP_GUARDED;
      op = a[1];
      int lua_mod = ins->op == ZX_OP_LUA_ARITH && op == ZX_LUA_MOD;
      if (ins->op == ZX_OP_LUA_ARITH && op > ZX_LUA_MOD) {
        return 0;
      }
      if (ins->op == ZX_OP_LUA_COMPARE) {
        if (op > ZX_LUA_GE) {
          return 0;
        }
        op += ZX_GUARD_EQ;
      }
      if (guard) {
        if (op == ZX_GUARD_APPEND) {
          if (f->result == ZX_RESULT_LUA || t->append || ins->count != 6 ||
              a[2] >= regs || a[3] >= regs || a[4] >= regs || a[5] >= regs ||
              path[a[4]] != 255) {
            return 0;
          }
          unsigned array = t->alias[a[3]], item = t->alias[a[5]];
          if (array >= ZX_TRACE_REGS || item == 255 ||
              !zx_trace_expect(t, array, ZX_ARRAY) ||
              !zx_trace_expect(t, item, ZX_NUMBER)) {
            return 0;
          }
          t->read[array] = 1;
          if (item < ZX_TRACE_REGS) {
            t->read[item] = 1;
          }
          t->append = array + 1;
          t->element = item;
          path[dst] = 0;
          t->alias[dst] = 255;
          continue;
        }
        if (op > ZX_GUARD_INDEX || ins->count != (op == ZX_GUARD_TRUTH   ? 4
                                                  : op == ZX_GUARD_INDEX ? 5
                                                                         : 6)) {
          return 0;
        }
        first = op < ZX_GUARD_TRUTH ? 4 : 3;
      } else {
        if (op > ZX_GUARD_GE || (!lua_mod && op == 4) || op == 5) {
          return 0;
        }
        first = 2;
      }
      for (unsigned i = 2; i < (guard ? ins->count : 4); ++i) {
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
        path[dst] = 0;
        t->alias[dst] = left;
        continue;
      }
      right = t->alias[a[first + 1]];
      if (right == 255 || !zx_trace_expect(t, right, ZX_NUMBER)) {
        return 0;
      }
      if (op == ZX_GUARD_INDEX) {
        reads_array = 1;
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
        if (lua_mod) {
          op = ZX_GUARD_FLOOR_MOD;
        } else if (!guard && op < ZX_GUARD_EQ) {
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
      path[dst] = 0;
      t->alias[dst] = result;
      t->type[result] = kind;
    }
  }
  if (!exit || (t->append && reads_array)) {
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

/* Join the two arms of a pure conditional at the loop backedge. Both must
   agree on incoming values, live numeric outputs and invariant lookups. The
   shared prefix ends at the branch itself. Only the selected arm may run,
   including all its bounds, overflow and division guards. */
static inline unsigned zx_trace_fork(const ZxScalarTrace *t, ZxScalarTrace *other,
                                     const ZxProgram *p, const ZxFunction *f,
                                     unsigned top, unsigned tail, unsigned reverse) {
  if (t->callee || t->append || !t->forks || t->forks > 8 ||
      !zx_trace_plan(other, p, f, top, tail, reverse ^ (1u << (t->forks - 1))) ||
      other->callee || other->append || other->carried != t->carried ||
      memcmp(other->carry, t->carry, t->carried) ||
      memcmp(other->type, t->type, f->registers) ||
      memcmp(other->read, t->read, f->registers) ||
      other->binding_count != t->binding_count ||
      memcmp(other->bindings, t->bindings, t->binding_count * sizeof *t->bindings)) {
    return ZX_TRACE_STEPS;
  }
  for (unsigned i = 0; i < f->registers; ++i) {
    if ((t->alias[i] == i) != (other->alias[i] == i)) {
      return ZX_TRACE_STEPS;
    }
  }
  for (unsigned i = 0; i < t->count && i < other->count; ++i) {
    const ZxTraceStep *a = &t->steps[i], *b = &other->steps[i];
    if (a->op != b->op) {
      if (a->left == b->left && ((a->op == ZX_TRACE_TRUE && b->op == ZX_TRACE_FALSE) ||
                                 (a->op == ZX_TRACE_FALSE && b->op == ZX_TRACE_TRUE))) {
        return i;
      }
      break;
    }
    if (a->left != b->left || a->right != b->right || a->bits != b->bits) {
      break;
    }
  }
  return ZX_TRACE_STEPS;
}
#endif
