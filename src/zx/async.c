#include "heap.h"
#include "lua/context.h"
#include "runtime.h"
#include <stdlib.h>
#include <string.h>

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

enum { TASK_RUNNING, TASK_RUNNABLE, TASK_SUSPENDED, TASK_DONE };

/* Reuse a parent/child pair only within one pump. */
enum { IDLE_FIBERS = 2 };

typedef struct Task Task;
typedef struct Waiter Waiter;
typedef struct Promise Promise;
typedef struct Hook Hook;
typedef struct Async Async;

struct Waiter {
  Waiter *next;
  Task *task; /* resumed when settled */
  ZxValue group;
  size_t index;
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
  ZxValue promise, function, awaiting;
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

struct Async {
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
  for (Waiter *w = promise->waiters; w; w = w->next) {
    mark(w->group);
  }
}

static ZxValue promise_access(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static const ZxClass promise_class = {"Promise", promise_finalize, promise_trace};

ZxValue zx_promise_new(ZxRuntime *r) {
  Promise *promise = calloc(1, sizeof *promise);
  if (!promise) {
    zx_error("out of memory");
  }
  return zx_userdata(r, &promise_class, promise,
                     zx_native_closure(r, promise_access, NULL, 0));
}

static Promise *promise_record(ZxValue value) {
  return zx_userdata_data(value, &promise_class);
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

/* Promise combinators attach one small listener per pending source. The
 * shared record keeps result slots in iteration order even if sources finish
 * out of order. Already settled inputs are processed in iteration order. */
enum { GROUP_TARGET, GROUP_MODE, GROUP_REMAINING, GROUP_VALUES };

static void group_complete(ZxRuntime *r, ZxValue group, size_t index, ZxValue value,
                           int ok) {
  ZxValue *slots = group.heap->items;
  ZxValue target = slots[GROUP_TARGET], values = slots[GROUP_VALUES];
  if (zx_promise_settled(target)) {
    return;
  }
  int mode = (int)slots[GROUP_MODE].number;
  if (mode == ZX_BUILTIN_PROMISE_RACE || (mode == ZX_BUILTIN_PROMISE_ALL && !ok) ||
      (mode == ZX_BUILTIN_PROMISE_ANY && ok)) {
    settle(r, target, value, ok);
    return;
  }
  if (slots[GROUP_REMAINING].number > 0) {
    if (mode == ZX_BUILTIN_PROMISE_ALL_SETTLED) {
      ZxValue keys[] = {zx_utf8(r, "status"), zx_utf8(r, ok ? "value" : "reason")};
      ZxValue result[] = {zx_utf8(r, ok ? "fulfilled" : "rejected"), value};
      value = zx_object(r, keys, result, 2);
    }
    zx_set(r, values, zx_number(index), value);
    if (--slots[GROUP_REMAINING].number) {
      return;
    }
  }
  if (mode == ZX_BUILTIN_PROMISE_ANY) {
    ZxValue args[] = {values, zx_utf8(r, "All promises were rejected")};
    settle(r, target, zx_call(r, zx_builtin(r, ZX_BUILTIN_AGGREGATE_ERROR), args, 2),
           0);
  } else {
    settle(r, target, values, 1);
  }
}

static ZxValue promise_group(ZxRuntime *r, int mode, ZxValue input) {
  if (input.type != ZX_ARRAY) {
    input = zx_call(r, zx_builtin(r, ZX_BUILTIN_ARRAY_FROM), &input, 1);
  }
  size_t length = input.heap->length;
  ZxValue target = zx_promise_new(r);
  ZxValue slots[] = {target, zx_number(mode), zx_number(length),
                     zx_array(r, input.heap->items, length)};
  ZxValue group = zx_array(r, slots, 4);
  if (!length && mode != ZX_BUILTIN_PROMISE_RACE) {
    group_complete(r, group, 0, zx_void(), mode == ZX_BUILTIN_PROMISE_ALL);
  }
  for (size_t i = 0; i < length; i++) {
    ZxValue item = input.heap->items[i];
    Promise *source = promise_record(item);
    observe_promise(r, item, source);
    if (zx_promise_settled(target)) {
      continue;
    }
    if (!source || source->state >= PROMISE_FULFILLED) {
      group_complete(r, group, i, source ? source->value : item,
                     !source || source->state == PROMISE_FULFILLED);
    } else {
      Waiter *waiter = calloc(1, sizeof *waiter);
      if (!waiter) {
        zx_error("out of memory");
      }
      waiter->group = group;
      waiter->index = i;
      waiter->next = source->waiters;
      source->waiters = waiter;
      retain(r, item, source);
    }
  }
  return target;
}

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
  /* Only fulfillment adopts another promise. Rejection preserves its reason. */
  Promise *source = ok ? promise_record(value) : NULL;
  if (source && value.heap == promise.heap) {
    ok = 0;
    value = zx_utf8(r, "a promise cannot settle to itself");
    source = NULL;
  }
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
    } else if (waiters->group.type == ZX_ARRAY) {
      group_complete(r, waiters->group, waiters->index, value, ok);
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

static ZxValue resolve_callback(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  settle(r, fn.heap->items[0], count ? args[0] : zx_void(),
         zx_truth(fn.heap->items[1]));
  return zx_void();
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

ZxValue zx_promise_builtin(ZxRuntime *r, int id, const ZxValue *args, size_t count) {
  if (id == ZX_BUILTIN_ARRAY_FROM_ASYNC && count) {
    return zx_async_call(r, zx_native_closure(r, array_from_async, NULL, 0), args,
                         count);
  }
  ZxValue input = count ? args[0] : zx_void();
  if (id >= ZX_BUILTIN_PROMISE_ALL && id <= ZX_BUILTIN_PROMISE_RACE) {
    return promise_group(r, id, input);
  }
  if (id == ZX_BUILTIN_PROMISE_TRY) {
    ZxValue result, promise = zx_promise_new(r);
    ZxRoots roots = {r->roots, &promise, 1};
    r->roots = &roots;
    int ok = zx_protected_call(r, input, count ? args + 1 : NULL, count ? count - 1 : 0,
                               &result);
    settle(r, promise, result, ok);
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
  if (id == ZX_BUILTIN_PROMISE_RESOLVE && promise_record(input)) {
    return input;
  }
  ZxValue promise = zx_promise_new(r);
  if (id == ZX_BUILTIN_PROMISE_RESOLVE || id == ZX_BUILTIN_PROMISE_REJECT) {
    settle(r, promise, input, id == ZX_BUILTIN_PROMISE_RESOLVE);
    return promise;
  }
  ZxValue captures[] = {promise, zx_boolean(1)};
  ZxValue callbacks[2];
  callbacks[0] = zx_native_closure(r, resolve_callback, captures, 2);
  captures[1] = zx_boolean(0);
  callbacks[1] = zx_native_closure(r, resolve_callback, captures, 2);
  if (id == ZX_BUILTIN_PROMISE_WITH_RESOLVERS) {
    ZxValue keys[] = {zx_utf8(r, "promise"), zx_utf8(r, "resolve"),
                      zx_utf8(r, "reject")};
    ZxValue values[] = {promise, callbacks[0], callbacks[1]};
    return zx_object(r, keys, values, 3);
  }
  if (input.type != ZX_FUNCTION || count != 1) {
    zx_error("Promise needs an executor");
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
  zx_fiber_resume(r, &task->fiber, task_entry);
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
  if (args[3].type == ZX_FUNCTION) {
    await_value(r, zx_call(r, args[3], NULL, 0), 1);
  }
  ZxValue callback = args[rejected ? 2 : 1];
  if (callback.type == ZX_FUNCTION) {
    return zx_call(r, callback, &value, 1);
  }
  if (rejected) {
    zx_throw(r, value);
  }
  return value;
}

static ZxValue promise_chain(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  ZxValue reaction[] = {fn.heap->items[0], zx_void(), zx_void(), zx_void()};
  observe_promise(r, reaction[0], promise_record(reaction[0]));
  int slot = (int)fn.heap->items[1].number;
  if (count) {
    reaction[slot] = args[0];
  }
  if (slot == 1 && count > 1) {
    reaction[2] = args[1];
  }
  return zx_async_call(r, zx_native_closure(r, promise_reaction, NULL, 0), reaction, 4);
}

static ZxValue promise_access(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  (void)fn;
  if (count != 2 || args[1].type != ZX_STRING) {
    return zx_void();
  }
  char *key = zx_to_utf8(r, args[1]);
  int slot = !strcmp(key, "then")      ? 1
             : !strcmp(key, "catch")   ? 2
             : !strcmp(key, "finally") ? 3
                                       : 0;
  free(key);
  if (!slot) {
    return zx_void();
  }
  ZxValue captures[] = {args[0], zx_number(slot)};
  return zx_native_closure(r, promise_chain, captures, 2);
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
  return async && (async->ready || (async->tasks && async->hooks));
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
