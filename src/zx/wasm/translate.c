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
#include <stdio.h>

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
      s.types[s.count++] = I32;
      for (uint32_t k = 0; k < f->arity; k++) {
        s.types[s.count++] = (unsigned char)wasm_type(form_of(f->types[k]));
      }
      uint32_t type = f->types[f->arity];
      s.result = type ? (unsigned char)wasm_type(form_of(type)) : EMPTY;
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

#ifdef ZX_WASM_ASYNCIFY
/* Pushes a field of the call that is being built again. */
static void going(Work *w, size_t field) {
  constant(w, (uint32_t)(uintptr_t)&zx_wasm_going + (uint32_t)field);
  memory(w, 0x28, 2, 0);
}

static int continuation(Module *m, Body *out) {
  enum { ID = BODY_PARAMETERS, PLACE, OPERATION, OWN = OPERATION + 1 - ID };

  Work w = {.m = m, .out = out, .parameters = BODY_PARAMETERS, .suspends = 1};
  Signature body = spelled("iiiii:i"), operation = spelled("iii");
  out->signature = signature(m, &body);
  u32(&out->code, 1);
  u32(&out->code, OWN);
  byte(&out->code, I32);
  /* Calls below this one use the same fields. */
  going(&w, offsetof(ZxWasmGoing, function));
  set(&w, ID);
  going(&w, offsetof(ZxWasmGoing, place));
  set(&w, PLACE);
  going(&w, offsetof(ZxWasmGoing, operation));
  set(&w, OPERATION);
  op(&w, 0x02);
  op(&w, I32);
  enter(&w, UNWIND, 0);
  get(&w, OPERATION);
  open_if(&w);
  get(&w, CTX);
  going(&w, offsetof(ZxWasmGoing, operands));
  going(&w, offsetof(ZxWasmGoing, count));
  get(&w, OPERATION);
  op1(&w, 0x11, signature(m, &operation));
  byte(&out->code, 0);
  get(&w, PLACE);
  leave_suspended(&w);
  get(&w, PLACE);
  constant(&w, 1);
  op(&w, 0x6a);
  constant(&w, ZX_WASM_REST);
  op(&w, 0x72);
  set(&w, PLACE);
  close_if(&w);
  get(&w, CTX);
  get(&w, ARGS);
  get(&w, COUNT);
  get(&w, PLACE);
  call(&w, FUNCTION(zx_wasm_rest), "iiii:i");
  get(&w, PLACE);
  leave_suspended(&w);
  op(&w, 0x0f);
  op(&w, 0x0b);
  w.depth--;
  set(&w, PLACE);
  op1(&w, 0x23, STATE_DATA);
  get(&w, ID);
  get(&w, PLACE);
  call(&w, FUNCTION(zx_wasm_suspended), "iii");
  constant(&w, 0);
  op(&w, 0x0b);
  int good = !w.failed && !out->code.failed;
  free(w.context);
  return good;
}
#endif

/* The ordinary body around a typed function. */
static int adapter(Module *m, uint32_t id, uint32_t target, Body *out) {
  const ZxFunction *f = m->r->program.functions + id;
  Work w = {.m = m, .f = f, .id = id, .out = out, .parameters = BODY_PARAMETERS};
  Signature s = spelled("iiiii:i");
  out->signature = signature(m, &s);
  uint32_t type = f->types[f->arity];
  unsigned form = form_of(type);
  uint32_t kept = BODY_PARAMETERS;
  u32(&out->code, type ? 1 : 0);
  if (type) {
    u32(&out->code, 1);
    byte(&out->code, wasm_type(form));
  }
  push_runtime(&w, offsetof(ZxRuntime, depth));
  memory(&w, 0x28, 2, 0);
  for (uint32_t k = 0; k < f->arity; k++) {
    unsigned want = form_of(f->types[k]);
    get(&w, ARGS);
    if (want == UNSIGNED || want == WIDE) {
      constant(&w, k);
      call(&w, want == WIDE ? FUNCTION(zx_ir_typed_i64) : FUNCTION(zx_ir_typed_i32),
           want == WIDE ? "ii:l" : "ii:i");
      continue;
    }
    memory(&w, 0x2b, 3, WORD_AT(k));
    if (want == TRUTH) {
      number(&w, 0);
      op(&w, 0x62);
    } else {
      convert(&w, FLOAT, want);
    }
  }
  fixup(&w, LOCAL_FUNCTION + target);
  if (type) {
    set(&w, kept);
    get(&w, REGS);
    push_tag(&w, form);
    memory(&w, 0x36, 2, TYPE_AT(0));
    get(&w, REGS);
    get(&w, kept);
    if (form == WIDE) {
      memory(&w, 0x37, 3, WORD_AT(0));
    } else {
      if (form == TRUTH) {
        op(&w, 0xb8);
      } else {
        convert(&w, form, FLOAT);
      }
      memory(&w, 0x39, 3, WORD_AT(0));
    }
  }
  constant(&w, 0);
  op(&w, 0x0b);
  return !w.failed && !out->code.failed;
}

static void section(Bytes *out, unsigned id, Bytes *content) {
  byte(out, id);
  u32(out, (uint32_t)content->used);
  put(out, content->data, content->used);
  out->failed |= content->failed;
  free(content->data);
  *content = (Bytes){0};
}

static void name(Bytes *b, const char *text) {
  u32(b, (uint32_t)strlen(text));
  put(b, text, strlen(text));
}

static void assemble(Module *m, Body *bodies, uint32_t body_count, uint32_t requests,
                     uint32_t first, Bytes *out) {
  static const unsigned char header[] = {0, 'a', 's', 'm', 1, 0, 0, 0};
  Bytes b = {0};
  put(out, header, sizeof header);
  u32(&b, m->signature_count);
  for (uint32_t i = 0; i < m->signature_count; i++) {
    const Signature *s = m->signatures + i;
    byte(&b, 0x60);
    u32(&b, s->count);
    put(&b, s->types, s->count);
    byte(&b, s->result != EMPTY);
    if (s->result != EMPTY) {
      byte(&b, s->result);
    }
  }
  section(out, 1, &b);
  u32(&b, m->import_count + 2 + (ZX_WASM_SUSPENDS ? 2 : 0));
  if (ZX_WASM_SUSPENDS) {
    for (uint32_t i = STATE; i <= STATE_DATA; i++) {
      name(&b, "a");
      name(&b, i == STATE ? "s" : "d");
      byte(&b, 3);
      byte(&b, I32);
      byte(&b, 1);
    }
  }
  name(&b, "e");
  name(&b, "m");
  byte(&b, 2);
  byte(&b, 0);
  u32(&b, 1);
  name(&b, "e");
  name(&b, "t");
  byte(&b, 1);
  byte(&b, 0x70);
  byte(&b, 0);
  u32(&b, 0);
  for (uint32_t i = 0; i < m->import_count; i++) {
    char text[12];
    snprintf(text, sizeof text, "%u", (unsigned)i);
    name(&b, "f");
    name(&b, text);
    byte(&b, 0);
    u32(&b, m->imports[i].signature);
  }
  section(out, 2, &b);
  u32(&b, body_count);
  for (uint32_t i = 0; i < body_count; i++) {
    u32(&b, bodies[i].signature);
  }
  section(out, 3, &b);
  /* The bodies for the engine come first and fill the table. */
  u32(&b, 1);
  byte(&b, 0);
  byte(&b, 0x41);
  s64(&b, (int32_t)first);
  byte(&b, 0x0b);
  u32(&b, requests);
  for (uint32_t i = 0; i < requests; i++) {
    u32(&b, m->import_count + i);
  }
  section(out, 9, &b);
  u32(&b, body_count);
  for (uint32_t i = 0; i < body_count; i++) {
    Bytes code = {0};
    size_t from = 0;
    for (uint32_t k = 0; k < bodies[i].fixup_count; k++) {
      const Fixup *f = bodies[i].fixups + k;
      put(&code, bodies[i].code.data + from, f->at - from);
      from = f->at;
      u32(&code, f->function < LOCAL_FUNCTION
                     ? f->function
                     : m->import_count + requests + (f->function - LOCAL_FUNCTION));
    }
    put(&code, bodies[i].code.data + from, bodies[i].code.used - from);
    u32(&b, (uint32_t)code.used);
    put(&b, code.data, code.used);
    b.failed |= code.failed;
    free(code.data);
  }
  section(out, 10, &b);
}

/* Room for one remembered field for each read and write. */
static int places(Module *m, const ZxWasmRequest *requests, uint32_t count) {
  size_t n = 0;
  for (uint32_t i = 0; i < count; i++) {
    zx_ready_function(m->r, requests[i].function);
    const ZxFunction *f = m->r->program.functions + requests[i].function;
    for (uint32_t pc = 0; f->code && pc < f->length; pc++) {
      n += f->code[pc].op == ZX_OP_GET || f->code[pc].op == ZX_OP_SET;
    }
  }
  m->places = malloc((n + 1) * sizeof *m->places);
  if (m->places) {
    memset(m->places, 255, (n + 1) * sizeof *m->places);
  }
  return m->places != NULL;
}

static void body_free(Body *body) {
  free(body->code.data);
  free(body->fixups);
  *body = (Body){0};
}

/* The module of the bodies, and the engine functions it imports. */
static int finish_module(Module *m, Body *bodies, uint32_t body_count,
                         uint32_t requests, uint32_t first, ZxWasmModule *out) {
  Bytes bytes = {0};
  assemble(m, bodies, body_count, requests, first, &bytes);
  out->bytes = bytes.data;
  out->size = bytes.used;
  out->import_count = m->import_count;
  out->imports = malloc(((size_t)m->import_count + 1) * sizeof *out->imports);
  for (uint32_t i = 0; out->imports && i < m->import_count; i++) {
    out->imports[i] = m->imports[i].pointer;
  }
  return !bytes.failed && out->imports;
}

#ifdef ZX_WASM_ASYNCIFY
int zx_wasm_continuation(ZxRuntime *r, uint32_t slot, ZxWasmModule *out) {
  Module m = {.r = r};
  Body body = {0};
  memset(out, 0, sizeof *out);
  int good =
      continuation(&m, &body) && !m.failed && finish_module(&m, &body, 1, 1, slot, out);
  body_free(&body);
  free(m.signatures);
  free(m.imports);
  if (!good) {
    zx_wasm_module_free(out);
  }
  return good;
}
#endif

int zx_wasm_translate(ZxRuntime *r, ZxWasmRequest *requests, uint32_t count,
                      uint32_t first, ZxWasmModule *out) {
  Module m = {.r = r};
  uint32_t size = count, used = 0, accepted = 0;
  Body *bodies = calloc((size_t)count + 1, sizeof *bodies);
  int good = bodies && places(&m, requests, count);
  memset(out, 0, sizeof *out);
  for (uint32_t i = 0; good && i < count; i++) {
    uint32_t id = requests[i].function;
    uint32_t target =
        requests[i].entry || requests[i].resumes ? UINT32_MAX : typed_function(&m, id);
    int done = target != UINT32_MAX ? adapter(&m, id, target, bodies + i)
                                    : function(&m, id, requests[i].entry, 0,
                                               requests[i].resumes, bodies + i);
    requests[i].refused = !done;
    accepted += done;
    if (!done) {
      /* The slot in the table needs some body. */
      Signature s = spelled("iiiii:i");
      body_free(bodies + i);
      bodies[i].signature = signature(&m, &s);
      u32(&bodies[i].code, 0);
      byte(&bodies[i].code, 0x00);
      byte(&bodies[i].code, 0x0b);
      good = !bodies[i].code.failed;
    }
  }
  good = good && accepted;
  used = count;
  /* Bodies that call typed functions add them to the list as they go. */
  for (uint32_t i = 0; good && i < m.typed_count; i++) {
    if (used == size) {
      Body *grown = realloc(bodies, ((size_t)size * 2 + 16) * sizeof *bodies);
      if (!grown) {
        good = 0;
        break;
      }
      memset(grown + size, 0, ((size_t)size + 16) * sizeof *bodies);
      bodies = grown;
      size = size * 2 + 16;
    }
    good = function(&m, m.typed[i], 0, 1, 0, bodies + used++);
  }
  if (good && !m.failed) {
    good = finish_module(&m, bodies, used, count, first, out);
  }
  for (uint32_t i = 0; i < used; i++) {
    body_free(bodies + i);
  }
  free(bodies);
  free(m.signatures);
  free(m.imports);
  free(m.typed);
  out->places = m.places;
  if (!good || m.failed) {
    zx_wasm_module_free(out);
    return 0;
  }
  return 1;
}

void zx_wasm_module_linked(ZxWasmModule *m) {
  free(m->bytes);
  free(m->imports);
  memset(m, 0, sizeof *m);
}

void zx_wasm_module_free(ZxWasmModule *m) {
  free(m->places);
  zx_wasm_module_linked(m);
}
