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
  NAV_RELOAD,
  NAV_TRANSITION,
  NAV_FOCUS,
  NAV_KEEP_FOCUS,
  NAV_SLOTS
};

enum { NAV_DISPATCH, NAV_PREPARING, NAV_COMMITTED, NAV_FINISHED };

/* The transition's promises resolve to void. The corresponding result promises
 * resolve to the committed entry. Never expose either promise pair as the other. */
static void end_transition(ZxRuntime *r, ZxValue operation, int success,
                           ZxValue reason) {
  ZxValue *s = operation.heap->items;
  Node *doc = unwrap(s[NAV_DOCUMENT]);
  ZxValue nav = history_data(r, doc->navigation, HOST_NAVIGATION_KEY);
  if (zx_same_value(field(r, nav, "active"), operation)) {
    put(r, nav, "transition", zx_null());
    put(r, nav, "active", zx_void());
  }
  if (s[NAV_TRANSITION].type == ZX_OBJECT) {
    ZxValue data = s[NAV_TRANSITION];
    if (success) {
      zx_promise_resolve(r, field(r, data, "finished"), zx_void());
    } else {
      zx_promise_reject(r, field(r, data, "committed"), reason);
      zx_promise_reject(r, field(r, data, "finished"), reason);
    }
  }
}

static ZxValue navigation_message(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                  size_t count) {
  (void)fn;
  (void)count;
  return zx_join_strings(r, zx_utf8(r, "Uncaught "), zx_text(r, args[0]));
}

static void fail_navigation(ZxRuntime *r, ZxValue operation, ZxValue reason) {
  ZxValue *s = operation.heap->items;
  if (s[NAV_STAGE].number == NAV_FINISHED) {
    return;
  }
  s[NAV_STAGE] = zx_number(NAV_FINISHED);
  end_transition(r, operation, 0, reason);
  abort_with(r, field(r, s[NAV_EVENT], "signal"), reason);
  zx_promise_reject(r, field(r, s[NAV_RESULT], "committed"), reason);
  zx_promise_reject(r, field(r, s[NAV_RESULT], "finished"), reason);
  Node *doc = unwrap(s[NAV_DOCUMENT]);
  ZxValue error = new_event(r, "ErrorEvent", "navigateerror");
  ZxValue held[] = {error, reason, operation};
  ZxRoots keep = {r->roots, held, 3};
  r->roots = &keep;
  set_part(r, error, "cancelable", zx_boolean(1));
  set_part(r, error, "error", reason);
  ZxValue text;
  if (zx_protected_call(r, zx_native_closure(r, navigation_message, NULL, 0), &reason,
                        1, &text)) {
    set_part(r, error, "message", text);
  }
  dispatch_event(r, doc->navigation, error);
  r->roots = keep.parent;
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
  ZxValue options = count ? args[0] : zx_void();
  if (options.type == ZX_VOID || options.type == ZX_NULL) {
    options = own_fields(r);
  } else if (!webidl_object(options)) {
    dom_exception(r, "TypeError", "expected navigation options");
  }
  /* Convert the dictionary before changing the event. A failed conversion must
   * not leave any handlers registered. */
  const char *names[] = {"focusReset", "handler", "precommitHandler", "scroll"};
  ZxValue values[4] = {zx_void(), zx_void(), zx_void(), zx_void()};
  ZxRoots roots = {r->roots, values, 4};
  r->roots = &roots;
  for (int i = 0; i < 4; i++) {
    ZxValue value = field(r, options, names[i]);
    if (value.type == ZX_VOID) {
      continue;
    }
    if (i == 0 || i == 3) {
      value = zx_text(r, value);
      if (!zx_same_value(value, zx_utf8(r, "manual")) &&
          !zx_same_value(value, zx_utf8(r, "after-transition"))) {
        dom_exception(r, "TypeError", "invalid navigation behavior");
      }
      values[i] = zx_boolean(zx_same_value(value, zx_utf8(r, "manual")));
    } else {
      if (value.type != ZX_FUNCTION) {
        dom_exception(r, "TypeError", "expected a navigation handler");
      }
      values[i] = value;
    }
  }
  s[NAV_INTERCEPTED] = zx_boolean(1);
  if (values[0].type != ZX_VOID) {
    s[NAV_KEEP_FOCUS] = values[0];
  }
  if (values[1].type != ZX_VOID) {
    push(r, s[NAV_HANDLERS], values[1]);
  }
  if (values[2].type != ZX_VOID) {
    push(r, s[NAV_PRECOMMIT], values[2]);
  }
  if (values[3].type != ZX_VOID) {
    s[NAV_MANUAL] = values[3];
  }
  r->roots = roots.parent;
  return zx_void();
}

static ZxValue precommit_method(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)fn;
  (void)count;
  ZxValue *call = args[1].heap->items;
  size_t argc = args[1].heap->length - 1;
  ZxValue *s = webidl_state(r, call[0], HOST_PRECOMMIT_KEY).heap->items;
  if (s[NAV_STAGE].number != NAV_PREPARING) {
    dom_exception(r, "InvalidStateError", "navigation is no longer preparing");
  }
  if (!argc) {
    dom_exception(r, "TypeError", "missing precommit argument");
  }
  if (zx_truth(args[0])) {
    if (call[1].type != ZX_FUNCTION) {
      dom_exception(r, "TypeError", "expected navigation handler");
    }
    push(r, s[NAV_HANDLERS], call[1]);
    return zx_void();
  }
  if (s[NAV_TRAVERSE].type == ZX_ARRAY || zx_truth(s[NAV_RELOAD])) {
    dom_exception(r, "InvalidStateError", "cannot redirect a traversal or reload");
  }
  Node *doc = unwrap(s[NAV_DOCUMENT]);
  ZxValue url = resolve_url(r, call[1], doc->address);
  check_same_document(r, doc, url);
  ZxValue data = history_data(r, s[NAV_DESTINATION], HOST_DESTINATION_KEY);
  if (argc > 1 && webidl_object(call[2])) {
    ZxValue history = field(r, call[2], "history"), info = field(r, call[2], "info"),
            state = field(r, call[2], "state");
    if (state.type != ZX_VOID) {
      put(r, data, "state", clone_value(r, state));
    }
    if (info.type != ZX_VOID) {
      set_part(r, s[NAV_EVENT], "info", info);
    }
    if (history.type != ZX_VOID && !zx_same_value(history, zx_utf8(r, "auto"))) {
      int replace = zx_same_value(history, zx_utf8(r, "replace"));
      if (!replace && !zx_same_value(history, zx_utf8(r, "push"))) {
        dom_exception(r, "TypeError", "invalid history behavior");
      }
      s[NAV_REPLACE] = zx_boolean(replace);
      set_part(r, s[NAV_EVENT], "navigationType", history);
    }
  }
  put(r, data, "url", url);
  return zx_void();
}

static void precommit_interface(ZxRuntime *r, ZxValue fields) {
  ZxValue proto = webidl_interface(r, fields, "NavigationPrecommitController");
  put(r, proto, "addHandler",
      receiver_function(r, precommit_method, zx_boolean(1), "addHandler", 1));
  put(r, proto, "redirect",
      receiver_function(r, precommit_method, zx_boolean(0), "redirect", 1));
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
    int reload = zx_truth(s[NAV_RELOAD]);
    if (reload) {
      s[NAV_ENTRY] = from;
      put(r, history_data(r, from, HOST_HISTORY_ENTRY_KEY), "state",
          field(r, history_data(r, s[NAV_DESTINATION], HOST_DESTINATION_KEY), "state"));
    } else if (traverse) {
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
    if (s[NAV_TRANSITION].type == ZX_OBJECT) {
      zx_promise_resolve(r, field(r, s[NAV_TRANSITION], "committed"), zx_void());
    }
    entry_change(r, doc, from,
                 reload     ? "reload"
                 : traverse ? "traverse"
                 : replace  ? "replace"
                            : "push");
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
    if (zx_truth(s[NAV_INTERCEPTED]) && !zx_truth(s[NAV_KEEP_FOCUS]) &&
        doc->focus.type == ZX_USERDATA && zx_same_value(doc->focus, s[NAV_FOCUS])) {
      focus_node(r, unwrap(doc->focus), 0);
      if (s[NAV_STAGE].number != NAV_COMMITTED) {
        return;
      }
    }
    s[NAV_STAGE] = zx_number(NAV_FINISHED);
    end_transition(r, operation, 1, zx_void());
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
                                 ZxValue traversal, int reload) {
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
  put(r, data, "sameDocument", zx_boolean(!reload));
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
  state_slots[NAV_TRANSITION] = zx_void();
  state_slots[NAV_FOCUS] = doc->focus;
  state_slots[NAV_KEEP_FOCUS] = zx_boolean(0);
  state_slots[NAV_INTERCEPTED] = zx_boolean(0);
  state_slots[NAV_TRAVERSE] = traversal;
  state_slots[NAV_RELOAD] = zx_boolean(reload);
  ZxValue op = zx_array(r, state_slots, NAV_SLOTS);
  ZxRoots roots = {r->roots, &op, 1};
  r->roots = &roots;
  put(r, nav, "active", op);
  ZxValue fields = doc->window.heap->items[0].heap->items[1];
  set_part(r, event, "signal",
           abort_signal(r, class_prototype(r, fields, "AbortSignal")));
  set_part(r, event, "info", info);
  set_part(r, event, "navigationType",
           zx_utf8(r, reload     ? "reload"
                      : traverse ? "traverse"
                      : replace  ? "replace"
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
    if (reload && !zx_truth(op.heap->items[NAV_INTERCEPTED])) {
      fail_navigation(r, op,
                      dom_error(r, "NotSupportedError",
                                "document reload requires a browsing host"));
      r->roots = roots.parent;
      return result;
    }
    op.heap->items[NAV_STAGE] = zx_number(NAV_PREPARING);
    if (zx_truth(op.heap->items[NAV_INTERCEPTED])) {
      ZxValue transition = navigation_result(r);
      put(r, transition, "from", field(r, nav, "currentEntry"));
      put(r, transition, "to", dest);
      put(r, transition, "navigationType", field(r, event, "navigationType"));
      op.heap->items[NAV_TRANSITION] = transition;
      put(r, nav, "transition",
          history_object(r, doc, "NavigationTransition", HOST_NAV_TRANSITION_KEY,
                         transition));
    }
    ZxValue controller = zx_void();
    if (op.heap->items[NAV_PRECOMMIT].heap->length) {
      controller = webidl_instance(
          r, HOST_PRECOMMIT_KEY, "NavigationPrecommitController", op,
          class_prototype(r, class_fields(r), "NavigationPrecommitController"));
    }
    navigation_handlers(r, op, op.heap->items[NAV_PRECOMMIT], controller);
  }
  r->roots = roots.parent;
  return result;
}
