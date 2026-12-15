/* Disposable stacks live on ordinary records whose traced side table holds
 * the private state. Prototype methods therefore brand the receiver instead
 * of capturing a per-instance closure, and move transfers the live entries
 * without copying registrations. */
enum { STACK_USE, STACK_ADOPT, STACK_DEFER, STACK_MOVE, STACK_DISPOSE, STACK_DISPOSED };

/* Iterators use positive kinds in the traced object slot. For a stack,
 * a null entries pointer means closed and the brand survives disposal. */
enum { STACK_KIND_SYNC = -1, STACK_KIND_ASYNC = -2 };

enum { CLEANUP_SYNC, CLEANUP_ASYNC, CLEANUP_ASYNC_FROM_SYNC };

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
  int mode = (int)record[3].number;
  if (mode != CLEANUP_SYNC) {
    /* A synchronous disposer on an async stack contributes an await,
     * but its return value is ignored. */
    if (mode == CLEANUP_ASYNC_FROM_SYNC) {
      result = zx_void();
    } else if (!zx_is_promise(result) && proxy_object(result)) {
      result = zx_promise_resolve(r, zx_promise_new(r), result);
    }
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
      live[1] = result;
      if (failed) {
        ZxValue errors[] = {live[1], live[2],
                            zx_utf8(r, "An error was suppressed during disposal")};
        live[2] = error_new(r, ZX_BUILTIN_SUPPRESSED_ERROR, errors, 3);
      } else {
        live[2] = result;
      }
      failed = 1;
    }
  }
  r->roots = roots.parent;
  if (failed) {
    zx_throw(r, live[2]);
  }
  return zx_void();
}

static ZxValue disposal_create(ZxRuntime *r, int async, ZxValue prototype,
                               ZxValue entries) {
  ZxValue live[] = {prototype, entries, zx_void()};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  if (!proxy_object(live[0])) {
    live[0] = intrinsic_prototype(
        r, zx_utf8(r, async ? "AsyncDisposableStack" : "DisposableStack"));
  }
  if (live[1].type == ZX_VOID) {
    live[1] = zx_array(r, NULL, 0);
  }
  live[2] = zx_object(r, NULL, NULL, 0);
  ObjectIndex *info = object_info(r, live[2]);
  info->prototype = live[0];
  info->iterator_kind = async ? STACK_KIND_ASYNC : STACK_KIND_SYNC;
  info->iterator_state = live[1].heap;
  r->roots = roots.parent;
  return live[2];
}

/* Direct calls without a call context still brand an undefined receiver. */
static ZxValue disposal_method(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t n) {
  return disposal_dispatch(r, fn, zx_void(), args, n);
}

static ZxValue disposal_dispatch(ZxRuntime *r, ZxValue fn, ZxValue receiver,
                                 const ZxValue *args, size_t n) {
  int kind = (int)fn.heap->items[0].number, async = zx_truth(fn.heap->items[1]);
  ObjectIndex *info = receiver.type == ZX_OBJECT ? receiver.heap->data : NULL;
  if (!info || info->iterator_kind != (async ? STACK_KIND_ASYNC : STACK_KIND_SYNC)) {
#ifndef ZX_NO_ASYNC
    if (async && kind == STACK_DISPOSE) {
      ZxValue message = zx_utf8(r, "expected an async disposable stack receiver");
      return zx_promise_reject(r, zx_promise_new(r),
                               error_new(r, ZX_BUILTIN_TYPE_ERROR, &message, 1));
    }
#endif
    property_error(r, "expected a disposable stack receiver");
  }
  if (kind == STACK_DISPOSED) {
    return zx_boolean(!info->iterator_state);
  }
  if (!info->iterator_state) {
    if (kind == STACK_DISPOSE) {
#ifndef ZX_NO_ASYNC
      if (async) {
        return zx_promise_resolve(r, zx_promise_new(r), zx_void());
      }
#endif
      return zx_void();
    }
    ZxValue message = zx_utf8(r, "disposable stack is already disposed");
    zx_throw(r, error_new(r, ZX_BUILTIN_REFERENCE_ERROR, &message, 1));
  }
  ZxValue entries = {ZX_ARRAY, .heap = info->iterator_state};
  if (kind == STACK_MOVE || kind == STACK_DISPOSE) {
    info->iterator_state = NULL;
    if (kind == STACK_MOVE) {
      return disposal_create(r, async, zx_void(), entries);
    }
    if (async) {
#ifndef ZX_NO_ASYNC
      ZxRoots roots = {r->roots, &entries, 1};
      r->roots = &roots;
      ZxValue promise = zx_async_start(
          r, zx_native_closure(r, drain_disposables, NULL, 0), &entries, 1);
      r->roots = roots.parent;
      return promise;
#else
      zx_error("async disposal requires the async runtime");
#endif
    }
    return drain_disposables(r, fn, &entries, 1);
  }
  /* Getting a disposal method can run user code, including move or dispose. */
  ZxRoots roots = {r->roots, &entries, 1};
  r->roots = &roots;
  ZxValue value = n ? args[0] : zx_void(), method = zx_void();
  int mode = async ? CLEANUP_ASYNC : CLEANUP_SYNC;
  if (kind == STACK_USE) {
    if (value.type == ZX_VOID || value.type == ZX_NULL) {
      r->roots = roots.parent;
      return value;
    }
    if (!proxy_object(value)) {
      property_error(r, "expected a disposable object");
    }
    if (async) {
      method = zx_get(r, value, disposal_key(r, 1));
    }
    if (method.type == ZX_VOID || method.type == ZX_NULL) {
      method = zx_get(r, value, disposal_key(r, 0));
      mode = async ? CLEANUP_ASYNC_FROM_SYNC : CLEANUP_SYNC;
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
  ZxValue record[] = {method, value, zx_number(kind), zx_number(mode)};
  ZxValue cleanup = zx_native_closure(r, run_cleanup, record, 4);
  put_array_index(r, entries, entries.heap->length, cleanup);
  r->roots = roots.parent;
  return value;
}

static ZxValue disposal_member(ZxRuntime *r, int async, int code, const char *name,
                               unsigned length) {
  ZxValue mode[] = {zx_number(code), zx_boolean(async)};
  ZxValue fn = zx_native_closure(r, disposal_method, mode, 2);
  ZxValue fields = function_fields(r, fn, 1);
  builtin_field(r, fields, "name", zx_utf8(r, name), PROP_CONFIG);
  builtin_field(r, fields, "length", zx_number(length), PROP_CONFIG);
  return fn;
}

static void disposal_prototype(ZxRuntime *r, int async, ZxValue proto) {
  const struct {
    const char *name;
    unsigned length;
    int code;
  } methods[] = {{"use", 1, STACK_USE},
                 {"adopt", 2, STACK_ADOPT},
                 {"defer", 1, STACK_DEFER},
                 {"move", 0, STACK_MOVE}};

  for (size_t i = 0; i < sizeof methods / sizeof *methods; i++) {
    builtin_field(
        r, proto, methods[i].name,
        disposal_member(r, async, methods[i].code, methods[i].name, methods[i].length),
        PROP_WRITE | PROP_CONFIG);
  }
  const char *label = async ? "disposeAsync" : "dispose";
  ZxValue dispose = disposal_member(r, async, STACK_DISPOSE, label, 0);
  builtin_field(r, proto, label, dispose, PROP_WRITE | PROP_CONFIG);
  ZxValue key = disposal_key(r, async);
  put_field(r, proto, key, dispose);
  save_state(r, proto, key, (PropertyState){.flags = PROP_WRITE | PROP_CONFIG});
  ZxValue disposed = disposal_member(r, async, STACK_DISPOSED, "get disposed", 0);
  key = zx_utf8(r, "disposed");
  put_field(r, proto, key, zx_void());
  save_state(r, proto, key,
             (PropertyState){.flags = PROP_ACCESSOR | PROP_CONFIG, .get = disposed});
  key = well_known_key(r, "toStringTag");
  put_field(r, proto, key,
            zx_utf8(r, async ? "AsyncDisposableStack" : "DisposableStack"));
  save_state(r, proto, key, (PropertyState){.flags = PROP_CONFIG});
}
