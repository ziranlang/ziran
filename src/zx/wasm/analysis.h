#ifndef ZIRAN_ZX_WASM_ANALYSIS_H
#define ZIRAN_ZX_WASM_ANALYSIS_H
/* What each instruction reads and writes, the blocks between jumps, and the form
   every register has and needs at each point. */
#include "work.h"

typedef struct {
  uint32_t reg, form;
  int writes;
} Result;

static void reads(Work *w, uint32_t reg, uint32_t mask) {
  if (!grow((void **)&w->reads, w->read_count, &w->read_size, sizeof *w->reads)) {
    w->failed = 1;
    return;
  }
  w->reads[w->read_count++] = (Read){reg, mask};
}

static unsigned known(const Work *w, uint32_t reg) {
  unsigned form = w->state[reg];
  return form == NONE ? ANY : form;
}

/* Read a register in the form it already has. */
static void reads_known(Work *w, uint32_t reg) {
  reads(w, reg, BIT(known(w, reg)));
}

static void reads_frame(Work *w, uint32_t from, uint32_t skip) {
  const ZxInstruction *i = w->f->code + w->now;
  for (uint32_t k = from; k < i->count; k++) {
    if (k != skip) {
      reads(w, i->args[k], BIT(ANY));
    }
  }
}

static unsigned slot_form(const Work *w, uint32_t module, uint32_t slot) {
  const ZxModule *m = w->m->r->program.modules + module;
  return m->types ? form_of(m->types[slot]) : ANY;
}

static unsigned parameter_form(const Work *w, uint32_t index) {
  if (w->typed) {
    return form_of(w->f->types[index]);
  }
  if (index < w->f->arity && w->f->parameters[index] == ZX_NUMBER) {
    return FLOAT;
  }
  if (index < w->f->arity && w->f->parameters[index] == ZX_BOOLEAN) {
    return TRUTH;
  }
  return ANY;
}

static unsigned literal_form(const Work *w, const uint32_t *a, uint32_t pc) {
  uint64_t bits = (uint64_t)a[1] | ((uint64_t)a[2] << 32);
  double value;
  memcpy(&value, &bits, sizeof value);
  if (w->f->types && w->f->types[w->f->arity + 1 + pc] == ZX01_I32) {
    return value < 0x1p31 ? WORD : UNSIGNED;
  }
  if (value >= 0 && value < 0x1p31 && (double)(int32_t)value == value &&
      !(bits >> 63)) {
    return WORD;
  }
  return FLOAT;
}

/* A typed function whose arguments are known to fit. */
static uint32_t direct_target(Work *w, const ZxInstruction *i) {
  const ZxFunction *callee = w->m->r->program.functions + i->args[1];
  if (i->count != callee->arity + 2) {
    return UINT32_MAX;
  }
  uint32_t target = typed_function(w->m, i->args[1]);
  if (target == UINT32_MAX || w->typed) {
    return target;
  }
  for (uint32_t k = 0; k < callee->arity; k++) {
    unsigned has = known(w, i->args[k + 2]), want = form_of(callee->types[k]);
    if (!(has == want || (want == UNSIGNED && has == WORD) ||
          (want == FLOAT && numeric(has)))) {
      return UINT32_MAX;
    }
  }
  return target;
}

/* The slot of a local that no cell holds, or UINT32_MAX. */
static uint32_t local_slot(const Work *w, uint32_t index) {
  return index < w->f->locals && !w->captured[index] ? w->f->registers + index
                                                     : UINT32_MAX;
}

/* Read a register that only the general way needs in the frame. That way puts
   it there itself, see settle(). */
static void reads_rarely(Work *w, uint32_t reg) {
  if (w->names[reg]) {
    reads(w, reg, BIT(NAMED));
  } else {
    reads_known(w, reg);
  }
  w->touched[reg] = 1;
}

/* Follow the constant texts after an instruction that writes RESULT. */
static void follow_names(Work *w, const ZxInstruction *i, Result result) {
  uint32_t name = i->op == ZX_OP_STRING ? i->args[1] + 1
                  : i->op == ZX_OP_MOVE ? w->names[i->args[1]]
                                        : 0;
  if (i->op == ZX_OP_CLEAR) {
    memset(w->names + i->args[0], 0, i->args[1] * sizeof *w->names);
  } else if (result.writes && result.reg < w->f->registers) {
    w->names[result.reg] = name;
  }
}

/* Record the reads of the instruction at w->now and return what it writes. */
static Result effect(Work *w) {
  uint32_t pc = w->now;
  const ZxInstruction *i = w->f->code + pc;
  const uint32_t *a = i->args;
  switch (i->op) {
  case ZX_OP_LINE:
  case ZX_OP_JUMP:
  case ZX_OP_CLEAR:
    return (Result){0, 0, 0};
  case ZX_OP_UNDEFINED:
    return (Result){a[0], ANY, !w->typed};
  case ZX_OP_NULL:
  case ZX_OP_STRING:
  case ZX_OP_CAPTURE_GET:
    return (Result){a[0], ANY, 1};
  case ZX_OP_LOCAL_GET: {
    uint32_t slot = local_slot(w, a[1]);
    if (slot == UINT32_MAX) {
      return (Result){a[0], ANY, 1};
    }
    reads_known(w, slot);
    return (Result){a[0], known(w, slot), 1};
  }
  case ZX_OP_NUMBER:
    return (Result){a[0], literal_form(w, a, pc), 1};
  case ZX_OP_BOOLEAN:
    return (Result){a[0], TRUTH, 1};
  case ZX_OP_TYPED_CONST:
    return (Result){a[0], a[1] == ZX01_I32 && a[2] < 0x80000000u ? WORD : form_of(a[1]),
                    1};
  case ZX_OP_MOVE:
    reads_known(w, a[1]);
    return (Result){a[0], known(w, a[1]), 1};
  case ZX_OP_LOCAL_SET:
  case ZX_OP_LOCAL_NEW: {
    uint32_t slot = local_slot(w, a[0]);
    if (slot != UINT32_MAX) {
      reads_known(w, a[1]);
      return (Result){slot, known(w, a[1]), 1};
    }
    if (i->op == ZX_OP_LOCAL_SET) {
      reads(w, a[1], BIT(ANY));
    } else {
      reads_known(w, a[1]);
    }
    return (Result){0, 0, 0};
  }
  case ZX_OP_CAPTURE_SET:
    reads_known(w, a[1]);
    return (Result){0, 0, 0};
  case ZX_OP_GLOBAL_GET:
    return (Result){a[0], slot_form(w, a[1], a[2]), 1};
  case ZX_OP_GLOBAL_SET:
    reads_known(w, a[2]);
    return (Result){0, 0, 0};
  case ZX_OP_ARGUMENT:
    return (Result){a[0], parameter_form(w, a[1]), 1};
  case ZX_OP_I32_ARGUMENT:
    return (Result){a[0], UNSIGNED, 1};
  case ZX_OP_TYPED_ARGUMENT:
    return (Result){a[0], form_of(a[2]), 1};
  case ZX_OP_BRANCH:
    reads_known(w, a[0]);
    return (Result){0, 0, 0};
  case ZX_OP_RETURN:
    if (w->typed) {
      if (w->f->types[w->f->arity]) {
        reads_known(w, a[0]);
      }
    } else {
      reads(w, a[0], BIT(ANY));
    }
    return (Result){0, 0, 0};
  case ZX_OP_THROW:
    reads(w, a[0], BIT(ANY));
    return (Result){0, 0, 0};
  case ZX_OP_ARITH: {
    unsigned x = known(w, a[2]), y = known(w, a[3]);
    if (w->typed || (numeric(x) && numeric(y))) {
      reads_known(w, a[2]);
      reads_known(w, a[3]);
      return (Result){a[0],
                      a[1] <= 5    ? FLOAT
                      : a[1] <= 11 ? TRUTH
                      : a[1] == 17 ? UNSIGNED
                                   : SIGNED,
                      1};
    }
    reads_frame(w, 2, 4);
    /* The short way computes with a known number as it is. */
    if (numeric(x)) {
      reads_known(w, a[2]);
    }
    if (numeric(y)) {
      reads_known(w, a[3]);
    }
    return (Result){a[0], a[1] == 6 || a[1] == 7 ? TRUTH : ANY, 1};
  }
  case ZX_OP_UNARY: {
    unsigned x = known(w, a[2]);
    if (!a[1]) {
      reads_known(w, a[2]);
      return (Result){a[0], TRUTH, 1};
    }
    if (numeric(x) || w->typed) {
      reads_known(w, a[2]);
      return (Result){a[0], a[1] == 1 ? FLOAT : a[1] == 3 ? SIGNED : x, 1};
    }
    reads_frame(w, 2, 3);
    return (Result){a[0], ANY, 1};
  }
  case ZX_OP_I32:
    reads_known(w, a[3]);
    if (a[1] != ZX01_CONVERT && a[1] != ZX01_NEG) {
      reads_known(w, a[4]);
    }
    return (Result){a[0],
                    a[1] == ZX01_COMPARE                ? TRUTH
                    : a[1] == ZX01_CONVERT && a[2] == 3 ? SIGNED
                                                        : UNSIGNED,
                    1};
  case ZX_OP_TYPED:
    reads_known(w, a[3]);
    if (a[2] != ZX01_NEG && !ZX01_FLOAT_UNARY(a[2])) {
      reads_known(w, a[4]);
    }
    return (Result){a[0], form_of(a[1]), 1};
  case ZX_OP_TYPED_COMPARE:
    reads_known(w, a[3]);
    reads_known(w, a[4]);
    return (Result){a[0], TRUTH, 1};
  case ZX_OP_TYPED_CONVERT:
    reads_known(w, a[4]);
    return (Result){a[0],
                    a[1] == 10 || (a[2] == ZX01_I32 && a[3] == ZX01_F64 && a[1] == 3)
                        ? (a[1] == 10 ? UNSIGNED : SIGNED)
                        : form_of(a[3]),
                    1};
  case ZX_OP_TYPED_SELECT: {
    unsigned form = join(known(w, a[2]), known(w, a[3]));
    reads_known(w, a[1]);
    reads(w, a[2], form == ANY ? BIT(ANY) : BIT(known(w, a[2])));
    reads(w, a[3], form == ANY ? BIT(ANY) : BIT(known(w, a[3])));
    return (Result){a[0], form, 1};
  }
  case ZX_OP_TYPED_UNBOX: {
    unsigned has = known(w, a[2]);
    if (a[1] == ZX01_BOOL ? has == TRUTH : numeric(has)) {
      reads_known(w, a[2]);
      return (Result){a[0], has, 1};
    }
    reads(w, a[2], BIT(ANY));
    return (Result){a[0], form_of(a[1]), 1};
  }
  case ZX_OP_TYPED_LOAD:
    if (a[1] == ZX_LOAD_VALUE) {
      reads(w, a[2], BIT(ANY));
      return (Result){a[0], ANY, 1};
    }
    reads_known(w, a[2]);
    return (Result){a[0], form_of(zx01_load_type(a[1])), 1};
  case ZX_OP_TYPED_STORE:
    if (a[0] == ZX_STORE_VALUE) {
      reads(w, a[1], BIT(ANY));
      reads(w, a[2], BIT(ANY));
    } else {
      reads_known(w, a[1]);
      reads_known(w, a[2]);
    }
    return (Result){0, 0, 0};
  case ZX_OP_TYPED_MEMORY: {
    uint32_t types[3], result;
    uint32_t n = zx01_memory_shape(a[1], types, &result);
    if (typed_operation(w->f, i)) {
      for (uint32_t k = 0; k < n; k++) {
        reads_known(w, a[k + 2]);
      }
      return (Result){a[0], UNSIGNED, result != ZX01_VOID};
    }
    reads_frame(w, 2, UINT32_MAX);
    return (Result){a[0], result == ZX01_DYN ? ANY : ANY, 1};
  }
  case ZX_OP_DIRECT: {
    const ZxFunction *callee = w->m->r->program.functions + a[1];
    if (direct_target(w, i) != UINT32_MAX) {
      for (uint32_t k = 2; k < i->count; k++) {
        reads_known(w, a[k]);
      }
      uint32_t type = callee->types[callee->arity];
      return (Result){a[0], type ? form_of(type) : ANY, type || !w->typed};
    }
    reads_frame(w, 2, UINT32_MAX);
    return (Result){a[0], ANY, 1};
  }
  case ZX_OP_SET:
    reads(w, a[0], BIT(ANY));
    reads_rarely(w, a[1]);
    reads_rarely(w, a[2]);
    return (Result){0, 0, 0};
  case ZX_OP_GET:
    reads(w, a[1], BIT(ANY));
    reads_rarely(w, a[2]);
    return (Result){a[0], ANY, 1};
  case ZX_OP_CALL:
  case ZX_OP_ARRAY:
  case ZX_OP_SPREAD_ARRAY:
  case ZX_OP_SPREAD_OBJECT:
  case ZX_OP_CALL_SPREAD:
  case ZX_OP_TRY:
  case ZX_OP_AWAIT:
    reads_frame(w, 1, UINT32_MAX);
    return (Result){a[0], ANY, 1};
  case ZX_OP_CLOSURE:
  case ZX_OP_GUARDED:
    reads_frame(w, 2, UINT32_MAX);
    return (Result){a[0], ANY, 1};
  case ZX_OP_OBJECT:
    for (uint32_t k = 2; k < i->count; k += 2) {
      reads(w, a[k], BIT(ANY));
    }
    return (Result){a[0], ANY, 1};
  case ZX_OP_METHOD:
  case ZX_OP_METHOD_SPREAD:
    reads_frame(w, 1, 2);
    return (Result){a[0], ANY, 1};
  case ZX_OP_BUILTIN:
  case ZX_OP_CELL_LOCAL:
  case ZX_OP_CELL_CAPTURE:
  case ZX_OP_RESOURCE:
  case ZX_OP_SERVICE:
  case ZX_OP_NATIVE:
  case ZX_OP_VALUE_SERVICE:
  case ZX_OP_VARARGS:
    return (Result){a[0], ANY, 1};
  default:
    w->failed = 1;
    return (Result){0, 0, 0};
  }
}

/* Whether the instruction can run a function of the program, which may suspend.
   Uses the forms before it. */
static int may_suspend(Work *w) {
  const ZxInstruction *i = w->f->code + w->now;
  const uint32_t *a = i->args;
  if (!w->suspends && !w->leaves) {
    return 0;
  }
  switch (i->op) {
  case ZX_OP_LINE:
  case ZX_OP_JUMP:
  case ZX_OP_BRANCH:
  case ZX_OP_RETURN:
  case ZX_OP_CLEAR:
  case ZX_OP_UNDEFINED:
  case ZX_OP_NULL:
  case ZX_OP_STRING:
  case ZX_OP_NUMBER:
  case ZX_OP_BOOLEAN:
  case ZX_OP_MOVE:
  case ZX_OP_GLOBAL_GET:
  case ZX_OP_GLOBAL_SET:
  case ZX_OP_CAPTURE_GET:
  case ZX_OP_CAPTURE_SET:
  case ZX_OP_LOCAL_NEW:
  case ZX_OP_LOCAL_GET:
  case ZX_OP_LOCAL_SET:
  case ZX_OP_ARGUMENT:
  case ZX_OP_I32_ARGUMENT:
  case ZX_OP_TYPED_ARGUMENT:
  case ZX_OP_TYPED_CONST:
  case ZX_OP_I32:
  case ZX_OP_TYPED:
  case ZX_OP_TYPED_COMPARE:
  case ZX_OP_TYPED_CONVERT:
    return 0;
  case ZX_OP_ARITH:
    return !(numeric(known(w, a[2])) && numeric(known(w, a[3])));
  case ZX_OP_UNARY:
    return a[1] && !numeric(known(w, a[2]));
  case ZX_OP_DIRECT:
    return direct_target(w, i) == UINT32_MAX;
  default:
    return 1;
  }
}

static int build_blocks(Work *w) {
  const ZxFunction *f = w->f;
  unsigned char *leader = calloc((size_t)f->length + 1, 1);
  w->block_at = calloc((size_t)f->length + 1, sizeof *w->block_at);
  if (!leader || !w->block_at) {
    free(leader);
    return 0;
  }
  leader[0] = leader[w->entry] = 1;
  uint32_t count = 0;
  for (uint32_t pc = 0; pc < f->length; pc++) {
    const ZxInstruction *i = f->code + pc;
    if (i->op == ZX_OP_JUMP) {
      leader[i->args[0]] = leader[pc + 1] = 1;
    } else if (i->op == ZX_OP_BRANCH) {
      leader[i->args[1]] = leader[pc + 1] = 1;
    } else if (i->op == ZX_OP_RETURN || i->op == ZX_OP_THROW) {
      leader[pc + 1] = 1;
    }
  }
  for (uint32_t pc = 0; pc < f->length; pc++) {
    count += leader[pc];
  }
  w->blocks = calloc((size_t)count + 1, sizeof *w->blocks);
  w->orders = calloc((size_t)count + 1, sizeof *w->orders);
  if (!w->blocks || !w->orders) {
    free(leader);
    return 0;
  }
  for (uint32_t pc = 0; pc < f->length; pc++) {
    if (leader[pc]) {
      w->blocks[w->block_count].start = pc;
      w->block_at[pc] = w->block_count++;
    }
    w->blocks[w->block_count - 1].end = pc + 1;
  }
  free(leader);
  for (uint32_t b = 0; b < w->block_count; b++) {
    Block *block = w->blocks + b;
    const ZxInstruction *last = f->code + block->end - 1;
    if (last->op == ZX_OP_JUMP) {
      block->next[block->count++] = w->block_at[last->args[0]];
    } else if (last->op == ZX_OP_BRANCH) {
      if (block->end == f->length) {
        return 0;
      }
      block->next[block->count++] = b + 1;
      block->next[block->count++] = w->block_at[last->args[1]];
    } else if (last->op != ZX_OP_RETURN && last->op != ZX_OP_THROW &&
               block->end < f->length) {
      block->next[block->count++] = b + 1;
    }
  }
  return 1;
}

/* Reverse postorder from ENTRY, then dominators after Cooper, Harvey and
   Kennedy. Returns 0 for a loop with two entries. */
static int order_blocks(Work *w, uint32_t entry) {
  uint32_t n = w->block_count, depth = 0;
  uint32_t *stack = malloc(((size_t)n + 1) * 2 * sizeof *stack);
  if (!stack) {
    return 0;
  }
  for (uint32_t b = 0; b < n; b++) {
    Block *block = w->blocks + b;
    block->reached = block->loop = 0;
    block->forward = 0;
    block->child = block->sibling = UINT32_MAX;
    block->dominator = UINT32_MAX;
  }
  w->order_count = 0;
  stack[0] = entry;
  stack[1] = 0;
  depth = 1;
  w->blocks[entry].reached = 1;
  while (depth) {
    uint32_t b = stack[2 * depth - 2], *k = stack + 2 * depth - 1;
    /* Visit the taken side last, so that it comes first in the order. */
    if (*k < w->blocks[b].count) {
      uint32_t next = w->blocks[b].next[w->blocks[b].count - 1 - (*k)++];
      if (!w->blocks[next].reached) {
        w->blocks[next].reached = 1;
        stack[2 * depth] = next;
        stack[2 * depth + 1] = 0;
        depth++;
      }
      continue;
    }
    w->orders[w->order_count++] = b;
    depth--;
  }
  free(stack);
  for (uint32_t i = 0, j = w->order_count - 1; i < j; i++, j--) {
    uint32_t b = w->orders[i];
    w->orders[i] = w->orders[j];
    w->orders[j] = b;
  }
  for (uint32_t i = 0; i < w->order_count; i++) {
    w->blocks[w->orders[i]].order = i;
  }
  w->blocks[entry].dominator = entry;
  for (int changed = 1; changed;) {
    changed = 0;
    for (uint32_t i = 0; i < w->order_count; i++) {
      uint32_t b = w->orders[i];
      if (w->blocks[b].dominator == UINT32_MAX) {
        continue;
      }
      for (uint32_t k = 0; k < w->blocks[b].count; k++) {
        Block *next = w->blocks + w->blocks[b].next[k];
        uint32_t x = b, y = next->dominator;
        if (y == UINT32_MAX) {
          next->dominator = b;
          changed = 1;
          continue;
        }
        while (x != y) {
          while (w->blocks[x].order > w->blocks[y].order) {
            x = w->blocks[x].dominator;
          }
          while (w->blocks[y].order > w->blocks[x].order) {
            y = w->blocks[y].dominator;
          }
        }
        if (next->dominator != x && w->blocks[b].next[k] != entry) {
          next->dominator = x;
          changed = 1;
        }
      }
    }
  }
  for (uint32_t i = 0; i < w->order_count; i++) {
    uint32_t b = w->orders[i];
    for (uint32_t k = 0; k < w->blocks[b].count; k++) {
      uint32_t next = w->blocks[b].next[k];
      if (w->blocks[next].order <= i) {
        uint32_t x = b;
        while (w->blocks[x].order > w->blocks[next].order) {
          x = w->blocks[x].dominator;
        }
        if (x != next) {
          return 0;
        }
        w->blocks[next].loop = 1;
      } else {
        w->blocks[next].forward++;
      }
    }
  }
  /* Children in descending order: the outermost label belongs to the last. */
  for (uint32_t i = 1; i < w->order_count; i++) {
    uint32_t b = w->orders[i];
    Block *parent = w->blocks + w->blocks[b].dominator;
    w->blocks[b].sibling = parent->child;
    parent->child = b;
  }
  return 1;
}

static int find_forms(Work *w) {
  const ZxFunction *f = w->f;
  size_t registers = w->slots;
  w->in = calloc((size_t)w->block_count * registers + 1, 1);
  w->live = calloc(((size_t)w->block_count + 1) * registers * sizeof(uint32_t) + 1, 1);
  w->state = calloc(registers + 1, 1);
  w->read_at = calloc((size_t)f->length + 1, sizeof *w->read_at);
  w->written = calloc((size_t)f->length + 1, sizeof *w->written);
  w->touched = calloc(registers + 1, 1);
  w->names = calloc(registers + 1, sizeof *w->names);
  if (!w->in || !w->live || !w->state || !w->read_at || !w->written || !w->touched ||
      !w->names) {
    return 0;
  }
  uint32_t pc;
  /* Every register starts as undefined in the frame. */
  unsigned char *first = w->in + (size_t)w->orders[0] * registers;
  memset(first, w->typed ? NONE : ANY, registers);
  for (uint32_t k = 0; !w->typed && k < f->arity; k++) {
    if (local_slot(w, k) != UINT32_MAX) {
      first[local_slot(w, k)] = (unsigned char)parameter_form(w, k);
    }
  }
  unsigned char *pending = calloc((size_t)w->block_count + 1, 1);
  if (!pending) {
    return 0;
  }
  pending[w->orders[0]] = 1;
  for (int changed = 1; changed && !w->failed;) {
    changed = 0;
    for (uint32_t i = 0; i < w->order_count; i++) {
      uint32_t b = w->orders[i];
      if (!pending[b]) {
        continue;
      }
      pending[b] = 0;
      changed = 1;
      memcpy(w->state, w->in + b * registers, registers);
      for (pc = w->blocks[b].start; pc < w->blocks[b].end; pc++) {
        w->now = pc;
        w->read_count = 0;
        Result result = effect(w);
        if (result.writes) {
          w->state[result.reg] = (unsigned char)result.form;
        }
        if (f->code[pc].op == ZX_OP_CLEAR && !w->typed) {
          memset(w->state + f->code[pc].args[0], ANY, f->code[pc].args[1]);
        }
      }
      for (uint32_t k = 0; k < w->blocks[b].count; k++) {
        uint32_t next = w->blocks[b].next[k];
        unsigned char *in = w->in + next * registers;
        int seen = w->blocks[next].memory;
        w->blocks[next].memory = 1;
        for (uint32_t reg = 0; reg < registers; reg++) {
          unsigned form = join(in[reg], w->state[reg]);
          if (form != in[reg]) {
            in[reg] = (unsigned char)form;
            seen = 0;
          }
        }
        if (!seen) {
          pending[next] = 1;
        }
      }
    }
  }
  if (w->failed) {
    free(pending);
    return 0;
  }
  /* Record every read once more with the final forms. */
  w->read_count = 0;
  uint32_t *defines = malloc(((size_t)f->length + 1) * sizeof *defines);
  unsigned char *calls = w->calls = calloc((size_t)f->length + 1, 1);
  if (!defines || !calls) {
    free(defines);
    free(pending);
    return 0;
  }
  for (uint32_t b = 0; b < w->block_count; b++) {
    if (!w->blocks[b].reached) {
      for (pc = w->blocks[b].start; pc < w->blocks[b].end; pc++) {
        w->read_at[pc] = w->read_count;
        defines[pc] = UINT32_MAX;
      }
      continue;
    }
    memcpy(w->state, w->in + b * registers, registers);
    memset(w->names, 0, registers * sizeof *w->names);
    for (pc = w->blocks[b].start; pc < w->blocks[b].end; pc++) {
      w->read_at[pc] = w->read_count;
      w->now = pc;
      calls[pc] = (unsigned char)may_suspend(w);
      Result result = effect(w);
      follow_names(w, f->code + pc, result);
      defines[pc] = result.writes ? result.reg : UINT32_MAX;
      if (result.writes) {
        w->state[result.reg] = (unsigned char)result.form;
      }
      if (f->code[pc].op == ZX_OP_CLEAR && !w->typed) {
        memset(w->state + f->code[pc].args[0], ANY, f->code[pc].args[1]);
      }
    }
  }
  w->read_at[f->length] = w->read_count;
  /* What later code reads, backwards. */
  uint32_t *live = (uint32_t *)(void *)w->live;
  uint32_t *now = live + (size_t)w->block_count * registers;
  memset(pending, 1, w->block_count);
  for (int changed = 1; changed;) {
    changed = 0;
    for (uint32_t i = w->order_count; i-- > 0;) {
      uint32_t b = w->orders[i];
      Block *block = w->blocks + b;
      memset(now, 0, registers * sizeof *now);
      for (uint32_t k = 0; k < block->count; k++) {
        const uint32_t *next = live + (size_t)block->next[k] * registers;
        const unsigned char *in = w->in + (size_t)block->next[k] * registers;
        for (uint32_t reg = 0; reg < registers; reg++) {
          now[reg] |= next[reg];
          (void)in;
        }
      }
      for (pc = block->end; pc-- > block->start;) {
        const ZxInstruction *op_ = f->code + pc;
        if (defines[pc] != UINT32_MAX) {
          w->written[pc] = now[defines[pc]];
          now[defines[pc]] = 0;
        } else if (op_->op == ZX_OP_CLEAR && !w->typed) {
          uint32_t used = 0;
          for (uint32_t k = 0; k < op_->args[1]; k++) {
            used |= now[op_->args[0] + k];
            now[op_->args[0] + k] = 0;
          }
          w->written[pc] = used;
        }
        /* A call that waits continues from the frame alone. */
        for (uint32_t reg = 0; calls[pc] && reg < registers; reg++) {
          now[reg] |= now[reg] ? BIT(ANY) : 0;
        }
        for (uint32_t k = w->read_at[pc]; k < w->read_at[pc + 1]; k++) {
          now[w->reads[k].reg] |= w->reads[k].mask;
        }
      }
      uint32_t *in = live + (size_t)b * registers;
      if (memcmp(in, now, registers * sizeof *now)) {
        memcpy(in, now, registers * sizeof *now);
        changed = 1;
      }
    }
  }
  for (pc = 0; pc < f->length; pc++) {
    if (defines[pc] != UINT32_MAX && (w->written[pc] & BIT(ANY))) {
      w->touched[defines[pc]] = 1;
    }
  }
  free(defines);
  free(pending);
  return !w->failed;
}

#endif
