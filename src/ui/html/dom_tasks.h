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
 * is hearing of an error. Private keys keep unrelated interfaces distinct. */
enum {
  HOST_SCOPE = 6,
  HOST_UPGRADES,
  HOST_EVENTS,
  HOST_EVENT,
  HOST_REPORTING,
  HOST_RECT_KEY,
  HOST_GEOMETRY_KEY,
  HOST_ANIMATION_KEY,
  HOST_TRANSITION_KEY,
  HOST_TRANSITION_TYPES_KEY,
  HOST_FONT_FACE_KEY,
  HOST_FONT_SET_KEY,
  HOST_HIGHLIGHT_KEY,
  HOST_HIGHLIGHT_REGISTRY_KEY,
  HOST_CRYPTO_KEY,
  HOST_LOCKS,
  HOST_LOCKS_KEY,
  HOST_LOCK_KEY,
  HOST_SUBTLE_KEY,
  HOST_CRYPTO_KEY_KEY,
  HOST_SANITIZER_KEY,
  HOST_TYPED_STYLE_KEY,
  HOST_SVG_KEY,
  HOST_QUERY_KEY,
  HOST_DISPLAY_KEY,
  HOST_EXTERNAL_KEY,
  HOST_XPATH_KEY,
  HOST_READER_KEY,
  HOST_XHR_KEY,
  HOST_NAVIGATOR_KEY,
  HOST_ACTIVATION_KEY,
  HOST_PLUGINS_KEY,
  HOST_MIME_TYPES_KEY,
  HOST_PLUGIN_KEY,
  HOST_MIME_TYPE_KEY,
  HOST_EXCEPTION_KEY,
  HOST_EXCEPTION_CTOR,
  HOST_ICE_KEY,
  HOST_SDP_KEY,
  HOST_TIMING_KEY,
  HOST_WORKER_GL,
  HOST_WORKER_GL2,
  HOST_WORKER_GL_PRECISION,
  HOST_WEBGL_PRECISION_KEY,
  HOST_GPU_KEY,
  HOST_WEBGL_KEY,
  HOST_WEBGL2_KEY,
  HOST_PERFORMANCE_KEY,
  HOST_LEGACY_TIMING_KEY,
  HOST_LEGACY_NAVIGATION_KEY,
  HOST_NAVIGATION_ENTRY_KEY,
  HOST_RESTORE_KEY,
  HOST_RESTORE_DETAIL_KEY,
  HOST_HISTORY_ENTRY_KEY,
  HOST_DESTINATION_KEY,
  HOST_NAVIGATION_KEY,
  HOST_NAV_ACTIVATION_KEY,
  HOST_NAV_TRANSITION_KEY,
  HOST_PRECOMMIT_KEY,
  HOST_SERVER_TIMING_KEY,
  HOST_TIMING_LIST_KEY,
  HOST_WASM_KEY,
  HOST_VALIDITY_KEY,
  HOST_ENCODED_AUDIO_KEY,
  HOST_ENCODED_VIDEO_KEY,
  HOST_VIDEO_COLOR_KEY,
  HOST_VIDEO_FRAME_KEY,
  HOST_MEDIA_TRACK_KEY,
  HOST_MEDIA_STREAM_KEY,
  HOST_VIDEO_QUALITY_KEY,
  HOST_TIME_RANGES_KEY,
  HOST_TEXT_TRACK_KEY,
  HOST_VTT_CUE_KEY,
  HOST_REMOTE_PLAYBACK_KEY,
  HOST_AUDIO_DATA_KEY,
  HOST_AUDIO_BUFFER_KEY,
  HOST_AUDIO_CONTEXT_KEY,
  HOST_VIEWPORTS,
  HOST_SCRIPT_TABLES,
  HOST_NETWORK,
  HOST_NETWORK_DUE,
  HOST_INPUT,
  HOST_POPUPS,         /* the windows that pages opened */
  HOST_LIBRARY_STATES, /* the hidden states of the objects of page libraries */
  HOST_LAYOUT, /* when to look at the layout again, and who does it for each page */
  HOST_LANGUAGES,
  HOST_HIDDEN
};

enum { EXCEPTION_SLOTS = 3, RTC_ERROR_SLOTS = EXCEPTION_SLOTS + 6 };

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
static double network_changed(ZxRuntime *, double, int);
static double input_changed(ZxRuntime *, double, int);

/* Something ran that can have changed the layout. The observers of a page look at it a
 * frame later. They do not run without a cause, so that an idle page stays idle. */
static void layout_touched(ZxRuntime *r) {
  ZxValue watch = host_state(r).heap->items[HOST_LAYOUT];
  if (watch.type == ZX_ARRAY && watch.heap->items[0].type == ZX_VOID) {
    watch.heap->items[0] = zx_number(monotonic_ms() + 1000.0 / 60);
  }
}

/* The time until the observers look, or 0 when they did. */
static double look_at_layout(ZxRuntime *r, double now, int run) {
  ZxValue watch = host_state(r).heap->items[HOST_LAYOUT];
  if (watch.type != ZX_ARRAY || watch.heap->items[0].type == ZX_VOID) {
    return INFINITY;
  }
  double wait = watch.heap->items[0].number - now;
  if (wait > 0 || !run) {
    return fmax(wait, 0);
  }
  watch.heap->items[0] = zx_void();
  ZxValue *state = host_state(r).heap->items, page = state[0];
  for (size_t i = watch.heap->length; i > 1; i--) {
    ZxValue *pair = watch.heap->items[i - 1].heap->items, more;
    state[0] = pair[0];
    int ok = zx_protected_call(r, pair[1], NULL, 0, &more);
    state[0] = page;
    if (!ok) {
      zx_throw(r, more);
    }
    if (!zx_truth(more)) {
      remove_index(watch, i - 1);
    }
  }
  return 0;
}

double html_dom_timers(ZxRuntime *r, int run) {
  if (r->builtins[ZX_BUILTIN_DOCUMENT].type != ZX_FUNCTION) {
    return -1;
  }
  ZxValue *state = host_state(r).heap->items;
  if (state[HOST_VIEWPORTS].type == ZX_ARRAY && viewport_changed(r, run)) {
    return 0;
  }
  double now = monotonic_ms(), wake = input_changed(r, now, run);
  if (!wake) {
    return 0;
  }
  wake = fmin(wake, look_at_layout(r, now, run));
  if (!wake) {
    return 0;
  }
  ZxValue queue = state[1];
  if (!queue.heap->length) {
    return isfinite(wake) ? wake : -1;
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
  if (state[HOST_NETWORK].type == ZX_NUMBER) {
    wake = fmin(wake, network_changed(r, now, run));
    if (!wake) {
      return 0;
    }
  }
  if (now < first_due || !run) {
    return fmin(wake, fmax(0, first_due - now));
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
  Node *page = zx_userdata_data(state[0], &node_class);
  if (page) {
    page->animation_time = now - state[3].number;
  }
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
  layout_touched(r);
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
