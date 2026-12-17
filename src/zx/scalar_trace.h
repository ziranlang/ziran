#ifndef ZIRAN_ZX_SCALAR_TRACE_H
#define ZIRAN_ZX_SCALAR_TRACE_H

#include "opcodes.h"
#include "packed_leaf.h"
#include "runtime.h"
#include "trace_lua.h"
#include <string.h>

/* Describe one acyclic path from a loop header to its backedge. Copies alias
   their source; each calculation gets a fresh name. Only carried numeric values
   change between iterations. Unless all other writes are proven dead, an
   exit leaves the inputs of the last completed iteration in the frame.
   Replaying that iteration rebuilds every other
   register, including the callee and label needed by a failing guard. A single
   append is allowed only when the trace cannot read back its destination.
   The final append is left to the replay, even on overflow or early exit. */
enum {
  ZX_TRACE_REGS = 96,
  ZX_TRACE_STEPS = 96,
  /* A Lua continue can skip a long arm. Keep the same emitted step bound. */
  ZX_TRACE_LUA_SPAN = 256,
  ZX_TRACE_BATCH = 4096,
  ZX_TRACE_FIRST_LIST = ZX_TRACE_REGS + ZX_TRACE_STEPS,
  ZX_TRACE_LISTS = 8,
  ZX_TRACE_ITEMS = 8,
  ZX_TRACE_CALLEES = 4,
  ZX_TRACE_PARTS = 250,
  ZX_TRACE_SIZED = 251,
  ZX_TRACE_FLEX_ITEM = 252,
  ZX_TRACE_BOXED_KEY = 253,
  ZX_TRACE_INDEXABLE = 254
};

/* IDs above the scalar temporaries describe fresh lists. They have no runtime
   representation in a batch. Moves preserve the ID, constant in-bounds reads
   alias the original item, and any escaping use disqualifies the path. The
   ordinary last iteration recreates the list and its identity at each exit. */
typedef struct {
  unsigned char count, lua, items[ZX_TRACE_ITEMS];
} ZxTraceList;

enum {
  ZX_TRACE_KEY_AT = 45,
  ZX_TRACE_KEY_NEXT,
  ZX_TRACE_SPLIT = ZX_TRACE_PLAIN + 4,
  ZX_TRACE_WORD,
  ZX_TRACE_INT,
  ZX_TRACE_CONSTANT,
  ZX_TRACE_TRUE,
  ZX_TRACE_FALSE,
  ZX_TRACE_NEXT,
  ZX_TRACE_JS_ITEM,
  ZX_TRACE_INDEX_LENGTH,
  ZX_TRACE_NOT,
  ZX_TRACE_ROW,
  ZX_TRACE_ROW_GET
};

typedef struct {
  unsigned char op, left, right;
  uint64_t bits;
} ZxTraceStep;

typedef struct {
  unsigned object, key, kind;
  uint64_t bits;
} ZxTraceField;

typedef struct {
  unsigned id, module, slot;
  uint64_t captures;
} ZxTraceCallee;

typedef struct {
  unsigned object, marker, name, receiver, prepend, id;
  uint64_t captures;
} ZxTraceMethod;

typedef struct {
  unsigned object, name, write, same;
} ZxTraceMapMethod;

typedef struct {
  unsigned object, module, slot, write;
} ZxTraceMapping;

typedef struct {
  ZxTraceStep steps[ZX_TRACE_STEPS];
  unsigned char type[ZX_TRACE_FIRST_LIST + ZX_TRACE_LISTS];
  unsigned char alias[ZX_TRACE_REGS], read[ZX_TRACE_REGS], carry[ZX_TRACE_REGS];
  ZxTraceBinding bindings[ZX_TRACE_BINDINGS];
  unsigned count, invariant, carried, forks, binding_count;
  ZxTraceField fields[ZX_TRACE_EXTRA];
  unsigned field_count, globals;
  unsigned slots, cells, next, iterator, missing, length_name;
  unsigned method_count;
  ZxTraceMethod methods[ZX_TRACE_CALLEES];
  unsigned map_method_count;
  ZxTraceMapMethod map_methods[ZX_TRACE_CALLEES];
  unsigned callee_count;
  ZxTraceCallee callees[ZX_TRACE_CALLEES];
  unsigned mapping_count;
  ZxTraceMapping mappings[2];
  unsigned store, key;      /* one plus the container register, numeric index */
  unsigned append, element; /* one plus the array register, 255 skips this append */
  unsigned reads_array, commit, split, unrolled, sampled;
  unsigned byte_source; /* one plus the register eligible for a borrowed byte view */
  unsigned row;
  ZxTraceProjection projection;
} ZxScalarTrace;

/* A batch borrows one rooted, invariant JS view. Admit only numeric steps
   and reads from that same register. A second arm, a mutable binding, a
   callback or a write must never inherit the borrow. Cache the register ID
   only. Every entry checks the current view, offset and attached storage. */
static inline unsigned zx_trace_byte_source(const ZxScalarTrace *t, unsigned fork) {
  if (!t->reads_array || fork != ZX_TRACE_STEPS || t->store || t->append ||
      t->iterator || t->binding_count || t->method_count || t->map_method_count ||
      t->callee_count || t->field_count || t->length_name || t->row || t->split) {
    return 0;
  }
  unsigned source = 0;
  for (unsigned i = 0; i < t->count; ++i) {
    const ZxTraceStep *s = t->steps + i;
    unsigned op = s->op;
    if (op == ZX_TRACE_JS_ITEM) {
      if ((source && source != s->left + 1u) || t->type[s->left] != ZX_ARRAY ||
          t->alias[s->left] != s->left) {
        return 0;
      }
      source = s->left + 1u;
    } else if (op > ZX_GUARD_TRUTH && op != ZX_TRACE_CONSTANT && op != ZX_TRACE_TRUE &&
               op != ZX_TRACE_FALSE && op != ZX_TRACE_NOT && op != ZX_TRACE_REMAINDER &&
               !(op >= ZX_TRACE_PLAIN && op < ZX_TRACE_PLAIN + 4)) {
      return 0;
    }
  }
  return source;
}

static inline int zx_trace_expect(ZxScalarTrace *t, unsigned id, unsigned type) {
  /* A pull can serve as a text or numeric key until a consumer requires
     arithmetic. Once specialized, every use must agree on the representation. */
  if (t->type[id] == ZX_TRACE_FLEX_ITEM && type == ZX_NUMBER) {
    t->type[id] = ZX_NUMBER;
  }
  /* A Python length is valid for plain text, arrays and collections.
     An additional subscript must independently prove indexability. */
  if (id < ZX_TRACE_REGS) {
    if (type == ZX_TRACE_SIZED &&
        (t->type[id] == ZX_ARRAY || t->type[id] == ZX_STRING ||
         t->type[id] == ZX_TRACE_INDEXABLE)) {
      return 1;
    }
    if (t->type[id] == ZX_TRACE_SIZED &&
        (type == ZX_ARRAY || type == ZX_STRING || type == ZX_TRACE_INDEXABLE)) {
      t->type[id] = type;
    }
  }
  /* An independent JS array guard narrows a generic index. */
  if (id < ZX_TRACE_REGS && t->type[id] == ZX_ARRAY && type == ZX_TRACE_INDEXABLE) {
    return 1;
  }
  if (id < ZX_TRACE_REGS &&
      (!t->type[id] || (t->type[id] == ZX_TRACE_INDEXABLE && type == ZX_ARRAY))) {
    t->type[id] = type;
  }
  return t->type[id] == type;
}

static inline int zx_trace_boxed_key(const ZxScalarTrace *t, unsigned id) {
  if (id < ZX_TRACE_REGS || id >= ZX_TRACE_REGS + t->count) {
    return 0;
  }
  unsigned op = t->steps[id - ZX_TRACE_REGS].op;
  return op == ZX_TRACE_KEY_AT || op == ZX_TRACE_KEY_NEXT || op == ZX_TRACE_WORD;
}

static inline int zx_trace_plan_key(ZxScalarTrace *t, unsigned id) {
  if (id == 255 || id >= ZX_TRACE_FIRST_LIST) {
    return 0;
  }
  if (id < ZX_TRACE_REGS) {
    t->read[id] = 1;
  }
  if (t->type[id] == ZX_TRACE_FLEX_ITEM) {
    ZxTraceStep *s = t->steps + (id - ZX_TRACE_REGS);
    s->op = s->op == ZX_TRACE_NEXT ? ZX_TRACE_KEY_NEXT : ZX_TRACE_KEY_AT;
    t->type[id] = ZX_TRACE_BOXED_KEY;
  }
  return t->type[id] == ZX_TRACE_BOXED_KEY || zx_trace_expect(t, id, ZX_NUMBER);
}

static inline int zx_trace_leaf_steps(ZxScalarTrace *t, const ZxPackedLeaf *leaf,
                                      unsigned char *map, const unsigned *fields,
                                      unsigned output) {
  if (t->count + leaf->count > ZX_TRACE_STEPS) {
    return 0;
  }
  for (unsigned i = 0; i < leaf->count; ++i) {
    const ZxPackStep *s = leaf->steps + i;
    unsigned dst = ZX_TRACE_REGS + t->count;
    map[ZX_PACK_INPUTS + i] = dst;
    /* Constants have no operands. Mapping their padding through argument
       zero would create a forward reference after hoisting the constant
       above a computed argument. */
    t->steps[t->count++] =
        s->op == ZX_PACK_CONST
            ? (ZxTraceStep){ZX_TRACE_CONSTANT, 0, 0, s->bits}
            : (ZxTraceStep){s->op, map[s->left], map[s->right], s->bits};
    t->type[dst] = zx_guard_comparison(s->op) ? ZX_BOOLEAN : ZX_NUMBER;
  }
  for (unsigned i = 0; i < leaf->fields; ++i) {
    if (leaf->writes[i]) {
      t->alias[fields[i]] = map[leaf->writes[i] - 1];
    }
  }
  t->alias[output] = leaf->type == ZX_NULL ? 255 : map[leaf->result];
  return 1;
}

static inline int zx_trace_arithmetic(ZxScalarTrace *t, const ZxPackedLeaf *leaf,
                                      const ZxInstruction *call, unsigned regs,
                                      unsigned first, const unsigned *fields) {
  unsigned char map[ZX_PACK_INPUTS + ZX_PACK_STEPS] = {0};
  for (unsigned i = 0; i < leaf->fields; ++i) {
    map[ZX_PACK_ARGS + i] = t->alias[fields[i]];
  }
  for (unsigned i = first; i < leaf->arity; ++i) {
    unsigned reg = call->args[(first ? 4 : 2) + i];
    if (reg >= regs || t->alias[reg] == 255 ||
        !zx_trace_expect(t, t->alias[reg], ZX_NUMBER)) {
      return 0;
    }
    map[i] = t->alias[reg];
    if (map[i] < ZX_TRACE_REGS) {
      t->read[map[i]] = 1;
    }
  }
  return zx_trace_leaf_steps(t, leaf, map, fields, call->args[0]);
}

/* Follow the frontend's function wrapper back to its closure. This only
   predicts a target. No assignment is assumed to dominate a call, and the
   generated loop must check the current global and captures at entry. */
static inline unsigned zx_trace_wrapped(const ZxFunction *f, unsigned end,
                                        unsigned value) {
  if (end < 6) {
    return UINT32_MAX;
  }
  const ZxInstruction *op = f->code + end - 6;
  if (op[0].op != ZX_OP_CLOSURE || op[1].op != ZX_OP_BUILTIN ||
      op[1].args[1] != ZX_BUILTIN_FUNCTION_WRAP || op[2].op != ZX_OP_NUMBER ||
      op[3].op != ZX_OP_NUMBER || op[4].op != ZX_OP_NUMBER || op[5].op != ZX_OP_CALL ||
      op[5].count != 6 || op[5].args[0] != value || op[5].args[1] != op[1].args[0] ||
      op[5].args[2] != op[0].args[0]) {
    return UINT32_MAX;
  }
  return op[0].args[1];
}

/* A module-level definition may call a factory to capture defaults. Follow
   that call through its returned wrapper, even if the module has other
   functions with the same signature. Limit work per ambiguous call site. */
static inline unsigned zx_trace_assignment(const ZxProgram *p, unsigned module,
                                           unsigned slot, int bound) {
  unsigned budget = 65536;
  for (unsigned i = 0; i < p->function_count; ++i) {
    const ZxFunction *f = p->functions + i;
    if (f->module != module) {
      continue;
    }
    for (unsigned j = 0; j < f->length; ++j) {
      if (!budget--) {
        return UINT32_MAX;
      }
      const ZxInstruction *store = f->code + j;
      if (bound) {
        /* A class initializer assigns a wrapper to a literal property. A
           nearby key is enough to predict the body. The receiver and the
           actual property must still match at every batch entry. */
        if (store->op != ZX_OP_SET) {
          continue;
        }
        unsigned k = j;
        while (k && j - k < 24) {
          const ZxInstruction *key = f->code + --k;
          if (key->op == ZX_OP_STRING && key->args[0] == store->args[1]) {
            break;
          }
        }
        if (f->code[k].op != ZX_OP_STRING || f->code[k].args[0] != store->args[1] ||
            f->code[k].args[1] != slot) {
          continue;
        }
      } else if (store->op != ZX_OP_GLOBAL_SET || store->args[0] != module ||
                 store->args[1] != slot) {
        continue;
      }
      unsigned value = store->args[2];
      unsigned id = zx_trace_wrapped(f, j, value);
      if (id < p->function_count) {
        return id;
      }
      if (j < 8 || store[-1].op != ZX_OP_CALL || store[-1].count != 3 ||
          store[-1].args[0] != value || store[-2].op != ZX_OP_ARRAY ||
          store[-2].args[0] != store[-1].args[2]) {
        continue;
      }
      unsigned factory = zx_trace_wrapped(f, j - 2, store[-1].args[1]);
      if (factory >= p->function_count) {
        continue;
      }
      const ZxFunction *body = p->functions + factory;
      if (body->length && body->code[body->length - 1].op == ZX_OP_RETURN) {
        id = zx_trace_wrapped(body, body->length - 1,
                              body->code[body->length - 1].args[0]);
        if (id < p->function_count) {
          return id;
        }
      }
    }
  }
  return UINT32_MAX;
}

/* Direct execution can inspect the current binding. AOT uses a unique body
   or resolves the slot assignment when several bodies match. Both tiers
   guard the actual wrapper and its captures on every batch. */
static inline unsigned zx_trace_target(const ZxProgram *p, const ZxValue *fn,
                                       unsigned module, unsigned slot, unsigned arity,
                                       int bound, ZxPackedLeaf *leaf) {
  unsigned id = UINT32_MAX;
  if (fn) {
    if (fn->type != ZX_FUNCTION || fn->heap->builtin != ZX_HEAP_NATIVE ||
        fn->heap->length != 4 || fn->heap->items[0].type != ZX_FUNCTION ||
        fn->heap->items[0].heap->builtin != ZX_HEAP_CLOSURE) {
      return UINT32_MAX;
    }
    id = fn->heap->items[0].heap->function;
  } else if (p->function_count <= 2048) {
    for (unsigned i = 0; i < p->function_count; ++i) {
      const ZxFunction *f = p->functions + i;
      if (f->module == module && zx_analyze_pack(p, f, leaf) &&
          !!leaf->receiver == bound && !leaf->conditional && leaf->arity == arity) {
        if (id != UINT32_MAX) {
          id = zx_trace_assignment(p, module, slot, bound);
          break;
        }
        id = i;
      }
    }
  }
  if (id >= p->function_count || (!fn && p->functions[id].module != module) ||
      !zx_analyze_pack(p, p->functions + id, leaf) || !!leaf->receiver != bound ||
      leaf->conditional || leaf->arity != arity) {
    return UINT32_MAX;
  }
  return id;
}

static inline int zx_trace_inline(ZxScalarTrace *t, const ZxProgram *p,
                                  const uint32_t *global, const ZxInstruction *call,
                                  unsigned regs) {
  unsigned module = global[1], slot = global[2];
  if (call->count < 3 || call->count > 2 + ZX_PACK_ARGS) {
    return 0;
  }
  const ZxValue *globals = p->modules[module].globals;
  const ZxValue *fn = globals && globals[slot].type != ZX_VOID ? globals + slot : NULL;
  ZxPackedLeaf leaf;
  /* The batch cannot change a global or call user code. Repeated uses of
     a slot share its entry check, including calls nested in arguments. */
  unsigned i = 0;
  while (i < t->callee_count &&
         (t->callees[i].module != module || t->callees[i].slot != slot)) {
    ++i;
  }
  if (i == t->callee_count) {
    if (i == ZX_TRACE_CALLEES) {
      return 0;
    }
    unsigned id = zx_trace_target(p, fn, module, slot, call->count - 2, 0, &leaf);
    if (id == UINT32_MAX) {
      return 0;
    }
    t->callees[t->callee_count++] = (ZxTraceCallee){id, module, slot, leaf.captures};
  } else if (!zx_analyze_pack(p, p->functions + t->callees[i].id, &leaf) ||
             leaf.arity != call->count - 2) {
    return 0;
  }
  return t->count + leaf.count <= ZX_TRACE_STEPS &&
         zx_trace_arithmetic(t, &leaf, call, regs, 0, NULL);
}

/* Integer left shifts can temporarily need more than 53 bits even when
   the consumer discards the high bits. Reassociate only a private result
   with known counts. The surviving operations still guard x as an integer
   and reject any final result outside the exact numeric range. */
static inline void zx_trace_fold_shifts(ZxScalarTrace *t, unsigned *uses) {
  for (unsigned i = 0; i < t->count; ++i) {
    ZxTraceStep *s = t->steps + i;
    if ((s->op != ZX_GUARD_RIGHT_SHIFT && s->op != ZX_GUARD_BIT_AND) ||
        s->left < ZX_TRACE_REGS || s->right < ZX_TRACE_REGS || uses[s->left] != 1) {
      continue;
    }
    ZxTraceStep *shift = t->steps + (s->left - ZX_TRACE_REGS);
    ZxTraceStep *rhs = t->steps + (s->right - ZX_TRACE_REGS);
    if (shift->op != ZX_GUARD_LEFT_SHIFT || shift->right < ZX_TRACE_REGS ||
        rhs->op != ZX_TRACE_CONSTANT) {
      continue;
    }
    ZxTraceStep *amount = t->steps + (shift->right - ZX_TRACE_REGS);
    if (amount->op != ZX_TRACE_CONSTANT) {
      continue;
    }
    double a = zx_scalar_constant(amount->bits), b = zx_scalar_constant(rhs->bits);
    if (!(a >= 0 && a <= 52 && a == trunc(a) && b >= 0 && b <= 9007199254740991.0 &&
          b == trunc(b))) {
      continue;
    }
    if (s->op == ZX_GUARD_RIGHT_SHIFT && b <= 52) {
      /* (x << a) >> b is one signed shift, including for negative x. */
      --uses[shift->right];
      --uses[s->right];
      s->op = a > b ? ZX_GUARD_LEFT_SHIFT : ZX_GUARD_RIGHT_SHIFT;
      s->right = s->left;
      s->left = shift->left;
      *shift = (ZxTraceStep){.op = ZX_TRACE_CONSTANT};
      double distance = fabs(a - b);
      memcpy(&shift->bits, &distance, sizeof distance);
    } else if (s->op == ZX_GUARD_BIT_AND && uses[shift->right] == 1 &&
               uses[s->right] == 1) {
      /* (x << a) & mask becomes (x & (mask >> a)) << a. */
      double mask = (double)((uint64_t)b >> (unsigned)a);
      shift->op = ZX_GUARD_BIT_AND;
      s->op = ZX_GUARD_LEFT_SHIFT;
      rhs->bits = amount->bits;
      memcpy(&amount->bits, &mask, sizeof mask);
    }
  }
}

/* Fuse a private split with constant field reads and integer conversion.
   Account for every use before discarding any operation, including unused
   field reads that could raise. A miss replays the original iteration. */
static inline void zx_trace_project(ZxScalarTrace *t, unsigned *used) {
  if (t->append || t->unrolled || !t->iterator) {
    return;
  }
  unsigned pull = 0, split = 0, number = 0, reads = 0, fields = 0;
  ZxTraceProjection p = {0};
  for (unsigned i = 0; i < t->count; ++i) {
    ZxTraceStep s = t->steps[i];
    unsigned id = ZX_TRACE_REGS + i;
    switch (s.op) {
    case ZX_TRACE_KEY_NEXT:
      if (pull || used[id] != 1) {
        return;
      }
      pull = id;
      break;
    case ZX_TRACE_SPLIT:
      if (!pull || s.left != pull || split) {
        return;
      }
      split = id;
      p.change = (int)s.bits;
      break;
    case ZX_TRACE_WORD: {
      if (!split || s.left != split || s.right < ZX_TRACE_REGS ||
          t->steps[s.right - ZX_TRACE_REGS].op != ZX_TRACE_CONSTANT) {
        return;
      }
      double column = zx_scalar_constant(t->steps[s.right - ZX_TRACE_REGS].bits);
      if (!(column >= -ZX_TRACE_COLUMNS && column < ZX_TRACE_COLUMNS &&
            column == (int)column)) {
        return;
      }
      ++fields;
      if (t->store && t->key == id) {
        p.key = (int)column;
      } else {
        if (number || used[id] != 1) {
          return;
        }
        number = id;
        p.number = (int)column;
      }
      break;
    }
    case ZX_TRACE_INT:
      if (!number || s.left != number) {
        return;
      }
      ++reads;
      break;
    case ZX_GUARD_INDEX:
    case ZX_GUARD_MAP_GET:
    case ZX_GUARD_MAP_GET_DEFAULT:
      if (!t->store || s.left + 1u != t->store || s.right != t->key) {
        return;
      }
      break;
    case ZX_TRACE_KEY_AT:
    case ZX_TRACE_INDEX_LENGTH:
    case ZX_TRACE_NEXT:
      return;
    }
  }
  if (reads != 1 || fields != 1 + !!t->store || used[split] != fields) {
    return;
  }
  /* The projection now owns the field indices. Remove constants that
     have no other consumers, without changing a shared literal. */
  for (unsigned i = 0; i < t->count; ++i) {
    if (t->steps[i].op == ZX_TRACE_WORD) {
      --used[t->steps[i].right];
    }
  }
  t->projection = p;
  t->row = pull;
}

/* Folding an index or a type check may leave a literal with no consumers.
   Apart from operations guarded by a fused pull, drop only constants.
   Even an unused calculation can raise an exception. */
static inline void zx_trace_prune_literals(ZxScalarTrace *t) {
  unsigned used[ZX_TRACE_FIRST_LIST] = {0};
  unsigned char map[ZX_TRACE_FIRST_LIST];
  for (unsigned i = 0; i < ZX_TRACE_REGS; ++i) {
    map[i] = i;
  }
  for (unsigned i = 0; i < t->count; ++i) {
    ++used[t->steps[i].left];
    ++used[t->steps[i].right];
  }
  for (unsigned i = 0; i < t->carried; ++i) {
    ++used[t->alias[t->carry[i]]];
  }
  ++used[t->element];
  ++used[t->key];
  if (!t->forks) {
    zx_trace_fold_shifts(t, used);
    if (t->split) {
      zx_trace_project(t, used);
    }
  }
  unsigned count = 0;
  for (unsigned i = 0; i < t->count; ++i) {
    unsigned id = ZX_TRACE_REGS + i;
    ZxTraceStep step = t->steps[i];
    if (t->row) {
      if (id == t->row) {
        step = (ZxTraceStep){.op = ZX_TRACE_ROW};
      } else if (step.op == ZX_TRACE_SPLIT || step.op == ZX_TRACE_WORD ||
                 step.op == ZX_TRACE_INT) {
        map[id] = map[t->row];
        continue;
      } else if (step.op == ZX_GUARD_INDEX || step.op == ZX_GUARD_MAP_GET ||
                 step.op == ZX_GUARD_MAP_GET_DEFAULT) {
        step = (ZxTraceStep){.op = ZX_TRACE_ROW_GET};
      }
    }
    if (step.op == ZX_TRACE_CONSTANT && !used[id]) {
      continue;
    }
    map[id] = ZX_TRACE_REGS + count;
    step.left = map[step.left];
    step.right = map[step.right];
    t->steps[count++] = step;
  }
  t->count = count;
  for (unsigned i = 0; i < t->carried; ++i) {
    unsigned reg = t->carry[i];
    t->alias[reg] = map[t->alias[reg]];
  }
  t->element = map[t->element];
  t->key = map[t->key];
}

/* Move a dependency-closed set of pure operations before the first iteration.
   A failed guard there resumes at the original loop inputs. Never move a read
   across a possible aliasing write or speculate through a two-arm branch.
   Step IDs are in definition order, so one forward pass proves invariance. */
static inline void zx_trace_hoist(ZxScalarTrace *t) {
  unsigned char stable[ZX_TRACE_FIRST_LIST] = {0}, map[ZX_TRACE_FIRST_LIST];
  for (unsigned i = 0; i < ZX_TRACE_REGS; ++i) {
    stable[i] = 1;
    map[i] = i;
  }
  for (unsigned i = 0; i < t->carried; ++i) {
    stable[t->carry[i]] = 0;
  }
  int readonly = !t->store && !t->append && !t->field_count;
  unsigned n = 0;
  for (unsigned i = 0; i < t->count; ++i) {
    const ZxTraceStep *s = &t->steps[i];
    unsigned op = s->op;
    if (op == ZX_TRACE_TRUE || op == ZX_TRACE_FALSE) {
      /* An invariant branch (for example a range's stride sign) is a
         one-time entry check. A changing fork must keep each arm local.
         An exit check has no second arm inside the batch. */
      if (stable[s->left]) {
        stable[ZX_TRACE_REGS + i] = 1;
        ++n;
      } else if (s->bits) {
        break;
      }
      continue;
    }
    int pure = op <= ZX_GUARD_TRUTH || zx_guard_bits(op) || zx_guard_unary(op) ||
               op == ZX_TRACE_REMAINDER ||
               (op >= ZX_TRACE_PLAIN && op < ZX_TRACE_PLAIN + 4) ||
               op == ZX_TRACE_FLOOR || op == ZX_TRACE_XOR || op == ZX_TRACE_NOT;
    int load = readonly && (op == ZX_TRACE_LEN || op == ZX_TRACE_ITEM ||
                            op == ZX_TRACE_JS_ITEM || op == ZX_TRACE_INDEX_LENGTH ||
                            op == ZX_GUARD_INDEX || op == ZX_TRACE_KEY_AT ||
                            op == ZX_GUARD_MAP_GET || op == ZX_GUARD_MAP_GET_DEFAULT);
    if (op == ZX_TRACE_CONSTANT || ((pure || load) && stable[s->left] &&
                                    (op == ZX_TRACE_LEN || op == ZX_TRACE_NOT ||
                                     op == ZX_TRACE_FLOOR || stable[s->right]))) {
      stable[ZX_TRACE_REGS + i] = 1;
      ++n;
    }
  }
  if (!n) {
    return;
  }
  ZxTraceStep ordered[ZX_TRACE_STEPS];
  unsigned before = 0, body = n;
  for (unsigned i = 0; i < t->count; ++i) {
    unsigned id = ZX_TRACE_REGS + i;
    unsigned dest = stable[id] ? before++ : body++;
    ZxTraceStep s = t->steps[i];
    s.left = map[s.left];
    s.right = map[s.right];
    ordered[dest] = s;
    map[id] = ZX_TRACE_REGS + dest;
  }
  memcpy(t->steps, ordered, t->count * sizeof *ordered);
  t->invariant = n;
  for (unsigned i = 0; i < t->carried; ++i) {
    unsigned reg = t->carry[i];
    t->alias[reg] = map[t->alias[reg]];
  }
  t->element = map[t->element];
  t->key = map[t->key];
}

static inline int zx_trace_plan_length(ZxScalarTrace *t, const ZxTraceList *lists,
                                       ZxTraceStep *step, unsigned *left, unsigned *op,
                                       int lua) {
  unsigned id = *left;
  if (id >= ZX_TRACE_FIRST_LIST && id != 255) {
    const ZxTraceList *list = lists + id - ZX_TRACE_FIRST_LIST;
    if (list->lua != lua) {
      return 0;
    }
    double n = list->count;
    memcpy(&step->bits, &n, sizeof n);
    *op = ZX_TRACE_CONSTANT;
    *left = 0;
    return 1;
  }
  if (id >= ZX_TRACE_REGS || !zx_trace_expect(t, id, lua ? ZX_TABLE : ZX_TRACE_SIZED)) {
    return 0;
  }
  t->read[id] = 1;
  *op = ZX_TRACE_LEN;
  return 1;
}

/* Treat each invariant object and literal key pair as another scalar slot.
   The value flows through reads, writes, aliases and backedge copies exactly
   like a local. It is published only at a verified restart point. */
static inline unsigned zx_trace_field_slot(ZxScalarTrace *t, unsigned regs,
                                           unsigned obj, unsigned key, unsigned kind,
                                           uint64_t bits) {
  if (obj >= regs || t->globals || t->cells || t->store || t->append) {
    return UINT32_MAX;
  }
  unsigned i = 0;
  while (i < t->field_count &&
         (t->fields[i].object != obj || t->fields[i].key != key ||
          t->fields[i].kind != kind || t->fields[i].bits != bits)) {
    ++i;
  }
  unsigned slot = regs + i;
  if (i == t->field_count) {
    if (i == ZX_TRACE_EXTRA || slot >= ZX_TRACE_REGS) {
      return UINT32_MAX;
    }
    t->fields[i] = (ZxTraceField){obj, key, kind, bits};
    t->field_count++;
    t->slots++;
    t->read[obj] = t->read[slot] = 1;
    t->alias[slot] = slot;
    /* Infer the type of an invariant Lua field from its consumers. A
       subscript needs the table itself, while arithmetic needs a number. */
    t->type[slot] = kind == ZX_FIELD_LUA ? 0 : ZX_NUMBER;
  }
  return slot;
}

static inline int zx_trace_transfer(ZxScalarTrace *t, unsigned slot, unsigned reg,
                                    int store) {
  if (store) {
    unsigned value = t->alias[reg];
    if (value >= ZX_TRACE_FIRST_LIST || !zx_trace_expect(t, value, ZX_NUMBER)) {
      return 0;
    }
    if (value < ZX_TRACE_REGS) {
      t->read[value] = 1;
    }
    t->alias[slot] = value;
  } else {
    t->alias[reg] = t->alias[slot];
  }
  return 1;
}

static inline int zx_trace_plan_field(ZxScalarTrace *t, unsigned regs, unsigned obj,
                                      unsigned key, unsigned kind, int store,
                                      unsigned reg, uint64_t bits) {
  unsigned slot = zx_trace_field_slot(t, regs, obj, key, kind, bits);
  if (slot == UINT32_MAX || (store && !zx_trace_expect(t, slot, ZX_NUMBER))) {
    return 0;
  }
  return zx_trace_transfer(t, slot, reg, store);
}

/* Module slots written by a numeric loop are scalar variables. Discover
   all of them before following either arm so a load preceding its store
   sees the loop-carried value. The prefix has identical IDs on both arms.
   Other global loads still identify possible callees. */
static inline unsigned zx_trace_global(const ZxScalarTrace *t, unsigned module,
                                       unsigned slot) {
  for (unsigned i = 0; i < t->globals; ++i) {
    if (t->fields[i].object == module && t->fields[i].key == slot) {
      return i;
    }
  }
  return t->globals;
}

static inline int zx_trace_globals(ZxScalarTrace *t, const ZxProgram *p,
                                   const ZxFunction *f, unsigned top, unsigned tail) {
  for (unsigned pc = top; pc < tail; ++pc) {
    const ZxInstruction *ins = &f->code[pc];
    if (ins->op != ZX_OP_GLOBAL_SET) {
      continue;
    }
    const uint32_t *a = ins->args;
    if (ins->count != 3 || a[0] >= p->module_count || a[1] >= p->modules[a[0]].slots ||
        a[2] >= f->registers) {
      return 0;
    }
    if (zx_trace_global(t, a[0], a[1]) == t->globals) {
      if (t->globals == ZX_TRACE_EXTRA || t->slots == ZX_TRACE_REGS) {
        return 0;
      }
      t->fields[t->globals++] = (ZxTraceField){.object = a[0], .key = a[1]};
      ++t->slots;
    }
  }
  t->field_count = t->globals;
  return 1;
}

/* A candidate is only a code generation choice. The actual wrapper, body,
   receiver cell, field and prepend operation are verified at batch entry.
   A detached method bound to another instance must not update this one. */
/* Predict a private dispatch closure from its actual live value. Entry
   authenticates the native entry and its private adapter captures again. */
static inline int zx_trace_mapping(ZxScalarTrace *t, const ZxProgram *p,
                                   const uint32_t *global, unsigned object,
                                   unsigned write) {
  unsigned module = global[1], slot = global[2];
  const ZxValue *globals = p->modules[module].globals;
  if (!globals || object >= t->slots || t->mapping_count == 2) {
    return 0;
  }
  ZxValue fn = globals[slot];
  if (fn.type != ZX_FUNCTION || fn.heap->builtin != ZX_HEAP_NATIVE ||
      fn.heap->length != 2 || fn.heap->items[0].type != ZX_FUNCTION ||
      fn.heap->items[1].type != ZX_BOOLEAN || !!fn.heap->items[1].number != !!write ||
      !zx_trace_expect(t, object, ZX_TRACE_INDEXABLE)) {
    return 0;
  }
  t->mappings[t->mapping_count++] = (ZxTraceMapping){object, module, slot, write};
  t->read[object] = 1;
  return 1;
}

static inline int zx_trace_member(ZxScalarTrace *t, const ZxProgram *p,
                                  const ZxInstruction *call, unsigned module,
                                  unsigned regs, const ZxValue *live, unsigned name,
                                  unsigned marker) {
  unsigned arity = call->count - 5;
  unsigned object = t->alias[call->args[3]];
  if (object >= regs || arity > ZX_PACK_ARGS) {
    return 0;
  }
  const ZxValue *fn = live ? zx_plain_field(live[object], p->strings[name]) : NULL;
  if (live && !fn) {
    return 0;
  }
  ZxPackedLeaf leaf;
  unsigned id = zx_trace_target(p, fn, module, name, arity, 1, &leaf);
  if (id == UINT32_MAX || t->count + leaf.count > ZX_TRACE_STEPS) {
    return 0;
  }
  unsigned fields[ZX_PACK_FIELDS];
  for (unsigned i = 0; i < leaf.fields; ++i) {
    fields[i] = zx_trace_field_slot(t, regs, object, leaf.keys[i], ZX_FIELD_OBJECT, 0);
    if (fields[i] == UINT32_MAX) {
      return 0;
    }
  }
  if (!zx_trace_arithmetic(t, &leaf, call, regs, 1, fields)) {
    return 0;
  }
  for (unsigned i = 0; i < t->method_count; ++i) {
    if (t->methods[i].object == object && t->methods[i].name == name &&
        t->methods[i].marker == marker) {
      return t->methods[i].id == id;
    }
  }
  if (t->method_count == ZX_TRACE_CALLEES) {
    return 0;
  }
  t->methods[t->method_count++] = (ZxTraceMethod){
      object, marker, name, leaf.receiver - 1, leaf.prepend, id, leaf.captures};
  return 1;
}

/* A live callable predicts a pure ordinary body. No name, assignment order or
   signature coincidence authorizes it: the exact wrapper and calling mode are
   checked again before any scalar work. UINT32_MAX distinguishes these guards
   from packed receiver bindings; a second sentinel denotes a direct callable. */
static inline unsigned zx_trace_call_method(ZxScalarTrace *t, const ZxProgram *p,
                                            const ZxValue *live, unsigned regs,
                                            unsigned object, unsigned name) {
  if (!live || object >= regs) {
    return 0;
  }
  const ZxValue *fn = name == UINT32_MAX
                          ? live + object
                          : zx_plain_field(live[object], p->strings[name]);
  if (!fn || fn->type != ZX_FUNCTION || fn->heap->builtin != ZX_HEAP_NATIVE ||
      fn->heap->length != 4 || fn->heap->items[0].type != ZX_FUNCTION ||
      fn->heap->items[0].heap->builtin != ZX_HEAP_CLOSURE) {
    return 0;
  }
  /* A callable property need not consume `this`. Direct calls still require
     the receiver-free ABI, so detached receiver methods cannot qualify. */
  unsigned receiver = name != UINT32_MAX && fn->heap->items[1].type == ZX_NUMBER &&
                      fn->heap->items[1].number == 1;
  unsigned id = fn->heap->items[0].heap->function;
  ZxPackedLeaf leaf;
  if (id >= p->function_count ||
      !zx_analyze_call(p, p->functions + id, receiver, &leaf)) {
    return 0;
  }
  for (unsigned i = 0; i < t->method_count; ++i) {
    const ZxTraceMethod *method = t->methods + i;
    if (method->marker == UINT32_MAX && method->object == object &&
        method->name == name) {
      return method->id == id ? i + 1 : 0;
    }
  }
  if (t->method_count == ZX_TRACE_CALLEES) {
    return 0;
  }
  unsigned index = t->method_count++;
  t->methods[index] =
      (ZxTraceMethod){object, UINT32_MAX, name, receiver, leaf.arity, id, 0};
  t->read[object] = 1;
  return index + 1;
}

static inline int zx_trace_call_steps(ZxScalarTrace *t, const ZxProgram *p,
                                      unsigned regs, unsigned method,
                                      const unsigned char *inputs, unsigned count,
                                      unsigned output) {
  const ZxTraceMethod *m = t->methods + method - 1;
  ZxPackedLeaf leaf;
  if (!zx_analyze_call(p, p->functions + m->id, m->receiver, &leaf) ||
      count != leaf.arity - m->receiver) {
    return 0;
  }
  unsigned char map[ZX_PACK_INPUTS + ZX_PACK_STEPS] = {0};
  for (unsigned i = 0; i < count; ++i) {
    unsigned id = inputs[i];
    if (id == 255 || id >= ZX_TRACE_FIRST_LIST || !zx_trace_expect(t, id, ZX_NUMBER)) {
      return 0;
    }
    map[i + m->receiver] = id;
    if (id < ZX_TRACE_REGS) {
      t->read[id] = 1;
    }
  }
  unsigned fields[ZX_PACK_FIELDS];
  for (unsigned i = 0; i < leaf.fields; ++i) {
    fields[i] =
        zx_trace_field_slot(t, regs, m->object, leaf.keys[i], ZX_FIELD_OBJECT, 0);
    if (fields[i] == UINT32_MAX) {
      return 0;
    }
    map[ZX_PACK_ARGS + i] = t->alias[fields[i]];
  }
  return zx_trace_leaf_steps(t, &leaf, map, fields, output);
}

static inline int zx_trace_method_name(ZxValue name, const char *word) {
  if (name.type != ZX_STRING || name.heap->length != 5) {
    return 0;
  }
  for (unsigned i = 0; i < 5; ++i) {
    if (name.heap->text[i] != (unsigned char)word[i]) {
      return 0;
    }
  }
  return 1;
}

/* Follow a small inner loop only when its condition can be evaluated
   without calling user code. A live bound is a prediction. Every decision
   on it, including the last false comparison, remains a guard in the plan. */
static inline int zx_trace_sample(const ZxScalarTrace *t, unsigned id,
                                  const ZxValue *live, unsigned regs, double *out) {
  if (id < ZX_TRACE_REGS) {
    if (!live || id >= regs || live[id].type != ZX_NUMBER) {
      return 0;
    }
    *out = live[id].number;
    return 1;
  }
  if (id >= ZX_TRACE_REGS + t->count ||
      t->steps[id - ZX_TRACE_REGS].op != ZX_TRACE_CONSTANT) {
    return 0;
  }
  *out = zx_scalar_constant(t->steps[id - ZX_TRACE_REGS].bits);
  return 1;
}

/* Every read must follow the entry test i < end, use that same i and
   advance it by exactly one on the backedge. Other carried values may
   change freely, but the upper bound must stay invariant. */
static inline int zx_trace_byte_range(const ZxScalarTrace *t) {
  unsigned k = t->invariant;
  if (!t->byte_source || t->unrolled || k + 2 >= t->count) {
    return 0;
  }
  const ZxTraceStep *test = t->steps + k;
  unsigned index = test->left, end = test->right;
  if (test->op != ZX_GUARD_LT || test[1].op != ZX_TRACE_TRUE ||
      test[1].left != ZX_TRACE_REGS + k || index >= ZX_TRACE_REGS ||
      end >= ZX_TRACE_REGS || t->type[index] != ZX_NUMBER ||
      t->type[end] != ZX_NUMBER || t->alias[end] != end) {
    return 0;
  }
  for (unsigned i = 0; i < t->count; ++i) {
    if (t->steps[i].op == ZX_TRACE_JS_ITEM &&
        (i < k + 2 || t->steps[i].right != index)) {
      return 0;
    }
  }
  unsigned next = t->alias[index];
  if (next < ZX_TRACE_REGS || next >= ZX_TRACE_REGS + t->count) {
    return 0;
  }
  const ZxTraceStep *add = t->steps + (next - ZX_TRACE_REGS);
  double stride;
  return add->op == ZX_TRACE_PLAIN && add->left == index &&
         zx_trace_sample(t, add->right, NULL, 0, &stride) && stride == 1;
}

static inline unsigned zx_trace_limit(const ZxScalarTrace *t) {
  return ZX_TRACE_BATCH / (1 + t->unrolled);
}

/* An AOT backend can splice one independently proven numeric loop into
   an outer plan. Keep the inner values private until its normal exit. */
typedef struct {
  ZxScalarTrace body;
  unsigned top, tail, start, test;
  unsigned char input[ZX_TRACE_REGS], written[ZX_TRACE_REGS];
} ZxTraceNest;

static inline int zx_trace_plan_body(ZxScalarTrace *t, const ZxProgram *program,
                                     const ZxFunction *f, unsigned top, unsigned tail,
                                     unsigned reverse, const ZxValue *live,
                                     ZxTraceNest *nest) {
  unsigned regs = f->registers;
  if (regs > ZX_TRACE_REGS || top >= tail ||
      tail - top > (f->result == ZX_RESULT_PACK ? ZX_TRACE_LUA_SPAN : ZX_TRACE_STEPS)) {
    return 0;
  }
  memset(t, 0, sizeof *t);
  t->slots = regs;
  if (f->result != ZX_RESULT_PACK && !zx_trace_globals(t, program, f, top, tail)) {
    return 0;
  }
  /* An arm which never touches a captured cell carries its input unchanged. */
  for (unsigned i = 0; i < ZX_TRACE_REGS; ++i) {
    t->alias[i] = i;
  }

  /* Non-Lua paths below 97 identify the global load that produced a
     callee. STRING_AT plus a relative instruction offset identifies a literal. */
  enum { TYPEOF_FN = ZX_TRACE_STEPS + 1, NUMBER_FN, TYPE_NUMBER, APPLY_FN, STRING_AT };

  unsigned char path[ZX_TRACE_REGS] = {0};
  unsigned char map_method[ZX_TRACE_REGS] = {0};
  ZxTraceList lists[ZX_TRACE_LISTS];
  unsigned list_count = 0;
  int exit = 0, reads_map = 0, predicate = 0;
  unsigned inner_tail = 0;
  for (unsigned pc = top; pc < tail; ++pc) {
    if (nest && pc == nest->top) {
      const ZxScalarTrace *body = &nest->body;
      if (nest->start || !t->count || t->count + body->carried > ZX_TRACE_STEPS) {
        return 0;
      }
      nest->start = t->count;
      for (unsigned i = 0; i < regs; ++i) {
        unsigned id = t->alias[i];
        if (body->type[i]) {
          if (id >= ZX_TRACE_FIRST_LIST || !zx_trace_expect(t, id, ZX_NUMBER)) {
            return 0;
          }
          nest->input[i] = id;
          if (id < ZX_TRACE_REGS) {
            t->read[id] = 1;
          }
        }
        if (nest->written[i]) {
          path[i] = 0;
          t->alias[i] = 255;
        }
      }
      for (unsigned j = 0; j < body->carried; ++j) {
        unsigned id = ZX_TRACE_REGS + t->count++;
        t->alias[body->carry[j]] = id;
        t->type[id] = ZX_NUMBER;
      }
      pc = nest->tail;
      continue;
    }
    const ZxInstruction *ins = &f->code[pc];
    const uint32_t *a = ins->args;
    if (!ins->count) {
      return 0;
    }
    unsigned dst = a[0], op, first, left = 0, right = 0, kind = ZX_NUMBER;
    if (ins->op == ZX_OP_JUMP) {
      /* A continue and the final backedge can share the same header. */
      if (dst == top) {
        break;
      }
      if (pc == inner_tail && dst > top && dst < pc) {
        if (++t->unrolled > 16) {
          return 0;
        }
        pc = dst - 1;
        continue;
      }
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
      memset(map_method + dst, 0, a[1]);
      continue;
    }
    if (t->globals && (ins->op == ZX_OP_GLOBAL_SET || ins->op == ZX_OP_GLOBAL_GET)) {
      int set = ins->op == ZX_OP_GLOBAL_SET;
      const uint32_t *location = set ? a : a + 1;
      unsigned field = zx_trace_global(t, location[0], location[1]);
      if (field < t->globals) {
        unsigned slot = regs + field, reg = a[set ? 2 : 0];
        if (reg >= regs || !zx_trace_transfer(t, slot, reg, set)) {
          return 0;
        }
        t->type[slot] = ZX_NUMBER;
        t->read[slot] = 1;
        if (!set) {
          path[reg] = 0;
          map_method[reg] = 0;
        }
        continue;
      }
    }
    if ((ins->op == ZX_OP_CAPTURE_GET || ins->op == ZX_OP_CAPTURE_SET) &&
        f->result != ZX_RESULT_PACK) {
      int load = ins->op == ZX_OP_CAPTURE_GET;
      unsigned cell = a[load ? 1 : 0], reg = a[load ? 0 : 1];
      /* A loop can update both a module variable and an iterator's captured
         state. Reserve the global prefix even on an arm that skips a store. */
      if (reg >= regs || t->field_count != t->globals ||
          cell >= ZX_TRACE_EXTRA - t->globals ||
          regs + t->globals + cell >= ZX_TRACE_REGS) {
        return 0;
      }
      unsigned slot = regs + t->globals + cell;
      if (!(t->cells & (1u << cell))) {
        t->cells |= 1u << cell;
        t->alias[slot] = slot;
        if (t->slots <= slot) {
          t->slots = slot + 1;
        }
      }
      unsigned from = load ? slot : reg, to = load ? reg : slot;
      unsigned id = t->alias[from];
      if (id >= ZX_TRACE_FIRST_LIST) {
        return 0;
      }
      if (id < ZX_TRACE_REGS) {
        t->read[id] = 1;
      }
      t->alias[to] = id;
      path[to] = path[from];
      map_method[to] = 0;
      continue;
    }
    if (dst >= regs || t->count >= ZX_TRACE_STEPS) {
      return 0;
    }
    unsigned result = ZX_TRACE_REGS + t->count;
    ZxTraceStep *step = t->steps + t->count;
    unsigned applied_method =
        ins->op == ZX_OP_CALL && ins->count == 5 && a[2] < regs ? map_method[a[2]] : 0;
    unsigned moved_method = ins->op == ZX_OP_MOVE && a[1] < regs ? map_method[a[1]] : 0;
    map_method[dst] = 0;
    if (ins->op == ZX_OP_ARRAY || ins->op == ZX_OP_LUA_TABLE) {
      int lua = ins->op == ZX_OP_LUA_TABLE;
      unsigned start = lua ? 3 : 1;
      if (list_count == ZX_TRACE_LISTS || ins->count <= start ||
          ins->count - start > ZX_TRACE_ITEMS || (lua && a[2] != ins->count - start)) {
        return 0;
      }
      ZxTraceList *list = &lists[list_count];
      list->lua = lua;
      list->count = ins->count - start;
      for (unsigned i = start; i < ins->count; i++) {
        if (a[i] >= regs) {
          return 0;
        }
        unsigned id = t->alias[a[i]];
        if (id == 255 || !((!lua && (t->type[id] == ZX_TRACE_FLEX_ITEM ||
                                     t->type[id] == ZX_TRACE_BOXED_KEY)) ||
                           zx_trace_expect(t, id, ZX_NUMBER))) {
          return 0;
        }
        if (id < ZX_TRACE_REGS) {
          t->read[id] = 1;
        }
        list->items[i - start] = id;
      }
      path[dst] = 0;
      t->alias[dst] = ZX_TRACE_FIRST_LIST + list_count++;
      continue;
    }
    /* JS preserves property lookup before argument evaluation with a private
       vector and Reflect.apply. Record only the candidate here; entry checks
       prove the actual native method and reject accessors or replacements. */
    if (ins->op == ZX_OP_GET && ins->count == 3 && a[1] < regs && a[2] < regs &&
        path[a[2]] >= STRING_AT) {
      unsigned object = t->alias[a[1]];
      unsigned name = f->code[top + path[a[2]] - STRING_AT].args[1];
      ZxValue key = program->strings[name];
      unsigned ordinary = zx_trace_call_method(t, program, live, regs, object, name);
      if (ordinary) {
        map_method[dst] = 128 + ordinary;
        path[dst] = 0;
        t->alias[dst] = 255;
        continue;
      }
      int get = zx_get_name(key);
      int set = key.type == ZX_STRING && key.heap->length == 3 &&
                key.heap->text[0] == 's' && key.heap->text[1] == 'e' &&
                key.heap->text[2] == 't';
      if (object < t->slots && (get || set)) {
        if (!zx_trace_expect(t, object, ZX_TRACE_INDEXABLE)) {
          return 0;
        }
        t->read[object] = 1;
        unsigned i = 0;
        while (i < t->map_method_count &&
               (t->map_methods[i].object != object || t->map_methods[i].name != name)) {
          ++i;
        }
        if (i == t->map_method_count) {
          if (i == ZX_TRACE_CALLEES) {
            return 0;
          }
          t->map_methods[t->map_method_count++] =
              (ZxTraceMapMethod){object, name, set, object};
        }
        map_method[dst] = i + 1;
        path[dst] = 0;
        t->alias[dst] = 255;
        continue;
      }
    }
    /* A trailing whitespace split already strips both edges. Only the last
       ASCII case conversion matters. Track one nonescaping list per pass. */
    if (ins->op == ZX_OP_GUARDED && f->result != ZX_RESULT_PACK &&
        (a[1] == ZX_GUARD_TEXT_CHAIN || (a[1] == ZX_GUARD_MEMBER && ins->count == 6)) &&
        ins->count >= 6 && a[3] < regs && a[ins->count - 2] < regs &&
        path[a[ins->count - 2]] >= STRING_AT &&
        zx_trace_method_name(
            program
                ->strings[f->code[top + path[a[ins->count - 2]] - STRING_AT].args[1]],
            "split")) {
      unsigned input = t->alias[a[3]], change = 0;
      if (t->split || !t->iterator || t->store || input < ZX_TRACE_REGS ||
          input >= ZX_TRACE_FIRST_LIST || !zx_trace_plan_key(t, input) ||
          !zx_trace_boxed_key(t, input)) {
        return 0;
      }
      for (unsigned i = 4; i + 2 < ins->count; ++i) {
        if (a[i] >= regs || path[a[i]] < STRING_AT) {
          return 0;
        }
        ZxValue name = program->strings[f->code[top + path[a[i]] - STRING_AT].args[1]];
        if (zx_trace_method_name(name, "lower")) {
          change = 'A';
        } else if (zx_trace_method_name(name, "upper")) {
          change = 'a';
        } else if (!zx_trace_method_name(name, "strip")) {
          return 0;
        }
      }
      *step = (ZxTraceStep){ZX_TRACE_SPLIT, input, 0, change};
      ++t->count;
      t->split = 1;
      t->alias[dst] = result;
      t->type[result] = ZX_TRACE_PARTS;
      path[dst] = 0;
      continue;
    }
    if (ins->op == ZX_OP_GUARDED && a[1] == ZX_GUARD_MEMBER && ins->count == 8 &&
        a[2] < regs && path[a[2]] && path[a[2]] <= ZX_TRACE_STEPS && a[3] < regs &&
        a[4] < regs && path[a[4]] >= STRING_AT && a[5] < regs && a[6] < regs &&
        zx_get_name(program->strings[f->code[top + path[a[4]] - STRING_AT].args[1]])) {
      unsigned map = t->alias[a[3]], key = t->alias[a[5]], fallback = t->alias[a[6]];
      const ZxInstruction *global = f->code + top + path[a[2]] - 1;
      if (global->op == ZX_OP_GLOBAL_GET &&
          zx_trace_mapping(t, program, global->args, map, 0)) {
        if (t->store || !zx_trace_plan_key(t, key) || fallback < ZX_TRACE_REGS ||
            fallback >= ZX_TRACE_FIRST_LIST || t->type[fallback] != ZX_NUMBER ||
            t->steps[fallback - ZX_TRACE_REGS].op != ZX_TRACE_CONSTANT) {
          return 0;
        }
        reads_map = 1;
        *step = (ZxTraceStep){ZX_GUARD_MAP_GET_DEFAULT, map, key,
                              t->steps[fallback - ZX_TRACE_REGS].bits};
        ++t->count;
        t->alias[dst] = result;
        t->type[result] = ZX_NUMBER;
        path[dst] = 0;
        continue;
      }
    }
    if (ins->op == ZX_OP_GUARDED && a[1] == ZX_GUARD_MEMBER) {
      unsigned last = ins->count - 1;
      if (f->result == ZX_RESULT_PACK || ins->count < 6 || a[3] >= regs ||
          a[4] >= regs || a[last] >= regs || path[a[4]] < STRING_AT ||
          path[a[last]] < STRING_AT ||
          !zx_trace_member(t, program, ins, f->module, regs, live,
                           f->code[top + path[a[4]] - STRING_AT].args[1],
                           f->code[top + path[a[last]] - STRING_AT].args[1])) {
        return 0;
      }
      path[dst] = 0;
      continue;
    }
    int indexed = ins->op == ZX_OP_GUARDED && ins->count == 5 && a[1] == ZX_GUARD_INDEX;
    if (indexed || ins->op == ZX_OP_GET || ins->op == ZX_OP_LUA_INDEX) {
      unsigned object = a[indexed ? 3 : 1], key = a[indexed ? 4 : 2];
      if (object >= regs || key >= regs) {
        return 0;
      }
      unsigned id = t->alias[object], index = t->alias[key];
      if (indexed && id < ZX_TRACE_FIRST_LIST && t->type[id] == ZX_TRACE_PARTS) {
        if (index >= ZX_TRACE_FIRST_LIST || !zx_trace_expect(t, index, ZX_NUMBER)) {
          return 0;
        }
        if (index < ZX_TRACE_REGS) {
          t->read[index] = 1;
        }
        *step = (ZxTraceStep){ZX_TRACE_WORD, id, index, 0};
        ++t->count;
        t->alias[dst] = result;
        t->type[result] = ZX_TRACE_BOXED_KEY;
        path[dst] = 0;
        continue;
      }
      if (id >= ZX_TRACE_FIRST_LIST && id != 255) {
        ZxTraceList *list = &lists[id - ZX_TRACE_FIRST_LIST];
        if (list->lua != (ins->op == ZX_OP_LUA_INDEX) || index < ZX_TRACE_REGS ||
            index >= ZX_TRACE_FIRST_LIST || t->type[index] != ZX_NUMBER ||
            t->steps[index - ZX_TRACE_REGS].op != ZX_TRACE_CONSTANT) {
          return 0;
        }
        double at =
            zx_scalar_constant(t->steps[index - ZX_TRACE_REGS].bits) - list->lua;
        if (indexed && at < 0) {
          at += list->count;
        }
        if (!(at >= 0 && at < list->count) || at != (unsigned)at) {
          return 0;
        }
        t->alias[dst] = list->items[(unsigned)at];
        path[dst] = 0;
        continue;
      }
    }
    if (ins->op == ZX_OP_GUARDED &&
        (a[1] == ZX_GUARD_MAP_GET || a[1] == ZX_GUARD_MAP_GET_DEFAULT)) {
      int optional = a[1] == ZX_GUARD_MAP_GET_DEFAULT;
      if (f->result == ZX_RESULT_PACK || ins->count != 6u + optional || a[3] >= regs ||
          a[4] >= regs || a[5] >= regs || path[a[4]] < STRING_AT ||
          !zx_get_name(
              program->strings[f->code[top + path[a[4]] - STRING_AT].args[1]])) {
        return 0;
      }
      uint64_t bits = 0;
      if (optional) {
        unsigned value = a[6] < regs ? t->alias[a[6]] : 255;
        if (value < ZX_TRACE_REGS || value >= ZX_TRACE_FIRST_LIST ||
            t->type[value] != ZX_NUMBER ||
            t->steps[value - ZX_TRACE_REGS].op != ZX_TRACE_CONSTANT) {
          return 0;
        }
        bits = t->steps[value - ZX_TRACE_REGS].bits;
      }
      if (path[a[5]] < STRING_AT) {
        unsigned map = t->alias[a[3]], index = t->alias[a[5]];
        if (t->store || map >= t->slots ||
            !zx_trace_expect(t, map, ZX_TRACE_INDEXABLE) ||
            !zx_trace_plan_key(t, index)) {
          return 0;
        }
        reads_map = 1;
        t->read[map] = 1;
        *step = (ZxTraceStep){a[1], map, index, bits};
        ++t->count;
        path[dst] = 0;
        t->alias[dst] = result;
        t->type[result] = ZX_NUMBER;
        continue;
      }
      unsigned key = f->code[top + path[a[5]] - STRING_AT].args[1];
      if (!zx_trace_plan_field(t, regs, t->alias[a[3]], key,
                               optional ? ZX_FIELD_DEFAULT : ZX_FIELD_GET, 0, dst,
                               bits)) {
        return 0;
      }
      path[dst] = 0;
      continue;
    }
    int lua_store = ins->op == ZX_OP_LUA_SET_INDEX;
    int store = lua_store || (ins->op == ZX_OP_GUARDED && a[1] == ZX_GUARD_STORE);
    int lua_field = lua_store || ins->op == ZX_OP_LUA_INDEX;
    int property = ins->op == ZX_OP_GET || ins->op == ZX_OP_SET;
    if (lua_field || indexed || store || property) {
      int write = store || ins->op == ZX_OP_SET;
      unsigned start = lua_field || property ? (write ? 0 : 1) : 3;
      if (ins->count < start + 2 + write || a[start] >= regs || a[start + 1] >= regs ||
          (write && a[start + 2] >= regs)) {
        return 0;
      }
      unsigned object = t->alias[a[start]], name = path[a[start + 1]], key = UINT32_MAX;
      if (f->result == ZX_RESULT_PACK && name && name <= t->binding_count &&
          t->bindings[name - 1].source == ZX_TRACE_TEXT) {
        key = t->bindings[name - 1].key;
      }
      if (f->result != ZX_RESULT_PACK && name >= STRING_AT) {
        key = f->code[top + name - STRING_AT].args[1];
      }
      if (object < regs && key < program->string_count) {
        /* Array length is an intrinsic value, not a plain object field.
           Predict only its representation here; the entry array guard still
           rejects a different receiver before any batched work. */
        if (ins->op == ZX_OP_GET && live && live[object].type == ZX_ARRAY &&
            zx_trace_length_name(program->strings[key])) {
          if (t->store || !zx_trace_expect(t, object, ZX_ARRAY)) {
            return 0;
          }
          t->read[object] = 1;
          t->reads_array = 1;
          *step = (ZxTraceStep){ZX_TRACE_LEN, object, 0, 0};
          ++t->count;
          path[dst] = 0;
          t->alias[dst] = result;
          t->type[result] = ZX_NUMBER;
          continue;
        }
        unsigned access = property    ? ZX_FIELD_OBJECT
                          : lua_field ? ZX_FIELD_LUA
                                      : ZX_FIELD_MAP;
        if (!zx_trace_plan_field(t, regs, object, key, access, write,
                                 write ? a[start + 2] : dst, 0)) {
          return 0;
        }
        if (!lua_store && ins->op != ZX_OP_SET) {
          path[dst] = 0;
          if (store) {
            t->alias[dst] = 255;
          }
        }
        continue;
      }
    }
    if (store) {
      unsigned arg = lua_store ? 0 : 3;
      if (t->store || t->append || ins->count != arg + 3 || a[arg] >= regs ||
          a[arg + 1] >= regs || a[arg + 2] >= regs) {
        return 0;
      }
      unsigned array = t->alias[a[arg]], key = t->alias[a[arg + 1]],
               item = t->alias[a[arg + 2]];
      if (array >= ZX_TRACE_REGS || key == 255 || item == 255 ||
          !zx_trace_expect(t, array, lua_store ? ZX_TABLE : ZX_TRACE_INDEXABLE) ||
          !(lua_store ? zx_trace_expect(t, key, ZX_NUMBER)
                      : zx_trace_plan_key(t, key)) ||
          !zx_trace_expect(t, item, ZX_NUMBER)) {
        return 0;
      }
      t->read[array] = 1;
      if (key < ZX_TRACE_REGS) {
        t->read[key] = 1;
      }
      if (item < ZX_TRACE_REGS) {
        t->read[item] = 1;
      }
      t->store = array + 1;
      t->key = key;
      t->element = item;
      if (!lua_store) {
        path[dst] = 0;
        t->alias[dst] = 255;
      }
      continue;
    }
    switch (ins->op) {
    case ZX_OP_GET: {
      if (a[1] >= regs || a[2] >= regs || t->store) {
        return 0;
      }
      left = t->alias[a[1]];
      right = t->alias[a[2]];
      if (left >= regs || right == 255 || !zx_trace_expect(t, left, ZX_ARRAY)) {
        return 0;
      }
      t->reads_array = 1;
      t->read[left] = 1;
      if (right < ZX_TRACE_REGS) {
        t->read[right] = 1;
      }
      if (right < regs && !t->type[right] && !t->length_name) {
        t->length_name = right + 1;
        op = ZX_TRACE_LEN;
        right = 0;
      } else {
        if (!zx_trace_expect(t, right, ZX_NUMBER)) {
          return 0;
        }
        op = ZX_TRACE_JS_ITEM;
      }
      break;
    }
    case ZX_OP_LUA_UNARY:
      if (a[1] == ZX_LUA_NOT && a[2] < regs && t->alias[a[2]] < ZX_TRACE_FIRST_LIST &&
          t->type[t->alias[a[2]]] == ZX_BOOLEAN) {
        left = t->alias[a[2]];
        if (left < ZX_TRACE_REGS) {
          t->read[left] = 1;
        }
        kind = ZX_BOOLEAN;
        op = ZX_TRACE_NOT;
        break;
      }
      if (a[1] != ZX_LUA_LEN || a[2] >= regs || t->store) {
        return 0;
      }
      left = t->alias[a[2]];
      if (!zx_trace_plan_length(t, lists, step, &left, &op, 1)) {
        return 0;
      }
      break;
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
      map_method[dst] = moved_method;
      t->alias[dst] = left;
      continue;
    case ZX_OP_CAPTURE_GET:
    case ZX_OP_LUA_INDEX:
    case ZX_OP_STRING:
      if (ins->op == ZX_OP_LUA_INDEX && t->alias[a[1]] < ZX_TRACE_REGS) {
        left = t->alias[a[1]];
        right = t->alias[a[2]];
        if (t->store || right == 255 || !zx_trace_expect(t, left, ZX_TABLE) ||
            !zx_trace_expect(t, right, ZX_NUMBER)) {
          return 0;
        }
        t->read[left] = 1;
        if (right < ZX_TRACE_REGS) {
          t->read[right] = 1;
        }
        op = ZX_TRACE_ITEM;
        break;
      }
      if (ins->op == ZX_OP_STRING && a[1] >= program->string_count) {
        return 0;
      }
      if (f->result == ZX_RESULT_PACK) {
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
        path[dst] = STRING_AT + pc - top;
      } else {
        return 0;
      }
      t->alias[dst] = 255;
      continue;
    case ZX_OP_LUA_CALL: {
      if (f->result != ZX_RESULT_PACK || (ins->count != 4 && ins->count != 5) ||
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
      /* A negated unary call can consume a known boolean without invoking
         user code. Only one closure is bound for the whole path. */
      if (ins->count == 4 && !(a[1] & ZX_LUA_RECEIVER) && pc + 1 < tail &&
          ins[1].op == ZX_OP_LUA_UNARY && ins[1].args[1] == ZX_LUA_NOT &&
          ins[1].args[2] == dst) {
        if (predicate) {
          return 0;
        }
        predicate = 1;
        op = ZX_TRACE_PREDICATE;
        kind = ZX_BOOLEAN;
      }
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
    case ZX_OP_BUILTIN:
      if (f->result == ZX_RESULT_PACK || (a[1] != 19 && a[1] != ZX_BUILTIN_NUMBER &&
                                          a[1] != ZX_BUILTIN_REFLECT_APPLY)) {
        return 0;
      }
      path[dst] = a[1] == 19                  ? TYPEOF_FN
                  : a[1] == ZX_BUILTIN_NUMBER ? NUMBER_FN
                                              : APPLY_FN;
      t->alias[dst] = 255;
      continue;
    case ZX_OP_CALL:
      if (ins->count == 5 && a[1] < regs && path[a[1]] &&
          path[a[1]] <= ZX_TRACE_STEPS && a[2] < regs && a[3] < regs && a[4] < regs &&
          t->mapping_count == 1) {
        unsigned map = t->alias[a[2]], key = t->alias[a[3]], value = t->alias[a[4]];
        const ZxInstruction *global = f->code + top + path[a[1]] - 1;
        if (global->op == ZX_OP_GLOBAL_GET && map == t->mappings[0].object &&
            zx_trace_mapping(t, program, global->args, map, 1)) {
          if (t->store || t->append || !zx_trace_plan_key(t, key) ||
              !zx_trace_expect(t, value, ZX_NUMBER)) {
            return 0;
          }
          unsigned matching = 0;
          for (unsigned i = 0; i < t->count; ++i) {
            const ZxTraceStep *s = t->steps + i;
            if (s->op == ZX_GUARD_MAP_GET_DEFAULT && s->left == map &&
                s->right == key) {
              matching++;
            }
          }
          if (matching != 1) {
            return 0;
          }
          if (value < ZX_TRACE_REGS) {
            t->read[value] = 1;
          }
          t->store = map + 1;
          t->key = key;
          t->element = value;
          t->alias[dst] = 255;
          path[dst] = 0;
          continue;
        }
      }
      if (ins->count == 5 && a[1] < regs && path[a[1]] == APPLY_FN &&
          applied_method > 128 && a[3] < regs && a[4] < regs) {
        unsigned method = applied_method - 128, list = t->alias[a[4]];
        if (t->alias[a[3]] != t->methods[method - 1].object ||
            list < ZX_TRACE_FIRST_LIST || list >= ZX_TRACE_FIRST_LIST + list_count ||
            lists[list - ZX_TRACE_FIRST_LIST].lua ||
            !zx_trace_call_steps(t, program, regs, method,
                                 lists[list - ZX_TRACE_FIRST_LIST].items,
                                 lists[list - ZX_TRACE_FIRST_LIST].count, dst)) {
          return 0;
        }
        path[dst] = 0;
        continue;
      }
      if (ins->count >= 3 && ins->count <= 2 + ZX_PACK_ARGS && a[1] < regs &&
          !path[a[1]] && t->alias[a[1]] < regs) {
        unsigned method =
            zx_trace_call_method(t, program, live, regs, t->alias[a[1]], UINT32_MAX);
        unsigned char inputs[ZX_PACK_ARGS];
        for (unsigned i = 2; i < ins->count; ++i) {
          if (a[i] >= regs) {
            return 0;
          }
          inputs[i - 2] = t->alias[a[i]];
        }
        if (!method || !zx_trace_call_steps(t, program, regs, method, inputs,
                                            ins->count - 2, dst)) {
          return 0;
        }
        path[dst] = 0;
        continue;
      }
      if (ins->count == 5 && a[1] < regs && path[a[1]] == APPLY_FN && applied_method &&
          applied_method < 128 && a[3] < regs && a[4] < regs) {
        ZxTraceMapMethod *method = t->map_methods + applied_method - 1;
        unsigned list = t->alias[a[4]];
        if (list < ZX_TRACE_FIRST_LIST || list >= ZX_TRACE_FIRST_LIST + list_count ||
            lists[list - ZX_TRACE_FIRST_LIST].lua ||
            lists[list - ZX_TRACE_FIRST_LIST].count != 1u + method->write ||
            t->alias[a[3]] != method->object || t->store ||
            !zx_trace_expect(t, method->object, ZX_TRACE_INDEXABLE)) {
          return 0;
        }
        const ZxTraceList *args = lists + list - ZX_TRACE_FIRST_LIST;
        unsigned key = args->items[0];
        if (!zx_trace_plan_key(t, key)) {
          return 0;
        }
        t->read[method->object] = 1;
        if (method->write) {
          unsigned value = args->items[1];
          if (t->append || !zx_trace_expect(t, value, ZX_NUMBER)) {
            return 0;
          }
          if (value < ZX_TRACE_REGS) {
            t->read[value] = 1;
          }
          t->store = method->object + 1;
          t->key = key;
          t->element = value;
          t->alias[dst] = 255;
        } else {
          /* Separate parameters or captures may hold the same Map. Use the
             pending setter's slot only when entry proves actual identity;
             distinct containers still need their original execution path. */
          for (unsigned i = 0; i < t->map_method_count; ++i) {
            if (t->map_methods[i].write) {
              method->same = t->map_methods[i].object;
              break;
            }
          }
          reads_map = 1;
          *step = (ZxTraceStep){ZX_GUARD_MAP_GET, method->same, key, 0};
          ++t->count;
          t->alias[dst] = result;
          t->type[result] = ZX_NUMBER;
        }
        path[dst] = 0;
        continue;
      }
      if (ins->count == 3 && a[1] < regs && a[2] < regs &&
          (path[a[1]] == TYPEOF_FN || path[a[1]] == NUMBER_FN)) {
        unsigned id = t->alias[a[2]];
        if (id == 255 || !zx_trace_expect(t, id, ZX_NUMBER)) {
          return 0;
        }
        if (id < ZX_TRACE_REGS) {
          t->read[id] = 1;
        }
        int type = path[a[1]] == TYPEOF_FN;
        t->alias[dst] = type ? 255 : id;
        path[dst] = type ? TYPE_NUMBER : 0;
        continue;
      }
      if (f->result == ZX_RESULT_PACK || ins->count < 3 || a[1] >= regs ||
          !path[a[1]] || path[a[1]] > ZX_TRACE_STEPS ||
          !zx_trace_inline(t, program, f->code[top + path[a[1]] - 1].args, ins, regs)) {
        return 0;
      }
      path[dst] = 0;
      continue;
    case ZX_OP_GLOBAL_GET:
      path[dst] = f->result == ZX_RESULT_PACK ? 0 : pc - top + 1;
      if (a[1] >= program->module_count || a[2] >= program->modules[a[1]].slots) {
        return 0;
      }
      t->alias[dst] = 255;
      continue;
    case ZX_OP_BOOLEAN:
      op = ZX_TRACE_CONSTANT;
      kind = ZX_BOOLEAN;
      step->bits = a[1] ? UINT64_C(0x3ff0000000000000) : 0;
      break;
    case ZX_OP_UNARY: {
      if (a[1] || a[2] >= regs) {
        return 0;
      }
      unsigned id = t->alias[a[2]];
      if (id < ZX_TRACE_REGS || id >= ZX_TRACE_FIRST_LIST ||
          t->type[id] != ZX_BOOLEAN) {
        return 0;
      }
      kind = ZX_BOOLEAN;
      if (t->steps[id - ZX_TRACE_REGS].op != ZX_TRACE_CONSTANT) {
        op = ZX_TRACE_NOT;
        left = id;
        break;
      }
      op = ZX_TRACE_CONSTANT;
      step->bits = t->steps[id - ZX_TRACE_REGS].bits ? 0 : UINT64_C(0x3ff0000000000000);
      break;
    }
    case ZX_OP_NUMBER:
      op = ZX_TRACE_CONSTANT;
      step->bits = (uint64_t)a[1] | ((uint64_t)a[2] << 32);
      break;
    case ZX_OP_BRANCH: {
      left = t->alias[dst];
      if (left >= ZX_TRACE_FIRST_LIST || a[1] <= pc) {
        return 0;
      }
      if (left < ZX_TRACE_REGS) {
        t->read[left] = 1;
      }
      /* A numeric branch needs the same truth conversion as zx_condition.
         Testing the raw double would incorrectly accept NaN. */
      if (t->type[left] == ZX_NUMBER) {
        if (t->count + 1 >= ZX_TRACE_STEPS) {
          return 0;
        }
        *step++ = (ZxTraceStep){.op = ZX_GUARD_TRUTH, .left = left, .right = left};
        t->type[result] = ZX_BOOLEAN;
        left = result++;
        ++t->count;
      } else if (!zx_trace_expect(t, left, ZX_BOOLEAN)) {
        return 0;
      }
      if (a[1] <= tail && f->code[a[1] - 1].op == ZX_OP_JUMP &&
          f->code[a[1] - 1].args[0] > top && f->code[a[1] - 1].args[0] <= pc &&
          f->result != ZX_RESULT_PACK && left >= ZX_TRACE_REGS &&
          left < ZX_TRACE_REGS + t->count) {
        const ZxTraceStep *condition = &t->steps[left - ZX_TRACE_REGS];
        double x, y, taken;
        if ((inner_tail && inner_tail != a[1] - 1) || condition->op < ZX_GUARD_EQ ||
            condition->op > ZX_GUARD_GE ||
            !zx_trace_sample(t, condition->left, live, regs, &x) ||
            !zx_trace_sample(t, condition->right, live, regs, &y) ||
            !zx_guard_number(condition->op, x, y, &taken)) {
          return 0;
        }
        t->sampled |=
            condition->left < ZX_TRACE_REGS || condition->right < ZX_TRACE_REGS;
        inner_tail = a[1] - 1;
        op = taken ? ZX_TRACE_TRUE : ZX_TRACE_FALSE;
        if (!taken) {
          pc = inner_tail;
        }
        break;
      }
      if (left >= ZX_TRACE_REGS &&
          t->steps[left - ZX_TRACE_REGS].op == ZX_TRACE_CONSTANT) {
        if (!t->steps[left - ZX_TRACE_REGS].bits) {
          if (a[1] > tail) {
            return 0;
          }
          pc = a[1] - 1;
        }
        continue;
      }
      int inner = a[1] <= tail;
      /* A successful search often assigns the index, then breaks. Trace
         only the nonmatching path. On a match the original instructions
         must still bind the result and run any other effects. */
      if (inner &&
          ((pc + 1 < tail && f->code[pc + 1].op == ZX_OP_JUMP &&
            f->code[pc + 1].args[0] > tail) ||
           (f->result == ZX_RESULT_PACK && a[1] > pc + 1 &&
            f->code[a[1] - 1].op == ZX_OP_JUMP && f->code[a[1] - 1].args[0] > tail))) {
        exit = 1;
        pc = a[1] - 1;
        op = ZX_TRACE_FALSE;
        break;
      }
      if (inner) {
        step->bits = 1; /* This branch has two in-loop successors. */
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
        if (op == ZX_GUARD_ITER_VALUE) {
          if (ins->count != 4 || a[2] >= regs || a[3] >= regs || t->iterator ||
              t->alias[a[2]] >= regs || t->alias[a[3]] >= regs) {
            return 0;
          }
          t->next = t->alias[a[2]] + 1;
          t->iterator = t->alias[a[3]] + 1;
          t->read[t->next - 1] = t->read[t->iterator - 1] = 1;
          op = ZX_TRACE_NEXT;
          exit = 1;
          break;
        }
        if (zx_guard_unary(op)) {
          if (ins->count != 4 || a[2] >= regs || a[3] >= regs) {
            return 0;
          }
          left = t->alias[a[3]];
          if (left >= ZX_TRACE_FIRST_LIST) {
            return 0;
          }
          /* Keep integer conversion of text pulls on the boxed path. Numeric
             intermediates and comparison results stay in scalar registers. */
          if (op == ZX_GUARD_INT &&
              (t->type[left] == ZX_TRACE_FLEX_ITEM || zx_trace_boxed_key(t, left))) {
            if (t->store || !zx_trace_plan_key(t, left)) {
              return 0;
            }
            op = ZX_TRACE_INT;
            break;
          }
          if (left < ZX_TRACE_REGS) {
            t->read[left] = 1;
          }
          if (t->type[left] != ZX_BOOLEAN && !zx_trace_expect(t, left, ZX_NUMBER)) {
            return 0;
          }
          right = left;
          break;
        }
        if (op == ZX_GUARD_LENGTH) {
          if (ins->count != 4 || a[3] >= regs || t->store) {
            return 0;
          }
          left = t->alias[a[3]];
          /* A deferred append through any alias would invalidate this read. */
          t->reads_array = 1;
          if (!zx_trace_plan_length(t, lists, step, &left, &op, 0)) {
            return 0;
          }
          break;
        }
        if (op == ZX_GUARD_APPEND) {
          if (f->result == ZX_RESULT_PACK || t->store || t->append || ins->count != 6 ||
              a[2] >= regs || a[3] >= regs || a[4] >= regs || a[5] >= regs ||
              path[a[4]] < STRING_AT ||
              !zx_append_name(
                  program->strings[f->code[top + path[a[4]] - STRING_AT].args[1]])) {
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
        if ((op > ZX_GUARD_INDEX && !zx_guard_bits(op)) ||
            ins->count != (op == ZX_GUARD_TRUTH   ? 4
                           : op == ZX_GUARD_INDEX ? 5
                                                  : 6)) {
          return 0;
        }
        first = op == ZX_GUARD_TRUTH || op == ZX_GUARD_INDEX ? 3 : 4;
      } else {
        if (op > ZX_GUARD_GE || op == 5) {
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
      /* Increment and decrement branch on typeof before ToNumeric. A
         proven Number can never take the BigInt edge or call valueOf. */
      if (ins->op == ZX_OP_BINARY && (op == 6 || op == 7) &&
          path[a[2]] == TYPE_NUMBER && path[a[3]] >= STRING_AT) {
        static const uint16_t number[] = {'n', 'u', 'm', 'b', 'e', 'r'};
        ZxValue key = program->strings[f->code[top + path[a[3]] - STRING_AT].args[1]];
        int equal = key.type == ZX_STRING && key.heap->length == 6 &&
                    !memcmp(key.heap->text, number, sizeof number);
        step->bits = equal == (op == 6) ? UINT64_C(0x3ff0000000000000) : 0;
        kind = ZX_BOOLEAN;
        op = ZX_TRACE_CONSTANT;
        break;
      }
      left = t->alias[a[first]];
      if (left == 255) {
        return 0;
      }
      /* A successful numeric pull cannot equal the undefined miss marker.
         The ordinary IteratorStep handles the first rejected pull. */
      if (ins->op == ZX_OP_BINARY && op == ZX_GUARD_EQ && left >= ZX_TRACE_REGS &&
          left < ZX_TRACE_FIRST_LIST &&
          t->steps[left - ZX_TRACE_REGS].op == ZX_TRACE_NEXT && t->alias[a[3]] < regs &&
          !t->missing) {
        t->missing = t->alias[a[3]] + 1;
        kind = ZX_BOOLEAN;
        op = ZX_TRACE_CONSTANT;
        left = 0;
        break;
      }
      if (op == ZX_GUARD_TRUTH) {
        if (t->type[left] == ZX_BOOLEAN) {
          path[dst] = 0;
          t->alias[dst] = left;
          continue;
        }
        if (!zx_trace_expect(t, left, ZX_NUMBER)) {
          return 0;
        }
        kind = ZX_BOOLEAN;
        right = left;
        break;
      }
      right = t->alias[a[first + 1]];
      if (right == 255 ||
          !(op == ZX_GUARD_INDEX ? zx_trace_plan_key(t, right)
                                 : zx_trace_expect(t, right, ZX_NUMBER))) {
        return 0;
      }
      if (op == ZX_GUARD_INDEX) {
        t->reads_array = 1;
        /* A borrowed string can name the same entry as a delayed literal
           field. The batch must never observe the old backing value. */
        reads_map |= zx_trace_boxed_key(t, right);
        if (t->store || left >= ZX_TRACE_REGS ||
            !zx_trace_expect(t, left, ZX_TRACE_INDEXABLE)) {
          return 0;
        }
        /* A length immediately consuming this item needs no boxed result.
           Mark the original register unavailable so any later use of the
           item itself disqualifies this path. */
        const ZxInstruction *next = &f->code[pc + 1];
        if (next->op == ZX_OP_GUARDED && next->count == 4 &&
            next->args[1] == ZX_GUARD_LENGTH && next->args[3] == dst &&
            next->args[0] < regs) {
          path[dst] = 0;
          t->alias[dst] = 255;
          dst = next->args[0];
          op = ZX_TRACE_INDEX_LENGTH;
          ++pc;
        }
      } else {
        if (!zx_trace_expect(t, left, ZX_NUMBER)) {
          return 0;
        }
        if (zx_guard_comparison(op)) {
          kind = ZX_BOOLEAN;
        }
        if (lua_mod) {
          op = ZX_GUARD_FLOOR_MOD;
        } else if (ins->op == ZX_OP_BINARY && op == 4) {
          /* The ordinary numeric remainder truncates toward zero. It must
             not acquire the guarded Python or Lua floor semantics. */
          op = ZX_TRACE_REMAINDER;
        } else if (!guard && op < ZX_GUARD_EQ) {
          op += ZX_TRACE_PLAIN;
        }
      }
      break;
    }
    default:
      return 0;
    }
    if (inner_tail &&
        (op <= ZX_GUARD_MUL || (op >= ZX_TRACE_PLAIN && op <= ZX_TRACE_PLAIN + 2))) {
      /* Keep the induction variable constant across unrolled copies. Only
         fold exact integer operations whose normal guard also succeeds. */
      double x, y, n;
      if (zx_trace_sample(t, left, NULL, regs, &x) &&
          zx_trace_sample(t, right, NULL, regs, &y) && fabs(x) <= 9007199254740991.0 &&
          fabs(y) <= 9007199254740991.0 && trunc(x) == x && trunc(y) == y &&
          zx_guard_number(op, x, y, &n) && fabs(n) <= 9007199254740991.0) {
        op = ZX_TRACE_CONSTANT;
        left = right = 0;
        memcpy(&step->bits, &n, sizeof n);
      }
    }
    if (inner_tail && op == ZX_TRACE_CONSTANT) {
      for (unsigned i = 0; i < t->count; ++i) {
        if (t->steps[i].op == op && t->steps[i].bits == step->bits &&
            t->type[ZX_TRACE_REGS + i] == kind) {
          result = ZX_TRACE_REGS + i;
          break;
        }
      }
    }
    if (result == ZX_TRACE_REGS + t->count) {
      step->op = op;
      step->left = left;
      step->right = right;
      ++t->count;
    } else {
      *step = (ZxTraceStep){0};
    }
    if (ins->op != ZX_OP_BRANCH) {
      path[dst] = 0;
      t->alias[dst] = result;
      t->type[result] =
          (op == ZX_GUARD_INDEX || op == ZX_TRACE_NEXT) ? ZX_TRACE_FLEX_ITEM : kind;
    }
  }
  if (t->mapping_count &&
      (t->mapping_count != 2 || !t->store || !t->iterator || t->forks || t->append ||
       t->row || t->split || !zx_trace_boxed_key(t, t->key))) {
    return 0;
  }
  /* Only whole, side-effect-free rows can restart at the outer header.
     No delayed write or partial iterator advance crosses the inner loop. */
  if (inner_tail &&
      (t->forks || t->iterator || t->append || t->store || t->cells || t->field_count ||
       t->method_count || t->map_method_count || t->callee_count)) {
    return 0;
  }
  /* A global arithmetic body only sees its scalar inputs. It cannot observe
     a pending field write or change a method binding during the batch. */
  if ((t->field_count && (reads_map || t->store || t->append ||
                          (t->iterator && t->field_count != t->globals))) ||
      !exit || (t->append && t->reads_array) || (t->cells && !t->iterator) ||
      (t->iterator &&
       (t->binding_count || (t->store && !zx_trace_boxed_key(t, t->key))))) {
    return 0;
  }
  for (unsigned i = 0; i < t->slots; ++i) {
    unsigned id = t->alias[i];
    if (i >= regs && i - regs < t->field_count &&
        t->fields[i - regs].kind == ZX_FIELD_LUA) {
      if (t->type[i] == ZX_TABLE && id == i) {
        t->fields[i - regs].kind = ZX_FIELD_LUA_TABLE;
        continue;
      }
      if (!zx_trace_expect(t, i, ZX_NUMBER)) {
        return 0;
      }
    }
    /* A captured container must stay bound to the same object throughout
       the batch. Only numeric values can cross a backedge under a new ID. */
    if (i >= regs && t->type[i] && t->type[i] != ZX_NUMBER &&
        t->type[i] != ZX_BOOLEAN && t->type[i] != ZX_TRACE_INDEXABLE &&
        t->type[i] != ZX_TRACE_SIZED && t->append != i + 1) {
      return 0;
    }
    if (t->read[i] && id != i) {
      /* A loop-carried value can be copied without ever being used by an
         arithmetic operation in this iteration. Guard both ends of every
         parallel copy, including intermediate slots in a rotation. */
      if (id == 255 || !zx_trace_expect(t, i, ZX_NUMBER) ||
          !zx_trace_expect(t, id, ZX_NUMBER)) {
        return 0;
      }
      t->carry[t->carried++] = i;
    }
  }
  /* A store through an alias could invalidate the predicate's captures.
     Pure register updates cannot change the checked bindings. */
  if (predicate) {
    if (t->store || t->append || t->iterator || t->cells) {
      return 0;
    }
    for (unsigned j = 0; j < t->carried; ++j) {
      if (t->carry[j] >= regs) {
        return 0;
      }
    }
  }
  /* A skipped item still advances the cursor. */
  if (!t->carried && !t->iterator) {
    return 0;
  }
  if (nest) {
    /* Nested input and output IDs must retain their positions. No deferred
       effect may become visible when abandoning an incomplete outer row. */
    return nest->start && !inner_tail && !t->forks && !t->iterator && !t->append &&
           !t->store && !t->cells && !t->field_count && !t->method_count &&
           !t->map_method_count && !t->callee_count && !t->binding_count &&
           !t->reads_array && !list_count;
  }
  if (list_count || f->result != ZX_RESULT_PACK) {
    zx_trace_prune_literals(t);
  }
  zx_trace_hoist(t);
  return 1;
}

static inline int zx_trace_plan(ZxScalarTrace *t, const ZxProgram *program,
                                const ZxFunction *f, unsigned top, unsigned tail,
                                unsigned reverse, const ZxValue *live) {
  return zx_trace_plan_body(t, program, f, top, tail, reverse, live, NULL);
}

/* Prove that a scratch register is overwritten before any possible read.
   Follow exits and enclosing loops as well as the body. An unknown operation
   or an edge outside the bounded window ends the proof. Each instruction is
   queued at most once because every incoming path still has the old value. */
static inline int zx_trace_dead(const ZxFunction *f, unsigned top, unsigned reg) {
  unsigned base = top > ZX_TRACE_STEPS ? top - ZX_TRACE_STEPS : 0;
  unsigned char seen[256] = {0}, pending[256];
  unsigned count = 1;
  pending[0] = top - base;
  seen[top - base] = 1;
  while (count) {
    unsigned pc = base + pending[--count];
    const ZxInstruction *ins = &f->code[pc];
    const uint32_t *a = ins->args;
    unsigned op = ins->op;
    if (op == ZX_OP_BRANCH || op == ZX_OP_JUMP) {
      unsigned target = a[op == ZX_OP_BRANCH];
      if (target >= f->length || target - base >= sizeof seen) {
        return 0;
      }
      if (!seen[target - base]) {
        seen[target - base] = 1;
        pending[count++] = target - base;
      }
      if (op == ZX_OP_JUMP) {
        continue;
      }
      if (a[0] == reg) {
        return 0;
      }
    } else if (op == ZX_OP_CLEAR) {
      if (reg >= a[0] && reg - a[0] < a[1]) {
        continue;
      }
    } else if (op == ZX_OP_LINE) {
      /* Only the source position changes. */
    } else if (op == ZX_OP_CAPTURE_SET) {
      if (a[1] == reg) {
        return 0;
      }
    } else if (op == ZX_OP_RETURN || op == ZX_OP_THROW) {
      if (a[0] == reg) {
        return 0;
      }
      continue;
    } else {
      unsigned first;
      switch (op) {
      case ZX_OP_ARRAY:
      case ZX_OP_MOVE:
      case ZX_OP_GET:
      case ZX_OP_CALL:
        first = 1;
        break;
      case ZX_OP_CLOSURE:
      case ZX_OP_BINARY:
      case ZX_OP_UNARY:
      case ZX_OP_GUARDED:
        first = 2;
        break;
      case ZX_OP_GLOBAL_GET:
      case ZX_OP_BUILTIN:
      case ZX_OP_CAPTURE_GET:
      case ZX_OP_BOOLEAN:
      case ZX_OP_NUMBER:
      case ZX_OP_STRING:
      case ZX_OP_UNDEFINED:
      case ZX_OP_NULL:
        first = ins->count;
        break;
      default:
        return 0;
      }
      for (unsigned j = first; j < ins->count; ++j) {
        if (a[j] == reg) {
          return 0;
        }
      }
      if (a[0] == reg) {
        continue;
      }
    }
    if (pc + 1 >= f->length || pc + 1 - base >= sizeof seen) {
      return 0;
    }
    if (!seen[pc + 1 - base]) {
      seen[pc + 1 - base] = 1;
      pending[count++] = pc + 1 - base;
    }
  }
  return 1;
}

/* With a single isolated reduction, substituting zero for the running sum
   gives its signed increment. Prove this for each arm, including a filter
   that skips the update. Neither the old nor the new total may escape. */
static inline int zx_trace_sum(const ZxScalarTrace *t, unsigned id, int allow_plain) {
  if (t->store || t->append || t->row || t->split || t->reads_array) {
    return 0;
  }
  unsigned result = t->alias[id];
  if (result != id && (result < ZX_TRACE_REGS || result >= ZX_TRACE_REGS + t->count)) {
    return 0;
  }
  for (unsigned i = 0; i < t->count; ++i) {
    const ZxTraceStep *s = t->steps + i;
    if (!(s->op <= ZX_GUARD_TRUTH || zx_guard_bits(s->op) || zx_guard_unary(s->op) ||
          (s->op >= ZX_TRACE_REMAINDER && s->op < ZX_TRACE_PLAIN + 4) ||
          s->op == ZX_TRACE_CONSTANT || s->op == ZX_TRACE_NOT ||
          s->op == ZX_TRACE_NEXT || s->op == ZX_TRACE_TRUE ||
          s->op == ZX_TRACE_FALSE)) {
      return 0;
    }
    if (ZX_TRACE_REGS + i == result) {
      int add = s->op == ZX_GUARD_ADD || (allow_plain && s->op == ZX_TRACE_PLAIN);
      int sub = s->op == ZX_GUARD_SUB || (allow_plain && s->op == ZX_TRACE_PLAIN + 1);
      if ((!add && !(sub && s->left == id)) || (s->left == id) == (s->right == id)) {
        return 0;
      }
    } else if (s->op != ZX_TRACE_CONSTANT && (s->left == id || s->left == result ||
                                              s->right == id || s->right == result)) {
      return 0;
    }
  }
  int carried = 0;
  for (unsigned j = 0; j < t->carried; ++j) {
    unsigned reg = t->carry[j];
    if (reg == id) {
      carried = 1;
    } else if (t->alias[reg] == id || t->alias[reg] == result) {
      return 0;
    }
  }
  return carried;
}

/* Only guarded integer arithmetic can widen into a two-word total. Pure
   inlined bodies and independent numeric fields are already checked at
   entry. A field itself always holds a number, never a boxed total. */
static inline int zx_trace_reduction(const ZxScalarTrace *t, unsigned id) {
  if (t->field_count != t->globals && id >= t->slots - t->field_count) {
    return 0;
  }
  return zx_trace_sum(t, id, 0);
}

/* With no externally visible writes and only carried numbers live at the
   header, the state after a successful iteration is an exact restart point.
   Other paths must replay their final iteration to restore live temporaries. */
static inline int zx_trace_can_commit(const ZxScalarTrace *t, const ZxFunction *f,
                                      unsigned top) {
  if (f->result == ZX_RESULT_PACK || t->forks || t->iterator || t->cells ||
      t->field_count || t->store || t->append || t->method_count ||
      t->map_method_count || t->callee_count) {
    return 0;
  }
  for (unsigned i = 0; i < f->registers; ++i) {
    if (t->alias[i] != i && !t->read[i] && !zx_trace_dead(f, top, i)) {
      return 0;
    }
  }
  return 1;
}

/* Join the two arms of a guarded conditional at the loop backedge. Both must
   agree on incoming values, live numeric outputs and invariant lookups. The
   shared prefix ends at the branch itself. Only the selected arm may run,
   including all its bounds, overflow and division guards. */
static inline unsigned zx_trace_fork(ZxScalarTrace *t, ZxScalarTrace *other,
                                     const ZxProgram *p, const ZxFunction *f,
                                     unsigned top, unsigned tail, unsigned reverse) {
  if (t->split || t->field_count != t->globals || t->length_name || t->method_count ||
      t->map_method_count || t->store || !t->forks || t->forks > 8 ||
      !zx_trace_plan(other, p, f, top, tail, reverse ^ (1u << (t->forks - 1)), NULL) ||
      other->split || other->field_count != t->globals || other->method_count ||
      other->map_method_count || other->length_name || other->store ||
      other->iterator != t->iterator || other->next != t->next ||
      other->missing != t->missing || other->invariant != t->invariant ||
      (t->append && other->append && t->append != other->append) ||
      ((t->append || other->append) && (t->reads_array || other->reads_array)) ||
      other->binding_count != t->binding_count ||
      memcmp(other->bindings, t->bindings, t->binding_count * sizeof *t->bindings)) {
    return ZX_TRACE_STEPS;
  }
  unsigned slots = t->slots > other->slots ? t->slots : other->slots;
  for (unsigned i = 0; i < slots; ++i) {
    if (i < f->registers && !t->read[i] && !other->read[i] && !t->type[i] &&
        !other->type[i] && (t->alias[i] == i) != (other->alias[i] == i) &&
        zx_trace_dead(f, top, i)) {
      continue;
    }
    if (t->read[i] == other->read[i] && t->type[i] == other->type[i] &&
        (t->alias[i] == i) == (other->alias[i] == i)) {
      continue;
    }
    /* A conditional reduction can leave its accumulator completely untouched
       on one arm. No load or assignment may have used that slot there, even
       as a temporary. This also prevents hoisting a changing input. */
    const ZxScalarTrace *idle = t->read[i] ? other : t;
    const ZxScalarTrace *active = t->read[i] ? t : other;
    if (idle->type[i] || idle->read[i] || idle->alias[i] != i || !active->read[i] ||
        (active->type[i] != ZX_NUMBER && active->append != i + 1)) {
      return ZX_TRACE_STEPS;
    }
  }
  /* A batched iterator must consume exactly one item in the common prefix.
     A branch can then skip a reduction or append without skipping the pull. */
  int pulled = !t->iterator;
  for (unsigned i = 0; i < t->count && i < other->count; ++i) {
    const ZxTraceStep *a = &t->steps[i], *b = &other->steps[i];
    if (a->op != b->op) {
      if (pulled && i >= t->invariant && a->left == b->left &&
          ((a->op == ZX_TRACE_TRUE && b->op == ZX_TRACE_FALSE) ||
           (a->op == ZX_TRACE_FALSE && b->op == ZX_TRACE_TRUE))) {
        /* The primary plan owns all entry guards, even for functions and
           captured cells used by the other arm alone. */
        unsigned count = t->callee_count;
        for (unsigned j = 0; j < other->callee_count; ++j) {
          const ZxTraceCallee *c = other->callees + j;
          unsigned k = 0;
          while (k < count &&
                 (t->callees[k].module != c->module || t->callees[k].slot != c->slot)) {
            ++k;
          }
          if (k < count) {
            if (t->callees[k].id != c->id) {
              return ZX_TRACE_STEPS;
            }
          } else if (count < ZX_TRACE_CALLEES) {
            t->callees[count++] = *c;
          } else {
            return ZX_TRACE_STEPS;
          }
        }
        t->callee_count = count;
        t->slots = other->slots = slots;
        t->cells = other->cells = t->cells | other->cells;
        /* Both arms retire the previous pending append, even when the
           current item is filtered out. Neither may read the output. */
        if (t->append != other->append) {
          ZxScalarTrace *skip = t->append ? other : t;
          skip->append = t->append ? t->append : other->append;
          skip->element = 255;
        }
        t->carried = other->carried = 0;
        for (unsigned j = 0; j < slots; ++j) {
          if (t->read[j] != other->read[j]) {
            t->type[j] = other->type[j] = t->append == j + 1 ? ZX_ARRAY : ZX_NUMBER;
            t->read[j] = other->read[j] = 1;
          }
          if (t->read[j] && (t->alias[j] != j || other->alias[j] != j)) {
            t->carry[t->carried++] = j;
            other->carry[other->carried++] = j;
          }
        }
        return i;
      }
      break;
    }
    if (a->op == ZX_TRACE_NEXT) {
      pulled = 1;
    }
    if (a->left != b->left || a->right != b->right || a->bits != b->bits) {
      break;
    }
  }
  return ZX_TRACE_STEPS;
}
#endif
