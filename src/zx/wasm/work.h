#ifndef ZIRAN_ZX_WASM_WORK_H
#define ZIRAN_ZX_WASM_WORK_H
/* One function while it is translated, and the instructions it writes. */
#include "forms.h"
#include "module.h"
#include "zx/heap.h"
#include "zx/opcodes.h"
#include "zx/typed.h"

/* Whether every value of the function is a number or a bool, so that it needs
   no frame, and which functions of the same kind it calls. */
static int typed_operation(const ZxFunction *f, const ZxInstruction *op) {
  switch (op->op) {
  case ZX_OP_NUMBER:
  case ZX_OP_BOOLEAN:
  case ZX_OP_TYPED_CONST:
  case ZX_OP_ARGUMENT:
  case ZX_OP_I32_ARGUMENT:
  case ZX_OP_TYPED_ARGUMENT:
  case ZX_OP_MOVE:
  case ZX_OP_I32:
  case ZX_OP_TYPED:
  case ZX_OP_TYPED_COMPARE:
  case ZX_OP_TYPED_CONVERT:
  case ZX_OP_TYPED_SELECT:
  case ZX_OP_UNARY:
  case ZX_OP_JUMP:
  case ZX_OP_BRANCH:
  case ZX_OP_RETURN:
  case ZX_OP_LINE:
  case ZX_OP_CLEAR:
  case ZX_OP_UNDEFINED:
  case ZX_OP_GLOBAL_GET:
  case ZX_OP_GLOBAL_SET:
  case ZX_OP_DIRECT:
    return 1;
  case ZX_OP_ARITH:
    return op->args[1] <= 17;
  case ZX_OP_TYPED_LOAD:
    return op->args[1] != ZX_LOAD_VALUE;
  case ZX_OP_TYPED_STORE:
    return op->args[0] != ZX_STORE_VALUE;
  case ZX_OP_TYPED_MEMORY: {
    uint32_t types[3], result;
    uint32_t n = zx01_memory_shape(op->args[1], types, &result);
    for (uint32_t i = 0; i < n; i++) {
      if (types[i] != ZX01_I32) {
        return 0;
      }
    }
    return result != ZX01_DYN && op->args[1] < ZX_MEMORY_OPERATIONS;
  }
  default:
    (void)f;
    return 0;
  }
}

static uint32_t typed_index(const Module *m, uint32_t id) {
  uint32_t count = m->typed_count;
  if (id >= m->r->program.function_count) {
    return UINT32_MAX;
  }
  if (m->typed_index) {
    uint32_t i = m->typed_index[id];
    if (i < count && m->typed[i] == id) {
      return i;
    }
  } else {
    for (uint32_t i = 0; i < count; i++) {
      if (m->typed[i] == id) {
        return i;
      }
    }
  }
  return UINT32_MAX;
}

/* Keep body order deterministic. Small groups need no extra storage. For a
   larger group, check the reverse mapping against the current list so that
   rolling back a refused call graph only needs to restore typed_count. */
static uint32_t typed_intern(Module *m, uint32_t id) {
  uint32_t count = m->typed_count;
  if (id >= m->r->program.function_count) {
    return UINT32_MAX;
  }
  if (!m->typed_index && count == 32) {
    m->typed_index = calloc(m->r->program.function_count, sizeof *m->typed_index);
    if (!m->typed_index) {
      m->failed = 1;
      return UINT32_MAX;
    }
    for (uint32_t i = 0; i < count; i++) {
      m->typed_index[m->typed[i]] = i;
    }
  }
  uint32_t found = typed_index(m, id);
  if (found != UINT32_MAX) {
    return found;
  }
  if (!grow((void **)&m->typed, count, &m->typed_size, sizeof *m->typed)) {
    m->failed = 1;
    return UINT32_MAX;
  }
  if (m->typed_index) {
    m->typed_index[id] = count;
  }
  m->typed[m->typed_count++] = id;
  return count;
}

/* A function joins together with all it calls, or not at all. */
static uint32_t typed_function(Module *m, uint32_t id) {
  ZxProgram *p = &m->r->program;
  uint32_t start = m->typed_count;
  uint32_t target = typed_intern(m, id);
  if (target != start) {
    return target;
  }
  for (uint32_t i = start; i < m->typed_count; i++) {
    zx_ready_function(m->r, m->typed[i]);
    const ZxFunction *f = p->functions + m->typed[i];
    int good = f->types && f->code && f->arity <= 64;
    for (uint32_t pc = 0; good && pc < f->length; pc++) {
      const ZxInstruction *op = f->code + pc;
      good = typed_operation(f, op);
      if (good && op->op == ZX_OP_DIRECT) {
        good = typed_intern(m, op->args[1]) != UINT32_MAX;
      }
    }
    if (!good) {
      m->typed_count = start;
      return UINT32_MAX;
    }
  }
  return start;
}

typedef struct {
  uint32_t start, end, next[2], count;
  uint32_t order, dominator, forward;
  unsigned char reached, loop, memory;
  uint32_t child, sibling;
} Block;

typedef struct {
  uint32_t reg, mask;
} Read;

typedef struct {
  uint32_t kind, block;
} Context;

enum { AFTER, LOOP, IF, UNWIND };

typedef struct {
  Module *m;
  const ZxFunction *f;
  uint32_t id, entry;
  int suspends, resumes, leaves;
  unsigned char *calls; /* The instructions that can run a function of the program. */
  /* Registers, then the locals of the frame, which are tracked the same way. */
  uint32_t slots;
  unsigned char *captured; /* The locals that live in a cell. */
  /* The constant text in each register, counted from one, or 0. */
  uint32_t *names;
  int typed;  /* No frame: parameters and result are WebAssembly values. */
  int memory; /* The function reads or writes C memory. */
  Block *blocks;
  uint32_t block_count, *block_at, *orders, order_count;
  /* The form of each register at the start of each block, and what later code
     reads from it there. */
  unsigned char *in, *live, *state;
  uint32_t now;
  Read *reads;
  uint32_t read_count, read_size, *read_at;
  uint32_t *written; /* The forms each instruction stores. */
  unsigned char *touched;
  Context *context;
  uint32_t depth, context_size;
  Body *out;
  uint32_t *locals, local_count;
  unsigned char *local_types;
  uint32_t local_size, parameters;
  uint32_t scratch[4], temporary[4], base, limit;
  uint32_t line;
  int line_pending, memory_valid;
  int failed;
} Work;

enum { CTX, REGS, ARGS, LOCALS, COUNT, BODY_PARAMETERS };

static void op(Work *w, unsigned code) {
  byte(&w->out->code, code);
}

static void op1(Work *w, unsigned code, uint32_t value) {
  byte(&w->out->code, code);
  u32(&w->out->code, value);
}

static void constant(Work *w, uint32_t value) {
  op(w, 0x41);
  s64(&w->out->code, (int32_t)value);
}

static void constant64(Work *w, uint64_t value) {
  op(w, 0x42);
  int64_t bits;
  memcpy(&bits, &value, sizeof bits);
  s64(&w->out->code, bits);
}

static void number(Work *w, double value) {
  op(w, 0x44);
  put(&w->out->code, &value, 8);
}

static void memory_instruction(Work *w, unsigned code, uint32_t align,
                               uint32_t offset) {
  op(w, code);
  u32(&w->out->code, align);
  u32(&w->out->code, offset);
}

static void memory(Work *w, unsigned code, uint32_t align, uint32_t offset) {
#ifdef ZX_WASM_TYPED_MODULE
  /* A frame access cannot be expressed in the numeric ABI. */
  w->failed = 1;
#endif
  memory_instruction(w, code, align, offset);
}

static void get(Work *w, uint32_t local) {
  op1(w, 0x20, local);
}

static void set(Work *w, uint32_t local) {
  op1(w, 0x21, local);
}

static void tee(Work *w, uint32_t local) {
  op1(w, 0x22, local);
}

static void fixup(Work *w, uint32_t function) {
  Body *b = w->out;
  if (!grow((void **)&b->fixups, b->fixup_count, &b->fixup_size, sizeof *b->fixups)) {
    w->failed = 1;
    return;
  }
  op(w, 0x10);
  b->fixups[b->fixup_count++] = (Fixup){b->code.used, function};
}

static void call(Work *w, uint32_t pointer, const char *types) {
  fixup(w, import(w->m, pointer, types));
}

static uint32_t new_local(Work *w, unsigned type) {
  if (!grow((void **)&w->local_types, w->local_count, &w->local_size, 1)) {
    w->failed = 1;
    return 0;
  }
  w->local_types[w->local_count] = (unsigned char)type;
  return w->parameters + w->local_count++;
}

/* The local that holds a register in one form. */
static uint32_t local(Work *w, uint32_t reg, unsigned form) {
  /* WORD, SIGNED and UNSIGNED share the bits but not the meaning. */
  uint32_t *slot = w->locals + (size_t)reg * FORMS + form;
  if (!*slot) {
    *slot = new_local(w, wasm_type(form)) + 1;
  }
  return *slot - 1;
}

static uint32_t scratch(Work *w, unsigned type) {
  uint32_t *slot = w->scratch + (type - F64);
  if (!*slot) {
    *slot = new_local(w, type) + 1;
  }
  return *slot - 1;
}

/* Another i32 for a short sequence of instructions. */
static uint32_t temporary(Work *w, uint32_t k) {
  if (!w->temporary[k]) {
    w->temporary[k] = new_local(w, I32) + 1;
  }
  return w->temporary[k] - 1;
}

#endif
