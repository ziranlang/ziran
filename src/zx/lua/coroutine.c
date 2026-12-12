#include "library.h"
#include "context.h"

#include <stdlib.h>
#include <string.h>

/* Lua coroutines. Each coroutine runs on its own C stack and keeps its own
   ZX frames and value stack; resume and yield switch between them. The
   resumer's state is saved in the coroutine while it runs, so the collector
   can still reach every suspended or waiting frame. */

enum { SUSPENDED, RUNNING, NORMAL, DEAD };

static const char *const status_names[] = {"suspended", "running", "normal", "dead"};

typedef struct Coroutine Coroutine;

struct Coroutine {
  ZxRuntime *runtime;
  ZxValue function, transfer;
  int status, failed;
  ZxFiber fiber;
  Coroutine *resumer;
  ZxHeap *self;
};

static _Thread_local Coroutine *current;

static void trace(void *data, void (*mark)(ZxValue)) {
  Coroutine *co = data;
  mark(co->function);
  mark(co->transfer);
  zx_fiber_mark(&co->fiber, mark);
}

static void finalize(void *data) {
  Coroutine *co = data;
  if (co->status == RUNNING || co->status == NORMAL) {
    return;
  }
  zx_fiber_dispose(&co->fiber);
  free(co);
}

static const ZxClass thread_class = {"thread", finalize, trace};

static void entry(void) {
  Coroutine *co = current;
  ZxRuntime *r = co->runtime;
  /* Root this thread on its own stack. Its trace visits the caller while
     running and the suspended frames after yield. */
  ZxValue self = {ZX_USERDATA, 0, co->self};
  ZxRoots roots = {r->roots, &self, 1};
  r->roots = &roots;
  const ZxValue *args;
  size_t count = zx_lua_unpack(co->transfer, &args);
  ZxValue result;
  int ok = zx_protected_call(r, co->function, args, count, &result);
  co->failed = !ok;
  co->transfer = ok && !zx_lua_is_pack(result) ? zx_lua_pack(r, &result, 1) : result;
  r->roots = roots.parent;
  co->status = DEAD;
  zx_fiber_yield(&co->fiber);
}

static Coroutine *check(const ZxValue *args, size_t n, const char *function) {
  return zx_check_userdata(args, n, 0, &thread_class, function);
}

static ZxValue create(ZxRuntime *r, ZxValue fn) {
  if (fn.type != ZX_FUNCTION) {
    zx_error("bad argument #1 to 'create' (function expected)");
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
  co->resumer = current;
  if (current) {
    current->status = NORMAL;
  }
  co->status = RUNNING;
  current = co;
  zx_fiber_resume(r, &co->fiber, entry);
  current = co->resumer;
  co->resumer = NULL;
  if (current) {
    current->status = RUNNING;
  }
  if (co->status == RUNNING) {
    co->status = SUSPENDED;
  } else {
    zx_fiber_dispose(&co->fiber);
    co->function = zx_void();
  }
  *ok = !co->failed;
  ZxValue result = co->transfer;
  co->transfer = zx_void();
  return result;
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
  ZxValue pack = zx_heap_value(r, ZX_ARRAY, count + 1);
  pack.heap->builtin = ZX_HEAP_PACK;
  pack.heap->items[0] = zx_boolean(1);
  memcpy(pack.heap->items + 1, items, count * sizeof *items);
  return pack;
}

static ZxValue lua_yield(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  Coroutine *co = current;
  if (!co) {
    zx_error("attempt to yield from outside a coroutine");
  }
  co->transfer = zx_lua_pack(r, args, n);
  zx_fiber_yield(&co->fiber);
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
        *frame = active->fiber.frame;
        break;
      }
    }
  } else {
    *frame = co->status == SUSPENDED ? co->fiber.frame : NULL;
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
