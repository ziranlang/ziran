#ifndef ZIRAN_ZX_WASM_INSTRUCTIONS_H
#define ZIRAN_ZX_WASM_INSTRUCTIONS_H
/* One instruction. */
#include "fields.h"

/* Push whether a register counts as true. */
static void push_truth(Work *w, uint32_t reg) {
  unsigned has = known(w, reg);
  if (has == TRUTH) {
    push(w, reg, TRUTH);
  } else if (numeric(has) && wasm_type(has) == I32) {
    push(w, reg, has);
    constant(w, 0);
    op(w, 0x47);
  } else if (numeric(has)) {
    /* Neither zero nor NaN. */
    push(w, reg, FLOAT);
    op(w, 0x99);
    number(w, 0);
    op(w, 0x64);
  } else {
    get(w, REGS);
    memory(w, 0x28, 2, TYPE_AT(reg));
    constant(w, ZX_BOOLEAN);
    op(w, 0x46);
    op(w, 0x04);
    op(w, I32);
    get(w, REGS);
    memory(w, 0x2b, 3, WORD_AT(reg));
    number(w, 0);
    op(w, 0x62);
    op(w, 0x05);
    push_number_test(w, reg);
    op(w, 0x04);
    op(w, I32);
    get(w, REGS);
    memory(w, 0x2b, 3, WORD_AT(reg));
    op(w, 0x99);
    number(w, 0);
    op(w, 0x64);
    op(w, 0x05);
    get(w, CTX);
    constant(w, reg);
    call(w, FUNCTION(zx_wasm_truth), "ii:i");
    op(w, 0x0b);
    op(w, 0x0b);
  }
}

/* The error about a value names the field it was read from, whose constant name may
   not be in the frame. */
static void name_field(Work *w, uint32_t reg) {
  for (uint32_t pc = w->now; pc-- > 0;) {
    const ZxInstruction *i = w->f->code + pc;
    if (i->op == ZX_OP_GET && i->args[0] == reg) {
      if (w->names[i->args[2]]) {
        settle(w, i->args[2]);
      }
      return;
    }
  }
}

#ifndef ZX_WASM_TYPED_MODULE
/* The address of a module slot. The runtime keeps its module table fixed. */
static uint32_t slot_address(const Work *w, uint32_t module, uint32_t slot) {
  return (uint32_t)(uintptr_t)(w->m->r->program.modules[module].globals + slot);
}

#else
/* Portable modules carry slot coordinates, never host pointers or frame offsets.
   Use the same scalar bit patterns as zx_typed_bits and zx_typed_value. */
static void typed_global(Work *w, uint32_t module, uint32_t slot, uint32_t reg,
                         int write, unsigned mask) {
  unsigned form = slot_form(w, module, slot);
  if (form == ANY || (write && known(w, reg) == ANY)) {
    refuse(w, "dynamic global requires the engine");
    return;
  }
  constant(w, module);
  constant(w, slot);
  if (write) {
    push(w, reg, form);
    if (form == SINGLE || form == FLOAT) {
      op(w, form == SINGLE ? 0xbc : 0xbd);
    }
    if (form == SINGLE || form == UNSIGNED) {
      op(w, 0xad);
    }
    call(w, FUNCTION(zx_set_global_bits), "iil");
  } else {
    call(w, FUNCTION(zx_global_bits), "ii:l");
    if (form == SINGLE || form == UNSIGNED) {
      op(w, 0xa7);
    }
    if (form == SINGLE || form == FLOAT) {
      op(w, form == SINGLE ? 0xbe : 0xbf);
    }
    finish(w, reg, form, mask);
  }
}
#endif

/* Push the address of the captured cell's value. */
static void capture_address(Work *w, uint32_t index) {
#ifdef ZX_WASM_TYPED_MODULE
  (void)index;
  refuse(w, "closure requires the engine");
#else
  get(w, CTX);
  memory(w, 0x28, 2, zx_wasm_closure_offset + (uint32_t)offsetof(ZxValue, heap));
  memory(w, 0x28, 2, (uint32_t)offsetof(ZxHeap, items));
  memory(w, 0x28, 2,
         index * (uint32_t)sizeof(ZxValue) + (uint32_t)offsetof(ZxValue, heap));
  memory(w, 0x28, 2, (uint32_t)offsetof(ZxHeap, items));
#endif
}

static void move(Work *w, uint32_t to, uint32_t from, unsigned form, uint32_t mask) {
  if (form == ANY) {
    if ((mask & BIT(ANY)) && to != from) {
      copy_slot(w, to, from);
    }
    w->state[to] = ANY;
  } else {
    push(w, from, form);
    finish(w, to, form, mask);
  }
}

static void instruction(Work *w, uint32_t pc, Result result) {
  const ZxInstruction *i = w->f->code + pc;
  const uint32_t *a = i->args;
  uint32_t mask = w->written[pc];
  switch (i->op) {
  case ZX_OP_LINE:
    w->line = a[0];
    w->line_pending = 1;
    return;
  case ZX_OP_CLEAR:
    if (w->typed) {
      return;
    }
    for (uint32_t reg = a[0]; reg < a[0] + a[1]; reg++) {
      if (mask || w->touched[reg]) {
        get(w, REGS);
        constant(w, ZX_VOID);
        memory(w, 0x36, 2, TYPE_AT(reg));
        get(w, REGS);
        constant64(w, 0);
        memory(w, 0x37, 3, WORD_AT(reg));
      }
      w->state[reg] = ANY;
    }
    return;
  case ZX_OP_UNDEFINED:
    if (w->typed) {
      return;
    }
    /* Fall through. */
  case ZX_OP_NULL:
    if (mask) {
      get(w, REGS);
      constant(w, i->op == ZX_OP_NULL ? (uint32_t)ZX_NULL : (uint32_t)ZX_VOID);
      memory(w, 0x36, 2, TYPE_AT(a[0]));
      get(w, REGS);
      constant64(w, 0);
      memory(w, 0x37, 3, WORD_AT(a[0]));
    }
    w->state[a[0]] = ANY;
    return;
  case ZX_OP_NUMBER: {
    uint64_t bits = (uint64_t)a[1] | ((uint64_t)a[2] << 32);
    double value;
    memcpy(&value, &bits, sizeof value);
    if (result.form == FLOAT) {
      number(w, value);
    } else {
      constant(w, (uint32_t)value);
    }
    finish(w, a[0], result.form, mask);
    return;
  }
  case ZX_OP_BOOLEAN:
    constant(w, a[1] != 0);
    finish(w, a[0], TRUTH, mask);
    return;
  case ZX_OP_TYPED_CONST: {
    uint64_t bits = (uint64_t)a[2] | ((uint64_t)a[3] << 32);
    if (a[1] == ZX01_F64) {
      op(w, 0x44);
      put(&w->out->code, &bits, 8);
    } else if (a[1] == ZX01_F32) {
      op(w, 0x43);
      put(&w->out->code, a + 2, 4);
    } else if (a[1] == ZX01_I64) {
      constant64(w, bits);
    } else {
      constant(w, a[1] == ZX01_BOOL ? bits != 0 : a[2]);
    }
    finish(w, a[0], result.form, mask);
    return;
  }
  case ZX_OP_STRING:
    if (mask & BIT(ANY)) {
      store_text(w, a[1], REGS, a[0] * (uint32_t)sizeof(ZxValue));
    }
    w->state[a[0]] = ANY;
    return;
  case ZX_OP_MOVE:
    move(w, a[0], a[1], result.form, mask);
    return;
  case ZX_OP_LOCAL_GET:
    if (local_slot(w, a[1]) == UINT32_MAX) {
      engine(w, i);
      w->state[a[0]] = ANY;
    } else {
      move(w, a[0], local_slot(w, a[1]), result.form, mask);
    }
    return;
  case ZX_OP_LOCAL_SET:
  case ZX_OP_LOCAL_NEW:
    if (local_slot(w, a[0]) != UINT32_MAX) {
      move(w, result.reg, a[1], result.form, mask);
    } else if (i->op == ZX_OP_LOCAL_SET) {
      engine(w, i);
    } else {
      store_known(w, a[1], LOCALS, a[0] * (uint32_t)sizeof(ZxValue));
    }
    return;
#ifdef ZX_WASM_TYPED_MODULE
  case ZX_OP_GLOBAL_GET:
    typed_global(w, a[1], a[2], a[0], 0, mask);
    return;
  case ZX_OP_GLOBAL_SET:
    typed_global(w, a[0], a[1], a[2], 1, 0);
    return;
#else
  case ZX_OP_GLOBAL_GET: {
    uint32_t at = slot_address(w, a[1], a[2]);
    if (result.form == ANY) {
      if (mask) {
        uint32_t base = scratch(w, I32);
        constant(w, at);
        set(w, base);
        copy(w, REGS, a[0] * (uint32_t)sizeof(ZxValue), base, 0);
      }
      w->state[a[0]] = ANY;
      return;
    }
    constant(w, at);
    if (result.form == WIDE) {
      memory(w, 0x29, 3, (uint32_t)offsetof(ZxValue, word));
    } else {
      memory(w, 0x2b, 3, (uint32_t)offsetof(ZxValue, number));
      if (result.form == TRUTH) {
        number(w, 0);
        op(w, 0x62);
      } else {
        convert(w, FLOAT, result.form);
      }
    }
    finish(w, a[0], result.form, mask);
    return;
  }
  case ZX_OP_GLOBAL_SET: {
    uint32_t base = scratch(w, I32);
    constant(w, slot_address(w, a[0], a[1]));
    set(w, base);
    store_known(w, a[2], base, 0);
    return;
  }
#endif
  case ZX_OP_CAPTURE_GET:
    if (mask) {
      uint32_t base = scratch(w, I32);
      capture_address(w, a[1]);
      set(w, base);
      copy(w, REGS, a[0] * (uint32_t)sizeof(ZxValue), base, 0);
    }
    w->state[a[0]] = ANY;
    return;
  case ZX_OP_CAPTURE_SET: {
    uint32_t base = scratch(w, I32);
    capture_address(w, a[0]);
    set(w, base);
    store_known(w, a[1], base, 0);
    return;
  }
  case ZX_OP_ARGUMENT:
  case ZX_OP_I32_ARGUMENT:
  case ZX_OP_TYPED_ARGUMENT:
    if (w->typed) {
      get(w, 1 + a[1]);
      finish(w, a[0], result.form, mask);
    } else if (i->op != ZX_OP_ARGUMENT && result.form == UNSIGNED) {
      get(w, ARGS);
      constant(w, a[1]);
      call(w, FUNCTION(zx_ir_typed_i32), "ii:i");
      finish(w, a[0], result.form, mask);
    } else if (result.form == WIDE) {
      get(w, ARGS);
      constant(w, a[1]);
      call(w, FUNCTION(zx_ir_typed_i64), "ii:l");
      finish(w, a[0], result.form, mask);
    } else if (result.form != ANY) {
      get(w, ARGS);
      memory(w, 0x2b, 3, WORD_AT(a[1]));
      if (result.form == TRUTH) {
        number(w, 0);
        op(w, 0x62);
      } else {
        convert(w, FLOAT, result.form);
      }
      finish(w, a[0], result.form, mask);
    } else if (mask) {
      if (a[1] < w->f->arity) {
        copy(w, REGS, a[0] * (uint32_t)sizeof(ZxValue), ARGS,
             a[1] * (uint32_t)sizeof(ZxValue));
      } else {
        engine(w, i);
      }
      w->state[a[0]] = ANY;
    } else {
      w->state[a[0]] = ANY;
    }
    return;
  case ZX_OP_ARITH: {
    unsigned x = known(w, a[2]), y = known(w, a[3]);
    if (w->typed || (numeric(x) && numeric(y))) {
      arithmetic(w, a[1], a[2], a[3]);
      finish(w, a[0], result.form, mask);
      return;
    }
    /* Both are Numbers most of the time. Test, compute here or ask the
       engine, which also knows the function the image names. */
    int inline_ = (a[1] <= 3 || (a[1] >= 6 && a[1] <= 11)) &&
                  (numeric(x) || x == ANY) && (numeric(y) || y == ANY);
    if (inline_) {
      if (!numeric(x)) {
        push_number_test(w, a[2]);
      }
      if (!numeric(y)) {
        push_number_test(w, a[3]);
      }
      if (!numeric(x) && !numeric(y)) {
        op(w, 0x71);
      }
      open_if(w);
      if (a[1] <= 3) {
        uint32_t value = scratch(w, F64);
        arithmetic(w, a[1], a[2], a[3]);
        set(w, value);
        get(w, REGS);
        constant(w, ZX_NUMBER);
        memory(w, 0x36, 2, TYPE_AT(a[0]));
        get(w, REGS);
        get(w, value);
      } else {
        uint32_t value = scratch(w, I32);
        arithmetic(w, a[1], a[2], a[3]);
        set(w, value);
        get(w, REGS);
        constant(w, ZX_BOOLEAN);
        memory(w, 0x36, 2, TYPE_AT(a[0]));
        get(w, REGS);
        get(w, value);
        op(w, 0xb8);
      }
      memory(w, 0x39, 3, WORD_AT(a[0]));
      otherwise(w);
      int pending = w->line_pending;
      engine(w, i);
      w->line_pending = pending;
      close_if(w);
    } else {
      engine(w, i);
    }
    finish_frame(w, a[0], result.form, mask);
    return;
  }
  case ZX_OP_UNARY:
    if (!a[1]) {
      push_truth(w, a[2]);
      op(w, 0x45);
      finish(w, a[0], TRUTH, mask);
      return;
    }
    if (result.form == ANY) {
      engine(w, i);
      w->state[a[0]] = ANY;
      return;
    }
    if (a[1] == 1) {
      push(w, a[2], FLOAT);
      op(w, 0x9a);
    } else if (a[1] == 2) {
      push(w, a[2], result.form);
    } else {
      push_bits(w, a[2]);
      constant(w, UINT32_MAX);
      op(w, 0x73);
    }
    finish(w, a[0], result.form, mask);
    return;
  case ZX_OP_I32:
    if (a[1] == ZX01_CONVERT) {
      if (a[2] >= 5) {
        typed_convert(w, a[2], ZX01_F64, ZX01_I32, a[3], 3);
      } else {
        push(w, a[3], UNSIGNED);
      }
    } else if (a[1] == ZX01_COMPARE) {
      compare(w, ZX01_I32, a[2], a[3], a[4]);
    } else {
      integer(w, ZX01_I32, a[1], a[3], a[4]);
    }
    finish(w, a[0], result.form, mask);
    return;
  case ZX_OP_TYPED:
    if (a[1] == ZX01_F32 || a[1] == ZX01_F64) {
      floating(w, a[1], a[2], a[3], a[4]);
    } else {
      integer(w, a[1], a[2], a[3], a[4]);
    }
    finish(w, a[0], result.form, mask);
    return;
  case ZX_OP_TYPED_COMPARE:
    compare(w, a[1], a[2], a[3], a[4]);
    finish(w, a[0], TRUTH, mask);
    return;
  case ZX_OP_TYPED_CONVERT:
    typed_convert(w, a[1], a[2], a[3], a[4], 4);
    finish(w, a[0], result.form, mask);
    return;
  case ZX_OP_TYPED_SELECT:
    if (result.form == ANY) {
      engine(w, i);
      w->state[a[0]] = ANY;
      return;
    }
    push(w, a[2], result.form);
    push(w, a[3], result.form);
    push_truth(w, a[1]);
    op(w, 0x1b);
    finish(w, a[0], result.form, mask);
    return;
  case ZX_OP_TYPED_UNBOX: {
    unsigned has = known(w, a[2]);
    if (has != ANY) {
      push(w, a[2], has);
      finish(w, a[0], has, mask);
      return;
    }
    get(w, REGS);
    memory(w, 0x28, 2, TYPE_AT(a[2]));
    constant(w, a[1] == ZX01_BOOL ? (uint32_t)ZX_BOOLEAN : (uint32_t)ZX_NUMBER);
    op(w, 0x47);
    open_if(w);
    int pending = w->line_pending;
    flush_line(w);
    name_field(w, a[2]);
    get(w, CTX);
    constant(w, w->now);
    call(w, FUNCTION(zx_wasm_unbox), "ii");
    op(w, 0x00);
    w->line_pending = pending;
    close_if(w);
    push(w, a[2], result.form);
    finish(w, a[0], result.form, mask);
    return;
  }
  case ZX_OP_TYPED_LOAD:
    if (a[1] == ZX_LOAD_VALUE) {
      engine(w, i);
      w->state[a[0]] = ANY;
      return;
    }
    load(w, a[1], a[2]);
    finish(w, a[0], result.form, mask);
    return;
  case ZX_OP_TYPED_STORE:
    if (a[0] == ZX_STORE_VALUE) {
      engine(w, i);
    } else {
      store(w, a[0], a[1], a[2]);
    }
    return;
  case ZX_OP_TYPED_MEMORY: {
    if (!typed_operation(w->f, i)) {
      engine(w, i);
      if (result.writes) {
        w->state[a[0]] = ANY;
      }
      return;
    }
    uint32_t types[3], type;
    uint32_t n = zx01_memory_shape(a[1], types, &type);
    flush_line(w);
#ifndef ZX_WASM_TYPED_MODULE
    push_runtime(w, offsetof(ZxRuntime, memory));
#endif
    constant(w, a[1]);
    for (uint32_t k = 0; k < 3; k++) {
      push(w, a[(k < n ? k : 0) + 2], UNSIGNED);
    }
#ifdef ZX_WASM_TYPED_MODULE
    call(w, FUNCTION(zx_ir_memory), "iiii:i");
#else
    call(w, FUNCTION(zx_ir_memory), "iiiii:i");
#endif
    w->memory_valid = 0;
    if (result.writes) {
      finish(w, a[0], result.form, mask);
    } else {
      op(w, 0x1a);
    }
    return;
  }
  case ZX_OP_DIRECT: {
    uint32_t target = direct_target(w, i);
    if (target == UINT32_MAX) {
      engine(w, i);
      w->state[a[0]] = ANY;
      return;
    }
    const ZxFunction *callee = w->m->r->program.functions + a[1];
    flush_line(w);
    if (w->typed) {
      get(w, 0);
      constant(w, 1);
      op(w, 0x6a);
    } else {
      push_runtime(w, offsetof(ZxRuntime, depth));
      memory(w, 0x28, 2, 0);
    }
    for (uint32_t k = 0; k < callee->arity; k++) {
      push(w, a[k + 2], form_of(callee->types[k]));
    }
    fixup(w, LOCAL_FUNCTION + target);
    w->memory_valid = 0;
    if (callee->types[callee->arity]) {
      finish(w, a[0], result.form, mask);
    } else if (result.writes) {
      get(w, REGS);
      constant(w, ZX_VOID);
      memory(w, 0x36, 2, TYPE_AT(a[0]));
      w->state[a[0]] = ANY;
    }
    return;
  }
  case ZX_OP_GET:
    access(w, i, 0, mask);
    w->state[a[0]] = ANY;
    return;
  case ZX_OP_SET:
    access(w, i, 1, 0);
    return;
  case ZX_OP_THROW:
    engine(w, i);
    op(w, 0x00);
    return;
  default:
    engine(w, i);
    if (result.writes) {
      w->state[a[0]] = ANY;
    }
  }
}

#endif
