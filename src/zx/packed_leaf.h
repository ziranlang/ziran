#ifndef ZIRAN_ZX_PACKED_LEAF_H
#define ZIRAN_ZX_PACKED_LEAF_H
#include "guarded.h"
#include "opcodes.h"

/* Prove that a packed argument vector and the fresh parameter list are
   consumed only by positional binding and constant-index reads. A successful
   path can neither publish an array nor run user code. Shared by the image
   executor and C emitter. All indices refer to scalar temporaries, never to
   runtime pointers or mutable cells. */
enum {
  ZX_PACK_ARGS = 8,
  ZX_PACK_FIELDS = 4,
  ZX_PACK_INPUTS = ZX_PACK_ARGS + ZX_PACK_FIELDS,
  ZX_PACK_STEPS = 32,
  ZX_PACK_REGS = 96,
  ZX_PACK_CONST = 64,
  ZX_PACK_IF,
  ZX_PACK_RETURN,
  ZX_PACK_SELF,
  ZX_PACK_DEPTH = 96
};

typedef struct {
  uint64_t bits;
  unsigned char op, left, right;
} ZxPackStep;

typedef struct {
  unsigned arity, count, result, type;
  uint64_t captures;
  unsigned conditional, recursive, module, slot;
  /* Numeric fields follow positional inputs. Track each final assignment
     separately so reads within a method observe earlier writes. */
  unsigned receiver, prepend, fields;
  unsigned keys[ZX_PACK_FIELDS], writes[ZX_PACK_FIELDS];
  ZxPackStep steps[ZX_PACK_STEPS];
} ZxPackedLeaf;

typedef struct {
  unsigned kind, id;
} ZxPackValue;

enum {
  PACK_VECTOR = 256,
  PACK_NAMES,
  PACK_CONSTANT,
  PACK_GLOBAL,
  PACK_CAPTURE,
  PACK_RECEIVER,
  PACK_STRING
};

static inline int zx_pack_literal(const ZxPackedLeaf *leaf, ZxPackValue v, double x) {
  return v.kind == PACK_CONSTANT &&
         zx_scalar_constant(leaf->steps[v.id - ZX_PACK_INPUTS].bits) == x;
}

static inline int zx_pack_numeric(ZxPackValue v) {
  return v.kind == PACK_CONSTANT || v.kind == ZX_NUMBER;
}

/* Ordinary dynamic functions use positional arguments rather than a packed
   binding vector. Prove the same bounded arithmetic representation, without
   borrowing captures, invoking coercions or following property dispatch. The
   caller separately guards the actual wrapper, receiver and numeric fields. */
static inline int zx_analyze_positional_call(const ZxProgram *p, const ZxFunction *f,
                                             unsigned receiver, ZxPackedLeaf *leaf) {
  if (!f->code || f->captures || f->arity <= receiver || f->arity > ZX_PACK_ARGS ||
      f->result != 255 || f->length > 160 || f->registers > ZX_PACK_REGS) {
    return 0;
  }
  for (unsigned i = 0; i < f->arity; ++i) {
    if (f->parameters[i] != 255) {
      return 0;
    }
  }
  ZxPackValue v[ZX_PACK_REGS] = {0}, fields[ZX_PACK_FIELDS];
  *leaf = (ZxPackedLeaf){.arity = f->arity, .receiver = receiver};
  for (unsigned pc = 0; pc < f->length; ++pc) {
    const ZxInstruction *ins = f->code + pc;
    const uint32_t *a = ins->args;
    if (ins->op == ZX_OP_LINE) {
      continue;
    }
    if (!ins->count || a[0] >= f->registers) {
      return 0;
    }
    ZxPackValue out = {0};
    switch (ins->op) {
    case ZX_OP_ARGUMENT:
      if (ins->count != 2 || a[1] >= f->arity) {
        return 0;
      }
      out = (ZxPackValue){receiver && !a[1] ? PACK_RECEIVER : ZX_NUMBER, a[1]};
      break;
    case ZX_OP_MOVE:
      if (ins->count != 2 || a[1] >= f->registers) {
        return 0;
      }
      out = v[a[1]];
      break;
    case ZX_OP_UNDEFINED:
      break;
    case ZX_OP_STRING:
      if (ins->count != 2 || a[1] >= p->string_count) {
        return 0;
      }
      out = (ZxPackValue){PACK_STRING, a[1]};
      break;
    case ZX_OP_NUMBER:
      if (ins->count != 3 || leaf->count == ZX_PACK_STEPS) {
        return 0;
      }
      out = (ZxPackValue){PACK_CONSTANT, ZX_PACK_INPUTS + leaf->count};
      leaf->steps[leaf->count++] =
          (ZxPackStep){a[1] | (uint64_t)a[2] << 32, ZX_PACK_CONST, 0, 0};
      break;
    case ZX_OP_GET: {
      if (ins->count != 3 || a[1] >= f->registers || a[2] >= f->registers ||
          v[a[1]].kind != PACK_RECEIVER || v[a[2]].kind != PACK_STRING) {
        return 0;
      }
      unsigned i = 0, key = v[a[2]].id;
      while (i < leaf->fields && leaf->keys[i] != key) {
        ++i;
      }
      if (i == leaf->fields) {
        if (i == ZX_PACK_FIELDS) {
          return 0;
        }
        leaf->keys[leaf->fields++] = key;
        fields[i] = (ZxPackValue){ZX_NUMBER, ZX_PACK_ARGS + i};
      }
      out = fields[i];
      break;
    }
    case ZX_OP_SET: {
      /* Receiver-field stores mirror the packed wrapper's proof: the key is
         a literal string on the receiver and the value stays numeric. A
         later read of the same field aliases the written value. */
      if (ins->count != 4 || a[1] >= f->registers || a[2] >= f->registers ||
          v[a[0]].kind != PACK_RECEIVER || v[a[1]].kind != PACK_STRING ||
          !zx_pack_numeric(v[a[2]])) {
        return 0;
      }
      unsigned i = 0, key = v[a[1]].id;
      while (i < leaf->fields && leaf->keys[i] != key) {
        ++i;
      }
      if (i == leaf->fields) {
        if (i == ZX_PACK_FIELDS) {
          return 0;
        }
        leaf->keys[leaf->fields++] = key;
      }
      fields[i] = v[a[2]];
      leaf->writes[i] = v[a[2]].id + 1;
      continue;
    }
    case ZX_OP_BINARY: {
      if (ins->count != 4 || a[1] > ZX_GUARD_GE || a[1] == 5 || a[2] >= f->registers ||
          a[3] >= f->registers || !zx_pack_numeric(v[a[2]]) ||
          !zx_pack_numeric(v[a[3]]) || leaf->count == ZX_PACK_STEPS) {
        return 0;
      }
      unsigned op = a[1] < 4    ? ZX_TRACE_PLAIN + a[1]
                    : a[1] == 4 ? ZX_TRACE_REMAINDER
                                : a[1];
      out = (ZxPackValue){zx_guard_comparison(op) ? ZX_BOOLEAN : ZX_NUMBER,
                          ZX_PACK_INPUTS + leaf->count};
      leaf->steps[leaf->count++] = (ZxPackStep){0, op, v[a[2]].id, v[a[3]].id};
      break;
    }
    case ZX_OP_RETURN:
      if (ins->count != 1 || pc + 1 != f->length ||
          (!zx_pack_numeric(v[a[0]]) && v[a[0]].kind != ZX_BOOLEAN)) {
        return 0;
      }
      leaf->result = v[a[0]].id;
      leaf->type = v[a[0]].kind == ZX_BOOLEAN ? ZX_BOOLEAN : ZX_NUMBER;
      return 1;
    default:
      return 0;
    }
    v[a[0]] = out;
  }
  return 0;
}

static inline int zx_analyze_pack(const ZxProgram *p, const ZxFunction *f,
                                  ZxPackedLeaf *leaf) {
  if (!f->code || f->arity != 1 ||
      (f->parameters[0] != 255 && f->parameters[0] != ZX_ARRAY) ||
      f->result == ZX_RESULT_PACK || f->result == ZX_RESULT_ASYNC || f->length > 160 ||
      f->registers > ZX_PACK_REGS) {
    return 0;
  }
  ZxPackValue v[ZX_PACK_REGS] = {0}, before[ZX_PACK_REGS];
  unsigned branch = 0, next = 0;
  ZxPackValue fields[ZX_PACK_FIELDS];
  *leaf = (ZxPackedLeaf){0};
  for (unsigned pc = 0; pc < f->length; pc++) {
    if (next && pc >= next) {
      return 0;
    }
    const ZxInstruction *instr = &f->code[pc];
    const uint32_t *a = instr->args;
    if (!instr->count) {
      return 0;
    }
    if (instr->op == ZX_OP_LINE) {
      continue;
    }
    if (a[0] >= f->registers) {
      return 0;
    }
    ZxPackValue out = {0};
    switch (instr->op) {
    case ZX_OP_ARGUMENT:
      if (a[1]) {
        return 0;
      }
      out.kind = PACK_VECTOR;
      break;
    case ZX_OP_MOVE:
      if (a[1] >= f->registers) {
        return 0;
      }
      out = v[a[1]];
      break;
    case ZX_OP_UNDEFINED:
      break;
    case ZX_OP_STRING:
      if (a[1] >= p->string_count) {
        return 0;
      }
      out = (ZxPackValue){PACK_STRING, a[1]};
      break;
    case ZX_OP_NULL:
      out.kind = ZX_NULL;
      break;
    case ZX_OP_CAPTURE_GET:
      if (a[1] >= f->captures || a[1] >= 64) {
        return 0;
      }
      leaf->captures |= UINT64_C(1) << a[1];
      out = (ZxPackValue){PACK_CAPTURE, a[1]};
      break;
    case ZX_OP_GLOBAL_GET:
      if (a[1] >= p->module_count || a[2] >= p->modules[a[1]].slots) {
        return 0;
      }
      out = (ZxPackValue){PACK_GLOBAL, pc};
      break;
    case ZX_OP_NUMBER:
      if (leaf->count == ZX_PACK_STEPS) {
        return 0;
      }
      out = (ZxPackValue){PACK_CONSTANT, ZX_PACK_INPUTS + leaf->count};
      leaf->steps[leaf->count++] =
          (ZxPackStep){a[1] | (uint64_t)a[2] << 32, ZX_PACK_CONST, 0, 0};
      break;
    case ZX_OP_ARRAY:
      if (instr->count > ZX_PACK_ARGS + 1) {
        return 0;
      }
      for (unsigned i = 1; i < instr->count; i++) {
        if (a[i] >= f->registers) {
          return 0;
        }
      }
      out = (ZxPackValue){PACK_NAMES, instr->count - 1};
      break;
    case ZX_OP_METHOD:
      if (leaf->arity || leaf->receiver || instr->count != 4 || a[1] >= f->registers ||
          a[2] >= p->string_count || a[3] >= f->registers ||
          v[a[1]].kind != PACK_VECTOR || v[a[3]].kind != PACK_CAPTURE) {
        return 0;
      }
      leaf->receiver = v[a[3]].id + 1;
      leaf->prepend = a[2];
      break;
    case ZX_OP_SET:
    case ZX_OP_GET: {
      int store = instr->op == ZX_OP_SET;
      if (!leaf->arity || a[1] >= f->registers || a[2] >= f->registers) {
        return 0;
      }
      unsigned object = store ? 0 : 1;
      if (v[a[object]].kind == PACK_RECEIVER) {
        ZxPackValue key = v[a[object + 1]];
        if (key.kind != PACK_STRING) {
          return 0;
        }
        unsigned i = 0;
        while (i < leaf->fields && leaf->keys[i] != key.id) {
          i++;
        }
        if (i == leaf->fields) {
          if (i == ZX_PACK_FIELDS) {
            return 0;
          }
          leaf->keys[leaf->fields++] = key.id;
          fields[i] = (ZxPackValue){ZX_NUMBER, ZX_PACK_ARGS + i};
        }
        if (store) {
          if (!zx_pack_numeric(v[a[2]])) {
            return 0;
          }
          fields[i] = v[a[2]];
          leaf->writes[i] = fields[i].id + 1;
          continue;
        }
        out = fields[i];
        break;
      }
      if (store || v[a[1]].kind != PACK_VECTOR) {
        return 0;
      }
      unsigned i = 0;
      while (i < leaf->arity && !zx_pack_literal(leaf, v[a[2]], i)) {
        i++;
      }
      if (i == leaf->arity) {
        return 0;
      }
      out = (ZxPackValue){!i && leaf->receiver ? PACK_RECEIVER : ZX_NUMBER, i};
      break;
    }
    case ZX_OP_GUARDED:
      for (unsigned i = 2; i < instr->count; i++) {
        if (a[i] >= f->registers) {
          return 0;
        }
      }
      if (a[1] == ZX_GUARD_POSITIONAL && instr->count == 10) {
        if (leaf->arity || v[a[3]].kind != PACK_VECTOR || v[a[4]].kind != PACK_NAMES ||
            !v[a[4]].id || !zx_pack_literal(leaf, v[a[6]], v[a[4]].id) ||
            !zx_pack_literal(leaf, v[a[8]], 0) || !zx_pack_literal(leaf, v[a[9]], 0)) {
          return 0;
        }
        leaf->arity = v[a[4]].id;
        out.kind = PACK_VECTOR;
      } else if (a[1] == ZX_GUARD_TRUTH && instr->count == 4 &&
                 v[a[3]].kind == ZX_BOOLEAN) {
        out = v[a[3]];
      } else if (zx_guard_unary(a[1]) && instr->count == 4 &&
                 (zx_pack_numeric(v[a[3]]) || v[a[3]].kind == ZX_BOOLEAN) &&
                 leaf->count < ZX_PACK_STEPS) {
        unsigned input = v[a[3]].id;
        out = (ZxPackValue){ZX_NUMBER, ZX_PACK_INPUTS + leaf->count};
        leaf->steps[leaf->count++] = (ZxPackStep){0, a[1], input, input};
      } else if ((a[1] <= ZX_GUARD_GE || zx_guard_bits(a[1])) && instr->count == 6 &&
                 zx_pack_numeric(v[a[4]]) && zx_pack_numeric(v[a[5]]) &&
                 leaf->count < ZX_PACK_STEPS) {
        out = (ZxPackValue){zx_guard_comparison(a[1]) ? ZX_BOOLEAN : ZX_NUMBER,
                            ZX_PACK_INPUTS + leaf->count};
        leaf->steps[leaf->count++] = (ZxPackStep){0, a[1], v[a[4]].id, v[a[5]].id};
      } else {
        return 0;
      }
      break;
    case ZX_OP_BRANCH:
      /* A single-entry arm must return before its false successor. Restore
         the aliases from before the branch when analyzing that successor. */
      if (leaf->receiver || !leaf->arity || next || v[a[0]].kind != ZX_BOOLEAN ||
          a[1] <= pc + 1 || a[1] >= f->length || leaf->count >= ZX_PACK_STEPS) {
        return 0;
      }
      memcpy(before, v, sizeof v);
      branch = leaf->count++;
      next = a[1];
      leaf->conditional = 1;
      leaf->steps[branch] = (ZxPackStep){0, ZX_PACK_IF, v[a[0]].id, 0};
      continue;
    case ZX_OP_CALL: {
      /* A live binding guard at entry proves that this is a self call for
         the entire side-effect-free computation, even after rebinding. */
      if (!leaf->conditional || instr->count != leaf->arity + 2 ||
          a[1] >= f->registers || v[a[1]].kind != PACK_GLOBAL ||
          leaf->count >= ZX_PACK_STEPS) {
        return 0;
      }
      const uint32_t *global = f->code[v[a[1]].id].args;
      if (leaf->recursive && (leaf->module != global[1] || leaf->slot != global[2])) {
        return 0;
      }
      leaf->recursive = 1;
      leaf->module = global[1];
      leaf->slot = global[2];
      uint64_t inputs = 0;
      for (unsigned k = 0; k < leaf->arity; k++) {
        if (a[k + 2] >= f->registers || !zx_pack_numeric(v[a[k + 2]])) {
          return 0;
        }
        inputs |= (uint64_t)v[a[k + 2]].id << (8 * k);
      }
      out = (ZxPackValue){ZX_NUMBER, ZX_PACK_INPUTS + leaf->count};
      leaf->steps[leaf->count++] = (ZxPackStep){inputs, ZX_PACK_SELF, 0, 0};
      break;
    }
    case ZX_OP_RETURN:
      if (leaf->conditional && !zx_pack_numeric(v[a[0]])) {
        return 0;
      }
      if (next) {
        if (pc + 1 != next || leaf->count >= ZX_PACK_STEPS) {
          return 0;
        }
        leaf->steps[leaf->count++] = (ZxPackStep){0, ZX_PACK_RETURN, v[a[0]].id, 0};
        leaf->steps[branch].right = leaf->count;
        memcpy(v, before, sizeof v);
        next = 0;
        continue;
      }
      if (leaf->receiver && !leaf->fields) {
        return 0;
      }
      if (leaf->receiver && v[a[0]].kind == ZX_NULL) {
        leaf->type = ZX_NULL;
        return 1;
      }
      if (!leaf->arity || (!zx_pack_numeric(v[a[0]]) && v[a[0]].kind != ZX_BOOLEAN)) {
        return 0;
      }
      leaf->result = v[a[0]].id;
      leaf->type = v[a[0]].kind == ZX_BOOLEAN ? ZX_BOOLEAN : ZX_NUMBER;
      return 1;
    default:
      return 0;
    }
    v[a[0]] = out;
  }
  return 0;
}

/* Python's public rest wrapper supplies one private Array to its positional
   binder. Reuse that proof only for a straight numeric computation: receiver
   fields, branches and self calls require their separate entry protocols.
   The runtime still checks the exact wrapper mode, logical arity and captured
   metadata cells before using this body through a direct numeric call. */
static inline int zx_analyze_call(const ZxProgram *p, const ZxFunction *f,
                                  unsigned receiver, ZxPackedLeaf *leaf) {
  if (zx_analyze_positional_call(p, f, receiver, leaf)) {
    return 1;
  }
  if (receiver || f->arity != 1 || f->parameters[0] != ZX_ARRAY || f->result != 255 ||
      !zx_analyze_pack(p, f, leaf) || leaf->receiver || leaf->fields ||
      leaf->conditional || leaf->recursive) {
    return 0;
  }
  return 1;
}

/* Python's $bindMethod helper emits one canonical private rest binder: it
   reads the definition wrapper and the bound self from two captures, flags
   the wrapper call as a spread of the private argument array, and returns
   the wrapped result. Recognize that exact emitted sequence so unrelated
   spread bodies never take the bound-member protocol. */
static inline int zx_rest_binder(const ZxFunction *f) {
  if (!f->code || f->arity != 1 || f->parameters[0] != ZX_ARRAY || f->captures != 2 ||
      f->result != 255 || f->length != 8) {
    return 0;
  }
  static const unsigned char ops[8] = {
      ZX_OP_ARGUMENT, ZX_OP_UNDEFINED, ZX_OP_CAPTURE_GET, ZX_OP_CAPTURE_GET,
      ZX_OP_BOOLEAN,  ZX_OP_BOOLEAN,   ZX_OP_CALL_SPREAD, ZX_OP_RETURN};
  static const uint32_t counts[8] = {2, 1, 2, 2, 2, 2, 6, 1};
  static const uint32_t words[8][6] = {
      {0, 0}, {1}, {2, 0}, {3, 1}, {4, 0}, {5, 1}, {6, 2, 3, 4, 0, 5}, {6}};
  for (unsigned pc = 0; pc < 8; ++pc) {
    const ZxInstruction *ins = f->code + pc;
    if (ins->op != ops[pc] || ins->count != counts[pc]) {
      return 0;
    }
    for (unsigned i = 0; i < counts[pc]; ++i) {
      if (ins->args[i] != words[pc][i]) {
        return 0;
      }
    }
  }
  return 1;
}

/* A miss can restart ordinary binding because these steps neither allocate
   nor observe any effects. Limit native stack space independently of VM depth. */
static inline int zx_eval_pack(const ZxPackedLeaf *leaf, const double *args,
                               unsigned depth, double *number, ZxValue **slots) {
  if (!depth) {
    return 0;
  }
  double v[ZX_PACK_INPUTS + ZX_PACK_STEPS];
  memcpy(v, args, leaf->arity * sizeof *args);
  for (unsigned i = 0; i < leaf->fields; ++i) {
    v[ZX_PACK_ARGS + i] = slots[i]->number;
  }
  for (unsigned i = 0; i < leaf->count; i++) {
    const ZxPackStep *s = leaf->steps + i;
    double *dst = &v[ZX_PACK_INPUTS + i];
    if (s->op == ZX_PACK_CONST) {
      *dst = zx_scalar_constant(s->bits);
    } else if (s->op == ZX_PACK_IF) {
      if (!v[s->left]) {
        i = s->right - 1;
      }
    } else if (s->op == ZX_PACK_RETURN) {
      *number = v[s->left];
      return 1;
    } else if (s->op == ZX_PACK_SELF) {
      double nested[ZX_PACK_ARGS];
      for (unsigned k = 0; k < leaf->arity; k++) {
        nested[k] = v[(s->bits >> (8 * k)) & 255];
      }
      if (!zx_eval_pack(leaf, nested, depth - 1, dst, NULL)) {
        return 0;
      }
    } else if (!zx_guard_number(s->op, v[s->left], v[s->right], dst)) {
      return 0;
    }
  }
  for (unsigned i = 0; i < leaf->fields; ++i) {
    if (leaf->writes[i]) {
      slots[i]->number = v[leaf->writes[i] - 1];
    }
  }
  *number = leaf->type == ZX_NULL ? 0 : v[leaf->result];
  return 1;
}

static inline int zx_run_numeric_args(ZxRuntime *r, ZxValue closure,
                                      const ZxValue *args, size_t n,
                                      const ZxPackedLeaf *leaf, ZxValue *result) {
  unsigned first = leaf->receiver != 0;
  if (!zx_numeric_args(r, closure, args, n, leaf->arity - first, leaf->captures) ||
      (leaf->recursive &&
       !zx_numeric_binding(r, leaf->module, leaf->slot, closure.heap->function,
                           leaf->captures))) {
    return 0;
  }
  double inputs[ZX_PACK_ARGS], number;
  ZxValue *slots[ZX_PACK_FIELDS];
  if (first) {
    if (!zx_bound_numbers(r, closure, leaf->receiver - 1, leaf->prepend, leaf->keys,
                          leaf->fields, slots)) {
      return 0;
    }
    inputs[0] = 0;
  }
  for (unsigned i = first; i < leaf->arity; i++) {
    inputs[i] = args[i - first].number;
  }
  unsigned room = 512 - r->depth;
  if (!zx_eval_pack(leaf, inputs, room < ZX_PACK_DEPTH ? room : ZX_PACK_DEPTH, &number,
                    slots)) {
    return 0;
  }
  *result = (ZxValue){leaf->type, .number = number};
  return 1;
}

static inline int zx_run_pack(ZxRuntime *r, ZxValue closure, const ZxValue *args,
                              size_t n, const ZxPackedLeaf *leaf, ZxValue *result) {
  return !leaf->receiver && n == 1 && args[0].type == ZX_ARRAY && !args[0].heap->data &&
         !args[0].heap->array_prototype &&
         zx_run_numeric_args(r, closure, args[0].heap->items, args[0].heap->length,
                             leaf, result);
}
#endif
