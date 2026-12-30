/* Each worker has its own program, heap, host globals and event queue. The
 * owning event loop schedules one turn at a time. Only serialized messages
 * cross runtimes, never references into a different garbage collector. */
#include "dom_worker_script.h"
#include "dom_worker_thread.h"

typedef struct {
  ZxRuntime runtime;
  ZxRuntime *owner;
  ZxValue handle, url, name, source, clients, endpoints;
  ZxValue scope, ports;
  int module, shared, extended, credentials, started, entered, closed, terminated;
  double timer;
  WorkerAgent *agent;
} WorkerRealm;

static void worker_globals(ZxRuntime *, ZxValue);
static void schedule_worker(WorkerRealm *, double);

static void trace_worker(void *data, void (*mark)(ZxValue)) {
  WorkerRealm *w = data;
  mark(w->url);
  mark(w->name);
  mark(w->source);
  mark(w->clients);
  mark(w->endpoints);
}

static int worker_closed(WorkerRealm *w) {
  return __atomic_load_n(&w->closed, __ATOMIC_ACQUIRE);
}

static void stop_worker(WorkerRealm *w) {
  __atomic_store_n(&w->closed, 1, __ATOMIC_RELEASE);
  WorkerAgent *a = w->agent;
  if (!a) {
    return;
  }
  if (a->launched) {
    pthread_mutex_lock(&a->lock);
    pthread_cond_signal(&a->wake);
    pthread_mutex_unlock(&a->lock);
#if defined(__linux__) && !defined(ZX_PORTABLE)
    zx_stop_waiting(&w->runtime);
#endif
    pthread_join(a->thread, NULL);
  }
  drop_queue(&a->in);
  drop_queue(&a->out);
  pthread_mutex_destroy(&a->lock);
  pthread_cond_destroy(&a->wake);
  free(a);
  w->agent = NULL;
}

static void free_worker(void *data) {
  WorkerRealm *w = data;
  stop_worker(w);
  zx_dispose(&w->runtime);
  free(w);
}

static const ZxClass worker_class = {"WorkerGlobalScope", free_worker, trace_worker};

static WorkerRealm *worker_realm(ZxRuntime *r, ZxValue source, ZxValue url,
                                 ZxValue name, int module, int shared) {
  WorkerRealm *w = calloc(1, sizeof *w);
  if (!w) {
    zx_error("out of memory");
  }
  w->owner = r;
  w->source = source;
  w->url = url;
  w->name = name;
  w->module = module;
  w->shared = shared;
  w->clients = zx_array(r, NULL, 0);
  w->endpoints = zx_array(r, NULL, 0);
  w->handle = zx_userdata(r, &worker_class, w, zx_void());
  return w;
}

static ZxValue worker_message(ZxRuntime *to, ZxValue value, int *shares) {
  ZxValue seen = zx_array(to, NULL, 0);
  ZxValue copy = clone_item(to, value, seen, 0, 1);
  *shares = shares_memory(to, seen);
  /* The map used source object identities while walking cycles. */
  seen.heap->length = 0;
  return copy;
}

static ZxValue worker_copy(ZxRuntime *to, ZxValue value) {
  int shares;
  return worker_message(to, value, &shares);
}

/* The classes of errors in the order of their builtins. */
static void error_globals(ZxRuntime *r, ZxValue scope) {
  put(r, scope, "DOMException", exception_class(r));
  static const char *const names[] = {
      "Error",     "EvalError", "RangeError",     "ReferenceError", "SyntaxError",
      "TypeError", "URIError",  "AggregateError", "SuppressedError"};
  for (int i = 0; i < (int)(sizeof names / sizeof *names); i++) {
    put(r, scope, names[i], zx_builtin(r, ZX_BUILTIN_ERROR + i));
  }
}

static ZxValue worker_close(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)fn;
  (void)args;
  (void)count;
  WorkerRealm *w = r->host;
  __atomic_store_n(&w->closed, 1, __ATOMIC_RELEASE);
  return zx_void();
}

static void cancel_worker_timer(WorkerRealm *w) {
  if (!w->timer) {
    return;
  }
  ZxValue tasks = host_state(w->owner).heap->items[1];
  for (size_t i = 0; i < tasks.heap->length; i++) {
    if (tasks.heap->items[i].heap->items[TASK_ID].number == w->timer) {
      remove_index(tasks, i);
      break;
    }
  }
  w->timer = 0;
}

static ZxValue worker_terminate(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)r;
  (void)args;
  (void)count;
  WorkerRealm *w = zx_userdata_data(fn.heap->items[0], &worker_class);
  w->terminated = 1;
  stop_worker(w);
  cancel_worker_timer(w);
  return zx_void();
}

static ZxValue worker_event(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)args;
  (void)count;
  WorkerRealm *w = zx_userdata_data(fn.heap->items[0], &worker_class);
  ZxValue target = fn.heap->items[1];
  if (!w->terminated) {
    dispatch_event(r, target, fn.heap->items[2]);
  }
  return zx_void();
}

static void send_worker_event(WorkerRealm *w, ZxValue target, ZxValue event) {
  ZxRuntime *r = w->owner;
  ZxValue captures[] = {w->handle, target, event};
  queue_task(r, zx_native_closure(r, worker_event, captures, 3), zx_array(r, NULL, 0),
             0, 0, 0);
}

static void report_worker_error(WorkerRealm *w, ZxValue message) {
  ZxRuntime *r = w->owner;
  for (size_t i = 0; i < w->clients.heap->length; i++) {
    ZxValue e = new_event(r, "ErrorEvent", "error");
    set_part(r, e, "cancelable", zx_boolean(1));
    set_part(r, e, "filename", w->url);
    set_part(r, e, "message", message);
    send_worker_event(w, w->clients.heap->items[i], e);
  }
}

// Both worker directions serialize in the sender's realm. Each ArrayBuffer
// is detached only after the entire message was copied successfully.
static ZxValue worker_serialize(ZxRuntime *r, const ZxValue *args, size_t count,
                                int *shares) {
  ZxValue transfer = count > 1 ? args[1] : zx_void();
  if (transfer.type == ZX_OBJECT) {
    transfer = field(r, transfer, "transfer");
  }
  validate_transfers(r, transfer);
  ZxValue seen = zx_array(r, NULL, 0);
  ZxValue message = clone_item(r, args[0], seen, 0, 0);
  if (shares) {
    *shares = shares_memory(r, seen);
  }
  detach_transfers(transfer);
  return message;
}

static ZxValue worker_send(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)fn;
  WorkerRealm *w = r->host;
  if (!count) {
    dom_exception(r, "TypeError", "message required");
  }
  if (worker_closed(w)) {
    return zx_void();
  }
  /* Validate in the sending realm, where DataCloneError must be thrown. */
  ZxValue data = worker_serialize(r, args, count, NULL);
  if (w->agent) {
    post_packet(w->agent, &w->agent->out, data, 0);
    return zx_void();
  }
  ZxRuntime *owner = w->owner;
  ZxValue e = new_event(owner, "MessageEvent", "message");
  set_part(owner, e, "data", worker_copy(owner, data));
  send_worker_event(w, w->clients.heap->items[0], e);
  return zx_void();
}

static void start_agent(WorkerRealm *);

static ZxValue worker_post(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  WorkerRealm *w = zx_userdata_data(fn.heap->items[0], &worker_class);
  if (!count) {
    dom_exception(r, "TypeError", "message required");
  }
  if (worker_closed(w)) {
    return zx_void();
  }
  int shares;
  ZxValue message = worker_serialize(r, args, count, &shares);
  if (shares && !w->agent) {
    start_agent(w);
    zx_raise_runtime(r);
    if (!w->agent) {
      return zx_void();
    }
  }
  if (w->agent) {
    post_packet(w->agent, &w->agent->in, message, 0);
    schedule_worker(w, 0);
  } else if (!w->started) {
    push(r, w->endpoints, message);
  } else {
    ZxRuntime *child = &w->runtime;
    ZxValue e = new_event(child, "MessageEvent", "message");
    set_part(child, e, "data", worker_copy(child, message));
    queue_event(child, w->scope, e);
    schedule_worker(w, 0);
  }
  return zx_void();
}

/* SharedWorker connections are independent MessagePorts. Each side owns its
 * local endpoint, delivery queue and start/close state. */
static ZxValue relay_port(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  if (!count) {
    return zx_void();
  }
  int inbound = fn.heap->length == 2;
  WorkerRealm *w =
      inbound ? zx_userdata_data(fn.heap->items[1], &worker_class) : r->host;
  if (worker_closed(w)) {
    return zx_void();
  }
  size_t i = (size_t)fn.heap->items[0].number;
  ZxRuntime *to = inbound ? &w->runtime : w->owner;
  ZxValue peer = (inbound ? w->ports : w->endpoints).heap->items[i];
  int shares;
  ZxValue data = worker_message(to, field(r, args[0], "data"), &shares);
  if (shares && w->shared) { /* A shared worker is an agent cluster of its own. */
    ZxValue endpoint = peer.heap->items[0].heap->items[0];
    ZxValue receiver = endpoint.heap->items[PORT_PEER];
    if (receiver.type == ZX_ARRAY) {
      send_message(to, receiver, new_event(to, "MessageEvent", "messageerror"));
    }
  } else {
    zx_call(to, field(to, peer, "postMessage"), &data, 1);
  }
  if (inbound) {
    schedule_worker(w, 0);
  }
  return zx_void();
}

static ZxValue connect_worker(WorkerRealm *w, size_t i, ZxValue local) {
  ZxRuntime *r = &w->runtime;
  ZxValue channel = message_channel(r, zx_void(), NULL, 0);
  ZxValue port = field(r, channel, "port1"), peer = field(r, channel, "port2");
  push(r, w->ports, peer);
  ZxValue captures[] = {zx_number(i), w->handle};
  ZxValue endpoint = peer.heap->items[0].heap->items[0];
  endpoint.heap->items[PORT_RELAY] = zx_native_closure(r, relay_port, captures, 1);
  put(w->owner, local, "onmessage",
      zx_native_closure(w->owner, relay_port, captures, 2));
  if (w->shared) {
    ZxValue event = new_event(r, "MessageEvent", "connect");
    set_part(r, event, "ports", frozen_list(r, zx_array(r, &port, 1)));
    set_part(r, event, "source", port);
    queue_event(r, w->scope, event);
  }
  return port;
}

static ZxValue window_crypto(ZxRuntime *, ZxValue);
static ZxValue performance_now(ZxRuntime *, ZxValue, const ZxValue *, size_t);

static int load_worker(WorkerRealm *w, int worklet) {
  ZxRuntime *r = &w->runtime;
  if (!script_image(w->owner, w->source, w->module, r)) {
    return 0;
  }
  w->source = zx_void();
  r->interpreted = 1;
  r->host = w;
  html_dom_install(r);
  /* Web globals use the host's defaultView ABI. Only the worker scope is
   * observable in this realm, with no Window or HTML document. */
  ZxValue env = zx_object(r, NULL, NULL, 0),
          scope = worklet ? zx_object(r, NULL, NULL, 0)
                          : target_object(r, "WorkerGlobalScope");
  host_state(r).heap->items[0] = env;
  put(r, env, "defaultView", scope);
  w->scope = scope;
  w->ports = r->retained = zx_array(r, NULL, 0);
  /* The globals below have parents, which the modules of the image make. The script
   * itself is the entry and runs later. */
  zx_initialize(r);
  ZxValue url = worker_copy(r, w->url);
  put(r, scope, "self", scope);
  put(r, scope, "globalThis", scope);
  if (w->module) {
    ZxValue meta = zx_object(r, NULL, NULL, 0);
    put(r, meta, "url", url);
    put(r, scope, "import.meta", meta);
  }
  if (worklet) {
    ZxValue base = webidl_interface(r, scope, "WorkletGlobalScope");
    ZxValue audio = webidl_interface(r, scope, "AudioWorkletGlobalScope");
    link_parent(r, audio, base);
    link_parent(r, scope, audio);
    error_globals(r, scope);
  } else {
    put(r, scope, "name", worker_copy(r, w->name));
    put(r, scope, "location", url_object(r, zx_array(r, &url, 1)));
    put(r, scope, "origin", url_part(r, url, "origin"));
    put(r, scope, "navigator", navigator_object(r, scope, NULL));
    ZxValue performance = zx_object(r, NULL, NULL, 0);
    ZxValue start = zx_number(monotonic_ms());
    put(r, performance, "now", zx_native_closure(r, performance_now, &start, 1));
    put(r, scope, "performance", performance);
    put(r, scope, "crypto", window_crypto(r, scope));
    error_globals(r, scope);
    put(r, scope, "close", zx_native_closure(r, worker_close, NULL, 0));
    if (!w->shared) {
      put(r, scope, "postMessage", zx_native_closure(r, worker_send, NULL, 0));
    }
    put(r, scope, "MessageChannel", zx_native_closure(r, message_channel, NULL, 0));
    put(r, scope, "structuredClone", zx_native_closure(r, structured_clone, NULL, 0));
    ZxValue module = zx_boolean(w->module);
    put(r, scope, "importScripts", zx_native_closure(r, import_scripts, &module, 1));
    init_events(r, scope);
    init_timers(r, scope);
    worker_globals(r, scope);
    blob_constructors(r, scope);
  }
  w->started = 1;
  return 1;
}

static ZxValue run_worker(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)fn;
  (void)args;
  (void)count;
  WorkerRealm *w = r->host;
  if (!w->entered) {
    w->entered = 1;
    zx_start(r);
    if (!w->shared && !w->agent) {
      ZxValue pending = w->endpoints;
      for (size_t i = 0; i < pending.heap->length; i++) {
        ZxValue e = new_event(r, "MessageEvent", "message");
        set_part(r, e, "data", worker_copy(r, pending.heap->items[i]));
        queue_event(r, w->scope, e);
      }
      pending.heap->length = 0;
    }
  }
  if (w->shared) {
    while (w->ports.heap->length < w->endpoints.heap->length) {
      size_t i = w->ports.heap->length;
      connect_worker(w, i, w->endpoints.heap->items[i]);
    }
  }
  if (worker_closed(w)) {
    return zx_number(-1);
  }
  if (zx_async_ready(r)) {
    zx_async_step(r, 1);
  }
  if (zx_async_ready(r)) {
    return zx_number(0);
  }
  return zx_number(zx_async_delay_ms(r, html_dom_pump(r)));
}

static ZxValue worker_exception(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)fn;
  (void)count;
  WorkerRealm *w = r->host;
  ZxValue event = new_event(r, "ErrorEvent", "error");
  set_part(r, event, "cancelable", zx_boolean(1));
  set_part(r, event, "filename", field(r, field(r, w->scope, "location"), "href"));
  set_part(r, event, "error", args[0]);
  set_part(r, event, "message", zx_text(r, args[0]));
  return zx_boolean(dispatch_event(r, w->scope, event));
}

static double worker_step(WorkerRealm *w) {
  ZxRuntime *child = &w->runtime;
  ZxValue turn = zx_native_closure(child, run_worker, NULL, 0), result;
  int ok = zx_protected_call(child, turn, NULL, 0, &result);
  int notify = !ok;
  if (!ok && !worker_closed(w)) {
    ZxValue uncanceled, handler = zx_native_closure(child, worker_exception, NULL, 0);
    if (zx_protected_call(child, handler, &result, 1, &uncanceled)) {
      notify = zx_truth(uncanceled);
    }
  }
  if (notify && !worker_closed(w)) {
    if (result.type == ZX_OBJECT) {
      result = field(child, result, "message");
    }
    if (result.type != ZX_STRING) {
      result = zx_utf8(child, "worker exception");
    }
    if (w->agent) {
      post_packet(w->agent, &w->agent->out, result, 1);
    } else {
      report_worker_error(w, worker_copy(w->owner, result));
    }
  }
  return ok ? result.number : 0;
}

#include "dom_worker_agent.h"

static ZxValue worker_turn(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)args;
  (void)count;
  WorkerRealm *w = zx_userdata_data(fn.heap->items[0], &worker_class);
  w->timer = 0;
  if (w->agent) {
    poll_agent(w);
    return zx_void();
  }
  if (worker_closed(w)) {
    return zx_void();
  }
  if (!w->started && !load_worker(w, 0)) {
    __atomic_store_n(&w->closed, 1, __ATOMIC_RELEASE);
    report_worker_error(w, zx_utf8(r, "cannot load worker script"));
    return zx_void();
  }
  double delay = worker_step(w);
  zx_raise_runtime(r);
  if (!worker_closed(w) && delay >= 0) {
    schedule_worker(w, delay);
  }
  return zx_void();
}

static void schedule_worker(WorkerRealm *w, double delay) {
  ZxRuntime *r = w->owner;
  cancel_worker_timer(w);
  ZxValue callback = zx_native_closure(r, worker_turn, &w->handle, 1);
  w->timer = queue_task(r, callback, zx_array(r, NULL, 0), delay, 0, 0).number;
}

static ZxValue worker_constructor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                  size_t count) {
  if (!count) {
    dom_exception(r, "TypeError", "worker script URL required");
  }
  ZxValue registry = fn.heap->items[0], url = zx_text(r, args[0]);
  int shared = registry.type == ZX_ARRAY;
  ZxValue options = count > 1 ? args[1] : zx_void();
  /* Convert the dictionary in Web IDL order. Local script URLs require no
   * credentials, but the request mode must still be read and validated. */
  int credentials = 0;
  if (!shared || options.type != ZX_STRING) {
    ZxValue mode = init_field(r, options, "credentials", zx_utf8(r, "same-origin"));
    credentials = zx_same_value(mode, zx_utf8(r, "omit"))      ? 1
                  : zx_same_value(mode, zx_utf8(r, "include")) ? 2
                                                               : 0;
    if (!zx_same_value(mode, zx_utf8(r, "omit")) &&
        !zx_same_value(mode, zx_utf8(r, "same-origin")) &&
        !zx_same_value(mode, zx_utf8(r, "include"))) {
      dom_exception(r, "TypeError", "invalid worker credentials");
    }
  }
  ZxValue name = shared && options.type == ZX_STRING
                     ? options
                     : init_field(r, options, "name", zx_utf8(r, ""));
  char *type = zx_to_utf8(r, init_field(r, options, "type", zx_utf8(r, "classic")));
  int module = !strcmp(type, "module"), valid = module || !strcmp(type, "classic");
  free(type);
  if (!valid) {
    dom_exception(r, "TypeError", "invalid worker type");
  }
  int extended = shared && options.type == ZX_OBJECT &&
                 zx_truth(field(r, options, "extendedLifetime"));
  WorkerRealm *w = NULL;
  for (size_t i = 0; shared && i < registry.heap->length; i++) {
    WorkerRealm *item = zx_userdata_data(registry.heap->items[i], &worker_class);
    if (!item->closed && zx_same_value(item->url, url) &&
        zx_same_value(item->name, name)) {
      w = item;
      break;
    }
  }
  if (!w) {
    w = worker_realm(r, script_source(r, url, module), url, name, module, shared);
    if (shared) {
      w->extended = extended;
      w->credentials = credentials;
      push(r, registry, w->handle);
    }
  }
  ZxValue client = target_object(r, shared ? "SharedWorker" : "Worker");
  if (shared) {
    ZxValue channel = message_channel(r, zx_void(), NULL, 0);
    put(r, client, "port", field(r, channel, "port1"));
    if (w->extended != extended || w->module != module ||
        w->credentials != credentials) {
      queue_event(r, client, new_event(r, "Event", "error"));
      return client;
    }
    push(r, w->endpoints, field(r, channel, "port2"));
  } else {
    put(r, client, "postMessage", zx_native_closure(r, worker_post, &w->handle, 1));
    put(r, client, "terminate", zx_native_closure(r, worker_terminate, &w->handle, 1));
  }
  push(r, w->clients, client);
  schedule_worker(w, 0);
  return client;
}

static void worker_globals(ZxRuntime *r, ZxValue fields) {
  ZxValue registry = zx_array(r, NULL, 0), empty = zx_void();
  put(r, fields, "Worker", zx_native_closure(r, worker_constructor, &empty, 1));
  put(r, fields, "SharedWorker",
      zx_native_closure(r, worker_constructor, &registry, 1));
}
