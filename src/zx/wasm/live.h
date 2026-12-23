#ifndef ZIRAN_ZX_WASM_LIVE_H
#define ZIRAN_ZX_WASM_LIVE_H
/* When to translate a function, and the calls of the translated ones. Every
   program starts in the interpreter, which reports its busy functions and loops
   (zx_live_busy, zx_live_loop). Part of compiled.c, like calls.h. */
#include "calls.h"
#include "translate.h"
#include <emscripten.h>

typedef struct {
  Body body;
  /* A function that writes a parameter's local keeps its arguments apart. */
  unsigned char refused, own_arguments;
} LiveSite;

typedef struct LiveLoop LiveLoop;

/* A second body of a function that begins at ENTRY: a loop taken over from the
   interpreter, or the place where a suspended call goes on. */
struct LiveLoop {
  LiveLoop *next;
  int resumes;
  uint32_t function, entry;
  Body body;
};

static struct {
  ZxRuntime *runtime;
  LiveSite *sites;
  LiveLoop *loops;
} live;

EM_JS_DEPS(zx_live, "$wasmTable,$wasmMemory");
EM_JS(int, live_slots, (int count), { return wasmTable.grow(count); });
/* "off", "all" for every function before the program starts, or live. */
EM_JS(int, live_mode, (void),
      { return [ "off", "all" ].indexOf(globalThis.zxLiveCode); });
EM_JS(int, live_link,
      (const unsigned char *bytes, int size, const unsigned *imports, int count,
       int functions),
      {
        const engine = {};
        for (let i = 0; i < count; i++) {
          engine[i] = wasmTable.get(HEAPU32[(imports >> 2) + i]);
        }
        const module = new WebAssembly.Module(HEAPU8.slice(bytes, bytes + size));
        const state = {
          s : wasmExports['__asyncify_state'],
          d : wasmExports['__asyncify_data']
        };
        const shared = {m : wasmMemory, t : wasmTable};
        new WebAssembly.Instance(module, {e : shared, f : engine, a : state});
        const done = globalThis.zxLiveStatistics;
        if (done) {
          done.functions += functions;
          done.modules++;
          done.bytes += size;
        }
        return 1;
      });

/* The table index of the first body, or 0. */
static uint32_t live_add(ZxRuntime *r, const ZxWasmRequest *requests, uint32_t count) {
  ZxWasmModule module;
  uint32_t first = (uint32_t)live_slots((int)count);
  if (!zx_wasm_translate(r, requests, count, first, &module)) {
    return 0;
  }
  live_link(module.bytes, (int)module.size, module.imports, (int)module.import_count,
            (int)count);
  zx_wasm_module_linked(&module);
  return first;
}

static ZxValue live_enter(ZxRuntime *r, ZxValue closure, const ZxValue *arguments,
                          size_t count) {
  return invoke(live.sites[closure.heap->function].body, r, closure, arguments, count,
                0);
}

static void live_install(ZxRuntime *r, uint32_t id, uint32_t body) {
  const ZxFunction *f = &r->program.functions[id];
  LiveSite *site = live.sites + id;
  site->body = (Body)(uintptr_t)body;
  for (uint32_t pc = 0; pc < f->length; pc++) {
    const ZxInstruction *i = f->code + pc;
    if (i->op == ZX_OP_LOCAL_SET || i->op == ZX_OP_LOCAL_NEW) {
      site->own_arguments |= i->args[0] < f->arity;
    } else if (i->op == ZX_OP_CELL_LOCAL) {
      site->own_arguments |= i->args[1] < f->arity;
    }
  }
  zx_steps_replace(r, id, live_enter);
  r->program.functions[id].numeric = NULL;
}

void zx_live_busy(ZxRuntime *r, uint32_t id) {
  LiveSite *site = r == live.runtime ? live.sites + id : NULL;
  if (!site || site->body || site->refused) {
    return;
  }
  ZxWasmRequest request = {id, 0, 0};
  uint32_t body = live_add(r, &request, 1);
  if (body) {
    live_install(r, id, body);
  } else {
    site->refused = 1;
  }
}

static LiveLoop *live_find(uint32_t id, uint32_t entry, int resumes) {
  LiveLoop *loop = live.loops;
  while (loop &&
         (loop->function != id || loop->entry != entry || loop->resumes != resumes)) {
    loop = loop->next;
  }
  return loop;
}

static LiveLoop *live_begin(ZxRuntime *r, uint32_t id, uint32_t entry, int resumes) {
  ZxWasmRequest request = {id, entry, resumes};
  uint32_t body = live_add(r, &request, 1);
  LiveLoop *loop = body ? malloc(sizeof *loop) : NULL;
  if (loop) {
    *loop = (LiveLoop){live.loops, resumes, id, entry, (Body)(uintptr_t)body};
    live.loops = loop;
  }
  return loop;
}

int zx_live_loop(ZxRuntime *r, ZxFrame *running, uint32_t id, uint32_t entry,
                 const ZxValue *arguments, size_t count) {
  if (r != live.runtime || live.sites[id].refused) {
    return -1;
  }
  LiveLoop *loop = live_find(id, entry, 0);
  if (loop) {
    /* It runs once more, so later calls are worth a body from the start. */
    zx_live_busy(r, id);
  } else if (!(loop = live_begin(r, id, entry, 0))) {
    live.sites[id].refused = 1;
    return -1;
  }
  Invocation ctx;
  invocation_start(&ctx, r, arguments, count);
  ctx.native.frame = *running;
  r->frame = &ctx.native.frame;
  uint32_t result =
      loop->body(&ctx, running->registers, arguments, running->locals, (uint32_t)count);
  r->frame = running;
  return (int)result;
}

/* Calls that were suspended. While the stack is built again nothing of the
   engine may run, so a missing body is made between two halves of that. */
#ifdef ZX_WASM_ASYNCIFY
EM_JS(void, live_prepare, (uint32_t *data, uint32_t id, uint32_t place), {
  _asyncify_stop_rewind();
  _zx_live_prepare(id, place);
  _asyncify_start_rewind(data);
});

EMSCRIPTEN_KEEPALIVE void zx_live_prepare(uint32_t id, uint32_t place) {
  if (!live_begin(live.runtime, id, place, 1)) {
    zx_error("cannot continue a suspended function");
  }
}
#endif

void zx_wasm_suspended(uint32_t *data, uint32_t id, uint32_t place) {
  (void)id;
  *(uint32_t *)(uintptr_t)data[0] = place;
  data[0] += sizeof place;
}

uint32_t zx_wasm_resume_slot(uint32_t *data, uint32_t id) {
  data[0] -= sizeof(uint32_t);
  uint32_t place = *(uint32_t *)(uintptr_t)data[0];
#ifdef ZX_WASM_ASYNCIFY
  if (!live_find(id, place, 1)) {
    live_prepare(data, id, place);
  }
#endif
  const LiveLoop *loop = live_find(id, place, 1);
  return loop ? (uint32_t)(uintptr_t)loop->body : 0;
}

/* One module with every function, as tests compare it with the interpreter. */
static void live_everything(ZxRuntime *r) {
  uint32_t count = r->program.function_count, used = 0;
  ZxWasmRequest *requests = malloc(((size_t)count + 1) * sizeof *requests);
  for (uint32_t i = 0; requests && i < count; i++) {
    ZxWasmModule probe;
    ZxWasmRequest one = {i, 0, 0};
    ZxValue (*native)(ZxRuntime *, ZxValue, const ZxValue *, size_t) =
        r->program.functions[i].native;
    if ((!native || native == zx_interpret) &&
        zx_wasm_translate(r, &one, 1, 0, &probe)) {
      requests[used++] = one;
      zx_wasm_module_free(&probe);
    }
  }
  uint32_t first = used ? live_add(r, requests, used) : 0;
  for (uint32_t i = 0; first && i < used; i++) {
    live_install(r, requests[i].function, first + i);
  }
  free(requests);
}

void zx_live_bind(ZxRuntime *r) {
  int mode = live_mode();
  if (!mode) {
    return;
  }
#ifdef ZX_WASM_ASYNCIFY
  zx_wasm_suspends = 1;
#endif
  live.sites = calloc((size_t)r->program.function_count + 1, sizeof *live.sites);
  if (!live.sites) {
    zx_error("out of memory");
  }
  live.runtime = r;
  if (mode > 0) {
    live_everything(r);
  }
}

/* Runs the translated body of the closure FN with COUNT arguments: RECEIVER, if
   there is one, and the registers FROM lists. Returns 0 when the call needs the
   general way. */
static int live_call(Invocation *ctx, ZxValue fn, const ZxValue *receiver,
                     const uint32_t *from, uint32_t count, ZxValue *to) {
  ZxRuntime *r = ctx->runtime;
  uint32_t id = fn.heap->function;
  const ZxFunction *f = &r->program.functions[id];
  const LiveSite *site = live.sites + id;
  ZxStackChunk *stack = r->stack;
  uint32_t self = receiver != NULL;
  uint32_t apart = site->own_arguments || count != f->arity ? count : 0;
  size_t slots = (size_t)f->registers + f->locals;
  if (!site->body || f->result == ZX_RESULT_ASYNC || count < f->arity || !stack ||
      slots + apart > stack->capacity - stack->used || r->depth >= ZX_WASM_CALL_DEPTH) {
    return 0;
  }
  const ZxValue *registers = ctx->native.frame.registers;
#define ARGUMENT(k) (self && !(k) ? receiver : registers + from[(k) - self])
  for (uint32_t k = 0; k < f->arity; k++) {
    if (f->parameters[k] != 255 && ARGUMENT(k)->type != f->parameters[k]) {
      return 0;
    }
  }
  /* The frame zx_native_frame builds, without its second copy of the
     arguments. */
  Invocation next;
  ZxFrame *frame = &next.native.frame;
  size_t used = stack->used;
  ZxValue *own = stack->values + used, *locals = own + f->registers;
  ZxValue *arguments = apart ? locals + f->locals : locals;
  r->depth++;
  zx_raise_runtime(r);
  frame->parent = r->frame;
  frame->closure = fn;
  frame->registers = own;
  frame->locals = locals;
  frame->nregisters = f->registers;
  frame->nlocals = f->locals;
  frame->line = 0;
  frame->stack = stack;
  frame->stack_used = used;
  frame->native = 0;
  frame->debug_scope = f->debug_scope;
  frame->debug_count = f->debug_scope_len;
  stack->used = used + slots + apart;
  for (uint32_t i = 0; i < f->registers; i++) {
    own[i].type = 0;
    own[i].word = 0;
  }
  for (uint32_t i = 0; i < f->arity; i++) {
    locals[i] = zx_read_value(ARGUMENT(i));
  }
  for (uint32_t i = f->arity; i < f->locals; i++) {
    locals[i].type = 0;
    locals[i].word = 0;
  }
  for (uint32_t i = 0; i < apart; i++) {
    arguments[i] = zx_read_value(ARGUMENT(i));
  }
#undef ARGUMENT
  invocation_start(&next, r, arguments, count);
  r->frame = frame;
  uint32_t slot = site->body(&next, own, arguments, locals, count);
  int type = own[slot].type;
  uint64_t word = own[slot].word;
  to->type = type;
  to->word = word;
  zx_leave_frame(r, frame);
  return 1;
}

static int live_closure(const ZxRuntime *r, ZxValue fn) {
  return fn.type == ZX_FUNCTION && fn.heap->builtin == ZX_HEAP_CLOSURE &&
         r == live.runtime;
}

/* An ordinary call with its operands in the frame. */
void zx_wasm_call(void *context, const uint32_t *a, uint32_t count) {
  Invocation *ctx = context;
  ZxRuntime *r = ctx->runtime;
  zx_heap_safepoint(r);
  ZxValue *registers = ctx->native.frame.registers;
  uint32_t n = count - 2;
  ZxValue fn = zx_read_value(registers + a[1]);
  if (live_closure(r, fn) && live_call(ctx, fn, NULL, a + 2, n, registers + a[0])) {
    return;
  }
  ZxValue values[n ? n : 1];
  for (uint32_t i = 0; i < n; i++) {
    values[i] = zx_read_value(registers + a[i + 2]);
  }
  ZxValue result = zx_call_values(r, fn, values, n);
  registers[a[0]] = result;
}

/* A method of a record, found and called as the interpreter does it. */
void zx_wasm_method(void *context, const uint32_t *a, uint32_t count) {
  Invocation *ctx = context;
  ZxRuntime *r = ctx->runtime;
  ZxValue *registers = ctx->native.frame.registers;
  const ZxValue *object = registers + a[1];
  if (object->type == ZX_OBJECT) {
    zx_heap_safepoint(r);
    ZxValue fn = zx_kind_method(r, *object, r->program.strings[a[2]]);
    const ZxValue *receiver = NULL;
    uint32_t n = count - 3;
    if (fn.type == ZX_FUNCTION && fn.heap->builtin == ZX_HEAP_NATIVE) {
      ZxValue body = zx_receiver_body(r, fn);
      if (live_closure(r, body)) {
        /* Such a function takes the arguments it names and no others. */
        uint32_t arity = r->program.functions[body.heap->function].arity;
        if (n + 1 >= arity && !live.sites[body.heap->function].own_arguments) {
          n = arity;
          receiver = object;
          fn = body;
        }
      }
    }
    if (live_closure(r, fn) &&
        live_call(ctx, fn, receiver, a + 3, n, registers + a[0])) {
      return;
    }
  }
  zx_op_METHOD(ctx, a, count);
}

#endif
