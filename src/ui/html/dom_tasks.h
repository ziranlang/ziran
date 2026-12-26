/* One event loop per runner. The document builtin retains the queue, including
 * pending callback arguments, even when the originating frame is detached. */
#include <time.h>

enum {
  TASK_CALLBACK,
  TASK_ARGUMENTS,
  TASK_DUE,
  TASK_ID,
  TASK_INTERVAL,
  TASK_FRAME,
  TASK_DOCUMENT,
  TASK_CONTEXT,
  TASK_FIELDS
};

static double monotonic_ms(void) {
  struct timespec t;
  if (clock_gettime(CLOCK_MONOTONIC, &t)) {
    zx_error("cannot read clock");
  }
  return (double)t.tv_sec * 1000 + t.tv_nsec / 1e6;
}

/* Where the state keeps the object with the global names of a worker, and the custom
 * elements whose class is running: pairs of the class and its element. Then come what
 * the classes of events share, the event that listeners run for, and whether the page
 * is hearing of an error. The last key identifies private rectangle state. */
enum {
  HOST_SCOPE = 6,
  HOST_UPGRADES,
  HOST_EVENTS,
  HOST_EVENT,
  HOST_REPORTING,
  HOST_RECT_KEY,
  HOST_QUERY_KEY,
  HOST_VIEWPORTS,
  HOST_HIDDEN
};

static int error_taken(ZxRuntime *, Node *, ZxValue);

static ZxValue host_state(ZxRuntime *r) {
  return r->builtins[ZX_BUILTIN_DOCUMENT].heap->items[0];
}

static void remove_index(ZxValue list, size_t index) {
  if (index >= list.heap->length) {
    return;
  }
  size_t tail = --list.heap->length - index;
  if (tail) {
    memmove(list.heap->items + index, list.heap->items + index + 1,
            tail * sizeof(ZxValue));
  }
}

static ZxValue document_task(ZxRuntime *r, ZxValue document, ZxValue callback,
                             ZxValue arguments, double delay, double interval,
                             int frame) {
  ZxValue *state = host_state(r).heap->items;
  ZxValue identifier = zx_number(++state[2].number);
  double due = delay < 0 ? -1 : monotonic_ms() + delay;
  ZxValue record[] = {callback,   arguments,           zx_number(due),
                      identifier, zx_number(interval), zx_boolean(frame),
                      document,   zx_async_context(r)};
  push(r, state[1], zx_array(r, record, TASK_FIELDS));
  return identifier;
}

static ZxValue queue_task(ZxRuntime *r, ZxValue callback, ZxValue arguments,
                          double delay, double interval, int frame) {
  return document_task(r, host_state(r).heap->items[0], callback, arguments, delay,
                       interval, frame);
}

static int viewport_changed(ZxRuntime *, int);

double html_dom_timers(ZxRuntime *r, int run) {
  if (r->builtins[ZX_BUILTIN_DOCUMENT].type != ZX_FUNCTION) {
    return -1;
  }
  ZxValue *state = host_state(r).heap->items;
  if (state[HOST_VIEWPORTS].type == ZX_ARRAY && viewport_changed(r, run)) {
    return 0;
  }
  ZxValue queue = state[1];
  if (!queue.heap->length) {
    return -1;
  }
  size_t index = 0;
  double first_due = queue.heap->items[0].heap->items[TASK_DUE].number;
  for (size_t i = 1; i < queue.heap->length; i++) {
    double due = queue.heap->items[i].heap->items[TASK_DUE].number;
    if (due < first_due) {
      index = i;
      first_due = due;
    }
  }
  double now = monotonic_ms();
  if (now < first_due || !run) {
    return fmax(0, first_due - now);
  }
  ZxValue record = queue.heap->items[index];
  ZxValue live[] = {record, state[0]};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  ZxValue *task = record.heap->items;
  remove_index(queue, index);
  if (task[TASK_INTERVAL].number > 0) {
    task[TASK_DUE] = zx_number(now + task[TASK_INTERVAL].number);
    push(r, queue, record);
  }
  ZxValue arguments = task[TASK_ARGUMENTS];
  if (zx_truth(task[TASK_FRAME])) {
    push(r, arguments, zx_number(now - state[3].number));
  }
  state[0] = task[TASK_DOCUMENT];
  ZxValue error;
  if (!zx_context_call(r, task[TASK_CONTEXT], task[TASK_CALLBACK],
                       arguments.heap->items, arguments.heap->length, &error)) {
    Node *doc = zx_userdata_data(state[0], &node_class);
    if (!doc || doc->window.type != ZX_USERDATA || !error_taken(r, doc, error)) {
      zx_throw(r, error);
    }
  }
  state[0] = live[1];
  r->roots = roots.parent;
  return 0;
}

/* A negative result means the queue is idle, zero means make another turn. */
double html_dom_pump(ZxRuntime *r) {
  return html_dom_timers(r, 1);
}

static ZxValue timer_call(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  char op[64];
  member_name(fn.heap->items[0], op);
  if (token_in("clearTimeout clearInterval cancelAnimationFrame", op)) {
    ZxValue queue = host_state(r).heap->items[1];
    for (size_t i = 0; count && i < queue.heap->length; i++) {
      ZxValue *task = queue.heap->items[i].heap->items;
      if (task[TASK_ID].number == args[0].number &&
          zx_truth(task[TASK_FRAME]) == !strcmp(op, "cancelAnimationFrame")) {
        remove_index(queue, i);
        break;
      }
    }
    return zx_void();
  }
  if (!count || args[0].type != ZX_FUNCTION) {
    dom_exception(r, "TypeError", "callback required");
  }
  int micro = !strcmp(op, "queueMicrotask"),
      frame = !strcmp(op, "requestAnimationFrame");
  /* Microtask callbacks share the promise-job FIFO so they run between
   * then-reactions exactly as the event loop processing model requires. */
  if (micro) {
    zx_async_call(r, args[0], NULL, 0);
    return zx_void();
  }
  double ms = count > 1 && args[1].type == ZX_NUMBER ? args[1].number : 0;
  if (!(ms >= 0 && ms <= 2147483647)) {
    ms = 0;
  }
  double delay = frame ? 1000.0 / 60 : trunc(ms);
  double interval = !strcmp(op, "setInterval") ? fmax(1, delay) : 0;
  ZxValue arguments =
      count > 2 && !frame ? zx_array(r, args + 2, count - 2) : zx_array(r, NULL, 0);
  ZxValue id = queue_task(r, args[0], arguments, delay, interval, frame);
  return id;
}

static void init_timers(ZxRuntime *r, ZxValue fields) {
  const char *ops[] = {"clearTimeout",        "clearInterval",  "setTimeout",
                       "setInterval",         "queueMicrotask", "requestAnimationFrame",
                       "cancelAnimationFrame"};
  for (size_t i = 0; i < sizeof ops / sizeof *ops; i++) {
    ZxValue key = zx_utf8(r, ops[i]);
    zx_set(r, fields, key, zx_native_closure(r, timer_call, &key, 1));
  }
}

/* The headless document starts with one navigation and one visibility entry.
 * Both are relative to the creation of this realm. */
static ZxValue performance_entries(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                   size_t count) {
  ZxValue entries = zx_array(r, NULL, 0);
  if (count && args[0].type == ZX_STRING) {
    ZxValue entry = zx_get(r, fn.heap->items[0], args[0]);
    if (entry.type == ZX_OBJECT) {
      push(r, entries, entry);
    }
  }
  return entries;
}

static ZxValue performance_now(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  (void)r;
  (void)args;
  (void)count;
  return zx_number(monotonic_ms() - fn.heap->items[0].number);
}

static void performance_globals(ZxRuntime *r, Node *doc, ZxValue fields) {
  ZxValue performance = zx_object(r, NULL, NULL, 0);
  ZxValue timeline = zx_object(r, NULL, NULL, 0);
  ZxValue start = zx_number(monotonic_ms());
  if (doc->self.heap == host_state(r).heap->items[0].heap) {
    host_state(r).heap->items[3] = start; /* Events and frames count from there too. */
  }
  for (int i = 0; i < 2; i++) {
    const char *type = i ? "visibility-state" : "navigation";
    ZxValue entry = zx_object(r, NULL, NULL, 0);
    put(r, entry, "entryType", zx_utf8(r, type));
    put(r, entry, "startTime", zx_number(0));
    put(r, entry, "duration", zx_number(0));
    put(r, entry, "name", field(r, doc->self, i ? "visibilityState" : "URL"));
    if (!i) {
      put(r, entry, "type", zx_utf8(r, "navigate"));
      put(r, entry, "notRestoredReasons", zx_null());
    }
    put(r, timeline, type, entry);
  }
  put(r, performance, "getEntriesByType",
      zx_native_closure(r, performance_entries, &timeline, 1));
  put(r, performance, "now", zx_native_closure(r, performance_now, &start, 1));
  struct timespec origin;
  clock_gettime(CLOCK_REALTIME, &origin);
  put(r, performance, "timeOrigin",
      zx_number((double)origin.tv_sec * 1000 + origin.tv_nsec / 1000000.0));
  put(r, fields, "performance", performance);
}
