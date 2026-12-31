#include "function.h"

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
  fixup(&w, target);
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

/* Bind the host-compiled numeric ABI to this engine's frame layout. The
   browser validates the imported function type when linking this adapter. */
int zx_wasm_adapter(ZxRuntime *r, uint32_t id, uint32_t target, uint32_t first,
                    ZxWasmModule *out) {
  Module m = {.r = r};
  Body body = {0};
  memset(out, 0, sizeof *out);
  int good = id < r->program.function_count && typed_function(&m, id) == 0;
  if (good) {
    Signature s = typed_signature(r->program.functions + id);
    uint32_t index = import_type(&m, target, signature(&m, &s));
    good = adapter(&m, id, index, &body) && !m.failed &&
           finish_module(&m, &body, 1, 1, first, out);
  }
  body_free(&body);
  free(m.typed_index);
  free(m.typed);
  free(m.signatures);
  free(m.imports);
  if (!good) {
    zx_wasm_module_free(out);
  }
  return good;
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
    int done =
        target != UINT32_MAX
            ? adapter(&m, id, LOCAL_FUNCTION + target, bodies + i)
            : function(&m, id, requests[i].entry, 0, requests[i].resumes, bodies + i);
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
  free(m.typed_index);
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
