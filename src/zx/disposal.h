/* Each registration captures the method at registration time. A stack owns a
 * private list, so move can transfer the registrations without copying them. */
enum { STACK_USE, STACK_ADOPT, STACK_DEFER, STACK_MOVE, STACK_DISPOSE, STACK_DISPOSED };

enum { STACK_ENTRIES, STACK_CLOSED, STACK_ASYNC };

static ZxValue disposal_key(ZxRuntime *r, int async) {
  ZxValue name = zx_utf8(r, async ? "asyncDispose" : "dispose");
  return symbol_builtin(r, ZX_BUILTIN_WELL_KNOWN_SYMBOL, &name, 1);
}

static ZxValue run_cleanup(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  (void)args;
  (void)n;
  ZxValue *record = fn.heap->items;
  int kind = (int)record[2].number;
  ZxValue result =
      invoke_with_receiver(r, record[0], kind == STACK_USE ? record[1] : zx_void(),
                           record + 1, kind == STACK_ADOPT);
#ifndef ZX_NO_ASYNC
  if (zx_truth(record[3])) {
    return zx_await(r, result);
  }
#else
  (void)result;
#endif
  return zx_void();
}

static ZxValue drain_disposables(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                 size_t n) {
  (void)fn;
  (void)n;
  ZxValue live[] = {args[0], zx_void(), zx_void()};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  int failed = 0;
  while (live[0].heap->length) {
    size_t index = --live[0].heap->length;
    live[1] = live[0].heap->items[index];
    ZxValue result;
    if (!zx_protected_call(r, live[1], NULL, 0, &result)) {
      ZxValue errors[] = {result, live[2]};
      live[2] = failed ? error_new(r, ZX_BUILTIN_SUPPRESSED_ERROR, errors, 2) : result;
      failed = 1;
    }
  }
  r->roots = roots.parent;
  if (failed) {
    zx_throw(r, live[2]);
  }
  return zx_void();
}

static ZxValue disposal_stack(ZxRuntime *, int, ZxValue);

static ZxValue disposal_method(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t n) {
  ZxValue *state = fn.heap->items[0].heap->items;
  int kind = (int)fn.heap->items[1].number, async = zx_truth(state[STACK_ASYNC]);
  if (kind == STACK_DISPOSED) {
    return state[STACK_CLOSED];
  }
  if (kind != STACK_DISPOSE && zx_truth(state[STACK_CLOSED])) {
    ZxValue message = zx_utf8(r, "disposable stack is already disposed");
    zx_throw(r, error_new(r, ZX_BUILTIN_REFERENCE_ERROR, &message, 1));
  }
  ZxValue entries = state[STACK_ENTRIES];
  if (kind == STACK_MOVE || kind == STACK_DISPOSE) {
    state[STACK_CLOSED] = zx_boolean(1);
    state[STACK_ENTRIES] = zx_array(r, NULL, 0);
    if (kind == STACK_MOVE) {
      return disposal_stack(r, async, entries);
    }
    if (async) {
#ifndef ZX_NO_ASYNC
      return zx_async_call(r, zx_native_closure(r, drain_disposables, NULL, 0),
                           &entries, 1);
#else
      zx_error("async disposal requires the async runtime");
#endif
    }
    return drain_disposables(r, fn, &entries, 1);
  }
  ZxValue value = n ? args[0] : zx_void(), method = zx_void();
  int await = async;
  if (kind == STACK_USE) {
    if (value.type == ZX_VOID || value.type == ZX_NULL) {
      return value;
    }
    if (value.type != ZX_OBJECT && value.type != ZX_USERDATA &&
        value.type != ZX_FUNCTION && value.type != ZX_ARRAY) {
      property_error(r, "expected a disposable object");
    }
    if (async) {
      method = zx_get(r, value, disposal_key(r, 1));
    }
    if (method.type == ZX_VOID || method.type == ZX_NULL) {
      method = zx_get(r, value, disposal_key(r, 0));
      await = 0;
    }
  } else if (kind == STACK_ADOPT) {
    if (n >= 2) {
      method = args[1];
    }
  } else {
    method = value;
    value = zx_void();
  }
  if (method.type != ZX_FUNCTION) {
    property_error(r, "expected a disposal callback");
  }
  ZxValue record[] = {method, value, zx_number(kind), zx_boolean(await)};
  ZxValue cleanup = zx_native_closure(r, run_cleanup, record, 4);
  zx_set(r, entries, zx_number(entries.heap->length), cleanup);
  return value;
}

static ZxValue disposal_stack(ZxRuntime *r, int async, ZxValue entries) {
  ZxValue fields[] = {entries, zx_boolean(0), zx_boolean(async)};
  ZxValue state = zx_array(r, fields, 3), stack = zx_object(r, NULL, NULL, 0);
  object_info(r, stack)->prototype = intrinsic_prototype(
      r, zx_utf8(r, async ? "AsyncDisposableStack" : "DisposableStack"));
  const char *names[] = {
      "use", "adopt", "defer", "move", async ? "disposeAsync" : "dispose", "disposed"};
  for (int i = STACK_USE; i <= STACK_DISPOSED; i++) {
    ZxValue captured[] = {state, zx_number(i)};
    ZxValue method = zx_native_closure(r, disposal_method, captured, 2);
    ZxValue key = zx_utf8(r, names[i]);
    PropertyState attributes = {.flags = PROP_CONFIG | PROP_WRITE};
    if (i == STACK_DISPOSED) {
      attributes.flags = PROP_CONFIG | PROP_ACCESSOR;
      attributes.get = method;
    }
    put_field(r, stack, key, i == STACK_DISPOSED ? zx_void() : method);
    save_state(r, stack, key, attributes);
    if (i == STACK_DISPOSE) {
      key = disposal_key(r, async);
      put_field(r, stack, key, method);
      save_state(r, stack, key, attributes);
    }
  }
  return stack;
}
