/* Keep the reason outside the listener table's string keys. Only a live
 * signal has an undefined reason. An explicit null is a valid reason. */
static ZxValue signal_state(ZxRuntime *r, ZxValue signal) {
  ZxValue state = signal_data(r, signal);
  if (state.type != ZX_ARRAY) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  return state;
}

static ZxValue abort_signal(ZxRuntime *r, ZxValue proto) {
  ZxValue slots_init[SIGNAL_FIELDS] = {zx_void(), zx_void(), zx_void()};
  ZxValue state = zx_array(r, slots_init, SIGNAL_FIELDS);
  ZxValue listeners = own_fields(r);
  ZxValue slots[] = {listeners, events_of(r)[EVENTS_KEY], zx_utf8(r, "Object"), state};
  zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_SET), slots, 4);
  ZxValue signal = with_state(r, "AbortSignal", listeners, proto);
  put(r, signal, "onabort", zx_null());
  return signal;
}

static ZxValue signal_member(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)fn;
  (void)count;
  ZxValue reason = signal_state(r, args[1].heap->items[0]).heap->items[SIGNAL_REASON];
  if (args[0].type == ZX_BOOLEAN) {
    return zx_truth(args[0]) ? zx_boolean(reason.type != ZX_VOID) : reason;
  }
  if (reason.type != ZX_VOID) {
    zx_throw(r, reason);
  }
  return zx_void();
}

static ZxValue abort_reason(ZxRuntime *r, const ZxValue *args, size_t count) {
  return count && args[0].type != ZX_VOID
             ? args[0]
             : dom_error(r, "AbortError", "signal is aborted without reason");
}

static ZxValue abort_signal_abort(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                  size_t count) {
  ZxValue signal = abort_signal(r, fn.heap->items[0]);
  signal_state(r, signal).heap->items[SIGNAL_REASON] = abort_reason(r, args, count);
  return signal;
}

/* Only original sources track dependents. Flatten nested combinations so
 * every reason is visible before the first listener runs, in creation order. */
static void signal_source(ZxRuntime *r, ZxValue sources, ZxValue source) {
  for (size_t i = 0; i < sources.heap->length; i++) {
    if (sources.heap->items[i].heap == source.heap) {
      return;
    }
  }
  push(r, sources, source);
}

static ZxValue signal_any(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  need_arguments(r, "AbortSignal", "any", count, 1);
  ZxValue list = args[0];
  if (list.type != ZX_ARRAY) {
    if ((list.type != ZX_OBJECT && list.type != ZX_USERDATA) ||
        zx_get(r, list, well_known(r, "iterator")).type != ZX_FUNCTION) {
      failed(r, "TypeError", "AbortSignal", "any",
             "The provided value cannot be converted to a sequence.");
    }
    list = zx_call(r, zx_builtin(r, ZX_BUILTIN_ARRAY_FROM), &list, 1);
  }
  ZxValue signal = abort_signal(r, fn.heap->items[0]);
  ZxValue live[] = {list, signal};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  ZxValue *state = signal_state(r, signal).heap->items;
  ZxValue sources = state[SIGNAL_SOURCES] = zx_array(r, NULL, 0);
  for (size_t i = 0; i < list.heap->length; i++) {
    ZxValue item = list.heap->items[i], data = signal_data(r, item);
    if (data.type != ZX_ARRAY) {
      failed(r, "TypeError", "AbortSignal", "any",
             "Failed to convert value to 'AbortSignal'.");
    }
    if (state[SIGNAL_REASON].type != ZX_VOID) {
      continue; /* Still validate the rest of the sequence. */
    }
    ZxValue parents = data.heap->items[SIGNAL_SOURCES];
    if (data.heap->items[SIGNAL_REASON].type != ZX_VOID) {
      state[SIGNAL_REASON] = data.heap->items[SIGNAL_REASON];
      sources.heap->length = 0;
    } else if (parents.type == ZX_ARRAY) {
      for (size_t j = 0; j < parents.heap->length; j++) {
        signal_source(r, sources, parents.heap->items[j]);
      }
    } else {
      signal_source(r, sources, item);
    }
  }
  for (size_t i = 0; i < sources.heap->length; i++) {
    ZxValue parent = signal_state(r, sources.heap->items[i]);
    ZxValue *pending = &parent.heap->items[SIGNAL_DEPENDENTS];
    if (pending->type == ZX_VOID) {
      *pending = zx_array(r, NULL, 0);
    }
    push(r, *pending, signal);
  }
  r->roots = roots.parent;
  return signal;
}

static void abort_with(ZxRuntime *r, ZxValue signal, ZxValue reason) {
  ZxValue *state = signal_state(r, signal).heap->items;
  if (state[SIGNAL_REASON].type != ZX_VOID) {
    return;
  }
  state[SIGNAL_REASON] = reason;
  ZxValue pending = state[SIGNAL_DEPENDENTS];
  size_t count = pending.type == ZX_ARRAY ? pending.heap->length : 0;
  for (size_t i = 0; i < count; i++) {
    ZxValue child = pending.heap->items[i];
    ZxValue *data = signal_state(r, child).heap->items;
    data[SIGNAL_REASON] = reason;
    ZxValue sources = data[SIGNAL_SOURCES];
    for (size_t j = 0; j < sources.heap->length; j++) {
      ZxValue other = sources.heap->items[j];
      if (other.heap == signal.heap) {
        continue;
      }
      ZxValue siblings = signal_state(r, other).heap->items[SIGNAL_DEPENDENTS];
      for (size_t k = 0; k < siblings.heap->length; k++) {
        if (siblings.heap->items[k].heap == child.heap) {
          remove_index(siblings, k);
          break;
        }
      }
    }
    data[SIGNAL_SOURCES] = zx_void();
  }
  dispatch_event(r, signal, new_event(r, "Event", "abort"));
  for (size_t i = 0; i < count; i++) {
    dispatch_event(r, pending.heap->items[i], new_event(r, "Event", "abort"));
  }
  state[SIGNAL_DEPENDENTS] = zx_void();
}

static ZxValue controller_abort(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  abort_with(r, fn.heap->items[0], abort_reason(r, args, count));
  return zx_void();
}

static ZxValue timeout_abort(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)args;
  (void)count;
  abort_with(r, fn.heap->items[0], dom_error(r, "TimeoutError", "signal timed out"));
  return zx_void();
}

static ZxValue signal_timeout(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  need_arguments(r, "AbortSignal", "timeout", count, 1);
  double delay = trunc(event_number(r, args[0], 0));
  if (!(delay >= 0 && delay < 0x1p64)) {
    failed(r, "TypeError", "AbortSignal", "timeout",
           isnan(delay)   ? "Value is not of type 'unsigned long long'."
           : isinf(delay) ? "Value is infinite and not of type 'unsigned long long'."
                          : "Value is outside the 'unsigned long long' value range.");
  }
  ZxValue signal = abort_signal(r, fn.heap->items[0]);
  queue_task(r, zx_native_closure(r, timeout_abort, &signal, 1), zx_array(r, NULL, 0),
             delay, 0, 0);
  return signal;
}

static ZxValue abort_controller(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)args;
  (void)count;
  ZxValue signal = abort_signal(r, fn.heap->items[0]);
  ZxValue controller = zx_object(r, NULL, NULL, 0);
  put(r, controller, "signal", signal);
  put(r, controller, "abort", zx_native_closure(r, controller_abort, &signal, 1));
  return controller;
}

static void init_signal_interface(ZxRuntime *r, ZxValue fields) {
  ZxValue type = field(r, fields, "AbortSignal"), proto = field(r, type, "prototype");
  put(r, type, "timeout", zx_native_closure(r, signal_timeout, &proto, 1));
  put(r, type, "any", zx_native_closure(r, signal_any, &proto, 1));
  put(r, type, "abort", zx_native_closure(r, abort_signal_abort, &proto, 1));
  put(r, proto, "throwIfAborted",
      receiver_function(r, signal_member, zx_void(), "throwIfAborted", 0));
  for (int i = 0; i < 2; i++) {
    ZxValue desc = zx_object(r, NULL, NULL, 0);
    ZxValue prop[] = {proto, zx_utf8(r, i ? "aborted" : "reason"), desc};
    put(r, desc, "get",
        receiver_function(r, signal_member, zx_boolean(i),
                          i ? "get aborted" : "get reason", 0));
    put(r, desc, "configurable", zx_boolean(1));
    put(r, desc, "enumerable", zx_boolean(1));
    zx_call(r, zx_builtin(r, ZX_BUILTIN_PROPERTY_DEFINE), prop, 3);
  }
  ZxValue controller = zx_native_closure(r, abort_controller, &proto, 1);
  give_prototype(r, controller, zx_utf8(r, "AbortController"));
  put(r, fields, "AbortController", controller);
}
