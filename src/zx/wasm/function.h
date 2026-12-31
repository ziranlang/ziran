#ifndef ZIRAN_ZX_WASM_FUNCTION_H
#define ZIRAN_ZX_WASM_FUNCTION_H
/* Verified ZX functions to WebAssembly. The module shares the engine's memory
   and function table. Typed numbers and C memory become plain instructions;
   every other operation calls the engine function the interpreter's rules come
   from. Nothing here knows a source language.

   A register's value lives in WebAssembly locals, in the frame, or in both.
   A forward pass finds the type each register has at each point, a backward
   pass finds which forms later code reads, and each write then stores just
   those. The frame always holds every value that an engine function reads, so
   the collector, error messages and the interpreter see ordinary frames. */
#include "translate.h"
#include "flow.h"
#include "writer.h"

static void work_free(Work *w) {
  free(w->blocks);
  free(w->block_at);
  free(w->orders);
  free(w->in);
  free(w->live);
  free(w->state);
  free(w->reads);
  free(w->read_at);
  free(w->written);
  free(w->touched);
  free(w->names);
  free(w->calls);
  free(w->captured);
  free(w->context);
  free(w->locals);
  free(w->local_types);
}

static Signature typed_signature(const ZxFunction *f) {
  Signature s = {0};
  s.types[s.count++] = I32;
  for (uint32_t k = 0; k < f->arity; k++) {
    s.types[s.count++] = (unsigned char)wasm_type(form_of(f->types[k]));
  }
  uint32_t type = f->types[f->arity];
  s.result = type ? (unsigned char)wasm_type(form_of(type)) : EMPTY;
  return s;
}

/* Translate one function into OUT. TYPED selects the form without a frame. */
static int function(Module *m, uint32_t id, uint32_t entry, int typed, int resumes,
                    Body *out) {
  zx_ready_function(m->r, id);
  const ZxFunction *f = m->r->program.functions + id;
  if (!f->code || !f->length || entry >= f->length ||
      (uint64_t)f->length * ((uint64_t)f->registers + f->locals) >
          (UINT64_C(1) << 26)) {
    return 0;
  }
  /* A program can look at the registers and locals of such a frame. */
  if (f->debug_scope) {
    return 0;
  }
  Bytes body = {0};
  Work w = {.m = m, .f = f, .id = id, .entry = entry, .typed = typed, .out = out};
  w.suspends = ZX_WASM_SUSPENDS && !typed;
  w.leaves = ZX_WASM_LEAVES && !typed;
  w.resumes = resumes;
  w.slots = f->registers + (typed ? 0 : f->locals);
  w.parameters = typed ? 1 + f->arity : BODY_PARAMETERS;
  w.locals = calloc((size_t)w.slots * FORMS + 1, sizeof *w.locals);
  w.captured = calloc((size_t)f->locals + 1, 1);
  int good = w.locals && w.captured && build_blocks(&w) && order_blocks(&w, 0);
  for (uint32_t pc = 0; good && pc < f->length; pc++) {
    if (f->code[pc].op == ZX_OP_CELL_LOCAL && f->code[pc].args[1] < f->locals) {
      w.captured[f->code[pc].args[1]] = 1;
    }
  }
  good = good && find_forms(&w);
  if (good && entry) {
    good = order_blocks(&w, w.block_at[entry]);
  }
  if (good) {
    memory_flow(&w);
    Signature s = {0};
    if (typed) {
      s = typed_signature(f);
    } else {
      s = spelled("iiiii:i");
    }
    out->signature = signature(m, &s);
    if (typed) {
      for (uint32_t pc = 0; pc < f->length && !w.line; pc++) {
        if (f->code[pc].op == ZX_OP_LINE) {
          w.line = f->code[pc].args[0];
        } else if (f->code_lines) {
          w.line = f->code_lines[pc];
        }
      }
      get(&w, 0);
      constant(&w, ZX_CALL_DEPTH);
      op(&w, 0x4f);
      op(&w, 0x04);
      op(&w, EMPTY);
      trap(&w, 0);
      op(&w, 0x0b);
    }
    uint32_t start = w.orders[0];
#ifdef ZX_WASM_ASYNCIFY
    if (w.suspends && !resumes) {
      op1(&w, 0x23, STATE);
      op(&w, 0x04);
      op(&w, EMPTY);
      for (uint32_t k = 0; k < BODY_PARAMETERS; k++) {
        get(&w, k);
      }
      op1(&w, 0x23, STATE_DATA);
      constant(&w, id);
      call(&w, FUNCTION(zx_wasm_resume_slot), "ii:i");
      op1(&w, 0x11, out->signature);
      byte(&out->code, 0);
      op(&w, 0x0f);
      op(&w, 0x0b);
    }
    if (w.suspends) {
      op(&w, 0x02);
      op(&w, I32);
      enter(&w, UNWIND, 0);
    }
#endif
    if (w.memory) {
      load_memory(&w);
    }
    if (!typed) {
      /* The frame holds the parameters and, for a call taken over from the
         interpreter, every register. Take the ones later code expects in
         WebAssembly locals. */
      const uint32_t *live =
          (const uint32_t *)(const void *)w.live + (size_t)start * w.slots;
      memset(w.state, ANY, w.slots);
      for (uint32_t reg = 0; reg < w.slots; reg++) {
        for (unsigned form = WORD; form < ANY; form++) {
          if (live[reg] & BIT(form)) {
            push(&w, reg, form);
            set(&w, local(&w, reg, form));
          }
        }
      }
    }
    tree(&w, start);
    op(&w, 0x00);
    op(&w, 0x0b);
#ifdef ZX_WASM_ASYNCIFY
    if (w.suspends) {
      uint32_t place = scratch(&w, I32);
      w.depth--;
      set(&w, place);
      op1(&w, 0x23, STATE_DATA);
      constant(&w, id);
      get(&w, place);
      call(&w, FUNCTION(zx_wasm_suspended), "iii");
      constant(&w, 0);
      op(&w, 0x0b);
    }
#endif
    good = !w.failed && !out->code.failed && w.local_count < 50000;
  }
  if (good) {
    /* The locals are known only now. */
    uint32_t groups = 0;
    for (uint32_t k = 0; k < w.local_count; k++) {
      groups += !k || w.local_types[k] != w.local_types[k - 1];
    }
    u32(&body, groups);
    for (uint32_t k = 0; k < w.local_count;) {
      uint32_t n = 1;
      while (k + n < w.local_count && w.local_types[k + n] == w.local_types[k]) {
        n++;
      }
      u32(&body, n);
      byte(&body, w.local_types[k]);
      k += n;
    }
    size_t shift = body.used;
    put(&body, out->code.data, out->code.used);
    for (uint32_t k = 0; k < out->fixup_count; k++) {
      out->fixups[k].at += shift;
    }
    free(out->code.data);
    out->code = body;
    good = !body.failed;
  }
  work_free(&w);
  return good;
}

static void body_free(Body *body) {
  free(body->code.data);
  free(body->fixups);
  *body = (Body){0};
}

#endif
