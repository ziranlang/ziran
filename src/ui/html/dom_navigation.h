/* Each navigation owns its callbacks and promises. Keep the current operation
 * in the Navigation object so a replacement can abort it, including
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
  NAV_REPLACE,
  NAV_HISTORY,
  NAV_STATE,
  NAV_INTERCEPTED,
  NAV_TRAVERSE,
  NAV_SLOTS
};

enum { NAV_DISPATCH, NAV_PREPARING, NAV_COMMITTED, NAV_FINISHED };

static void fail_navigation(ZxRuntime *r, ZxValue operation, ZxValue reason) {
  ZxValue *s = operation.heap->items;
  if (s[NAV_STAGE].number == NAV_FINISHED) {
    return;
  }
  s[NAV_STAGE] = zx_number(NAV_FINISHED);
  abort_with(r, field(r, s[NAV_EVENT], "signal"), reason);
  zx_promise_reject(r, field(r, s[NAV_RESULT], "committed"), reason);
  zx_promise_reject(r, field(r, s[NAV_RESULT], "finished"), reason);
}

static void abort_navigation(ZxRuntime *r, ZxValue operation) {
  fail_navigation(r, operation, dom_error(r, "AbortError", "Navigation was aborted"));
}

static ZxValue navigation_intercept(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                    size_t count) {
  ZxValue *s = fn.heap->items[0].heap->items;
  if (s[NAV_STAGE].number != NAV_DISPATCH ||
      zx_truth(field(r, s[NAV_EVENT], "defaultPrevented"))) {
    dom_exception(r, "InvalidStateError", "intercept during navigate dispatch");
  }
  s[NAV_INTERCEPTED] = zx_boolean(1);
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
  put(r, history_data(r, s[NAV_DESTINATION], HOST_DESTINATION_KEY), "url", url);
  return zx_void();
}

static ZxValue navigation_scroll(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                 size_t count) {
  (void)args;
  (void)count;
  ZxValue *s = fn.heap->items[0].heap->items;
  if (!zx_truth(s[NAV_INTERCEPTED]) || s[NAV_STAGE].number != NAV_COMMITTED ||
      s[NAV_MANUAL].type == ZX_NULL) {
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
  if (!callbacks.heap->length &&
      operation.heap->items[NAV_STAGE].number == NAV_PREPARING) {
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
    int replace = zx_truth(s[NAV_REPLACE]);
    ZxValue entries = doc->entries;
    ZxValue from = entries.heap->items[doc->index].heap->items[0];
    ZxValue removed = zx_array(r, NULL, 0);
    ZxValue live[] = {old, from, removed, operation};
    ZxRoots roots = {r->roots, live, 4};
    r->roots = &roots;
    int traverse = s[NAV_TRAVERSE].type == ZX_ARRAY;
    if (traverse) {
      ZxValue *record = s[NAV_TRAVERSE].heap->items;
      double index = field(r, record[2], "index").number;
      if (index < 0) {
        abort_navigation(r, operation);
        r->roots = roots.parent;
        return;
      }
      doc->index = (size_t)index;
      doc->address = url;
      s[NAV_ENTRY] = record[0];
      set_current_entry(r, doc, record[0]);
      put(r, doc->history, "state", clone_value(r, record[1]));
    } else {
      if (replace) {
        push(r, removed, from);
      } else {
        for (size_t i = doc->index + 1; i < entries.heap->length; i++) {
          push(r, removed, entries.heap->items[i].heap->items[0]);
        }
      }
      s[NAV_ENTRY] = history_entry(r, doc, url, s[NAV_STATE], replace);
      put(r, history_data(r, s[NAV_ENTRY], HOST_HISTORY_ENTRY_KEY), "state",
          field(r, history_data(r, s[NAV_DESTINATION], HOST_DESTINATION_KEY), "state"));
    }
    s[NAV_STAGE] = zx_number(NAV_COMMITTED);
    zx_promise_resolve(r, field(r, s[NAV_RESULT], "committed"), s[NAV_ENTRY]);
    entry_change(r, doc, from, traverse ? "traverse" : replace ? "replace" : "push");
    if (traverse) {
      ZxValue pop = new_event(r, "PopStateEvent", "popstate");
      set_part(r, pop, "state", field(r, doc->history, "state"));
      dispatch_event(r, doc->window, pop);
    }
    for (size_t i = 0; i < removed.heap->length; i++) {
      dispatch_event(r, removed.heap->items[i], new_event(r, "Event", "dispose"));
    }
    if (s[NAV_STAGE].number == NAV_COMMITTED && !zx_truth(s[NAV_HISTORY])) {
      hash_change(r, doc, old, url);
    }
    if (s[NAV_STAGE].number == NAV_COMMITTED) {
      navigation_handlers(r, operation, s[NAV_HANDLERS], zx_void());
    }
    r->roots = roots.parent;
  } else if (s[NAV_STAGE].number == NAV_COMMITTED) {
    if (!zx_truth(s[NAV_HISTORY]) && s[NAV_MANUAL].type != ZX_NULL &&
        !zx_truth(s[NAV_MANUAL])) {
      scroll_fragment(r, doc);
    }
    s[NAV_STAGE] = zx_number(NAV_FINISHED);
    zx_promise_resolve(r, field(r, s[NAV_RESULT], "finished"), s[NAV_ENTRY]);
    dispatch_event(r, doc->navigation, new_event(r, "Event", "navigatesuccess"));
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

static ZxValue navigation_result(ZxRuntime *r) {
  ZxValue result = zx_object(r, NULL, NULL, 0);
  put(r, result, "committed", navigation_promise(r));
  put(r, result, "finished", navigation_promise(r));
  return result;
}

static ZxValue navigation_error(ZxRuntime *r, const char *name, const char *message) {
  ZxValue result = navigation_result(r),
          error = make_exception(r, zx_utf8(r, message), zx_utf8(r, name));
  zx_promise_reject(r, field(r, result, "committed"), error);
  zx_promise_reject(r, field(r, result, "finished"), error);
  return result;
}

/* History state and Navigation API state have separate structured snapshots.
 * Both APIs dispatch a cancelable navigate before mutating the entry list. */
static ZxValue navigate_document(ZxRuntime *r, Node *doc, ZxValue url, int replace,
                                 int history, ZxValue state, ZxValue info,
                                 ZxValue traversal) {
  check_same_document(r, doc, url);
  ZxValue nav = history_data(r, doc->navigation, HOST_NAVIGATION_KEY);
  ZxValue active = field(r, nav, "active");
  if (active.type == ZX_ARRAY) {
    abort_navigation(r, active);
  }
  ZxValue data = own_fields(r);
  put(r, data, "url", url);
  put(r, data, "index", zx_number(-1));
  put(r, data, "id", zx_utf8(r, ""));
  put(r, data, "key", zx_utf8(r, ""));
  put(r, data, "sameDocument", zx_boolean(1));
  int traverse = traversal.type == ZX_ARRAY;
  if (traverse) {
    ZxValue entry = traversal.heap->items[2];
    put(r, data, "index", field(r, entry, "index"));
    put(r, data, "key", field(r, entry, "key"));
    put(r, data, "id", field(r, entry, "id"));
    put(r, data, "state", field(r, entry, "state"));
  } else if (!history) {
    put(r, data, "state", state);
  }
  ZxValue dest =
      history_object(r, doc, "NavigationDestination", HOST_DESTINATION_KEY, data);
  ZxValue event = new_event(r, "NavigateEvent", "navigate"),
          result = navigation_result(r);
  ZxValue state_slots[NAV_SLOTS] = {[NAV_DOCUMENT] = doc->self,
                                    [NAV_DESTINATION] = dest,
                                    [NAV_EVENT] = event,
                                    [NAV_RESULT] = result,
                                    [NAV_PRECOMMIT] = zx_array(r, NULL, 0),
                                    [NAV_HANDLERS] = zx_array(r, NULL, 0),
                                    [NAV_STAGE] = zx_number(NAV_DISPATCH),
                                    [NAV_MANUAL] = zx_boolean(0),
                                    [NAV_ENTRY] = zx_void(),
                                    [NAV_REPLACE] = zx_boolean(replace),
                                    [NAV_HISTORY] = zx_boolean(history),
                                    [NAV_STATE] = history ? state : zx_null()};
  state_slots[NAV_INTERCEPTED] = zx_boolean(0);
  state_slots[NAV_TRAVERSE] = traversal;
  ZxValue op = zx_array(r, state_slots, NAV_SLOTS);
  ZxRoots roots = {r->roots, &op, 1};
  r->roots = &roots;
  put(r, nav, "active", op);
  ZxValue fields = doc->window.heap->items[0].heap->items[1];
  set_part(r, event, "signal",
           abort_signal(r, class_prototype(r, fields, "AbortSignal")));
  set_part(r, event, "info", info);
  set_part(r, event, "navigationType",
           zx_utf8(r, traverse  ? "traverse"
                      : replace ? "replace"
                                : "push"));
  set_part(r, event, "hashChange",
           zx_boolean(!history && !zx_same_value(doc->address, url)));
  set_part(r, event, "destination", dest);
  set_part(r, event, "canIntercept", zx_boolean(1));
  set_part(r, event, "cancelable", zx_boolean(1));
  put(r, event, "intercept", zx_native_closure(r, navigation_intercept, &op, 1));
  put(r, event, "scroll", zx_native_closure(r, navigation_scroll, &op, 1));
  if (!dispatch_event(r, doc->navigation, event)) {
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
