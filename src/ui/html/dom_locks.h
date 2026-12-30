/* navigator.locks. The windows and frames of a program share one list of held locks and
 * one of waiting requests, both in the order in which they were asked for. A third one
 * has the requests whose callback runs without a lock. */
enum { LOCKS_HELD, LOCKS_PENDING, LOCKS_WITHOUT, LOCKS_LAST, LOCKS_LOCK, LOCKS_COUNT };

enum {
  LOCK_ID,
  LOCK_NAME,
  LOCK_MODE,
  LOCK_CALLBACK,
  LOCK_PROMISE,
  LOCK_CLIENT,
  LOCK_PARTS
};

/* What waits for the end of a callback: the number of its request. */
typedef struct {
  ZxRuntime *runtime;
  double id;
  int returned;
} LockWait;

static ZxValue *lock_lists(ZxRuntime *r) {
  return host_state(r).heap->items[HOST_LOCKS].heap->items;
}

static int lock_index(ZxValue list, double id) {
  for (size_t i = 0; i < list.heap->length; i++) {
    if (list.heap->items[i].heap->items[LOCK_ID].number == id) {
      return (int)i;
    }
  }
  return -1;
}

static int lock_exclusive(ZxRuntime *r, ZxValue request) {
  return zx_same_value(request.heap->items[LOCK_MODE], zx_utf8(r, "exclusive"));
}

/* Whether REQUEST must wait for a held lock, or for one of the first N requests. */
static int lock_blocked(ZxRuntime *r, ZxValue request, size_t n) {
  ZxValue *lists = lock_lists(r), name = request.heap->items[LOCK_NAME];
  for (size_t i = 0; i < n; i++) {
    if (zx_same_value(lists[LOCKS_PENDING].heap->items[i].heap->items[LOCK_NAME],
                      name)) {
      return 1;
    }
  }
  for (size_t i = 0; i < lists[LOCKS_HELD].heap->length; i++) {
    ZxValue held = lists[LOCKS_HELD].heap->items[i];
    if (zx_same_value(held.heap->items[LOCK_NAME], name) &&
        (lock_exclusive(r, held) || lock_exclusive(r, request))) {
      return 1;
    }
  }
  return 0;
}

static ZxValue signal_state(ZxRuntime *, ZxValue);
static void grant_locks(ZxRuntime *);

static ZxValue settle_lock_value(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                 size_t count) {
  return (zx_truth(fn.heap->items[1]) ? zx_promise_resolve : zx_promise_reject)(
      r, fn.heap->items[0], count ? args[0] : zx_void());
}

/* The promise that VALUE, what a callback returned, stands for. */
static ZxValue lock_value(ZxRuntime *r, ZxValue value) {
  if (zx_is_promise(value)) {
    return value;
  }
  ZxValue promise = zx_promise_new(r);
  ZxValue then = webidl_object(value) ? field(r, value, "then") : zx_void();
  if (then.type != ZX_FUNCTION) {
    return zx_promise_resolve(r, promise, value);
  }
  ZxValue yes[] = {promise, zx_boolean(1)}, no[] = {promise, zx_boolean(0)};
  ZxValue pair[] = {zx_native_closure(r, settle_lock_value, yes, 2),
                    zx_native_closure(r, settle_lock_value, no, 2)};
  zx_call_this(r, then, value, pair, 2);
  return promise;
}

static void wait_for_lock(ZxRuntime *, ZxValue, double, int);

/* The callback of a lock ended, or a promise that it returned did. */
static void lock_settled(void *host, ZxValue value, int ok) {
  LockWait wait = *(LockWait *)host;
  ZxRuntime *r = wait.runtime;
  free(host);
  ZxValue live[] = {value, zx_void()};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  if (ok && !wait.returned) {
    live[1] = lock_value(r, value);
    wait_for_lock(r, live[1], wait.id, 1);
  } else {
    ZxValue list = lock_lists(r)[LOCKS_HELD];
    int at = lock_index(list, wait.id);
    if (at < 0) {
      list = lock_lists(r)[LOCKS_WITHOUT];
      at = lock_index(list, wait.id);
    }
    if (at >= 0) { /* Another request may have taken the lock. */
      live[1] = list.heap->items[at].heap->items[LOCK_PROMISE];
      remove_index(list, (size_t)at);
      (ok ? zx_promise_resolve : zx_promise_reject)(r, live[1], value);
      grant_locks(r);
    }
  }
  r->roots = roots.parent;
}

static void wait_for_lock(ZxRuntime *r, ZxValue promise, double id, int returned) {
  LockWait *wait = malloc(sizeof *wait);
  if (!wait) {
    zx_error("out of memory");
  }
  *wait = (LockWait){r, id, returned};
  zx_promise_then(r, promise, lock_settled, wait);
}

/* Runs the callback of REQUEST in LIST, LOCKS_HELD or LOCKS_WITHOUT. */
static void run_lock(ZxRuntime *r, ZxValue request, int list) {
  ZxValue *part = request.heap->items, *lists = lock_lists(r);
  push(r, lists[list], request);
  ZxValue lock = list == LOCKS_WITHOUT ? zx_null()
                                       : webidl_instance(r, HOST_LOCK_KEY, "Lock",
                                                         request, lists[LOCKS_LOCK]);
  wait_for_lock(r, zx_async_call(r, part[LOCK_CALLBACK], &lock, 1),
                part[LOCK_ID].number, 0);
}

static void grant_locks(ZxRuntime *r) {
  ZxValue pending = lock_lists(r)[LOCKS_PENDING];
  for (size_t i = 0; i < pending.heap->length;) {
    ZxValue request = pending.heap->items[i];
    if (lock_blocked(r, request, i)) {
      i++;
      continue;
    }
    ZxRoots roots = {r->roots, &request, 1};
    r->roots = &roots;
    remove_index(pending, i);
    run_lock(r, request, LOCKS_HELD);
    r->roots = roots.parent;
  }
}

/* Its signal aborted a request, which counts only while the request waits. */
static ZxValue abort_lock(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)args;
  (void)count;
  ZxValue pending = lock_lists(r)[LOCKS_PENDING], request = fn.heap->items[0];
  int at = lock_index(pending, request.heap->items[LOCK_ID].number);
  if (at >= 0) {
    remove_index(pending, (size_t)at);
    zx_promise_reject(r, request.heap->items[LOCK_PROMISE],
                      field(r, fn.heap->items[1], "reason"));
    grant_locks(r);
  }
  return zx_void();
}

/* Takes the locks of a name away from those who hold it. Their callbacks go on. */
static void steal_locks(ZxRuntime *r, ZxValue name) {
  ZxValue held = lock_lists(r)[LOCKS_HELD];
  for (size_t i = held.heap->length; i-- > 0;) {
    ZxValue request = held.heap->items[i];
    if (zx_same_value(request.heap->items[LOCK_NAME], name)) {
      ZxRoots roots = {r->roots, &request, 1};
      r->roots = &roots;
      remove_index(held, i);
      zx_promise_reject(r, request.heap->items[LOCK_PROMISE],
                        dom_error(r, "AbortError",
                                  "Lock broken by another request with "
                                  "the 'steal' option."));
      r->roots = roots.parent;
    }
  }
}

/* The options of a request: { mode, ifAvailable, steal, signal } */
enum { ASK_MODE, ASK_AVAILABLE, ASK_STEAL, ASK_SIGNAL, ASK_COUNT };

static void read_lock_options(ZxRuntime *r, ZxValue options, ZxValue *ask) {
  ask[ASK_MODE] = zx_utf8(r, "exclusive");
  if (options.type == ZX_VOID || options.type == ZX_NULL) {
    return;
  }
  if (!webidl_object(options)) {
    dom_exception(r, "TypeError", "The provided value is not of type 'LockOptions'.");
  }
  ask[ASK_AVAILABLE] = zx_boolean(zx_truth(field(r, options, "ifAvailable")));
  ZxValue mode = field(r, options, "mode");
  if (mode.type != ZX_VOID) {
    ask[ASK_MODE] = zx_text(r, mode);
    if (!zx_same_value(ask[ASK_MODE], zx_utf8(r, "shared")) &&
        !zx_same_value(ask[ASK_MODE], zx_utf8(r, "exclusive"))) {
      dom_exception(r, "TypeError",
                    "The provided value is not a valid enum value of type "
                    "LockMode.");
    }
  }
  ask[ASK_SIGNAL] = field(r, options, "signal");
  if (ask[ASK_SIGNAL].type != ZX_VOID) {
    signal_state(r, ask[ASK_SIGNAL]);
  }
  ask[ASK_STEAL] = zx_boolean(zx_truth(field(r, options, "steal")));
}

static ZxValue request_lock(ZxRuntime *r, ZxValue client, const ZxValue *args,
                            size_t count) {
  need_arguments(r, "LockManager", "request", count, 2);
  ZxValue live[ASK_COUNT + 2];
  for (int i = 0; i < ASK_COUNT + 2; i++) {
    live[i] = zx_void();
  }
  ZxRoots roots = {r->roots, live, ASK_COUNT + 2};
  r->roots = &roots;
  ZxValue *ask = live, *name = &live[ASK_COUNT], callback = args[count > 2 ? 2 : 1];
  *name = zx_text(r, args[0]);
  if (callback.type != ZX_FUNCTION) {
    failed(r, "TypeError", "LockManager", "request", "The callback is not a function.");
  }
  read_lock_options(r, count > 2 ? args[1] : zx_void(), ask);
  int available = zx_truth(ask[ASK_AVAILABLE]), steal = zx_truth(ask[ASK_STEAL]),
      signal = ask[ASK_SIGNAL].type != ZX_VOID;
  const char *why =
      name->heap->length && name->heap->text[0] == '-' ? "Names cannot start with '-'."
      : steal && available
          ? "The 'steal' and 'ifAvailable' options cannot be used together."
      : steal && !zx_same_value(ask[ASK_MODE], zx_utf8(r, "exclusive"))
          ? "The 'steal' option may only be used with 'exclusive' locks."
      : signal && (steal || available)
          ? "The 'signal' option cannot be used with 'steal' or "
            "'ifAvailable'."
          : NULL;
  if (why) {
    failed(r, "NotSupportedError", "LockManager", "request", why);
  }
  if (signal && zx_truth(field(r, ask[ASK_SIGNAL], "aborted"))) {
    zx_throw(r, field(r, ask[ASK_SIGNAL], "reason"));
  }
  ZxValue *lists = lock_lists(r), promise = zx_promise_new(r);
  ZxValue parts[LOCK_PARTS] = {zx_number(++lists[LOCKS_LAST].number),
                               *name,
                               ask[ASK_MODE],
                               callback,
                               promise,
                               client};
  ZxValue request = live[ASK_COUNT + 1] = zx_array(r, parts, LOCK_PARTS);
  if (steal) {
    steal_locks(r, *name);
    run_lock(r, request, LOCKS_HELD);
  } else if (available && lock_blocked(r, request, lists[LOCKS_PENDING].heap->length)) {
    run_lock(r, request, LOCKS_WITHOUT);
  } else {
    push(r, lists[LOCKS_PENDING], request);
    if (signal) {
      ZxValue pair[] = {request, ask[ASK_SIGNAL]};
      ZxValue listener[] = {zx_utf8(r, "abort"),
                            zx_native_closure(r, abort_lock, pair, 2)};
      zx_call_this(r, field(r, ask[ASK_SIGNAL], "addEventListener"), ask[ASK_SIGNAL],
                   listener, 2);
    }
    grant_locks(r);
  }
  r->roots = roots.parent;
  return promise;
}

static ZxValue lock_records(ZxRuntime *r, ZxValue list) {
  ZxValue result = zx_array(r, NULL, 0);
  for (size_t i = 0; i < list.heap->length; i++) {
    ZxValue *part = list.heap->items[i].heap->items, info = zx_object(r, NULL, NULL, 0);
    put(r, info, "clientId", part[LOCK_CLIENT]);
    put(r, info, "mode", part[LOCK_MODE]);
    put(r, info, "name", part[LOCK_NAME]);
    push(r, result, info);
  }
  return result;
}

static ZxValue locks_run(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)count;
  ZxValue *a = args[1].heap->items, client = webidl_state(r, a[0], HOST_LOCKS_KEY);
  if (zx_truth(args[0])) {
    return request_lock(r, client, a + 1, args[1].heap->length - 1);
  }
  ZxValue snapshot = zx_object(r, NULL, NULL, 0);
  put(r, snapshot, "held", lock_records(r, lock_lists(r)[LOCKS_HELD]));
  put(r, snapshot, "pending", lock_records(r, lock_lists(r)[LOCKS_PENDING]));
  return snapshot;
}

/* What a method throws rejects its promise. */
static ZxValue locks_method(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)fn;
  ZxValue live[] = {zx_promise_new(r), zx_void()};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  int ok = zx_protected_call(r, zx_native_closure(r, locks_run, NULL, 0), args, count,
                             &live[1]);
  ZxValue result =
      ok && zx_is_promise(live[1])
          ? live[1]
          : (ok ? zx_promise_resolve : zx_promise_reject)(r, live[0], live[1]);
  r->roots = roots.parent;
  return result;
}

static ZxValue lock_member(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)fn;
  (void)count;
  return webidl_state(r, args[1].heap->items[0], HOST_LOCK_KEY)
      .heap->items[(int)args[0].number];
}

static ZxValue lock_manager(ZxRuntime *r, ZxValue scope) {
  ZxValue manager = webidl_interface(r, scope, "LockManager"),
          lock = webidl_interface(r, scope, "Lock");
  om_method(r, manager, "request", locks_method, zx_boolean(1), 2);
  om_method(r, manager, "query", locks_method, zx_boolean(0), 0);
  webidl_getter(r, lock, "mode", lock_member, LOCK_MODE);
  webidl_getter(r, lock, "name", lock_member, LOCK_NAME);
  ZxValue *lists = &host_state(r).heap->items[HOST_LOCKS];
  if (lists->type == ZX_VOID) {
    ZxValue parts[LOCKS_COUNT] = {zx_array(r, NULL, 0), zx_array(r, NULL, 0),
                                  zx_array(r, NULL, 0), zx_number(0), lock};
    *lists = zx_array(r, parts, LOCKS_COUNT);
  }
  char id[37];
  random_id(id);
  return webidl_instance(r, HOST_LOCKS_KEY, "LockManager", zx_utf8(r, id), manager);
}
