#include "heap.h"
#include "lua/context.h"
#include "runtime.h"
#include <stdlib.h>
#include <string.h>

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

/* Reuse a parent/child pair only within one pump. */
enum { IDLE_FIBERS = 2 };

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
  ZxValue promise, function, awaiting;
  int state;
  ZxFiber fiber;
  size_t count;
  ZxValue arguments[];
};

struct Hook {
  Hook *next;
  void (*advance)(void *);
  void *host;
  void (*dispose)(void *);
};

struct Async {
  Task *tasks, *cursor;
  ZxFiber idle[IDLE_FIBERS];
  unsigned idle_count;
  Hook *hooks;
  ZxValue *retained;
  size_t retained_count, retained_capacity;
  int pumping;
};

static _Thread_local Task *task_current;
static void async_mark(ZxRuntime *r, void (*mark)(ZxValue));
static void async_mark_hook(ZxRuntime *r, void (*mark)(ZxValue));

/* Register each process-wide hook once: re-inserting a hook that is already
   in the chain creates a cycle when another runtime installs the other hook.
   The hooks stay registered and only mark the runtime being collected.
   The collector hook chains to whichever mark function registered first, so
   async tasks and Lua coroutines can coexist in one runtime. */
static void (*previous_mark)(ZxRuntime *, void (*mark)(ZxValue));
static int mark_registered;

static Async *state(ZxRuntime *r) {
  if (!r->async) {
    r->async = calloc(1, sizeof(Async));
    if (!r->async) {
      zx_error("out of memory");
    }
    if (!mark_registered) {
      previous_mark = zx_extra_mark;
      zx_extra_mark = async_mark_hook;
      mark_registered = 1;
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
    for (size_t i = 0; i < task->count; i++) {
      mark(task->arguments[i]);
    }
    mark(task->awaiting);
    zx_fiber_mark(&task->fiber, mark);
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
  Promise *source = promise_record(value);
  if (source && value.heap == promise.heap) {
    zx_error("a promise cannot settle to itself");
  }
  if (source && source->state != PROMISE_PENDING) {
    ok = source->state == PROMISE_FULFILLED;
    value = promise_value(value);
  } else if (source) {
    /* Adopt: this promise mirrors the settlement of a pending promise. */
    Waiter *waiter = calloc(1, sizeof *waiter);
    if (!waiter) {
      zx_error("out of memory");
    }
    waiter->adopted = promise;
    waiter->next = source->waiters;
    source->waiters = waiter;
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
      Async *async = r->async;
      async->cursor = async->tasks;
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

ZxValue zx_async_call(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  Async *async = state(r);
  if (n > (SIZE_MAX - sizeof(Task)) / sizeof(ZxValue)) {
    zx_error("out of memory");
  }
  Task *task = calloc(1, sizeof *task + n * sizeof *args);
  if (!task) {
    zx_error("out of memory");
  }
  task->runtime = r;
  task->function = fn;
  task->count = n;
  if (n) {
    memcpy(task->arguments, args, n * sizeof *args);
  }
  task->promise = zx_promise_new(r);
  task->state = TASK_RUNNABLE;
  task->next = async->tasks;
  if (task->next) {
    task->next->previous = task;
  }
  async->cursor = async->tasks = task;
  return task->promise;
}

static void task_entry(void) {
  for (;;) {
    Task *task = task_current;
    ZxValue result;
    /* Enter the body without scheduling the async function again. */
    int ok = zx_protected_body_call(task->runtime, task->function, task->arguments,
                                    task->count, &result);
    settle(task->runtime, task->promise, result, ok);
    task->state = TASK_DONE;
    zx_fiber_yield(&task->fiber);
    /* The previous task has been freed. Read the new owner on each pass. */
  }
}

static void resume_task(ZxRuntime *r, Task *task) {
  Async *async = r->async;
  if (!task->fiber.context.saved && async->idle_count) {
    task->fiber = async->idle[--async->idle_count];
  }
  Task *previous = task_current;
  task_current = task;
  zx_fiber_resume(r, &task->fiber, task_entry);
  task_current = previous;
  if (task->state == TASK_DONE) {
    if (async->cursor == task) {
      async->cursor = task->next;
    }
    if (task->previous) {
      task->previous->next = task->next;
    } else {
      async->tasks = task->next;
    }
    if (task->next) {
      task->next->previous = task->previous;
    }
    if (async->idle_count < IDLE_FIBERS) {
      async->idle[async->idle_count++] = task->fiber;
    } else {
      zx_fiber_dispose(&task->fiber);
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
  task->state = TASK_SUSPENDED;
  zx_fiber_yield(&task->fiber);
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

int zx_async_ready(ZxRuntime *r) {
  Async *async = r->async;
  return async && (async->cursor || (async->tasks && async->hooks));
}

int zx_async_pump(ZxRuntime *r) {
  return zx_async_step(r, SIZE_MAX);
}

int zx_async_step(ZxRuntime *r, size_t limit) {
  Async *async = r->async;
  if (!async || async->pumping) {
    return 0;
  }
  async->pumping = 1;
  int progress = 0;
  while (limit > 0) {
    for (Hook *hook = async->hooks; hook; hook = hook->next) {
      hook->advance(hook->host);
    }
    /* New calls and wakeups reset the cursor to preserve newest-first order. */
    Task *runnable = async->cursor;
    while (runnable && runnable->state != TASK_RUNNABLE) {
      runnable = runnable->next;
    }
    async->cursor = runnable ? runnable->next : NULL;
    if (!runnable) {
      break;
    }
    progress = 1;
    limit--;
    resume_task(r, runnable);
  }
  while (async->idle_count) {
    zx_fiber_dispose(&async->idle[--async->idle_count]);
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
    zx_fiber_dispose(&task->fiber);
    free(task);
  }
  free(async->retained);
  free(async);
  r->async = NULL;
}
