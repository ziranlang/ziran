/* Each navigation owns its callbacks and promises. Keep the current operation
 * in the navigate function's captures so a replacement can abort it, including
 * while it is waiting for an asynchronous precommit or completion handler. */
enum {
  NAV_DOCUMENT,
  NAV_DESTINATION,
  NAV_EVENT,
  NAV_RESULT,
  NAV_PRECOMMIT,
  NAV_HANDLERS,
  NAV_STAGE,
  NAV_MANUAL,
  NAV_ENTRY,
  NAV_SLOTS
};

enum { NAV_DISPATCH, NAV_PREPARING, NAV_COMMITTED, NAV_FINISHED };

static void fail_navigation(ZxRuntime *r, ZxValue operation, ZxValue reason) {
  ZxValue *s = operation.heap->items;
  if (s[NAV_STAGE].number == NAV_FINISHED) {
    return;
  }
  s[NAV_STAGE] = zx_number(NAV_FINISHED);
  zx_promise_reject(r, field(r, s[NAV_RESULT], "committed"), reason);
  zx_promise_reject(r, field(r, s[NAV_RESULT], "finished"), reason);
}

static void abort_navigation(ZxRuntime *r, ZxValue operation) {
  ZxValue reason = zx_object(r, NULL, NULL, 0);
  put(r, reason, "name", zx_utf8(r, "AbortError"));
  fail_navigation(r, operation, reason);
}

static ZxValue navigation_intercept(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                    size_t count) {
  ZxValue *s = fn.heap->items[0].heap->items;
  if (s[NAV_STAGE].number != NAV_DISPATCH ||
      zx_truth(field(r, s[NAV_EVENT], "defaultPrevented"))) {
    dom_exception(r, "InvalidStateError", "intercept during navigate dispatch");
  }
  if (!count || args[0].type == ZX_VOID || args[0].type == ZX_NULL) {
    return zx_void();
  }
  const char *names[] = {"precommitHandler", "handler"};
  for (int i = 0; i < 2; i++) {
    ZxValue handler = field(r, args[0], names[i]);
    if (handler.type != ZX_VOID) {
      if (handler.type != ZX_FUNCTION) {
        dom_exception(r, "TypeError", "expected a navigation handler");
      }
      push(r, s[i ? NAV_HANDLERS : NAV_PRECOMMIT], handler);
    }
  }
  ZxValue scroll = field(r, args[0], "scroll");
  if (scroll.type == ZX_STRING) {
    s[NAV_MANUAL] = zx_boolean(zx_same_value(scroll, zx_utf8(r, "manual")));
  }
  return zx_void();
}

static ZxValue navigation_redirect(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                   size_t count) {
  ZxValue *s = fn.heap->items[0].heap->items;
  if (s[NAV_STAGE].number != NAV_PREPARING) {
    dom_exception(r, "InvalidStateError", "redirect before committing navigation");
  }
  if (!count) {
    dom_exception(r, "TypeError", "missing redirect URL");
  }
  Node *doc = unwrap(s[NAV_DOCUMENT]);
  ZxValue url = resolve_url(r, args[0], doc->address);
  check_same_document(r, doc, url);
  put(r, s[NAV_DESTINATION], "url", url);
  return zx_void();
}

static ZxValue navigation_scroll(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                 size_t count) {
  (void)args;
  (void)count;
  ZxValue *s = fn.heap->items[0].heap->items;
  if (s[NAV_STAGE].number != NAV_COMMITTED || s[NAV_MANUAL].type == ZX_NULL) {
    dom_exception(r, "InvalidStateError", "navigation is not ready to scroll");
  }
  scroll_fragment(r, unwrap(s[NAV_DOCUMENT]));
  s[NAV_MANUAL] = zx_null();
  return zx_void();
}

static void advance_navigation(ZxRuntime *, ZxValue);

/* The state is [operation, results still awaited]. A replaced or failed
 * navigation is finished already, so late results change nothing. */
static ZxValue navigation_done(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  (void)fn;
  (void)count;
  ZxValue *state = args[0].heap->items;
  if (!--state[1].number) {
    advance_navigation(r, state[0]);
  }
  return zx_void();
}

static ZxValue navigation_failed(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                 size_t count) {
  (void)fn;
  (void)count;
  fail_navigation(r, args[0].heap->items[0], args[1]);
  return zx_void();
}

static void navigation_handlers(ZxRuntime *r, ZxValue operation, ZxValue callbacks,
                                ZxValue argument) {
  if (!callbacks.heap->length) {
    advance_navigation(r, operation);
    return;
  }
  ZxValue live[] = {operation, argument,  zx_array(r, NULL, 0),
                    zx_void(), zx_void(), zx_void()};
  ZxRoots roots = {r->roots, live, 6};
  r->roots = &roots;
  for (size_t i = 0; i < callbacks.heap->length; i++) {
    ZxValue value;
    if (!zx_protected_call(r, callbacks.heap->items[i], &argument,
                           argument.type != ZX_VOID, &value)) {
      fail_navigation(r, operation, value);
      r->roots = roots.parent;
      return;
    }
    push(r, live[2], value);
  }
  live[3] = zx_native_closure(r, navigation_done, NULL, 0);
  live[4] = zx_native_closure(r, navigation_failed, NULL, 0);
  ZxValue state[] = {operation, zx_number(1)};
  live[5] = zx_array(r, state, 2);
  for (size_t i = 0; i < live[2].heap->length; i++) {
    if (zx_is_promise(live[2].heap->items[i])) {
      live[5].heap->items[1].number++;
      zx_awaitable_react(r, live[2].heap->items[i], live[3], live[4], live[5]);
    }
  }
  /* The navigation goes on in a turn of its own, also without any promise. */
  zx_async_call(r, live[3], &live[5], 1);
  r->roots = roots.parent;
}

static void advance_navigation(ZxRuntime *r, ZxValue operation) {
  ZxValue *s = operation.heap->items;
  Node *doc = unwrap(s[NAV_DOCUMENT]);
  if (s[NAV_STAGE].number == NAV_PREPARING) {
    ZxValue url = field(r, s[NAV_DESTINATION], "url"), old = doc->address;
    ZxValue change = zx_object(r, NULL, NULL, 0);
    put(r, change, "from", field(r, doc->navigation, "currentEntry"));
    ZxRoots roots = {r->roots, &old, 1};
    r->roots = &roots;
    s[NAV_ENTRY] = history_entry(r, doc, url, zx_null(), 0);
    s[NAV_STAGE] = zx_number(NAV_COMMITTED);
    zx_promise_resolve(r, field(r, s[NAV_RESULT], "committed"), s[NAV_ENTRY]);
    notify_handler(r, doc->navigation, "oncurrententrychange", change);
    if (s[NAV_STAGE].number == NAV_COMMITTED) {
      hash_change(r, doc, old, url);
    }
    if (s[NAV_STAGE].number == NAV_COMMITTED) {
      navigation_handlers(r, operation, s[NAV_HANDLERS], zx_void());
    }
    r->roots = roots.parent;
  } else if (s[NAV_STAGE].number == NAV_COMMITTED) {
    if (s[NAV_MANUAL].type != ZX_NULL && !zx_truth(s[NAV_MANUAL])) {
      scroll_fragment(r, doc);
    }
    s[NAV_STAGE] = zx_number(NAV_FINISHED);
    zx_promise_resolve(r, field(r, s[NAV_RESULT], "finished"), s[NAV_ENTRY]);
  }
}

static void navigation_settled(void *host, ZxValue value, int ok) {
  (void)host;
  (void)value;
  (void)ok;
}

/* A promise of a navigation, which counts as handled: a program that ignores a
 * cancelled navigation has no lost error. */
static ZxValue navigation_promise(ZxRuntime *r) {
  ZxValue promise = zx_promise_new(r);
  zx_promise_then(r, promise, navigation_settled, NULL);
  return promise;
}

static ZxValue navigate_document(ZxRuntime *r, Node *doc, ZxValue active,
                                 ZxValue target) {
  ZxValue url = resolve_url(r, target, doc->address);
  check_same_document(r, doc, url);
  if (active.heap->items[0].type == ZX_ARRAY) {
    abort_navigation(r, active.heap->items[0]);
  }
  ZxValue event = zx_object(r, NULL, NULL, 0), dest = zx_object(r, NULL, NULL, 0),
          result = zx_object(r, NULL, NULL, 0);
  put(r, result, "committed", navigation_promise(r));
  put(r, result, "finished", navigation_promise(r));
  ZxValue state[NAV_SLOTS] = {doc->self,
                              dest,
                              event,
                              result,
                              zx_array(r, NULL, 0),
                              zx_array(r, NULL, 0),
                              zx_number(NAV_DISPATCH),
                              zx_boolean(0),
                              zx_void()};
  ZxValue op = active.heap->items[0] = zx_array(r, state, NAV_SLOTS);
  ZxRoots roots = {r->roots, &op, 1};
  r->roots = &roots;
  put(r, dest, "url", url);
  put(r, dest, "sameDocument", zx_boolean(1));
  put(r, event, "hashChange",
      zx_boolean(!zx_same_value(doc->address, url)));
  put(r, event, "destination", dest);
  put(r, event, "canIntercept", zx_boolean(1));
  put(r, event, "cancelable", zx_boolean(1));
  put(r, event, "preventDefault", zx_native_closure(r, cancel_event, &event, 1));
  put(r, event, "intercept", zx_native_closure(r, navigation_intercept, &op, 1));
  put(r, event, "scroll", zx_native_closure(r, navigation_scroll, &op, 1));
  notify_handler(r, doc->navigation, "onnavigate", event);
  if (zx_truth(field(r, event, "defaultPrevented"))) {
    abort_navigation(r, op);
  } else if (op.heap->items[NAV_STAGE].number == NAV_DISPATCH) {
    op.heap->items[NAV_STAGE] = zx_number(NAV_PREPARING);
    ZxValue controller = zx_object(r, NULL, NULL, 0);
    put(r, controller, "redirect", zx_native_closure(r, navigation_redirect, &op, 1));
    navigation_handlers(r, op, op.heap->items[NAV_PRECOMMIT], controller);
  }
  r->roots = roots.parent;
  return result;
}
