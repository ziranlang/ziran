#include "heap.h"
#include "lua/context.h"
#include "runtime.h"
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

/* Promises, async tasks and awaited values.

 * Calling a function compiled with the ZX_RESULT_ASYNC result byte returns a
 * pending promise and schedules its body as a task. Tasks run on their own C
 * stacks exactly like Lua coroutines: AWAIT suspends the current task while
 * its promise is pending, and zx_async_pump runs runnable tasks on the
 * host's stack until every task waits or finishes. The collector reaches
 * suspended frames through the zx_extra_mark hook.

 * A promise is userdata holding its settled value in items[0] and a C state
 * record in data. Waiting tasks and C continuations attach to that record;
 * continuations keep promises retained until they observe settlement so a
 * host pointer can never dangle. */

enum { PROMISE_PENDING, PROMISE_FULFILLED, PROMISE_REJECTED };

enum { TASK_RUNNABLE, TASK_SUSPENDED, TASK_DONE };

enum { STACK_SIZE = 2 << 20, GUARD = 1 << 14 };

typedef struct Task Task;
typedef struct Waiter Waiter;
typedef struct Promise Promise;
typedef struct Hook Hook;
typedef struct Async Async;

struct Waiter {
  Waiter *next;
  Task *task;                                /* resumed when settled */
  ZxValue adopted;                           /* promise settled by this one */
  void (*callback)(void *, ZxValue, int ok); /* C continuation */
  void *host;
};

struct Promise {
  Waiter *waiters;
  int state;
};

struct Task {
  struct Task *next, *previous;
  ZxRuntime *runtime;
  ZxValue promise, function, arguments, awaiting;
  int state, started;
  void *sp, *caller_sp, *protection;
  unsigned char *stack;
  ZxFrame *frame, *caller_frame;
  unsigned depth, caller_depth;
  ZxStackChunk *value_stack, *value_base, *caller_stack, *caller_base;
  ZxRoots *roots, *caller_roots;
};

struct Hook {
  Hook *next;
  void (*advance)(void *);
  void *host;
  void (*dispose)(void *);
};

struct Async {
  Task *tasks;
  Hook *hooks;
  ZxValue *retained;
  size_t retained_count, retained_capacity;
  int pumping;
};

static _Thread_local Task *task_current;
void *zx_protection_swap(void *next);
static void mark_frames(ZxFrame *frame, void (*mark)(ZxValue));
static void mark_roots(ZxRoots *roots, void (*mark)(ZxValue));
static void async_mark(ZxRuntime *r, void (*mark)(ZxValue));
static void async_mark_hook(ZxRuntime *r, void (*mark)(ZxValue));

/* The collector hook chains to whichever mark function registered first, so
   async tasks and Lua coroutines can coexist in one runtime. */
static void (*previous_mark)(ZxRuntime *, void (*mark)(ZxValue));

static Async *state(ZxRuntime *r) {
  if (!r->async) {
    r->async = calloc(1, sizeof(Async));
    if (!r->async) {
      zx_error("out of memory");
    }
    if (zx_extra_mark != async_mark_hook) {
      previous_mark = zx_extra_mark;
      zx_extra_mark = async_mark_hook;
    }
  }
  return r->async;
}

static void async_mark(ZxRuntime *r, void (*mark)(ZxValue)) {
  Async *async = r->async;
  if (!async) {
    return;
  }
  for (Task *task = async->tasks; task; task = task->next) {
    mark(task->promise);
    mark(task->function);
    mark(task->arguments);
    mark(task->awaiting);
    if (task->state == TASK_SUSPENDED) {
      mark_frames(task->frame, mark);
      mark_roots(task->roots, mark);
    } else if (task == task_current) {
      mark_frames(task->caller_frame, mark);
      mark_roots(task->caller_roots, mark);
    }
  }
  for (size_t i = 0; i < async->retained_count; i++) {
    mark(async->retained[i]);
  }
}

static void async_mark_hook(ZxRuntime *r, void (*mark)(ZxValue)) {
  if (previous_mark) {
    previous_mark(r, mark);
  }
  async_mark(r, mark);
}

static ZxValue promise_value(ZxValue promise) {
  return promise.heap->items[0];
}

static void promise_finalize(void *data) {
  Promise *promise = data;
  Waiter *waiter = promise->waiters;
  while (waiter) {
    Waiter *next = waiter->next;
    free(waiter);
    waiter = next;
  }
  free(promise);
}

static const ZxClass promise_class = {"Promise", promise_finalize, NULL};

ZxValue zx_promise_new(ZxRuntime *r) {
  Promise *promise = calloc(1, sizeof *promise);
  if (!promise) {
    zx_error("out of memory");
  }
  return zx_userdata(r, &promise_class, promise, zx_void());
}

static Promise *promise_record(ZxValue value) {
  return zx_userdata_data(value, &promise_class);
}

static void retain(ZxRuntime *r, ZxValue value) {
  Async *async = state(r);
  if (async->retained_count == async->retained_capacity) {
    async->retained_capacity =
        async->retained_capacity ? async->retained_capacity * 2 : 8;
    ZxValue *kept = realloc(async->retained, async->retained_capacity * sizeof *kept);
    if (!kept) {
      zx_error("out of memory");
    }
    async->retained = kept;
  }
  async->retained[async->retained_count++] = value;
}

static void release_retained(ZxRuntime *r, ZxValue value) {
  Async *async = r->async;
  for (size_t i = 0; async && i < async->retained_count; i++) {
    if (async->retained[i].heap == value.heap) {
      async->retained[i] = async->retained[--async->retained_count];
      return;
    }
  }
}

static void settle(ZxRuntime *r, ZxValue promise, ZxValue value, int ok);

ZxValue zx_promise_resolve(ZxRuntime *r, ZxValue promise, ZxValue value) {
  settle(r, promise, value, 1);
  return promise;
}

ZxValue zx_promise_reject(ZxRuntime *r, ZxValue promise, ZxValue error) {
  settle(r, promise, error, 0);
  return promise;
}

static void settle(ZxRuntime *r, ZxValue promise, ZxValue value, int ok) {
  Promise *record = promise_record(promise);
  if (!record || record->state != PROMISE_PENDING) {
    return;
  }
  if (promise_record(value) && value.heap == promise.heap) {
    zx_error("a promise cannot settle to itself");
  }
  if (promise_record(value)) {
    /* Adopt: this promise mirrors the settlement of a pending promise. */
    Waiter *waiter = calloc(1, sizeof *waiter);
    if (!waiter) {
      zx_error("out of memory");
    }
    waiter->adopted = promise;
    waiter->next = promise_record(value)->waiters;
    promise_record(value)->waiters = waiter;
    retain(r, promise);
    retain(r, value);
    return;
  }
  record->state = ok ? PROMISE_FULFILLED : PROMISE_REJECTED;
  promise.heap->items[0] = value;
  release_retained(r, promise);
  Waiter *waiters = record->waiters;
  record->waiters = NULL;
  while (waiters) {
    Waiter *next = waiters->next;
    if (waiters->task) {
      waiters->task->state = TASK_RUNNABLE;
    } else if (waiters->adopted.type == ZX_USERDATA) {
      settle(r, waiters->adopted, value, ok);
      release_retained(r, waiters->adopted);
      release_retained(r, promise);
    } else if (waiters->callback) {
      waiters->callback(waiters->host, value, ok);
    }
    free(waiters);
    waiters = next;
  }
}

int zx_promise_settled(ZxValue promise) {
  Promise *record = promise_record(promise);
  return record && record->state != PROMISE_PENDING;
}

int zx_promise_rejected(ZxValue promise) {
  Promise *record = promise_record(promise);
  return record && record->state == PROMISE_REJECTED;
}

ZxValue zx_promise_value(ZxValue promise) {
  return promise_value(promise);
}

void zx_promise_then(ZxRuntime *r, ZxValue promise,
                     void (*callback)(void *, ZxValue, int ok), void *host) {
  Promise *record = promise_record(promise);
  if (!record) {
    zx_error("promise_then requires a promise");
  }
  if (record->state != PROMISE_PENDING) {
    callback(host, promise_value(promise), record->state == PROMISE_FULFILLED);
    return;
  }
  Waiter *waiter = calloc(1, sizeof *waiter);
  if (!waiter) {
    zx_error("out of memory");
  }
  waiter->callback = callback;
  waiter->host = host;
  waiter->next = record->waiters;
  record->waiters = waiter;
  retain(r, promise);
}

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

ZxValue zx_async_call(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  Async *async = state(r);
  Task *task = calloc(1, sizeof *task);
  if (!task) {
    zx_error("out of memory");
  }
  task->runtime = r;
  task->function = fn;
  task->arguments = zx_array(r, args, n);
  task->promise = zx_promise_new(r);
  task->state = TASK_RUNNABLE;
  task->next = async->tasks;
  if (task->next) {
    task->next->previous = task;
  }
  async->tasks = task;
  return task->promise;
}

static void task_entry(void) {
  Task *task = task_current;
  ZxRuntime *r = task->runtime;
  const ZxValue *args = NULL;
  size_t count = 0;
  if (task->arguments.type == ZX_ARRAY) {
    args = task->arguments.heap->items;
    count = task->arguments.heap->length;
  }
  ZxValue result;
  /* The body starts through the raw call so its ZX_RESULT_ASYNC byte does
     not schedule another task. */
  int ok = zx_protected_body_call(r, task->function, args, count, &result);
  if (ok) {
    zx_promise_resolve(r, task->promise, result);
  } else {
    zx_promise_reject(r, task->promise, result);
  }
  task->state = TASK_DONE;
  zx_context_switch(&task->sp, task->caller_sp);
}

static void resume_task(ZxRuntime *r, Task *task) {
  if (!task->started) {
    task->stack = mmap(NULL, STACK_SIZE, PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (task->stack == MAP_FAILED) {
      task->stack = NULL;
      zx_error("cannot allocate an async task stack");
    }
    mprotect(task->stack, GUARD, PROT_NONE);
    task->sp = zx_context_make(task->stack, STACK_SIZE, task_entry);
    task->started = 1;
  }
  task->caller_frame = r->frame;
  task->caller_depth = r->depth;
  task->caller_stack = r->stack;
  task->caller_base = r->stack_base;
  task->caller_roots = r->roots;
  r->frame = task->frame;
  r->depth = task->depth;
  r->stack = task->value_stack;
  r->stack_base = task->value_base;
  r->roots = task->roots;
  task_current = task;
  void *saved_protection = zx_protection_swap(task->protection);
  /* The scheduler frame stays live while the task runs, and the switch
     saves its context straight into caller_sp so suspends jump back into
     it. */
  zx_context_switch(&task->caller_sp, task->sp);
  task->protection = zx_protection_swap(saved_protection);
  task->frame = r->frame;
  task->depth = r->depth;
  task->value_stack = r->stack;
  task->value_base = r->stack_base;
  task->roots = r->roots;
  r->frame = task->caller_frame;
  r->depth = task->caller_depth;
  r->stack = task->caller_stack;
  r->stack_base = task->caller_base;
  r->roots = task->caller_roots;
  task_current = NULL;
  if (task->state == TASK_DONE) {
    if (task->previous) {
      task->previous->next = task->next;
    } else {
      state(r)->tasks = task->next;
    }
    if (task->next) {
      task->next->previous = task->previous;
    }
    if (task->stack) {
      munmap(task->stack, STACK_SIZE);
    }
    free(task);
  }
}

ZxValue zx_await(ZxRuntime *r, ZxValue value) {
  Promise *record = promise_record(value);
  if (!record) {
    return value;
  }
  if (record->state == PROMISE_FULFILLED) {
    return promise_value(value);
  }
  if (record->state == PROMISE_REJECTED) {
    zx_throw(r, promise_value(value));
  }
  Task *task = task_current;
  if (!task || task->runtime != r) {
    zx_error("await requires a pending promise inside an async function");
  }
  Waiter *waiter = calloc(1, sizeof *waiter);
  if (!waiter) {
    zx_error("out of memory");
  }
  waiter->task = task;
  waiter->next = record->waiters;
  record->waiters = waiter;
  task->awaiting = value;
  task->frame = r->frame;
  task->depth = r->depth;
  task->value_stack = r->stack;
  task->value_base = r->stack_base;
  task->roots = r->roots;
  task->state = TASK_SUSPENDED;
  zx_context_switch(&task->sp, task->caller_sp);
  task->awaiting = zx_void();
  if (record->state == PROMISE_REJECTED) {
    zx_throw(r, promise_value(value));
  }
  return promise_value(value);
}

int zx_async_pending(ZxRuntime *r) {
  Async *async = r->async;
  return async && async->tasks;
}

void zx_async_advance(ZxRuntime *r, void (*advance)(void *), void *host,
                      void (*dispose)(void *)) {
  Hook *hook = calloc(1, sizeof *hook);
  if (!hook) {
    zx_error("out of memory");
  }
  hook->advance = advance;
  hook->host = host;
  hook->dispose = dispose;
  hook->next = state(r)->hooks;
  state(r)->hooks = hook;
}

int zx_async_pump(ZxRuntime *r) {
  Async *async = state(r);
  if (async->pumping) {
    return 0;
  }
  async->pumping = 1;
  int progress = 0;
  for (;;) {
    for (Hook *hook = async->hooks; hook; hook = hook->next) {
      hook->advance(hook->host);
    }
    Task *runnable = NULL;
    for (Task *task = async->tasks; task; task = task->next) {
      if (task->state == TASK_RUNNABLE) {
        runnable = task;
        break;
      }
    }
    if (!runnable) {
      break;
    }
    progress = 1;
    resume_task(r, runnable);
  }
  async->pumping = 0;
  return progress;
}

void zx_async_dispose(ZxRuntime *r) {
  Async *async = r->async;
  if (!async) {
    return;
  }
  while (async->hooks) {
    Hook *hook = async->hooks;
    async->hooks = hook->next;
    if (hook->dispose) {
      hook->dispose(hook->host);
    }
    free(hook);
  }
  while (async->tasks) {
    Task *task = async->tasks;
    async->tasks = task->next;
    if (task->stack) {
      munmap(task->stack, STACK_SIZE);
    }
    free(task);
  }
  free(async->retained);
  free(async);
  r->async = NULL;
  if (zx_extra_mark == async_mark_hook) {
    zx_extra_mark = previous_mark;
    previous_mark = NULL;
  }
}
