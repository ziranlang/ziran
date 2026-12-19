/* Private numeric helpers in the linked frontend IR. A module can only be
 * entered through its published closures if no other module constructs one
 * of its functions or calls it directly. Require initialization to consist
 * entirely of unconditional function declarations and a final return. */
static uint32_t *private_bindings(const ZxProgram *p, uint32_t owner) {
  const ZxModule *m = &p->modules[owner];
  if (m->init >= p->function_count) {
    return NULL;
  }
  const ZxFunction *f = &p->functions[m->init];
  if (f->module != owner || f->length < 4 || f->length % 2 ||
      f->code[f->length - 2].op != ZX_OP_UNDEFINED ||
      f->code[f->length - 1].op != ZX_OP_RETURN) {
    return NULL;
  }
  uint32_t *map = slots(m->slots);
  for (uint32_t i = 0; i < f->length - 2; i += 2) {
    const ZxInstruction *make = f->code + i, *store = make + 1;
    if (make->op != ZX_OP_CLOSURE || make->count != 2 ||
        store->op != ZX_OP_GLOBAL_SET || store->args[0] != owner ||
        store->args[1] >= m->slots || store->args[2] != make->args[0] ||
        make->args[1] >= p->function_count || map[store->args[1]]) {
      free(map);
      return NULL;
    }
    map[store->args[1]] = make->args[1] + 1;
  }
  for (uint32_t i = 0; i < m->export_count; i++) {
    if (m->exports[i].slot < m->slots) {
      map[m->exports[i].slot] = 0;
    }
  }
  return map;
}

static void check_binding(Linkage *link, uint32_t caller, const ZxInstruction *op) {
  const ZxProgram *p = link->program;
  const uint32_t *a = op->args;
  if (op->op == ZX_OP_GLOBAL_SET && a[0] < p->module_count) {
    uint32_t *map = link->bindings[a[0]];
    if (map && caller != p->modules[a[0]].init && a[1] < p->modules[a[0]].slots) {
      map[a[1]] = 0;
    }
  } else if ((op->op == ZX_OP_CLOSURE || op->op == ZX_OP_DIRECT) &&
             a[1] < p->function_count) {
    uint32_t owner = p->functions[a[1]].module;
    if (owner < p->module_count && owner != p->functions[caller].module) {
      free(link->bindings[owner]);
      link->bindings[owner] = NULL;
    }
  }
}

enum {
  INLINE_REGISTERS = 32,
  INLINE_LENGTH = 32,
  INLINE_ARGUMENTS = 8,
  INLINE_BUDGET = 32
};

/* Values are SSA IDs plus one. First validate the entire straight-line body
 * with no output, then emit through the caller's normal expression table.
 * Count operations before reuse so the expansion bound is deterministic. */
static uint32_t numeric_body(Lower *l, const ZxFunction *f, const uint32_t *args,
                             uint32_t *budget) {
  uint32_t values[INLINE_REGISTERS] = {0}, cost = 0;
  for (uint32_t i = 0; i < f->length; i++) {
    const ZxInstruction *op = f->code + i;
    const uint32_t *a = op->args;
    if (!op->count || a[0] >= f->registers) {
      return 0;
    }
    switch (op->op) {
    case ZX_OP_LOCAL_GET:
      if (a[1] >= f->arity) {
        return 0;
      }
      values[a[0]] = args[a[1]];
      break;
    case ZX_OP_NUMBER:
      cost++;
      values[a[0]] = l ? EMIT(CONST, F64, a[1], a[2]) + 1 : 1;
      break;
    case ZX_OP_BINARY:
      if (a[1] > 4 || a[2] >= f->registers || a[3] >= f->registers || !values[a[2]] ||
          !values[a[3]]) {
        return 0;
      }
      cost++;
      values[a[0]] = l ? numeric_binary(l, a[1], values[a[2]], values[a[3]]) + 1 : 1;
      break;
    case ZX_OP_UNARY:
      if (a[1] != 1 || a[2] >= f->registers || !values[a[2]]) {
        return 0;
      }
      cost++;
      values[a[0]] = l ? EMIT(NEG, F64, values[a[2]] - 1) + 1 : 1;
      break;
    case ZX_OP_RETURN:
      if (!values[a[0]] || cost > *budget) {
        return 0;
      }
      if (l) {
        *budget -= cost;
      }
      return values[a[0]];
    default:
      return 0;
    }
  }
  return 0;
}

static int private_temporary(const Lower *l, uint32_t reg) {
  return l->uses[reg] == 1 && !l->named[reg] && !l->flow[reg] && l->spill[reg] == NONE;
}

/* Consume a global read, one private local read per argument and the call
 * together. No control-flow edge may enter the middle of the sequence. */
static uint32_t inline_number(Lower *l, uint32_t *pc, uint32_t *budget) {
  const ZxFunction *caller = l->fn;
  const ZxInstruction *get = caller->code + *pc;
  const uint32_t *a = get->args;
  const ZxProgram *p = l->link->program;
  const uint32_t *map = l->link->bindings[caller->module];
  if (!map || l->init || l->pack || a[1] != caller->module ||
      a[2] >= p->modules[a[1]].slots || !map[a[2]] || !private_temporary(l, a[0])) {
    return 0;
  }
  uint32_t id = map[a[2]] - 1;
  const ZxFunction *f = &p->functions[id];
  if (f->module != caller->module || f->captures || l->packs[id] ||
      f->result == ZX_RESULT_ASYNC || f->native || f->arity > INLINE_ARGUMENTS ||
      f->length > INLINE_LENGTH || f->registers > INLINE_REGISTERS ||
      caller->length - *pc < f->arity + 2) {
    return 0;
  }
  const ZxInstruction *call = get + f->arity + 1;
  if (l->blocks[*pc + f->arity + 1] != NONE || call->op != ZX_OP_CALL ||
      call->count != f->arity + 2 || call->args[1] != a[0]) {
    return 0;
  }
  uint32_t args[INLINE_ARGUMENTS] = {0};
  for (uint32_t k = 0; k < f->arity; k++) {
    const ZxInstruction *arg = get + k + 1;
    int local = arg->op == ZX_OP_LOCAL_GET;
    uint32_t number = local && !l->cell[arg->args[1]] ? l->local_numbers[arg->args[1]]
                      : arg->op == ZX_OP_MOVE         ? l->numbers[arg->args[1]]
                                                      : 0;
    if (l->blocks[*pc + k + 1] != NONE || (!local && arg->op != ZX_OP_MOVE) ||
        arg->args[0] != call->args[k + 2] || arg->args[0] == a[0] ||
        !private_temporary(l, arg->args[0]) || !number || parameter(f, k) != ZX01_F64) {
      return 0;
    }
    args[k] = number;
  }
  if (!numeric_body(NULL, f, args, budget)) {
    return 0;
  }
  *pc += f->arity + 1;
  return numeric_body(l, f, args, budget);
}
