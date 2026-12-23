#include "../runtime.h"
#include "../ui.h"
#include <math.h>
#include <string.h>
#include <time.h>

/* Timers and their clock for native windows without an HTML document. Programs reach
 * them through the window of the active document, as they do in a browser. */
enum {
  TIMER_CALLBACK,
  TIMER_ARGUMENTS,
  TIMER_DUE,
  TIMER_ID,
  TIMER_REPEAT,
  TIMER_FRAME,
  TIMER_CONTEXT,
  TIMER_FIELDS
};

enum { STATE_QUEUE, STATE_COUNTER, STATE_DOCUMENT, STATE_START, STATE_FIELDS };

enum { SET_TIMEOUT, SET_INTERVAL, REQUEST_FRAME, CLEAR_TIMER, CANCEL_FRAME, MICROTASK };

static ZxValue timer_document(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  (void)r;
  (void)args;
  (void)count;
  return fn.heap->items[0].heap->items[STATE_DOCUMENT];
}

static ZxValue timer_queue(ZxRuntime *r) {
  return r->builtins[ZX_BUILTIN_DOCUMENT].heap->items[0].heap->items[STATE_QUEUE];
}

static void remove_timer(ZxValue queue, size_t index) {
  size_t tail = --queue.heap->length - index;
  memmove(queue.heap->items + index, queue.heap->items + index + 1,
          tail * sizeof(ZxValue));
}

/* The time that programs see starts at 0 with them, as in a browser and Node. */
static double program_time(ZxRuntime *r, double now) {
  ZxValue state = r->builtins[ZX_BUILTIN_DOCUMENT].heap->items[0];
  return now - state.heap->items[STATE_START].number;
}

/* The time until the next timer, or -1 when there is none. With RUN, a timer that
 * is due runs first and the result is 0. */
static double run_timers(ZxRuntime *r, int run) {
  ZxValue queue = timer_queue(r);
  size_t index = 0;
  if (!queue.heap->length) {
    return -1;
  }
  for (size_t i = 1; i < queue.heap->length; i++) {
    if (queue.heap->items[i].heap->items[TIMER_DUE].number <
        queue.heap->items[index].heap->items[TIMER_DUE].number) {
      index = i;
    }
  }
  ZxValue record = queue.heap->items[index];
  ZxValue *timer = record.heap->items;
  double now = zx_async_time(), left = timer[TIMER_DUE].number - now;
  if (left > 0 || !run) {
    return left > 0 ? left : 0;
  }
  ZxRoots roots = {r->roots, &record, 1};
  r->roots = &roots;
  remove_timer(queue, index);
  if (timer[TIMER_REPEAT].number > 0) {
    timer[TIMER_DUE] = zx_number(now + timer[TIMER_REPEAT].number);
    zx_set(r, queue, zx_number((double)queue.heap->length), record);
  }
  ZxValue time = zx_number(program_time(r, now)), error;
  ZxValue arguments = timer[TIMER_ARGUMENTS];
  int frame = zx_truth(timer[TIMER_FRAME]);
  if (!zx_context_call(r, timer[TIMER_CONTEXT], timer[TIMER_CALLBACK],
                       frame ? &time : arguments.heap->items,
                       frame ? 1 : arguments.heap->length, &error)) {
    zx_throw(r, error);
  }
  r->roots = roots.parent;
  return 0;
}

static ZxValue timer_call(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  int op = (int)fn.heap->items[0].number;
  ZxValue queue = timer_queue(r);
  if (op == CLEAR_TIMER || op == CANCEL_FRAME) {
    for (size_t i = 0; count && args[0].type == ZX_NUMBER && i < queue.heap->length;
         i++) {
      ZxValue *timer = queue.heap->items[i].heap->items;
      if (timer[TIMER_ID].number == args[0].number &&
          zx_truth(timer[TIMER_FRAME]) == (op == CANCEL_FRAME)) {
        remove_timer(queue, i);
        break;
      }
    }
    return zx_void();
  }
  if (!count || args[0].type != ZX_FUNCTION) {
    zx_throw_error(r, ZX_BUILTIN_TYPE_ERROR, "callback required");
  }
  if (op == MICROTASK) {
    zx_async_call(r, args[0], NULL, 0);
    return zx_void();
  }
  double delay = count > 1 && args[1].type == ZX_NUMBER ? trunc(args[1].number) : 0;
  if (!(delay >= 0 && delay <= 2147483647)) {
    delay = 0;
  }
  int frame = op == REQUEST_FRAME;
  if (frame) {
    delay = 1000.0 / 60;
  }
  ZxValue *state = r->builtins[ZX_BUILTIN_DOCUMENT].heap->items[0].heap->items;
  ZxValue id = zx_number(++state[STATE_COUNTER].number);
  int rest = count > 2 && !frame;
  ZxValue fields[TIMER_FIELDS] = {
      args[0],
      zx_array(r, rest ? args + 2 : NULL, rest ? count - 2 : 0),
      zx_number(zx_async_time() + delay),
      id,
      zx_number(op == SET_INTERVAL ? fmax(1, delay) : 0),
      zx_boolean(frame),
      zx_async_context(r)};
  ZxRoots roots = {r->roots, fields, TIMER_FIELDS};
  r->roots = &roots;
  ZxValue record = zx_array(r, fields, TIMER_FIELDS);
  zx_set(r, queue, zx_number((double)queue.heap->length), record);
  r->roots = roots.parent;
  return id;
}

/* Frame callbacks receive the same clock. */
static ZxValue timer_now(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)args;
  (void)count;
  return zx_number(program_time(r, zx_async_time()));
}

void zx_ui_timers_install(ZxRuntime *r) {
  if (r->builtins[ZX_BUILTIN_DOCUMENT].type == ZX_FUNCTION) {
    return;
  }

  static const struct {
    const char *name;
    int op;
  } calls[] = {{"setTimeout", SET_TIMEOUT},
               {"setInterval", SET_INTERVAL},
               {"requestAnimationFrame", REQUEST_FRAME},
               {"clearTimeout", CLEAR_TIMER},
               {"clearInterval", CLEAR_TIMER},
               {"cancelAnimationFrame", CANCEL_FRAME},
               {"queueMicrotask", MICROTASK}};

  ZxValue live[] = {zx_object(r, NULL, NULL, 0), zx_void(), zx_void(), zx_void()};
  ZxRoots roots = {r->roots, live, 4};
  r->roots = &roots;
  for (size_t i = 0; i < sizeof calls / sizeof *calls; i++) {
    ZxValue op = zx_number(calls[i].op);
    live[1] = zx_utf8(r, calls[i].name);
    live[2] = zx_native_closure(r, timer_call, &op, 1);
    zx_set(r, live[0], live[1], live[2]);
  }
  live[1] = zx_utf8(r, "now");
  live[2] = zx_native_closure(r, timer_now, NULL, 0);
  live[2] = zx_object(r, &live[1], &live[2], 1);
  struct timespec start;
  clock_gettime(CLOCK_REALTIME, &start);
  live[1] = zx_utf8(r, "timeOrigin");
  zx_set(r, live[2], live[1],
         zx_number((double)start.tv_sec * 1000 + start.tv_nsec / 1000000.0));
  live[1] = zx_utf8(r, "performance");
  zx_set(r, live[0], live[1], live[2]);
  live[1] = zx_utf8(r, "defaultView");
  live[1] = zx_object(r, &live[1], &live[0], 1);
  live[2] = zx_array(r, NULL, 0);
  ZxValue state[STATE_FIELDS] = {live[2], zx_number(0), live[1],
                                 zx_number(zx_async_time())};
  live[3] = zx_array(r, state, STATE_FIELDS);
  r->builtins[ZX_BUILTIN_DOCUMENT] = zx_native_closure(r, timer_document, &live[3], 1);
  r->roots = roots.parent;
  zx_ui_timers = run_timers;
}
