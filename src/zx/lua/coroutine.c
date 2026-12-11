#include "library.h"
#include "context.h"

#include <stdlib.h>
#include <string.h>
#ifndef __EMSCRIPTEN__
#include <sys/mman.h>
#endif

/* Lua coroutines. Each coroutine runs on its own C stack and keeps its own
   ZX frames and value stack; resume and yield switch between them. The
   resumer's state is saved in the coroutine while it runs, so the collector
   can still reach every suspended or waiting frame. */

enum { STACK_SIZE = 2 << 20, GUARD = 1 << 14 };

enum { SUSPENDED, RUNNING, NORMAL, DEAD };

static const char *const status_names[] = {"suspended", "running", "normal", "dead"};

typedef struct Coroutine Coroutine;

struct Coroutine {
  ZxRuntime *runtime;
  ZxValue function, transfer;
  int status, failed, started;
  void *sp, *caller_sp;
  unsigned char *stack;
  ZxFrame *frame, *resumer_frame;
  unsigned depth, resumer_depth;
  ZxStackChunk *value_stack, *value_base, *resumer_stack, *resumer_base;
  ZxRoots *roots, *resumer_roots;
  void *protection, *resumer_protection;
  Coroutine *resumer;
  ZxHeap *self;
};

static _Thread_local Coroutine *current;

void *zx_protection_swap(void *next);

static void mark_frames(ZxFrame *frame, void (*mark)(ZxValue)) {
  for (; frame; frame = frame->parent) {
    mark(frame->closure);
    for (uint32_t i = 0; i < frame->nlocals; i++) {
      mark(frame->locals[i]);
    }
    for (uint32_t i = 0; i < frame->nregisters; i++) {
      mark(frame->registers[i]);
    }
  }
}

static void mark_roots(ZxRoots *roots, void (*mark)(ZxValue)) {
  for (; roots; roots = roots->parent) {
    for (size_t i = 0; i < roots->count; i++) {
      mark(roots->values[i]);
    }
  }
}

static void trace(void *data, void (*mark)(ZxValue)) {
  Coroutine *co = data;
  mark(co->function);
  mark(co->transfer);
  if (co->status == SUSPENDED) {
    mark_frames(co->frame, mark);
    mark_roots(co->roots, mark);
  }
}

/* The collector hook chains to whichever mark function registered first, so
   coroutines and async tasks can coexist in one runtime. */
static void (*previous_mark)(ZxRuntime *, void (*mark)(ZxValue));

/* While coroutines run, the frames of everything that resumed them wait. */
static void mark_waiting(ZxRuntime *r, void (*mark)(ZxValue)) {
  if (previous_mark) {
    previous_mark(r, mark);
  }
  for (Coroutine *co = current; co; co = co->resumer) {
    mark(co->function);
    mark(co->transfer);
    mark_frames(co->resumer_frame, mark);
    mark_roots(co->resumer_roots, mark);
  }
}

static void free_chunks(ZxStackChunk *chunk) {
  while (chunk) {
    ZxStackChunk *next = chunk->next;
    free(chunk);
    chunk = next;
  }
}

static void finalize(void *data) {
  Coroutine *co = data;
  if (co->status == RUNNING || co->status == NORMAL) {
    return;
  }
  if (co->stack) {
#ifdef __EMSCRIPTEN__
    free(co->stack);
#else
    munmap(co->stack, STACK_SIZE);
#endif
  }
  zx_context_free(co->sp);
  zx_context_free(co->caller_sp);
  free_chunks(co->value_base);
  free(co);
}

static const ZxClass thread_class = {"thread", finalize, trace};

static void entry(void) {
  Coroutine *co = current;
  ZxRuntime *r = co->runtime;
  const ZxValue *args;
  size_t count = zx_lua_unpack(co->transfer, &args);
  ZxValue result;
  int ok = zx_protected_call(r, co->function, args, count, &result);
  co->failed = !ok;
  co->transfer = ok && !zx_lua_is_pack(result) ? zx_lua_pack(r, &result, 1) : result;
  co->status = DEAD;
  zx_context_switch(&co->sp, co->caller_sp);
}

static Coroutine *check(const ZxValue *args, size_t n, const char *function) {
  return zx_check_userdata(args, n, 0, &thread_class, function);
}

static ZxValue create(ZxRuntime *r, ZxValue fn) {
  if (fn.type != ZX_FUNCTION) {
    zx_error("bad argument #1 to 'create' (function expected)");
  }
  if (zx_extra_mark != mark_waiting) {
    previous_mark = zx_extra_mark;
    zx_extra_mark = mark_waiting;
  }
  Coroutine *co = calloc(1, sizeof *co);
  if (!co) {
    zx_error("out of memory");
  }
  co->runtime = r;
  co->function = fn;
  co->transfer = zx_void();
  co->status = SUSPENDED;
  ZxValue value = zx_userdata(r, &thread_class, co, zx_void());
  co->self = value.heap;
  return value;
}

/* Resumes CO with ARGS. Returns the yielded or returned values, or the error
   when *ok is cleared. */
static ZxValue resume(ZxRuntime *r, Coroutine *co, const ZxValue *args, size_t n,
                      int *ok) {
  if (co->status != SUSPENDED) {
    *ok = 0;
    return lua_text(r, co->status == DEAD ? "cannot resume dead coroutine"
                                          : "cannot resume non-suspended coroutine");
  }
  co->transfer = zx_lua_pack(r, args, n);
  if (!co->started) {
#ifdef __EMSCRIPTEN__
    co->stack = malloc(STACK_SIZE);
    if (!co->stack) {
      zx_error("cannot allocate a coroutine stack");
    }
#else
    co->stack = mmap(NULL, STACK_SIZE, PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (co->stack == MAP_FAILED) {
      co->stack = NULL;
      zx_error("cannot allocate a coroutine stack");
    }
    mprotect(co->stack, GUARD, PROT_NONE);
#endif
    co->sp = zx_context_make(co->stack, STACK_SIZE, entry);
    co->started = 1;
  }
  co->resumer = current;
  if (current) {
    current->status = NORMAL;
  }
  co->resumer_frame = r->frame;
  co->resumer_depth = r->depth;
  co->resumer_stack = r->stack;
  co->resumer_base = r->stack_base;
  co->resumer_roots = r->roots;
  co->resumer_protection = zx_protection_swap(co->protection);
  r->frame = co->frame;
  r->depth = co->depth;
  r->stack = co->value_stack;
  r->stack_base = co->value_base;
  r->roots = co->roots;
  co->status = RUNNING;
  current = co;
  zx_context_switch(&co->caller_sp, co->sp);
  co->frame = r->frame;
  co->depth = r->depth;
  co->value_stack = r->stack;
  co->value_base = r->stack_base;
  co->roots = r->roots;
  co->protection = zx_protection_swap(co->resumer_protection);
  r->frame = co->resumer_frame;
  r->depth = co->resumer_depth;
  r->stack = co->resumer_stack;
  r->stack_base = co->resumer_base;
  r->roots = co->resumer_roots;
  current = co->resumer;
  if (current) {
    current->status = RUNNING;
  }
  if (co->status == RUNNING) {
    co->status = SUSPENDED;
  }
  *ok = !co->failed;
  return co->transfer;
}

static ZxValue lua_create(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  return create(r, lua_argument(args, n, 0));
}

static ZxValue lua_resume(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  Coroutine *co = check(args, n, "resume");
  int ok;
  ZxValue result = resume(r, co, args + 1, n ? n - 1 : 0, &ok);
  if (!ok) {
    ZxValue failure[] = {zx_boolean(0), result};
    return zx_lua_pack(r, failure, 2);
  }
  const ZxValue *items;
  size_t count = zx_lua_unpack(result, &items);
  ZxValue *all = malloc((count + 1) * sizeof *all);
  if (!all) {
    zx_error("out of memory");
  }
  all[0] = zx_boolean(1);
  memcpy(all + 1, items, count * sizeof *items);
  ZxValue pack = zx_lua_pack(r, all, count + 1);
  free(all);
  return pack;
}

static ZxValue lua_yield(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  Coroutine *co = current;
  if (!co) {
    zx_error("attempt to yield from outside a coroutine");
  }
  co->transfer = zx_lua_pack(r, args, n);
  zx_context_switch(&co->sp, co->caller_sp);
  return co->transfer;
}

static ZxValue lua_status(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  return lua_text(r, status_names[check(args, n, "status")->status]);
}

ZxValue lua_debug_current_thread(ZxRuntime *r) {
  return current && current->runtime == r ? (ZxValue){ZX_USERDATA, 0, current->self}
                                          : zx_void();
}

int lua_debug_thread_frame(ZxRuntime *r, ZxValue thread, ZxFrame **frame) {
  Coroutine *co = zx_userdata_data(thread, &thread_class);
  if (!co || co->runtime != r) {
    return 0;
  }
  if (co == current) {
    *frame = r->frame;
  } else if (co->status == NORMAL) {
    *frame = NULL;
    for (Coroutine *active = current; active; active = active->resumer) {
      if (active->resumer == co) {
        *frame = active->resumer_frame;
        break;
      }
    }
  } else {
    *frame = co->status == SUSPENDED ? co->frame : NULL;
  }
  return 1;
}

static ZxValue lua_running(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  (void)args;
  (void)n;
  return lua_debug_current_thread(r);
}

static ZxValue lua_isyieldable(ZxRuntime *r, ZxValue self, const ZxValue *args,
                               size_t n) {
  (void)r;
  (void)self;
  (void)args;
  (void)n;
  return zx_boolean(current != NULL);
}

static ZxValue wrap_step(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  Coroutine *co = zx_userdata_data(self.heap->items[0], &thread_class);
  int ok;
  ZxValue result = resume(r, co, args, n, &ok);
  if (!ok) {
    zx_throw(r, result);
  }
  return result;
}

static ZxValue lua_wrap(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxValue co = create(r, lua_argument(args, n, 0));
  return zx_native_closure(r, wrap_step, &co, 1);
}

static const LuaFunctionEntry coroutine_functions[] = {{"create", lua_create},
                                                       {"resume", lua_resume},
                                                       {"yield", lua_yield},
                                                       {"status", lua_status},
                                                       {"running", lua_running},
                                                       {"wrap", lua_wrap},
                                                       {"isyieldable", lua_isyieldable},
                                                       {NULL, NULL}};

void lua_open_coroutine(ZxRuntime *r, ZxValue globals) {
  lua_library(r, globals, "coroutine", coroutine_functions);
}
