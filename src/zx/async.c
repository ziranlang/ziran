#include "heap.h"
#include "lua/context.h"
#include "runtime.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Promises, async tasks and awaited values.

 * Calling a function compiled with the ZX_RESULT_ASYNC result byte returns a
 * promise and starts its body immediately. Tasks run on their own C stacks
 * like Lua coroutines. AWAIT queues a continuation even for plain values
 * and settled promises. zx_async_pump runs runnable tasks on the
 * host's stack until every task waits or finishes. The collector reaches
 * suspended frames through zx_async_mark.

 * Promise userdata traces its settlement value. Waiting tasks and C
 * continuations attach to its waiter list. Retain promises until their
 * continuations observe settlement so a host pointer can never dangle. */

enum { PROMISE_PENDING, PROMISE_ADOPTING, PROMISE_FULFILLED, PROMISE_REJECTED };

enum { TASK_RUNNING, TASK_RUNNABLE, TASK_SUSPENDED, TASK_DEFERRED, TASK_DONE };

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
  ZxValue value;
  Waiter *waiters;
  uint32_t slot; /* One-based index into the runtime's retained promises. */
  int state, handled, reported;
};

struct Task {
  struct Task *next, *previous, *ready_next;
  ZxRuntime *runtime;
  ZxValue promise, function, awaiting, context;
  int state, async_body;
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

typedef struct Delay {
  struct Delay *next;
  double deadline;
  ZxValue promise;
} Delay;

struct Async {
  Delay *delays, *last_delay;
  ZxValue context;
  Task *tasks, *ready, *tail;
  ZxFiber idle[IDLE_FIBERS];
  unsigned idle_count;
  Hook *hooks;
  ZxHeap **retained;
  size_t retained_count, retained_capacity;
  int pumping;
};

static _Thread_local Task *task_current;

static Async *state(ZxRuntime *r) {
  if (!r->async) {
    r->async = calloc(1, sizeof(Async));
    if (!r->async) {
      zx_error("out of memory");
    }
  }
  return r->async;
}

/* The task list owns suspended frames. The separate FIFO contains each
 * runnable continuation once, in the order it became ready. */
static void enqueue_task(Async *async, Task *task) {
  task->state = TASK_RUNNABLE;
  task->ready_next = NULL;
  if (async->tail) {
    async->tail->ready_next = task;
  } else {
    async->ready = task;
  }
  async->tail = task;
}

void zx_async_mark(ZxRuntime *r, void (*mark)(ZxValue)) {
  Async *async = r->async;
  if (!async) {
    return;
  }
  mark(async->context);
  for (Delay *delay = async->delays; delay; delay = delay->next) {
    mark(delay->promise);
  }
  for (Task *task = async->tasks; task; task = task->next) {
    mark(task->context);
    mark(task->promise);
    mark(task->function);
    for (size_t i = 0; i < task->count; i++) {
      mark(task->arguments[i]);
    }
    mark(task->awaiting);
    zx_fiber_mark(&task->fiber, mark);
  }
  for (size_t i = 0; i < async->retained_count; i++) {
    mark((ZxValue){ZX_USERDATA, 0, async->retained[i]});
  }
}

static ZxValue promise_value(ZxValue promise) {
  return ((Promise *)promise.heap->data)->value;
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

static void promise_trace(void *data, void (*mark)(ZxValue)) {
  Promise *promise = data;
  mark(promise->value);
}

const ZxClass zx_promise_class = {"Promise", promise_finalize, promise_trace};

ZxValue zx_promise_new(ZxRuntime *r) {
  Promise *promise = calloc(1, sizeof *promise);
  if (!promise) {
    zx_error("out of memory");
  }
  return zx_userdata(r, &zx_promise_class, promise, zx_void());
}

static Promise *promise_record(ZxValue value) {
  return zx_userdata_data(value, &zx_promise_class);
}

/* The host queues rejection reporting until its microtask checkpoint. An
 * observer installed before then suppresses reporting. Later observers cause
 * a single rejectionhandled notification instead. */
int zx_promise_notify_unhandled(ZxValue promise) {
  Promise *record = promise_record(promise);
  if (!record || record->state != PROMISE_REJECTED || record->handled ||
      record->reported) {
    return 0;
  }
  record->reported = 1;
  return 1;
}

static void observe_promise(ZxRuntime *r, ZxValue promise, Promise *record) {
  if (!record || record->handled) {
    return;
  }
  record->handled = 1;
  if (record->reported && r->promise_rejection) {
    r->promise_rejection(r, promise, 1);
  }
}

/* A promise needs one GC root regardless of its number of listeners. */
static void retain(ZxRuntime *r, ZxValue value, Promise *record) {
  if (record->slot) {
    return;
  }
  Async *async = state(r);
  if (async->retained_count == async->retained_capacity) {
    size_t capacity = async->retained_capacity ? async->retained_capacity * 2 : 8;
    if (capacity > UINT32_MAX || capacity > SIZE_MAX / sizeof *async->retained) {
      zx_error("too many pending promises");
    }
    ZxHeap **kept = realloc(async->retained, capacity * sizeof *kept);
    if (!kept) {
      zx_error("out of memory");
    }
    async->retained = kept;
    async->retained_capacity = capacity;
  }
  async->retained[async->retained_count++] = value.heap;
  record->slot = (uint32_t)async->retained_count;
}

/* Publish before invoking any callbacks. Splice adopted promises into the
   same work list so a long chain consumes no additional C stack. */
static Waiter *publish(ZxRuntime *r, ZxValue promise, ZxValue value, int ok,
                       Waiter *next) {
  Promise *record = promise_record(promise);
  record->state = ok ? PROMISE_FULFILLED : PROMISE_REJECTED;
  record->value = value;
  if (!ok && !record->handled && r->promise_rejection) {
    r->promise_rejection(r, promise, 0);
  }
  if (record->slot) {
    Async *async = r->async;
    ZxHeap *last = async->retained[--async->retained_count];
    async->retained[record->slot - 1] = last;
    ((Promise *)last->data)->slot = record->slot;
    record->slot = 0;
    if (!async->retained_count && async->retained_capacity > 64) {
      free(async->retained);
      async->retained = NULL;
      async->retained_capacity = 0;
    }
  }
  /* Waiters are pushed at the head. Publish them in registration order. */
  Waiter *head = record->waiters;
  record->waiters = NULL;
  while (head) {
    Waiter *rest = head->next;
    head->next = next;
    next = head;
    head = rest;
  }
  return next;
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

static ZxValue thenable_job(ZxRuntime *, ZxValue, const ZxValue *, size_t);

static void settle(ZxRuntime *r, ZxValue promise, ZxValue value, int ok) {
  Promise *record = promise_record(promise);
  if (!record || record->state != PROMISE_PENDING) {
    return;
  }
  if (ok && value.type == ZX_USERDATA && value.heap == promise.heap) {
    ZxValue message = zx_utf8(r, "a promise cannot settle to itself");
    value = zx_call(r, zx_builtin(r, ZX_BUILTIN_TYPE_ERROR), &message, 1);
    ok = 0;
  }
  /* Fulfillment with an object first reads its then. A callable then other
     than the intrinsic one runs in a later job with fresh resolving functions. */
  if (ok) {
    ZxValue live[] = {promise, value, zx_void()};
    ZxRoots roots = {r->roots, live, 3};
    r->roots = &roots;
    int kind = zx_promise_thenable(r, value, &live[2]);
    if (kind == 1) {
      zx_async_call(r, zx_native_closure(r, thenable_job, live, 3), NULL, 0);
      r->roots = roots.parent;
      return;
    }
    r->roots = roots.parent;
    if (kind < 0) {
      ok = 0;
      value = live[2];
    }
  }
  /* Only fulfillment adopts another promise. Rejection preserves its reason. */
  Promise *source = ok ? promise_record(value) : NULL;
  observe_promise(r, value, source);
  if (source && source->state >= PROMISE_FULFILLED) {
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
    record->state = PROMISE_ADOPTING;
    retain(r, promise, record);
    retain(r, value, source);
    return;
  }
  Waiter *waiters = publish(r, promise, value, ok, NULL);
  ZxRoots roots = {r->roots, &value, 1};
  r->roots = &roots;
  while (waiters) {
    Waiter *next = waiters->next;
    if (waiters->task) {
      enqueue_task(r->async, waiters->task);
    } else if (waiters->adopted.type == ZX_USERDATA) {
      next = publish(r, waiters->adopted, value, ok, next);
    } else if (waiters->callback) {
      waiters->callback(waiters->host, value, ok);
    }
    free(waiters);
    waiters = next;
  }
  r->roots = roots.parent;
}

int zx_promise_settled(ZxValue promise) {
  Promise *record = promise_record(promise);
  return record && record->state >= PROMISE_FULFILLED;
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
  observe_promise(r, promise, record);
  if (record->state >= PROMISE_FULFILLED) {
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
  retain(r, promise, record);
}

/* The two resolving functions share one flag, so only the first call counts. */
static ZxValue resolve_callback(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  ZxValue *resolved = fn.heap->items[2].heap->items;
  if (zx_truth(*resolved)) {
    return zx_void();
  }
  *resolved = zx_boolean(1);
  settle(r, fn.heap->items[0], count ? args[0] : zx_void(),
         zx_truth(fn.heap->items[1]));
  return zx_void();
}

static void resolving_functions(ZxRuntime *r, ZxValue promise, ZxValue callbacks[2]) {
  ZxValue resolved = zx_boolean(0);
  ZxValue captures[] = {promise, zx_boolean(1), zx_array(r, &resolved, 1)};
  ZxRoots roots = {r->roots, captures, 3};
  r->roots = &roots;
  callbacks[0] = zx_native_closure(r, resolve_callback, captures, 3);
  captures[1] = zx_boolean(0);
  callbacks[1] = zx_native_closure(r, resolve_callback, captures, 3);
  r->roots = roots.parent;
}

static ZxValue call_then(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)args;
  (void)count;
  ZxValue *slots = fn.heap->items;
  return zx_call_receiver(r, slots[0], slots[1], slots + 2, 2);
}

/* NewPromiseResolveThenableJob: then(resolve, reject) on the thenable. */
static ZxValue thenable_job(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)args;
  (void)count;
  ZxValue *saved = fn.heap->items;
  ZxValue slots[4] = {saved[2], saved[1], zx_void(), zx_void()};
  ZxRoots roots = {r->roots, slots, 4};
  r->roots = &roots;
  resolving_functions(r, saved[0], slots + 2);
  ZxValue result;
  if (!zx_protected_call(r, zx_native_closure(r, call_then, slots, 4), NULL, 0,
                         &result)) {
    zx_call(r, slots[3], &result, 1);
  }
  r->roots = roots.parent;
  return zx_void();
}

int zx_promise_resolver(ZxRuntime *r, ZxValue fn) {
  return fn.type == ZX_FUNCTION && fn.heap->builtin == ZX_HEAP_NATIVE &&
         fn.heap->function < r->native_count &&
         r->natives[fn.heap->function].function == resolve_callback;
}

static ZxValue array_from_async(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)fn;
  ZxValue source = args[0];
  if (source.type != ZX_ARRAY) {
    source = zx_call(r, zx_builtin(r, ZX_BUILTIN_ARRAY_FROM), args, 1);
  }
  ZxValue live[] = {source, zx_array(r, NULL, 0), zx_void()};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  for (size_t i = 0; i < source.heap->length; i++) {
    live[2] = zx_await(r, source.heap->items[i]);
    ZxValue index = zx_number(i);
    if (count > 1 && args[1].type != ZX_VOID) {
      ZxValue call[] = {live[2], index};
      live[2] = zx_await(r, zx_call(r, args[1], call, 2));
    }
    zx_set(r, live[1], index, live[2]);
  }
  r->roots = roots.parent;
  return live[1];
}

ZxValue zx_async_context(ZxRuntime *r) {
  Async *async = r->async;
  return async ? async->context : zx_void();
}

int zx_context_call(ZxRuntime *r, ZxValue context, ZxValue callback,
                    const ZxValue *args, size_t count, ZxValue *result) {
  if (context.type == ZX_VOID && !r->async) {
    return zx_protected_call(r, callback, args, count, result);
  }
  Async *async = state(r);
  ZxValue caller = async->context;
  ZxRoots roots = {r->roots, &caller, 1};
  r->roots = &roots;
  async->context = context;
  int ok = zx_protected_call(r, callback, args, count, result);
  async->context = caller;
  r->roots = roots.parent;
  return ok;
}

/* Snapshot on rebinding, never on scheduling. Replace an existing entry so
   recursively queued jobs cannot retain all their ancestors' stores. */
static ZxValue context_binding(ZxRuntime *r, int id, const ZxValue *args,
                               size_t count) {
  if (!count || args[0].type != ZX_OBJECT) {
    zx_error("async context requires an object key");
  }
  ZxValue context = zx_async_context(r);
  size_t length = context.type == ZX_ARRAY ? context.heap->length : 0;
  size_t index = 0;
  while (index < length && context.heap->items[index].heap != args[0].heap) {
    index += 2;
  }
  if (id == ZX_BUILTIN_ASYNC_GET) {
    return index < length ? context.heap->items[index + 1] : zx_void();
  }
  if (count != 4 || args[2].type != ZX_FUNCTION || args[3].type != ZX_ARRAY) {
    zx_error("async context requires a callback and an argument array");
  }
  ZxValue next = zx_array(r, length ? context.heap->items : NULL, length);
  zx_set(r, next, zx_number(index), args[0]);
  zx_set(r, next, zx_number(index + 1), args[1]);
  ZxValue result;
  if (!zx_context_call(r, next, args[2], args[3].heap->items, args[3].heap->length,
                       &result)) {
    zx_throw(r, result);
  }
  return result;
}

double zx_async_time(void) {
  struct timespec t;
#ifdef ZX_PORTABLE
  timespec_get(&t, TIME_UTC);
#else
  clock_gettime(CLOCK_MONOTONIC, &t);
#endif
  return (double)t.tv_sec * 1000 + t.tv_nsec / 1000000.0;
}

/* Keep deadlines in order, including registration order for ties. The
 * common case of appending equal-duration timers takes constant time. */
static ZxValue delay_promise(ZxRuntime *r, double milliseconds) {
  Async *async = state(r);
  Delay *delay = calloc(1, sizeof *delay);
  if (!delay) {
    zx_error("out of memory");
  }
  delay->deadline = zx_async_time() + milliseconds;
  delay->promise = zx_promise_new(r);
  if (async->last_delay && async->last_delay->deadline <= delay->deadline) {
    async->last_delay->next = delay;
    async->last_delay = delay;
  } else {
    Delay **position = &async->delays;
    while (*position && (*position)->deadline <= delay->deadline) {
      position = &(*position)->next;
    }
    delay->next = *position;
    *position = delay;
    if (!delay->next) {
      async->last_delay = delay;
    }
  }
  return delay->promise;
}

ZxValue zx_promise_builtin(ZxRuntime *r, int id, const ZxValue *args, size_t count) {
  if (id == ZX_BUILTIN_DELAY) {
    if (count != 1 || args[0].type != ZX_NUMBER ||
        !(args[0].number >= 0 && args[0].number <= 2147483647)) {
      zx_error("invalid promise delay");
    }
    return delay_promise(r, args[0].number);
  }
  if (id == ZX_BUILTIN_ASYNC_GET || id == ZX_BUILTIN_ASYNC_RUN) {
    return context_binding(r, id, args, count);
  }
  if (id == ZX_BUILTIN_ARRAY_FROM_ASYNC && count) {
    return zx_async_call(r, zx_native_closure(r, array_from_async, NULL, 0), args,
                         count);
  }
  ZxValue input = count ? args[0] : zx_void();
  if (id >= ZX_BUILTIN_PROMISE_ALL && id <= ZX_BUILTIN_PROMISE_RACE) {
    return zx_promise_combine(r, id, input);
  }
  if (id == ZX_BUILTIN_PROMISE_TRY) {
    ZxValue result = zx_void();
    ZxRoots roots = {r->roots, &result, 1};
    r->roots = &roots;
    int ok = zx_protected_call(r, input, count ? args + 1 : NULL, count ? count - 1 : 0,
                               &result);
    ZxValue promise = zx_promise_builtin(
        r, ok ? ZX_BUILTIN_PROMISE_RESOLVE : ZX_BUILTIN_PROMISE_REJECT, &result, 1);
    r->roots = roots.parent;
    return promise;
  }
  if (id == ZX_BUILTIN_TASK_PROMISE) {
    return task_current && task_current->runtime == r ? task_current->promise
                                                      : zx_void();
  }
  if (id == ZX_BUILTIN_PROMISE_INFO) {
    if (!promise_record(input)) {
      return zx_void();
    }
    const char *status = !zx_promise_settled(input)   ? "pending"
                         : zx_promise_rejected(input) ? "rejected"
                                                      : "fulfilled";
    ZxValue result[] = {zx_utf8(r, status), promise_value(input)};
    return zx_array(r, result, 2);
  }
  if (id == ZX_BUILTIN_PROMISE_RESOLVE && promise_record(input) &&
      zx_intrinsic_promise_constructor(r,
                                       zx_get(r, input, zx_utf8(r, "constructor")))) {
    return input;
  }
  ZxValue promise = zx_promise_new(r);
  if (id == ZX_BUILTIN_PROMISE_RESOLVE || id == ZX_BUILTIN_PROMISE_REJECT) {
    settle(r, promise, input, id == ZX_BUILTIN_PROMISE_RESOLVE);
    return promise;
  }
  ZxValue callbacks[2];
  ZxRoots kept = {r->roots, &promise, 1};
  r->roots = &kept;
  resolving_functions(r, promise, callbacks);
  r->roots = kept.parent;
  if (id == ZX_BUILTIN_PROMISE_WITH_RESOLVERS) {
    ZxValue keys[] = {zx_utf8(r, "promise"), zx_utf8(r, "resolve"),
                      zx_utf8(r, "reject")};
    ZxValue values[] = {promise, callbacks[0], callbacks[1]};
    return zx_object(r, keys, values, 3);
  }
  if (input.type != ZX_FUNCTION || count != 1) {
    zx_throw_error(r, ZX_BUILTIN_TYPE_ERROR, "Promise needs an executor");
  }
  /* The executor runs now and may collect, throw, or retain either callback. */
  ZxRoots roots = {r->roots, callbacks, 2};
  r->roots = &roots;
  ZxValue result;
  if (!zx_protected_call(r, input, callbacks, 2, &result)) {
    zx_promise_reject(r, promise, result);
  }
  r->roots = roots.parent;
  return promise;
}

static void resume_task(ZxRuntime *, Task *);

static ZxValue create_task(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n,
                           int async_body) {
  Async *async = state(r);
  if (n > (SIZE_MAX - sizeof(Task)) / sizeof(ZxValue)) {
    zx_error("out of memory");
  }
  Task *task = calloc(1, sizeof *task + n * sizeof *args);
  if (!task) {
    zx_error("out of memory");
  }
  task->runtime = r;
  task->context = async->context;
  task->function = fn;
  task->count = n;
  if (n) {
    memcpy(task->arguments, args, n * sizeof *args);
  }
  ZxValue promise = task->promise = zx_promise_new(r);
  task->async_body = async_body;
  task->next = async->tasks;
  if (task->next) {
    task->next->previous = task;
  }
  async->tasks = task;
  if (async_body) {
    resume_task(r, task);
  } else {
    enqueue_task(async, task);
  }
  return promise;
}

ZxValue zx_async_call(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  return create_task(r, fn, args, n, 0);
}

ZxValue zx_async_start(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  return create_task(r, fn, args, n, 1);
}

static void task_entry(void) {
  for (;;) {
    Task *task = task_current;
    ZxValue result;
    /* Enter the body without scheduling the async function again. */
    int ok = task->function.heap->builtin == ZX_HEAP_NATIVE
                 ? zx_protected_call(task->runtime, task->function, task->arguments,
                                     task->count, &result)
                 : zx_protected_body_call(task->runtime, task->function,
                                          task->arguments, task->count, &result);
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
  task->state = TASK_RUNNING;
  task_current = task;
  ZxValue caller = async->context;
  ZxRoots roots = {r->roots, &caller, 1};
  r->roots = &roots;
  async->context = task->context;
  zx_fiber_resume(r, &task->fiber, task_entry);
  task->context = async->context;
  async->context = caller;
  r->roots = roots.parent;
  task_current = previous;
  if (task->state == TASK_DONE) {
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

static ZxValue await_value(ZxRuntime *r, ZxValue value, int propagate) {
  Promise *record = promise_record(value);
  if (!record) {
    return value;
  }
  observe_promise(r, value, record);
  if (record->state == PROMISE_FULFILLED) {
    return promise_value(value);
  }
  if (record->state == PROMISE_REJECTED) {
    if (propagate) {
      zx_throw(r, promise_value(value));
    }
    return promise_value(value);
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
  if (propagate && record->state == PROMISE_REJECTED) {
    zx_throw(r, promise_value(value));
  }
  return promise_value(value);
}

ZxValue zx_await(ZxRuntime *r, ZxValue value) {
  /* Await uses the intrinsic PromiseResolve. This observes a promise's
   * constructor and assimilates thenables before scheduling the continuation. */
  if (value.type == ZX_OBJECT || value.type == ZX_FUNCTION || value.type == ZX_ARRAY ||
      value.type == ZX_USERDATA) {
    value = zx_promise_builtin(r, ZX_BUILTIN_PROMISE_RESOLVE, &value, 1);
  }
  Task *task = task_current;
  Promise *record = promise_record(value);
  if (task && task->runtime == r && task->async_body &&
      (!record || record->state >= PROMISE_FULFILLED)) {
    if (record) {
      observe_promise(r, value, record);
    }
    task->awaiting = value;
    enqueue_task(r->async, task);
    zx_fiber_yield(&task->fiber);
    task->awaiting = zx_void();
  }
  return await_value(r, value, 1);
}

/* Host API results can flow through dynamically typed expressions. Their
 * continuations must enter the task queue even for already settled values. */
static ZxValue promise_reaction(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)fn;
  (void)count;
  ZxValue value = await_value(r, args[0], 0);
  int rejected = zx_promise_rejected(args[0]);
  ZxValue callback = args[rejected ? 2 : 1];
  if (callback.type == ZX_FUNCTION) {
    return zx_call(r, callback, &value, 1);
  }
  if (rejected) {
    zx_throw(r, value);
  }
  return value;
}

/* A .then continuation for a still-pending promise must not occupy the
 * runnable FIFO before its turn. Register the continuation task as a waiter;
 * publish enqueues it when the promise settles, behind every job queued
 * before settlement. */
static ZxValue defer_reaction(ZxRuntime *r, ZxValue source, ZxValue fulfilled,
                              ZxValue rejected) {
  ZxValue reaction[] = {source, fulfilled, rejected};
  Task *task = calloc(1, sizeof *task + sizeof reaction);
  if (!task) {
    zx_error("out of memory");
  }
  task->runtime = r;
  task->context = zx_async_context(r);
  task->function = zx_native_closure(r, promise_reaction, NULL, 0);
  task->count = 3;
  memcpy(task->arguments, reaction, sizeof reaction);
  task->promise = zx_promise_new(r);
  task->state = TASK_DEFERRED;
  Async *async = state(r);
  task->next = async->tasks;
  if (task->next) {
    task->next->previous = task;
  }
  async->tasks = task;
  Promise *record = promise_record(source);
  Waiter *waiter = calloc(1, sizeof *waiter);
  if (!waiter) {
    zx_error("out of memory");
  }
  waiter->task = task;
  waiter->next = record->waiters;
  record->waiters = waiter;
  retain(r, source, record);
  return task->promise;
}

ZxValue zx_promise_react(ZxRuntime *r, ZxValue source, ZxValue fulfilled,
                         ZxValue rejected) {
  observe_promise(r, source, promise_record(source));
  Promise *record = promise_record(source);
  if (record && record->state < PROMISE_FULFILLED) {
    return defer_reaction(r, source, fulfilled, rejected);
  }
  ZxValue reaction[] = {source, fulfilled, rejected};
  return zx_async_call(r, zx_native_closure(r, promise_reaction, NULL, 0), reaction, 3);
}

/* A host delay of -1 means no other work is scheduled. */
double zx_async_delay_ms(ZxRuntime *r, double host_delay) {
  Async *async = r->async;
  if (async && async->delays) {
    double left = async->delays->deadline - zx_async_time();
    if (host_delay < 0 || left < host_delay) {
      return left > 0 ? left : 0;
    }
  }
  return host_delay;
}

/* Cap the sleep so that other host callbacks still get polled. */
unsigned zx_async_wait_us(ZxRuntime *r) {
  double left = zx_async_delay_ms(r, 20);
  return left > 0 ? (unsigned)(left * 1000 + 0.999) : 0;
}

int zx_async_pending(ZxRuntime *r) {
  Async *async = r->async;
  if (!async) {
    return 0;
  }
  if (async->ready || async->delays || (async->hooks && async->tasks)) {
    return 1;
  }
  /* A registered .then handler alone cannot make progress or keep the
   * process alive. Settlement moves it to the runnable queue as usual. */
  for (Task *task = async->tasks; task; task = task->next) {
    if (task->state != TASK_DEFERRED) {
      return 1;
    }
  }
  return 0;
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
  return async && (async->ready || (async->tasks && async->hooks) ||
                   (async->delays && async->delays->deadline <= zx_async_time()));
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
    /* Drain microtasks between consecutive timer callbacks. */
    if (!async->ready && async->delays && async->delays->deadline <= zx_async_time()) {
      Delay *delay = async->delays;
      async->delays = delay->next;
      if (!async->delays) {
        async->last_delay = NULL;
      }
      zx_promise_resolve(r, delay->promise, zx_void());
      free(delay);
      progress = 1;
      limit--;
      continue;
    }
    Task *runnable = async->ready;
    if (!runnable) {
      break;
    }
    async->ready = runnable->ready_next;
    if (!async->ready) {
      async->tail = NULL;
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
  while (async->delays) {
    Delay *delay = async->delays;
    async->delays = delay->next;
    free(delay);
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
