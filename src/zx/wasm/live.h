#ifndef ZIRAN_ZX_WASM_LIVE_H
#define ZIRAN_ZX_WASM_LIVE_H
/* When to translate a function, and the calls of the translated ones. Every
   program starts in the interpreter, which reports its busy functions and loops
   (zx_live_busy, zx_live_loop). They wait until the page has time, are
   translated in short slices, several into one module, and the browser compiles
   the module beside the page. Only a turn that has already taken long, which no
   module could reach before its end, gets its bodies at once, as far as the browser
   allows that. Part of compiled.c, like calls.h. */
#include "calls.h"
#include "translate.h"
#include <emscripten.h>

/* Milliseconds: a turn that is long, the time a slice may take, and the longest
   time for one function while the page is not idle. */
enum { LIVE_LONG_TURN = 8, LIVE_SLICE = 2, LIVE_PAUSE = 3 };

/* The largest module that every browser compiles at once in a page. Chrome before
   version 115 refuses larger ones there. */
enum { LIVE_SMALL = 4096 };

/* A program that never settles does not fill the browser's memory. */
enum { LIVE_MODULES = 500, LIVE_BYTES = 32 << 20 };

/* The instructions of the longest function to translate. Chrome compiles no more
   than 8 MB at once, and an instruction takes about 20 bytes. */
enum { LIVE_LENGTH = 100000 };

/* What became of a wish for a body: it waits, or the browser compiles it. */
enum { LIVE_WAITS = 1, LIVE_COMPILES };

typedef struct {
  Body body;
  /* A function that writes a parameter's local keeps its arguments apart. */
  unsigned char wanted, refused, own_arguments;
} LiveSite;

typedef struct LiveLoop LiveLoop;

/* A second body of a function that begins at ENTRY: a loop taken over from the
   interpreter, or the place where a call goes on that has waited. BODY is NULL until
   it is ready. */
struct LiveLoop {
  LiveLoop *next;
  uint32_t function, entry;
  unsigned char resumes, wanted, refused;
  unsigned char waits; /* How often a call has gone on here without a body. */
  Body body;
};

/* A module that the browser compiles. */
typedef struct {
  uint32_t first, count;
  ZxWasmRequest requests[];
} LiveModule;

EMSCRIPTEN_KEEPALIVE void zx_live_ready(LiveModule *batch, int good);

static struct {
  ZxRuntime *runtime;
  LiveSite *sites;
  LiveLoop *loops;
  ZxWasmRequest *waiting;
  uint32_t waiting_count, waiting_size;
  uint32_t modules;
  size_t bytes;
  /* When the turn reported something first, or 0, and whether a slice is due. */
  double since;
  int due;
  /* Whether the browser compiles more than LIVE_SMALL at once, and whether every body
     has to be made so, as tests need it. */
  int large, at_once;
#ifdef ZX_WASM_ASYNCIFY
  /* The body that goes on with any suspended call. */
  uint32_t continuation;
#endif
  /* Milliseconds spent on so many instructions. Begins as if the engine were as
     slow as a browser that has only just loaded it. */
  double took, instructions;
#ifdef ZX_WASM_ASYNCIFY
  /* Places of suspended calls, noted while the stack unwinds. */
  ZxWasmRequest suspended[32];
  uint32_t suspended_count;
#endif
} live = {.took = 4, .instructions = 300};

EM_JS_DEPS(zx_live, "$wasmTable,$wasmMemory");
EM_JS(int, live_slots, (int count), { return wasmTable.grow(count); });
/* "off", "all" for every function before the program starts, "now" for each at
   its first report, or live. */
EM_JS(int, live_mode, (void),
      { return [ "off", "all", "now" ].indexOf(globalThis.zxLiveCode); });
/* An empty module with an 8 KB section that means nothing shows it. */
EM_JS(int, live_large, (void), {
  const module = new Uint8Array(8203);
  module.set([ 0, 97, 115, 109, 1, 0, 0, 0, 0, 128, 64 ]);
  try {
    return new WebAssembly.Module(module) ? 1 : 0;
  } catch (error) {
    return 0;
  }
});
#ifdef ZX_WASM_ASYNCIFY
/* Asyncify's own variables, for the modules that live_link makes. */
EM_JS(void, live_asyncify, (void), {
  wasmTable.asyncify = {
    s : wasmExports['__asyncify_state'],
    d : wasmExports['__asyncify_data']
  };
});
#endif
/* The module now, or later for BATCH. */
EM_JS(void, live_link,
      (const unsigned char *bytes, int size, const unsigned *imports, int count,
       int functions, LiveModule *batch, double took),
      {
        const engine = {};
        for (let i = 0; i < count; i++) {
          engine[i] = wasmTable.get(HEAPU32[(imports >> 2) + i]);
        }
        const shared = {m : wasmMemory, t : wasmTable};
        const all = {e : shared, f : engine, a : wasmTable.asyncify};
        const code = HEAPU8.slice(bytes, bytes + size);
        const done = globalThis.zxLiveStatistics;
        if (done) {
          done.functions += functions;
          done.modules++;
          done.bytes += size;
          done.longest = Math.max(done.longest || 0, took);
        }
        if (!batch) {
          new WebAssembly.Instance(new WebAssembly.Module(code), all);
          return;
        }
        const ready = function(module) {
          return WebAssembly.instantiate(module, all);
        };
        WebAssembly.compile(code).then(ready).then(
            function() { _zx_live_ready(batch, 1); },
            function() { _zx_live_ready(batch, 0); });
      });
/* Calls zx_live_turn once the page's current task is over. */
EM_JS(void, live_turn, (void),
      { Promise.resolve().then(function() { _zx_live_turn(); }); });
/* Calls zx_live_slice with the idle time, after at least DELAY milliseconds. */
EM_JS(void, live_later, (double delay), {
  const slice = function(deadline) {
    const idle = deadline && !deadline.didTimeout;
    _zx_live_slice(idle ? deadline.timeRemaining() : 0);
  };
  const start = function() {
    if (globalThis.requestIdleCallback) {
      requestIdleCallback(slice, {timeout : 200});
    } else {
      slice();
    }
  };
  setTimeout(start, delay);
});

static int live_full(void) {
  return live.modules >= LIVE_MODULES || live.bytes >= LIVE_BYTES;
}

static ZxValue live_enter(ZxRuntime *r, ZxValue closure, const ZxValue *arguments,
                          size_t count) {
  return invoke(live.sites[closure.heap->function].body, r, closure, arguments, count,
                0);
}

static LiveLoop *live_find(uint32_t id, uint32_t entry, int resumes) {
  LiveLoop *loop = live.loops;
  while (loop &&
         (loop->function != id || loop->entry != entry || loop->resumes != resumes)) {
    loop = loop->next;
  }
  return loop;
}

/* The entry for a second body, made without one if it is new. */
static LiveLoop *live_place(uint32_t id, uint32_t entry, int resumes) {
  LiveLoop *loop = live_find(id, entry, resumes);
  if (!loop && (loop = malloc(sizeof *loop))) {
    *loop = (LiveLoop){live.loops, id, entry, (unsigned char)resumes, 0, 0, 0, NULL};
    live.loops = loop;
  }
  return loop;
}

/* Takes the body in table slot SLOT into use. */
static void live_install(ZxRuntime *r, const ZxWasmRequest *request, uint32_t slot) {
  uint32_t id = request->function;
  const ZxFunction *f = &r->program.functions[id];
  LiveSite *site = live.sites + id;
  if (request->entry || request->resumes) {
    LiveLoop *loop = live_place(id, request->entry, request->resumes);
    if (loop && request->refused) {
      loop->refused = 1;
    } else if (loop) {
      loop->body = (Body)(uintptr_t)slot;
    }
    return;
  }
  if (request->refused || site->body) {
    site->refused |= request->refused;
    return;
  }
  site->body = (Body)(uintptr_t)slot;
  for (uint32_t pc = 0; pc < f->length; pc++) {
    const ZxInstruction *i = f->code + pc;
    if (i->op == ZX_OP_LOCAL_SET || i->op == ZX_OP_LOCAL_NEW) {
      site->own_arguments |= i->args[0] < f->arity;
    } else if (i->op == ZX_OP_CELL_LOCAL) {
      site->own_arguments |= i->args[1] < f->arity;
    }
  }
  zx_steps_replace(r, id, live_enter);
  r->program.functions[id].leaf = NULL;
}

/* Whether to translate at once. Measures the turn from its first report. */
static int live_long_turn(void) {
  double now = emscripten_get_now();
  if (!live.since) {
    live.since = now;
    live_turn();
  }
  return live.at_once || now - live.since > LIVE_LONG_TURN;
}

static unsigned char *live_wanted(uint32_t id, uint32_t entry, int resumes) {
  LiveLoop *loop = entry || resumes ? live_place(id, entry, resumes) : NULL;
  return loop ? &loop->wanted : entry || resumes ? NULL : &live.sites[id].wanted;
}

/* Room for COUNT requests, or NULL. */
static LiveModule *live_batch(uint32_t count) {
  LiveModule *batch = malloc(sizeof *batch + count * sizeof *batch->requests);
  if (batch) {
    batch->count = 0;
  }
  return batch;
}

/* Translates BATCH into one module and takes its bodies into use: before it returns
   with NOW, if the browser allows that, or else once they are compiled. */
static void live_add(ZxRuntime *r, LiveModule *batch, int now) {
  ZxWasmModule module;
  uint32_t length = 0, accepted = 0;
  double began = emscripten_get_now();
  batch->first = (uint32_t)live_slots((int)batch->count);
  if (!zx_wasm_translate(r, batch->requests, batch->count, batch->first, &module)) {
    zx_live_ready(batch, 0);
    return;
  }
  double took = emscripten_get_now() - began;
  for (uint32_t i = 0; i < batch->count; i++) {
    const ZxWasmRequest *request = batch->requests + i;
    length += r->program.functions[request->function].length;
    accepted += !request->refused;
    unsigned char *wanted =
        live_wanted(request->function, request->entry, request->resumes);
    if (wanted) {
      *wanted = LIVE_COMPILES;
    }
  }
  live.took += took;
  live.instructions += length;
  live.modules++;
  live.bytes += module.size;
  now = now && (live.large || module.size <= LIVE_SMALL);
  live_link(module.bytes, (int)module.size, module.imports, (int)module.import_count,
            (int)accepted, now ? NULL : batch, now ? 0 : took);
  zx_wasm_module_linked(&module);
  if (now) {
    zx_live_ready(batch, 1);
  }
}

/* Makes the body NOW, or lets it wait until the page has time. */
static void live_ask(ZxRuntime *r, uint32_t id, uint32_t entry, int resumes, int now) {
  ZxWasmRequest request = {id, entry, (unsigned char)resumes, 0};
  unsigned char *wanted = live_wanted(id, entry, resumes);
  if (!wanted || *wanted == LIVE_COMPILES || (*wanted && !now)) {
    return;
  }
  if (now) {
    LiveModule *batch = live_batch(1);
    if (batch) {
      batch->requests[batch->count++] = request;
      live_add(r, batch, 1);
    }
    return;
  }
  if (live.waiting_count == live.waiting_size) {
    uint32_t size = live.waiting_size ? live.waiting_size * 2 : 64;
    ZxWasmRequest *waiting = realloc(live.waiting, size * sizeof *waiting);
    if (!waiting) {
      return;
    }
    live.waiting = waiting;
    live.waiting_size = size;
  }
  live.waiting[live.waiting_count++] = request;
  *wanted = LIVE_WAITS;
}

static void live_schedule(void) {
  if (live.waiting_count && !live.due) {
    live.due = 1;
    /* The more modules there are, the more functions share the next one. */
    live_later(live.modules * 10.0);
  }
}

EMSCRIPTEN_KEEPALIVE void zx_live_turn(void) {
  ZX_ONLY_WITH(ZX_PART_LIVE);
  live.since = 0;
  if (!live.runtime) {
    return;
  }
#ifdef ZX_WASM_ASYNCIFY
  uint32_t count = live.suspended_count;
  live.suspended_count = 0;
  for (uint32_t i = 0; i < count; i++) {
    const ZxWasmRequest *at = live.suspended + i;
    live_ask(live.runtime, at->function, at->entry, 1, live.at_once);
  }
#endif
  live_schedule();
}

/* Translates what fits: IDLE is how many milliseconds the page needs nothing. */
EMSCRIPTEN_KEEPALIVE void zx_live_slice(double idle) {
  ZX_ONLY_WITH(ZX_PART_LIVE);
  ZxRuntime *r = live.runtime;
  if (!r) {
    return;
  }
  double slice = idle / 2 > LIVE_SLICE ? idle / 2 : LIVE_SLICE;
  double pause = idle > LIVE_PAUSE ? idle : LIVE_PAUSE;
  uint32_t left = 0;
  live.due = 0;
  LiveModule *batch = live_full() ? NULL : live_batch(live.waiting_count);
  if (!batch) {
    return;
  }
  for (uint32_t i = 0; i < live.waiting_count; i++) {
    ZxWasmRequest request = live.waiting[i];
    unsigned char *wanted =
        live_wanted(request.function, request.entry, request.resumes);
    if (!wanted || *wanted == LIVE_COMPILES) {
      continue;
    }
    double took =
        r->program.functions[request.function].length * live.took / live.instructions;
    if (batch->count ? took <= slice : took <= pause) {
      slice -= took;
      batch->requests[batch->count++] = request;
    } else if (took <= LIVE_PAUSE) {
      live.waiting[left++] = request;
    } else {
      /* Too long for now. Its next report asks again. */
      *wanted = 0;
    }
  }
  live.waiting_count = left;
  if (!batch->count) {
    free(batch);
    return;
  }
  live_add(r, batch, 0);
  live_schedule();
}

/* Takes the bodies into use, or notes that there are none. */
void zx_live_ready(LiveModule *batch, int good) {
  ZX_ONLY_WITH(ZX_PART_LIVE);
  for (uint32_t i = 0; live.runtime && i < batch->count; i++) {
    batch->requests[i].refused |= !good;
    live_install(live.runtime, batch->requests + i, batch->first + i);
  }
  free(batch);
}

void zx_live_busy(ZxRuntime *r, uint32_t id) {
  LiveSite *site = r == live.runtime ? live.sites + id : NULL;
  if (!site || site->body || site->refused || live_full()) {
    return;
  }
  live_ask(r, id, 0, 0, live_long_turn());
}

/* Runs a body that takes over the call of RUNNING. Returns the register of its result.
 */
static uint32_t live_over(Body body, ZxRuntime *r, ZxFrame *running,
                          const ZxValue *arguments, size_t count) {
#ifdef ZX_RESUMABLE
  /* A call that goes on again and again keeps the one record it has. */
  Invocation *ctx = (Invocation *)(void *)running;
  ZxStackChunk *stack = r->stack;
  size_t used = stack->used;
  if (!running->hosted) {
    ctx = zx_stack_record(r, sizeof *ctx, &stack, &used);
    ctx->native.frame = *running;
    ctx->native.frame.hosted = 1;
    ctx->native.frame.top = r->stack->values + r->stack->used;
  }
  ctx->native.frame.plan = NULL;
#else
  Invocation own, *ctx = &own;
  ctx->native.frame = *running;
#endif
  invocation_start(ctx, r, arguments, count);
  r->frame = &ctx->native.frame;
  uint32_t result =
      body(ctx, running->registers, arguments, running->locals, (uint32_t)count);
  r->frame = running;
#ifdef ZX_RESUMABLE
  r->stack = stack;
  stack->used = used;
#endif
  return result;
}

int zx_live_loop(ZxRuntime *r, ZxFrame *running, uint32_t id, uint32_t entry,
                 const ZxValue *arguments, size_t count) {
  LiveLoop *loop = r == live.runtime ? live_find(id, entry, 0) : NULL;
  if (r != live.runtime || live.sites[id].refused || (loop && loop->refused)) {
    return -1;
  }
  if (loop && loop->body) {
    /* It runs once more, so later calls are worth a body from the start. */
    zx_live_busy(r, id);
  } else {
    if (live_full()) {
      return -1;
    }
    int now = live_long_turn();
    if (!now && !live.sites[id].body) {
      zx_live_busy(r, id);
    } else {
      /* Later calls may be translated, but this one still goes on. */
      live_ask(r, id, entry, 0, now);
      loop = live_find(id, entry, 0);
    }
    if (!loop || !loop->body) {
      return -1;
    }
  }
  return (int)live_over(loop->body, r, running, arguments, count);
}

#ifdef ZX_RESUMABLE
/* A place that a call has to reach so often is worth a body of its own. */
enum { LIVE_WAITED = 8 };

int zx_live_on(ZxRuntime *r, ZxFrame *frame, uint32_t id, uint32_t entry,
               ZxValue *result) {
  if (r != live.runtime || live.sites[id].refused) {
    return 0;
  }
  LiveLoop *place = live_place(id, entry, 0);
  if (!place || place->refused) {
    return 0;
  }
  if (!place->body) {
    if (live_full() || (!live.at_once && ++place->waits < LIVE_WAITED)) {
      return 0;
    }
    place->waits = 0;
    live_ask(r, id, entry, 0, live_long_turn());
    if (!place->body) {
      return 0;
    }
  }
  uint32_t slot = live_over(place->body, r, frame, frame->args, frame->argc);
  *result = zx_read_value(zx_frame_register(frame, slot));
  zx_leave_frame(r, frame);
  return 1;
}
#endif

#ifdef ZX_WASM_ASYNCIFY
/* Calls that were suspended. While the stack is built again nothing of the engine may
   run, so one body is ready for every place that has none of its own yet. */
ZxWasmGoing zx_wasm_going;

void zx_wasm_suspended(uint32_t *data, uint32_t id, uint32_t place) {
  *(uint32_t *)(uintptr_t)data[0] = place;
  data[0] += sizeof place;
  /* The call goes on in a later turn, most of the time. */
  const LiveLoop *loop = live_find(id, place, 1);
  if (!(place & ZX_WASM_REST) && !(loop && (loop->body || loop->wanted)) &&
      live.suspended_count < sizeof live.suspended / sizeof *live.suspended) {
    live.suspended[live.suspended_count++] = (ZxWasmRequest){id, place, 1, 0};
    (void)live_long_turn();
  }
}

uint32_t zx_wasm_resume_slot(uint32_t *data, uint32_t id) {
  data[0] -= sizeof(uint32_t);
  uint32_t place = *(uint32_t *)(uintptr_t)data[0];
  const LiveLoop *loop = live_find(id, place, 1);
  if (loop && loop->body) {
    return (uint32_t)(uintptr_t)loop->body;
  }
  zx_wasm_going = (ZxWasmGoing){id, place, 0, 0, 0};
  if (!(place & ZX_WASM_REST)) {
    const ZxInstruction *i = live.runtime->program.functions[id].code + place;
    zx_wasm_going.operation = operation_slot(i->op);
    zx_wasm_going.operands = (uint32_t)(uintptr_t)i->args;
    zx_wasm_going.count = i->count;
  }
  return live.continuation;
}

uint32_t zx_wasm_rest(void *context, const ZxValue *arguments, uint32_t count,
                      uint32_t place) {
  Invocation *ctx = context;
  ZxFrame *frame = &ctx->native.frame;
  frame->registers[0] =
      zx_interpret_rest(ctx->runtime, frame, place & ~ZX_WASM_REST, arguments, count);
  return 0;
}

/* Links the body for suspended calls. Returns its table slot. */
static uint32_t live_continuation(ZxRuntime *r) {
  ZxWasmModule module;
  uint32_t slot = (uint32_t)live_slots(1);
  if (!zx_wasm_continuation(r, slot, &module)) {
    zx_error("out of memory");
  }
  live_link(module.bytes, (int)module.size, module.imports, (int)module.import_count, 0,
            NULL, 0);
  zx_wasm_module_linked(&module);
  return slot;
}
#endif

/* The host module has no addresses. Resolve its named imports here, then
   install an adapter with this engine's frame layout in the next slot. */
static void live_trap(uint32_t code, uint32_t line, uint32_t id) {
  zx_ir_typed_trap(&live.runtime->memory, code, line, id);
}

static uint32_t live_memory_base(void) {
  return (uintptr_t)live.runtime->memory.base;
}

static uint32_t live_memory_size(void) {
  return live.runtime->memory.size;
}

static void live_memory_check(uint32_t address, uint32_t width, uint32_t line,
                              uint32_t id) {
  zx_wasm_memory_check(&live.runtime->memory, address, width, line, id);
}

static uint32_t live_memory(uint32_t op, uint32_t a, uint32_t b, uint32_t c) {
  return zx_ir_memory(&live.runtime->memory, op, a, b, c);
}

/* Host pointers never enter a separately compiled module. The image reader
   checks ownership and slot types, and these imports only expose scalars. */
static ZxModule *live_global_module(uint32_t module, uint32_t slot) {
  ZxProgram *p = &live.runtime->program;
  if (module >= p->module_count || slot >= p->modules[module].slots ||
      !p->modules[module].types || p->modules[module].types[slot] == ZX01_DYN) {
    zx_error("invalid compiled ZX global");
  }
  return p->modules + module;
}

static uint64_t live_global_bits(uint32_t module, uint32_t slot) {
  ZxModule *m = live_global_module(module, slot);
  return zx_typed_bits(m->types[slot], m->globals[slot]);
}

static void live_set_global_bits(uint32_t module, uint32_t slot, uint64_t bits) {
  ZxModule *m = live_global_module(module, slot);
  m->globals[slot] = zx_typed_value(m->types[slot], bits);
}

EM_JS(int, live_typed_id, (unsigned index), {
  const typed = Module['zxTyped'];
  if (!typed) {
    return -1;
  }
  if (!Array.isArray(typed.id)) {
    return index ? -1 : typed.id;
  }
  return index < typed.id.length ? typed.id[index] : -1;
});
EM_JS(void, live_typed_link, (unsigned slot, unsigned index, const unsigned *helpers), {
  const typed = Module['zxTyped'];
  if (index) {
    wasmTable.set(slot, typed.entries['run' + index]);
    return;
  }
  const names = [
    'zx_ir_typed_trap', 'zx_ir_missing_return', 'zx_wasm_word', 'zx_wasm_remainder',
    'zx_wasm_power', 'zx_wasm_fmodf', 'zx_wasm_fmod', 'zx_memory_base',
    'zx_memory_size', 'zx_wasm_memory_check', 'zx_ir_memory', 'zx_global_bits',
    'zx_set_global_bits'
  ];
  const imports = {memory : wasmMemory};
  for (let i = 0; i < names.length; i++) {
    imports[names[i]] = wasmTable.get(HEAPU32[(helpers >> 2) + i]);
  }
  const instance = new WebAssembly.Instance(typed.module, {'zx.typed.v1' : imports});
  typed.entries = instance.exports;
  wasmTable.set(slot, instance.exports.run);
  typed.bound = true;
});

static void live_typed(ZxRuntime *r, uint32_t id, uint32_t index) {
  const unsigned helpers[] = {
      (uintptr_t)live_trap,           (uintptr_t)zx_ir_missing_return,
      (uintptr_t)zx_wasm_word,        (uintptr_t)zx_wasm_remainder,
      (uintptr_t)zx_wasm_power,       (uintptr_t)zx_wasm_fmodf,
      (uintptr_t)zx_wasm_fmod,        (uintptr_t)live_memory_base,
      (uintptr_t)live_memory_size,    (uintptr_t)live_memory_check,
      (uintptr_t)live_memory,         (uintptr_t)live_global_bits,
      (uintptr_t)live_set_global_bits};
  uint32_t slot = live_slots(2);
  ZxWasmModule adapter;
  if (!zx_wasm_adapter(r, id, slot, slot + 1, &adapter)) {
    zx_error("cannot bind compiled ZX function");
  }
  live_typed_link(slot, index, helpers);
  live_link(adapter.bytes, adapter.size, adapter.imports, adapter.import_count, 1, NULL,
            0);
  zx_wasm_module_free(&adapter);
  live_install(r, &(ZxWasmRequest){id, 0, 0, 0}, slot + 1);
}

/* One module with every function, as tests compare it with the interpreter. */
static void live_everything(ZxRuntime *r) {
  uint32_t count = r->program.function_count;
  LiveModule *batch = live_batch(count);
  if (!batch) {
    zx_error("out of memory");
  }
  for (uint32_t i = 0; i < count; i++) {
    ZxValue (*native)(ZxRuntime *, ZxValue, const ZxValue *, size_t) =
        r->program.functions[i].native;
    if ((!native || native == zx_interpret) && !live.sites[i].refused) {
      batch->requests[batch->count++] = (ZxWasmRequest){i, 0, 0, 0};
    }
  }
  if (batch->count) {
    live_add(r, batch, 1);
  } else {
    free(batch);
  }
}

void zx_live_bind(ZxRuntime *r) {
  int mode = live_mode();
  int typed = live_typed_id(0);
  if (!mode && typed < 0) {
    return;
  }
  live.sites = calloc((size_t)r->program.function_count + 1, sizeof *live.sites);
  if (!live.sites) {
    zx_error("out of memory");
  }
  for (uint32_t i = 0; i < r->program.function_count; i++) {
    live.sites[i].refused = r->program.functions[i].length > LIVE_LENGTH;
  }
  live.runtime = r;
  live.large = live_large();
  live.at_once = live.large && mode > 0;
#ifdef ZX_WASM_ASYNCIFY
  live_asyncify();
  live.continuation = live_continuation(r);
#endif
  for (uint32_t i = 0; typed >= 0; typed = live_typed_id(++i)) {
    live_typed(r, (uint32_t)typed, i);
  }
  if (live.at_once && mode == 1) {
    live_everything(r);
  }
}

/* Before the program is disposed. The page may still have a slice planned or a module
   to compile, and both end without a program. An engine runs only one. */
void zx_live_release(void) {
  live.runtime = NULL;
  for (LiveLoop *loop = live.loops, *next; loop; loop = next) {
    next = loop->next;
    free(loop);
  }
  free(live.sites);
  free(live.waiting);
  live.loops = NULL;
  live.sites = NULL;
  live.waiting = NULL;
  live.waiting_count = live.waiting_size = 0;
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
#ifdef ZX_RESUMABLE
  /* The record of the call comes first; see invoke(). */
  const size_t record = (sizeof(Invocation) + sizeof(ZxValue) - 1) / sizeof(ZxValue);
#else
  const size_t record = 0;
#endif
  if (!site->body || f->result == ZX_RESULT_ASYNC || count < f->arity || !stack ||
      record + slots + apart > stack->capacity - stack->used ||
      r->depth >= ZX_CALL_DEPTH) {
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
  size_t used = stack->used;
#ifdef ZX_RESUMABLE
  Invocation *next = (Invocation *)(void *)(stack->values + used);
#else
  Invocation there, *next = &there;
#endif
  ZxFrame *frame = &next->native.frame;
  ZxValue *own = stack->values + used + record, *locals = own + f->registers;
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
  stack->used = used + record + slots + apart;
#ifdef ZX_RESUMABLE
  zx_frame_begin(r, frame, arguments, count);
  frame->entered = ZX_ENTERED_LAST;
  frame->hosted = 1;
#endif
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
  invocation_start(next, r, arguments, count);
  r->frame = frame;
  uint32_t slot = site->body(next, own, arguments, locals, count);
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
  ZxValue result = zx_call_values(zx_last_call(r), fn, values, n);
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
