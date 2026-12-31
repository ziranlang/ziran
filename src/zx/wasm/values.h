#ifndef ZIRAN_ZX_WASM_VALUES_H
#define ZIRAN_ZX_WASM_VALUES_H
/* Registers, calls into the engine and C memory. */
#include "analysis.h"

#define TYPE_AT(reg)                                                                   \
  ((reg) * (uint32_t)sizeof(ZxValue) + (uint32_t)offsetof(ZxValue, type))
#define WORD_AT(reg)                                                                   \
  ((reg) * (uint32_t)sizeof(ZxValue) + (uint32_t)offsetof(ZxValue, word))

/* Where a register or local lies in the frame: the base and the bytes after it. */
static uint32_t frame_of(const Work *w, uint32_t slot) {
  return slot < w->f->registers ? REGS : LOCALS;
}

static uint32_t place_of(const Work *w, uint32_t slot) {
  return (slot < w->f->registers ? slot : slot - w->f->registers) *
         (uint32_t)sizeof(ZxValue);
}

/* Turn the value on the stack from one numeric form into another. */
static void convert(Work *w, unsigned from, unsigned to) {
  if (from == to || (wasm_type(from) == I32 && wasm_type(to) == I32)) {
    return;
  }
  if (to == FLOAT) {
    op(w, from == SINGLE ? 0xbb : from == UNSIGNED ? 0xb8 : 0xb7);
  } else if (to == SINGLE) {
    op(w, from == FLOAT ? 0xb6 : from == UNSIGNED ? 0xb3 : 0xb2);
  } else if (wasm_type(to) == I32) {
    /* A Number that holds an i32 word. */
    if (from == SINGLE) {
      op(w, 0xbb);
    }
    op(w, 0xfc);
    op(w, to == SIGNED ? 2 : 3);
  }
}

/* Push a register in form WANT. */
/* The last function that was refused, for the statistics. */
ZxWasmRefusal zx_wasm_refusal;

static void refuse(Work *w, const char *reason) {
  if (!w->failed) {
    zx_wasm_refusal = (ZxWasmRefusal){w->id, w->now, w->f->code[w->now].op, reason};
  }
  w->failed = 1;
}

/* Take a register from its local. The table in effect() has to name this read:
   otherwise nothing filled the local, and the function is refused. */
static void get_register(Work *w, uint32_t reg, unsigned form) {
  uint32_t k = w->read_at[w->now], end = w->read_at[w->now + 1];
  while (k < end && !(w->reads[k].reg == reg && (w->reads[k].mask & BIT(form)))) {
    k++;
  }
  if (k == end) {
    refuse(w, "a read is missing in the table");
  }
  get(w, local(w, reg, form));
}

static void push(Work *w, uint32_t reg, unsigned want) {
  unsigned has = known(w, reg);
  if (has != ANY) {
    get_register(w, reg, has);
    convert(w, has, want);
    return;
  }
  get(w, frame_of(w, reg));
  uint32_t offset = place_of(w, reg) + (uint32_t)offsetof(ZxValue, word);
  if (want == WIDE) {
    memory(w, 0x29, 3, offset);
    return;
  }
  memory(w, 0x2b, 3, offset);
  if (want == TRUTH) {
    number(w, 0);
    op(w, 0x62);
  } else {
    convert(w, FLOAT, want);
  }
}

static void push_tag(Work *w, unsigned form) {
  constant(w, form == TRUTH  ? (uint32_t)ZX_BOOLEAN
              : form == WIDE ? (uint32_t)ZX_WORD
                             : (uint32_t)ZX_NUMBER);
}

/* Store a register's value at address local BASE plus OFFSET. */
static void box(Work *w, uint32_t reg, unsigned form, uint32_t base, uint32_t offset) {
  get(w, base);
  push_tag(w, form);
  memory(w, 0x36, 2, offset + (uint32_t)offsetof(ZxValue, type));
  get(w, base);
  get(w, local(w, reg, form));
  if (form == WIDE) {
    memory(w, 0x37, 3, offset + (uint32_t)offsetof(ZxValue, word));
    return;
  }
  if (form == TRUTH) {
    op(w, 0xb8);
  } else {
    convert(w, form, FLOAT);
  }
  memory(w, 0x39, 3, offset + (uint32_t)offsetof(ZxValue, number));
}

/* Copy a value; both addresses are a local plus a constant. */
static void copy(Work *w, uint32_t to, uint32_t to_offset, uint32_t from,
                 uint32_t from_offset) {
  get(w, to);
  get(w, from);
  memory(w, 0x28, 2, from_offset + (uint32_t)offsetof(ZxValue, type));
  memory(w, 0x36, 2, to_offset + (uint32_t)offsetof(ZxValue, type));
  get(w, to);
  get(w, from);
  memory(w, 0x29, 3, from_offset + (uint32_t)offsetof(ZxValue, word));
  memory(w, 0x37, 3, to_offset + (uint32_t)offsetof(ZxValue, word));
}

/* Store the value on the stack, which has FORM, in every form that is read. */
static void finish(Work *w, uint32_t reg, unsigned form, uint32_t mask) {
  if (!mask) {
    op(w, 0x1a);
  } else {
    set(w, local(w, reg, form));
    for (unsigned other = WORD; other < ANY; other++) {
      if (other != form && (mask & BIT(other))) {
        get(w, local(w, reg, form));
        convert(w, form, other);
        set(w, local(w, reg, other));
      }
    }
    if (mask & BIT(ANY)) {
      box(w, reg, form, frame_of(w, reg), place_of(w, reg));
    }
  }
  w->state[reg] = (unsigned char)form;
}

/* Copy one register or local to another inside the frame. */
static void copy_slot(Work *w, uint32_t to, uint32_t from) {
  copy(w, frame_of(w, to), place_of(w, to), frame_of(w, from), place_of(w, from));
}

/* Store a constant text at address local BASE plus OFFSET. Program texts never
   move. */
static void store_text(Work *w, uint32_t text, uint32_t base, uint32_t offset) {
  get(w, base);
  constant(w, ZX_STRING);
  memory(w, 0x36, 2, offset + (uint32_t)offsetof(ZxValue, type));
  get(w, base);
  constant64(w, w->m->r->program.strings[text].word);
  memory(w, 0x37, 3, offset + (uint32_t)offsetof(ZxValue, word));
}

/* Before the general way of an instruction: the frame gets a register that
   reads_rarely() left out of it. */
static void settle(Work *w, uint32_t reg) {
  unsigned form = known(w, reg);
  if (w->names[reg]) {
    store_text(w, w->names[reg] - 1, REGS, reg * (uint32_t)sizeof(ZxValue));
  } else if (form != ANY) {
    box(w, reg, form, REGS, reg * (uint32_t)sizeof(ZxValue));
  }
}

/* The value is already in the frame; take it into the local its known form
   needs. */
static void finish_frame(Work *w, uint32_t reg, unsigned form, uint32_t mask) {
  w->state[reg] = ANY;
  if (form != ANY && (mask & ~BIT(ANY))) {
    push(w, reg, form);
    set(w, local(w, reg, form));
    for (unsigned other = WORD; other < ANY; other++) {
      if (other != form && (mask & BIT(other))) {
        get(w, local(w, reg, form));
        convert(w, form, other);
        set(w, local(w, reg, other));
      }
    }
  }
  w->state[reg] = (unsigned char)form;
}

static void push_number_test(Work *w, uint32_t reg) {
  get(w, REGS);
  memory(w, 0x28, 2, TYPE_AT(reg));
  constant(w, ZX_NUMBER);
  op(w, 0x46);
}

static void enter(Work *w, uint32_t kind, uint32_t block) {
  if (!grow((void **)&w->context, w->depth, &w->context_size, sizeof *w->context)) {
    w->failed = 1;
    return;
  }
  w->context[w->depth++] = (Context){kind, block};
}

static uint32_t label(Work *w, uint32_t kind, uint32_t block) {
  for (uint32_t k = w->depth; k-- > 0;) {
    if (w->context[k].kind == kind && w->context[k].block == block) {
      return w->depth - 1 - k;
    }
  }
  w->failed = 1;
  return 0;
}

/* An if without a value. The nesting is counted, so that a call inside can
   leave the body. */
static void open_if(Work *w) {
  op(w, 0x04);
  op(w, EMPTY);
  enter(w, IF, UINT32_MAX);
}

static void open_block(Work *w) {
  op(w, 0x02);
  op(w, EMPTY);
  enter(w, IF, UINT32_MAX);
}

static void otherwise(Work *w) {
  op(w, 0x05);
}

static void close_if(Work *w) {
  op(w, 0x0b);
  w->depth--;
}

#ifndef ZX_WASM_TYPED_MODULE
/* Leaves the function with the place on the stack if the call before it suspended.
   All values are in the frame, so only the place has to be kept. */
static void leave_suspended(Work *w) {
  op1(w, 0x23, STATE);
  op1(w, 0x0d, label(w, UNWIND, 0));
  op(w, 0x1a);
}

static void suspendable(Work *w) {
  if (w->suspends) {
    constant(w, w->now);
    leave_suspended(w);
  }
}

#endif

static void flush_line(Work *w) {
#ifndef ZX_WASM_TYPED_MODULE
  if (w->line_pending && !w->typed) {
    get(w, CTX);
    constant(w, w->line);
    memory(w, 0x36, 2, zx_wasm_line_offset);
  }
#endif
  w->line_pending = 0;
}

/* Whether this instruction is where a suspended call goes on. The stack is
   built again there first, and then only the call itself may run: what the
   short way looks at can have changed meanwhile. */
static int rebuilds(const Work *w) {
  return w->resumes && w->now == w->entry;
}

static void engine(Work *w, const ZxInstruction *i) {
#ifdef ZX_WASM_TYPED_MODULE
  (void)i;
  refuse(w, "instruction requires the engine");
#else
  flush_line(w);
#ifdef ZX_RESUMABLE
  if (w->calls[w->now]) {
    get(w, CTX);
    constant(w, (uint32_t)(uintptr_t)(w->f->code + w->now));
    memory(w, 0x36, 2, zx_wasm_at_offset);
  }
#endif
  get(w, CTX);
  constant(w, (uint32_t)(uintptr_t)i->args);
  constant(w, i->count);
  call(w, zx_wasm_operation(i->op), "iii");
  suspendable(w);
  w->memory_valid = 0;
#endif
}

/* The engine function for an instruction, called in the middle of its short
   way. The line stays pending, as the short way has not stored it. */
static void general(Work *w, const ZxInstruction *i) {
  int pending = w->line_pending;
  engine(w, i);
  w->line_pending = pending;
}

static void push_runtime(Work *w, size_t offset) {
  constant(w, (uint32_t)(uintptr_t)w->m->r + (uint32_t)offset);
}

static void trap(Work *w, uint32_t code) {
#ifndef ZX_WASM_TYPED_MODULE
  push_runtime(w, offsetof(ZxRuntime, memory));
#endif
  constant(w, code);
  constant(w, w->line);
  constant(w, w->id);
#ifdef ZX_WASM_TYPED_MODULE
  call(w, FUNCTION(zx_ir_typed_trap), "iii");
#else
  call(w, FUNCTION(zx_ir_typed_trap), "iiii");
#endif
  op(w, 0x00);
}

/* The first address a load of eight bytes cannot use, and the base. */
static void load_memory(Work *w) {
  if (!w->base) {
    w->base = new_local(w, I32) + 1;
    w->limit = new_local(w, I32) + 1;
  }
#ifdef ZX_WASM_TYPED_MODULE
  /* The engine can relocate the C arena when it grows. Query it again
     wherever live code would reload the base and size from its runtime. */
  w->m->linear_memory = 1;
  call(w, FUNCTION(zx_memory_base), ":i");
  set(w, w->base - 1);
  call(w, FUNCTION(zx_memory_size), ":i");
#else
  push_runtime(w, offsetof(ZxRuntime, memory) + offsetof(ZxMemory, base));
  memory(w, 0x28, 2, 0);
  set(w, w->base - 1);
  push_runtime(w, offsetof(ZxRuntime, memory) + offsetof(ZxMemory, size));
  memory(w, 0x28, 2, 0);
#endif
  tee(w, w->limit - 1);
  constant(w, 7);
  op(w, 0x6b);
  constant(w, 0);
  get(w, w->limit - 1);
  op(w, 0x1b);
  set(w, w->limit - 1);
  w->memory_valid = 1;
}

/* Push the engine address of the C address in REG. */
static void address(Work *w, uint32_t reg, uint32_t width) {
  if (!w->memory_valid) {
    load_memory(w);
  }
  uint32_t at = scratch(w, I32);
  push(w, reg, UNSIGNED);
  tee(w, at);
  get(w, w->limit - 1);
  op(w, 0x4f);
  op(w, 0x04);
  op(w, EMPTY);
  /* Only this path records the line; the other one still has to. */
  int pending = w->line_pending;
  flush_line(w);
  w->line_pending = pending;
#ifndef ZX_WASM_TYPED_MODULE
  push_runtime(w, offsetof(ZxRuntime, memory));
#endif
  get(w, at);
  constant(w, width);
  constant(w, w->line);
  constant(w, w->id);
#ifdef ZX_WASM_TYPED_MODULE
  call(w, FUNCTION(zx_wasm_memory_check), "iiii");
#else
  call(w, FUNCTION(zx_wasm_memory_check), "iiiii");
#endif
  op(w, 0x0b);
  get(w, at);
  get(w, w->base - 1);
  op(w, 0x6a);
}

static void load(Work *w, uint32_t kind, uint32_t reg) {
  static const unsigned char codes[] = {0x2d, 0x2c, 0x2f, 0x2e, 0x28,
                                        0x29, 0x2a, 0x2b, 0x28};
  static const unsigned char widths[] = {1, 1, 2, 2, 4, 8, 4, 8, 4};
  address(w, reg, widths[kind]);
  memory_instruction(w, codes[kind], 0, 0);
}

static void store(Work *w, uint32_t kind, uint32_t reg, uint32_t value) {
  static const unsigned char codes[] = {0x3a, 0x3b, 0x36, 0x37, 0x38, 0x39, 0x37};
  static const unsigned char widths[] = {1, 2, 4, 8, 4, 8, 8};
  address(w, reg, widths[kind]);
  push(w, value, form_of(zx01_store_type(kind)));
  if (kind == ZX_STORE_POINTER) {
    op(w, 0xad);
  }
  memory_instruction(w, codes[kind], 0, 0);
}

#endif
