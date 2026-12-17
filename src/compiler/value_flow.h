#ifndef ZIRAN_COMPILER_VALUE_FLOW_H
#define ZIRAN_COMPILER_VALUE_FLOW_H

/* A frame local that no closure and no debug hook can observe is an ordinary
 * value. Give it a register of its own so it flows between blocks like any
 * other value, including as a typed block parameter. Fixed positional
 * parameters enter those registers at the top of the body. */
typedef struct {
  ZxFunction fn;
  ZxInstruction *code;
  uint32_t *words;
} Promoted;

static const ZxFunction *promote_locals(const ZxFunction *f, int pack, Promoted *out) {
  if (!f->locals || !f->length || f->code[0].op == ZX_OP_LUA_DEBUG_INFO ||
      f->signature) {
    return f;
  }
  for (uint32_t k = 0; k < f->arity; k++) {
    if (typed_parameter(f, k)) {
      return f;
    }
  }
  unsigned char *keep = calloc(f->locals, 1);
  uint32_t *slot = slots(f->locals);
  if (!keep) {
    zx_error("out of memory");
  }
  int used = 0;
  size_t words = 0;
  for (uint32_t i = 0; i < f->length; i++) {
    const ZxInstruction *op = &f->code[i];
    words += op->count;
    switch (op->op) {
    case ZX_OP_LUA_DEBUG_SCOPE:
      free(keep);
      free(slot);
      return f;
    case ZX_OP_CELL_LOCAL:
      if (op->args[1] >= f->locals) {
        zx_error("ZX01 invalid local capture");
      }
      keep[op->args[1]] = 1;
      break;
    case ZX_OP_LOCAL_GET:
      used |= op->args[1] < f->locals;
      break;
    case ZX_OP_LOCAL_SET:
    case ZX_OP_LOCAL_NEW:
      used |= op->args[0] < f->locals;
      break;
    default:
      break;
    }
  }
  uint32_t promoted = 0, prologue = 0;
  for (uint32_t k = 0; used && k < f->locals; k++) {
    if (!keep[k] && (k >= f->arity || !pack)) {
      slot[k] = f->registers + promoted++;
      prologue += k < f->arity;
    } else {
      slot[k] = NONE;
    }
  }
  free(keep);
  if (!promoted) {
    free(slot);
    return f;
  }
  if (f->registers > UINT32_MAX - promoted || f->length > UINT32_MAX - prologue) {
    zx_error("ZX01 function too large");
  }
  out->fn = *f;
  out->fn.registers = f->registers + promoted;
  out->fn.length = f->length + prologue;
  out->code = calloc(out->fn.length, sizeof *out->code);
  out->words = calloc(words + 2 * (size_t)prologue + 1, sizeof *out->words);
  if (!out->code || !out->words) {
    zx_error("out of memory");
  }
  uint32_t *next = out->words, at = 0;
  for (uint32_t k = 0; k < f->arity; k++) {
    if (slot[k] != NONE) {
      next[0] = slot[k];
      next[1] = k;
      out->code[at++] = (ZxInstruction){ZX_OP_ARGUMENT, 2, next};
      next += 2;
    }
  }
  for (uint32_t i = 0; i < f->length; i++) {
    const ZxInstruction *op = &f->code[i];
    ZxInstruction *copy = &out->code[prologue + i];
    *copy = (ZxInstruction){op->op, op->count, next};
    if (op->count) {
      memcpy(next, op->args, op->count * sizeof *next);
    }
    next += op->count;
    uint32_t *a = copy->args;
    switch (op->op) {
    case ZX_OP_JUMP:
      a[0] += prologue;
      break;
    case ZX_OP_BRANCH:
      a[1] += prologue;
      break;
    case ZX_OP_LOCAL_GET:
      if (a[1] < f->locals && slot[a[1]] != NONE) {
        copy->op = ZX_OP_MOVE;
        a[1] = slot[a[1]];
      }
      break;
    case ZX_OP_LOCAL_SET:
    case ZX_OP_LOCAL_NEW:
      if (a[0] < f->locals && slot[a[0]] != NONE) {
        copy->op = ZX_OP_MOVE;
        a[0] = slot[a[0]];
      }
      break;
    default:
      break;
    }
  }
  free(slot);
  out->fn.code = out->code;
  return &out->fn;
}

static uint32_t parameter(const ZxFunction *fn, uint32_t k);

/* The f64 or bool result a dynamic-language operation proves from its own
 * semantics or from its inputs' proofs, or V3_DYN. lower_function emits
 * exactly these as typed values, so a proof never outlives its value. */
static uint32_t inferred_type(const Lower *l, const ZxInstruction *op,
                              const unsigned char *state) {
  const uint32_t *a = op->args;
  switch (op->op) {
  case ZX_OP_NUMBER:
    return V3_F64;
  case ZX_OP_BOOLEAN:
    return V3_BOOL;
  case ZX_OP_ARGUMENT:
    if (!l->pack && a[1] < l->fn->arity) {
      uint32_t type = parameter(l->fn, a[1]);
      return type == V3_F64 || type == V3_BOOL ? type : V3_DYN;
    }
    return V3_DYN;
  case ZX_OP_BINARY:
    /* JavaScript comparisons always return bool, whatever the operands.
     * + can concatenate and the other arithmetic can produce BigInt, so
     * they need both inputs proved. Only + - * / % lower to f64 operations;
     * exponent and bitwise results stay dynamic values. */
    if (a[1] >= 6 && a[1] <= 11) {
      return V3_BOOL;
    }
    return a[1] <= 4 && state[a[2]] == V3_F64 && state[a[3]] == V3_F64 ? V3_F64
                                                                       : V3_DYN;
  case ZX_OP_LUA_ARITH:
    /* With both operands numbers no metamethod can run, so a returning op
     * is a number; otherwise __add and friends may return anything. */
    return a[1] <= ZX_LUA_DIV && state[a[2]] == V3_F64 && state[a[3]] == V3_F64
               ? V3_F64
               : V3_DYN;
  case ZX_OP_LUA_COMPARE:
    return a[1] <= ZX_LUA_GE && state[a[2]] == V3_F64 && state[a[3]] == V3_F64 ? V3_BOOL
                                                                               : V3_DYN;
  case ZX_OP_LUA_UNARY:
    /* Unary minus dispatches __unm on an unproved operand; not is a plain
     * truth test with no metamethod. */
    return a[1] == ZX_LUA_NOT                            ? V3_BOOL
           : a[1] == ZX_LUA_UNM && state[a[2]] == V3_F64 ? V3_F64
                                                         : V3_DYN;
  case ZX_OP_UNARY:
    /* not is bool and unary plus coerces to number whatever the operand;
     * unary minus can negate a BigInt, so it needs its input proved. */
    return a[1] == 0                            ? V3_BOOL
           : a[1] == 2                          ? V3_F64
           : a[1] == 1 && state[a[2]] == V3_F64 ? V3_F64
                                                : V3_DYN;
  case ZX_OP_LUA_TEST:
    return V3_BOOL;
  default:
    return V3_DYN;
  }
}
#endif
