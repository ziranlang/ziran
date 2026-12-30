/* Preserve cycles and shared references in structured data. Host objects
 * require explicit serialization support and cannot be copied by reference. */
static ZxValue clone_item(ZxRuntime *r, ZxValue source, ZxValue seen, unsigned depth,
                          int copy_strings) {
  if (copy_strings && source.type == ZX_STRING) {
    return zx_string(r, source.heap->text, source.heap->length);
  }
  if (source.type == ZX_STRING || source.type == ZX_NUMBER ||
      source.type == ZX_BOOLEAN || source.type == ZX_NULL || source.type == ZX_VOID) {
    return source;
  }
  for (size_t i = 0; i < seen.heap->length; i += 2) {
    if (seen.heap->items[i].heap == source.heap) {
      return seen.heap->items[i + 1];
    }
  }
  if (depth > 512) {
    zx_error("structured data too deeply nested");
  }
  int kind = zx_collection_kind(source);
  if (kind == ZX_BUILTIN_MAP || kind == ZX_BUILTIN_SET) {
    ZxValue copy = zx_collection_new(r, kind);
    push(r, seen, source);
    push(r, seen, copy);
    size_t cursor = 0;
    ZxValue key, value;
    while (zx_collection_next(source, &cursor, &key, &value)) {
      ZxValue cloned_key = clone_item(r, key, seen, depth + 1, copy_strings);
      ZxValue cloned_value = kind == ZX_BUILTIN_SET
                                 ? cloned_key
                                 : clone_item(r, value, seen, depth + 1, copy_strings);
      zx_collection_insert(copy, cloned_key, cloned_value);
    }
    return copy;
  }
  if (source.type == ZX_USERDATA) {
    ZxValue storage = zx_view_storage(source);
    ZxValue copy =
        storage.type == ZX_VOID
            ? zx_buffer_copy(r, source)
            : zx_copy_view(r, source,
                           clone_item(r, storage, seen, depth + 1, copy_strings));
    if (copy.type == ZX_VOID) {
      dom_exception(r, "DataCloneError", "unsupported or detached host object");
    }
    push(r, seen, source);
    push(r, seen, copy);
    return copy;
  }
  if (source.type != ZX_ARRAY && source.type != ZX_OBJECT) {
    dom_exception(r, "DataCloneError", "value is not serializable");
  }
  ZxValue copy =
      source.type == ZX_ARRAY ? zx_array(r, NULL, 0) : zx_object(r, NULL, NULL, 0);
  push(r, seen, source);
  push(r, seen, copy);
  if (!zx_copy_state(r, source, copy)) {
    dom_exception(r, "DataCloneError", "value is not serializable");
  }
  for (size_t i = 0; i < source.heap->length; i++) {
    ZxValue key = source.type == ZX_ARRAY ? zx_number((double)i) : source.heap->keys[i];
    if (copy_strings && key.type == ZX_STRING) {
      key = zx_string(r, key.heap->text, key.heap->length);
    }
    zx_set(r, copy, key,
           clone_item(r, source.heap->items[i], seen, depth + 1, copy_strings));
  }
  return copy;
}

static ZxValue clone_value(ZxRuntime *r, ZxValue source) {
  return clone_item(r, source, zx_array(r, NULL, 0), 0, 0);
}

static void validate_transfers(ZxRuntime *r, ZxValue list) {
  if (list.type == ZX_VOID) {
    return;
  }
  if (list.type != ZX_ARRAY) {
    dom_exception(r, "TypeError", "transfer list must be an array");
  }
  for (size_t i = 0; i < list.heap->length; i++) {
    ZxValue item = list.heap->items[i];
    if (!zx_buffer_transferable(item)) {
      dom_exception(r, "DataCloneError", "expected a transferable ArrayBuffer");
    }
    for (size_t j = 0; j < i; j++) {
      if (list.heap->items[j].heap == item.heap) {
        dom_exception(r, "DataCloneError", "duplicate transfer");
      }
    }
  }
}

static void detach_transfers(ZxValue list) {
  if (list.type == ZX_VOID) {
    return;
  }
  for (size_t i = 0; i < list.heap->length; i++) {
    zx_buffer_detach(list.heap->items[i]);
  }
}

static ZxValue structured_clone(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)fn;
  if (!count) {
    dom_exception(r, "TypeError", "structuredClone requires a value");
  }
  ZxValue list = count > 1 && args[1].type == ZX_OBJECT ? field(r, args[1], "transfer")
                                                        : zx_void();
  validate_transfers(r, list);
  /* Serialize the whole graph successfully before detaching any input. */
  ZxValue copy = clone_value(r, args[0]);
  detach_transfers(list);
  return copy;
}

static void random_id(char id[37]);
static ZxValue abort_signal(ZxRuntime *, ZxValue);
static void abort_with(ZxRuntime *, ZxValue, ZxValue);

/* Event targets already use their private slot for listeners. Keep the history
 * record on that registry, separate from arbitrary event type strings. */
static ZxValue history_data(ZxRuntime *r, ZxValue object, int key) {
  if (key == HOST_HISTORY_ENTRY_KEY || key == HOST_NAVIGATION_KEY) {
    object = hidden_state(r, object);
  }
  return webidl_state(r, object, key);
}

static ZxValue history_object(ZxRuntime *r, Node *doc, const char *name, int key,
                              ZxValue data) {
  ZxValue fields = doc->window.heap->items[0].heap->items[1];
  ZxValue proto = class_prototype(r, fields, name);
  if (key == HOST_HISTORY_ENTRY_KEY || key == HOST_NAVIGATION_KEY) {
    return webidl_target(r, key, name, data, proto);
  }
  return webidl_instance(r, key, name, data, proto);
}

static ZxValue history_member(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  (void)fn;
  (void)count;
  ZxValue *info = args[0].heap->items;
  ZxValue data = history_data(r, args[1].heap->items[0], (int)info[0].number);
  return info[1].type == ZX_VOID ? clone_value(r, field(r, data, "state"))
                                 : zx_get(r, data, info[1]);
}

static void history_interface(ZxRuntime *r, ZxValue fields, const char *name, int key,
                              const char *members) {
  ZxValue proto = webidl_interface(r, fields, name);
  while (*members) {
    char member[32];
    size_t n = strcspn(members, " ");
    snprintf(member, sizeof member, "%.*s", (int)n, members);
    int method = !strcmp(member, "getState");
    ZxValue info[] = {zx_number(key), method ? zx_void() : zx_utf8(r, member)};
    ZxValue context = zx_array(r, info, 2);
    if (method) {
      put(r, proto, member, receiver_function(r, history_member, context, member, 0));
    } else {
      webidl_accessor(r, proto, member, history_member, context);
    }
    members += n + (members[n] == ' ');
  }
}

static int navigation_enabled(Node *doc) {
  return !doc->initial_blank && !doc->opaque_origin && !doc->closed &&
         doc->window.type == ZX_USERDATA;
}

static void set_current_entry(ZxRuntime *r, Node *doc, ZxValue entry) {
  ZxValue data = history_data(r, doc->navigation, HOST_NAVIGATION_KEY);
  int enabled = navigation_enabled(doc);
  put(r, data, "currentEntry", enabled ? entry : zx_null());
  put(r, data, "canGoBack", zx_boolean(enabled && doc->index > 0));
  put(r, data, "canGoForward",
      zx_boolean(enabled && doc->index + 1 < doc->entries.heap->length));
}

static ZxValue history_id(ZxRuntime *r) {
  char id[37];
  random_id(id);
  return zx_utf8(r, id);
}

static ZxValue history_entry(ZxRuntime *r, Node *doc, ZxValue url, ZxValue state,
                             int replace) {
  ZxValue entries = doc->entries;
  ZxValue key = zx_void();
  if (entries.heap->length) {
    if (!replace && !doc->initial_blank) {
      doc->index++;
    } else {
      key = field(r, entries.heap->items[doc->index].heap->items[0], "key");
    }
    size_t end = replace || doc->initial_blank ? doc->index + 1 : entries.heap->length;
    for (size_t i = doc->index; i < end; i++) {
      put(r, entries.heap->items[i].heap->items[2], "index", zx_number(-1));
    }
    if (!replace && !doc->initial_blank) {
      entries.heap->length = doc->index;
    }
  }
  ZxValue data = own_fields(r);
  put(r, data, "key", key.type == ZX_VOID ? history_id(r) : key);
  put(r, data, "id", history_id(r));
  put(r, data, "url", url);
  put(r, data, "index", zx_number((double)doc->index));
  put(r, data, "sameDocument", zx_boolean(1));
  ZxValue entry =
      history_object(r, doc, "NavigationHistoryEntry", HOST_HISTORY_ENTRY_KEY, data);
  put(r, entry, "ondispose", zx_null());
  ZxValue record[] = {entry, state, data};
  zx_set(r, entries, zx_number((double)doc->index), zx_array(r, record, 3));
  doc->address = url;
  size_t others =
      doc->session.type == ZX_ARRAY ? doc->session.heap->items[0].heap->length - 1 : 0;
  put(r, doc->history, "length", zx_number((double)(entries.heap->length + others)));
  put(r, doc->history, "state", clone_value(r, state));
  set_current_entry(r, doc, entry);
  return entry;
}

static void entry_change(ZxRuntime *r, Node *doc, ZxValue from, const char *kind) {
  if (!navigation_enabled(doc)) {
    return;
  }
  ZxValue event =
      new_event(r, "NavigationCurrentEntryChangeEvent", "currententrychange");
  set_part(r, event, "from", from);
  set_part(r, event, "navigationType", kind ? zx_utf8(r, kind) : zx_null());
  dispatch_event(r, doc->navigation, event);
}

static void check_same_document(ZxRuntime *r, Node *doc, ZxValue url) {
  char *old = zx_to_utf8(r, doc->address), *next = zx_to_utf8(r, url);
  old[strcspn(old, "#")] = 0;
  next[strcspn(next, "#")] = 0;
  int same = !strcmp(old, next);
  free(old);
  free(next);
  if (!same) {
    dom_exception(r, "SecurityError", "cannot navigate outside the current document");
  }
}

static void hash_change(ZxRuntime *r, Node *doc, ZxValue old, ZxValue url) {
  if (zx_same_value(old, url)) {
    return;
  }
  ZxValue event = new_event(r, "HashChangeEvent", "hashchange");
  set_part(r, event, "oldURL", old);
  set_part(r, event, "newURL", url);
  dispatch_event(r, doc->window, event);
}

static void navigate_fragment(ZxRuntime *r, Node *doc, ZxValue url, int replace) {
  check_same_document(r, doc, url);
  ZxValue old = doc->address;
  if (zx_same_value(old, url)) {
    return;
  }
  history_entry(r, doc, url, zx_null(), replace);
  scroll_fragment(r, doc);
  hash_change(r, doc, old, url);
}

#include "dom_navigation.h"

static int session_traverse(ZxRuntime *, Node *, double);

static ZxValue history_action(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  Node *doc = unwrap(fn.heap->items[0]);
  char op[64];
  member_name(fn.heap->items[1], op);
  ZxValue entries = doc->entries, old = doc->address;
  int navigation = zx_truth(fn.heap->items[2]);
  if (!navigation && (doc->closed || doc->window.type != ZX_USERDATA)) {
    dom_exception(r, "SecurityError", "inactive history document");
  }
  if (!strcmp(op, "entries")) {
    ZxValue result = zx_array(r, NULL, 0);
    for (size_t i = 0; navigation_enabled(doc) && i < entries.heap->length; i++) {
      push(r, result, entries.heap->items[i].heap->items[0]);
    }
    return result;
  }
  if (!strcmp(op, "updateCurrentEntry")) {
    if (!count) {
      dom_exception(r, "TypeError", "missing state");
    }
    ZxValue state = field(r, args[0], "state");
    if (!navigation_enabled(doc)) {
      dom_exception(r, "InvalidStateError", "no active navigation entry");
    }
    ZxValue record = entries.heap->items[doc->index];
    put(r, record.heap->items[2], "state", clone_value(r, state));
    entry_change(r, doc, record.heap->items[0], NULL);
    return zx_void();
  }
  if (!strcmp(op, "navigate")) {
    if (!count) {
      dom_exception(r, "TypeError", "missing navigation URL");
    }
    ZxValue options = count > 1 && webidl_object(args[1]) ? args[1] : own_fields(r);
    ZxValue mode = field(r, options, "history"), info = field(r, options, "info"),
            state = field(r, options, "state");
    ZxValue url = try_url(r, args[0], old);
    if (url.type == ZX_NULL) {
      return navigation_error(r, "SyntaxError", "invalid navigation URL");
    }
    if (doc->closed || doc->window.type != ZX_USERDATA) {
      return navigation_error(r, "InvalidStateError", "inactive document");
    }
    return navigate_document(r, doc, url, zx_same_value(mode, zx_utf8(r, "replace")), 0,
                             clone_value(r, state), info, zx_void(), 0);
  }
  if (token_in("pushState replaceState", op)) {
    if (count < 2) {
      zx_error("history state and title required");
    }
    ZxValue url = count > 2 && args[2].type != ZX_NULL && args[2].type != ZX_VOID
                      ? resolve_url(r, args[2], old)
                      : old;
    ZxValue state = clone_value(r, args[0]);
    int replace = !strcmp(op, "replaceState");
    if (navigation_enabled(doc)) {
      navigate_document(r, doc, url, replace, 1, state, zx_void(), zx_void(), 0);
    } else {
      check_same_document(r, doc, url);
      history_entry(r, doc, url, state, replace);
    }
    return zx_void();
  }
  int keyed = !strcmp(op, "traverseTo");
  if (keyed && !count) {
    dom_exception(r, "TypeError", "missing entry key");
  }
  ZxValue info = zx_void();
  if (navigation) {
    ZxValue options = count > (size_t)keyed && webidl_object(args[keyed])
                          ? args[keyed]
                          : own_fields(r);
    info = field(r, options, "info");
    if (!strcmp(op, "reload")) {
      ZxValue state = field(r, options, "state");
      if (!navigation_enabled(doc)) {
        return navigation_error(r, "InvalidStateError", "inactive document");
      }
      if (state.type == ZX_VOID) {
        state = field(r, entries.heap->items[doc->index].heap->items[2], "state");
      }
      return navigate_document(r, doc, doc->address, 0, 0, clone_value(r, state), info,
                               zx_void(), 1);
    }
  }
  double delta = !strcmp(op, "back")      ? -1
                 : !strcmp(op, "forward") ? 1
                 : !keyed && count        ? trunc(args[0].number)
                                          : 0;
  double next = (double)doc->index + delta;
  if (keyed) {
    ZxValue key = zx_text(r, args[0]);
    next = -1;
    for (size_t i = 0; i < entries.heap->length; i++) {
      if (zx_same_value(key, field(r, entries.heap->items[i].heap->items[2], "key"))) {
        next = (double)i;
        break;
      }
    }
  }
  if (!navigation && !(next >= 0 && next < (double)entries.heap->length) &&
      session_traverse(r, doc, delta)) {
    return zx_void();
  }
  if (!(next >= 0 && next < (double)entries.heap->length) ||
      (navigation && !navigation_enabled(doc))) {
    return navigation
               ? navigation_error(r, "InvalidStateError", "history entry unavailable")
               : zx_void();
  }
  ZxValue record = entries.heap->items[(size_t)next];
  if ((size_t)next == doc->index) {
    if (!navigation) {
      return zx_void();
    }
    ZxValue result = navigation_result(r);
    zx_promise_resolve(r, field(r, result, "committed"), record.heap->items[0]);
    zx_promise_resolve(r, field(r, result, "finished"), record.heap->items[0]);
    return result;
  }
  ZxValue url = field(r, record.heap->items[2], "url");
  ZxValue result = navigate_document(r, doc, url, 0, 0, zx_void(), info, record, 0);
  return navigation ? result : zx_void();
}

static void init_history(ZxRuntime *r, Node *doc, ZxValue fields) {
  const char *members = "url key id index sameDocument getState";
  history_interface(r, fields, "NavigationHistoryEntry", HOST_HISTORY_ENTRY_KEY,
                    members);
  history_interface(r, fields, "NavigationDestination", HOST_DESTINATION_KEY, members);
  history_interface(r, fields, "NavigationActivation", HOST_NAV_ACTIVATION_KEY,
                    "entry from navigationType");
  history_interface(r, fields, "NavigationTransition", HOST_NAV_TRANSITION_KEY,
                    "committed finished from navigationType to");
  precommit_interface(r, fields);
  history_interface(r, fields, "Navigation", HOST_NAVIGATION_KEY,
                    "currentEntry activation transition canGoBack canGoForward");
  ZxValue nav = own_fields(r);
  doc->history = zx_object(r, NULL, NULL, 0);
  link_parent(r, doc->history, webidl_interface(r, fields, "History"));
  doc->navigation = history_object(r, doc, "Navigation", HOST_NAVIGATION_KEY, nav);
  doc->entries = zx_array(r, NULL, 0);
  ZxValue entry = history_entry(r, doc, document_url(r, doc), zx_null(), 0);
  ZxValue activation = own_fields(r);
  put(r, activation, "entry", entry);
  put(r, activation, "from", zx_null());
  put(r, activation, "navigationType", zx_utf8(r, "push"));
  put(r, nav, "activation",
      navigation_enabled(doc) ? history_object(r, doc, "NavigationActivation",
                                               HOST_NAV_ACTIVATION_KEY, activation)
                              : zx_null());
  put(r, nav, "transition", zx_null());
  put(r, doc->history, "scrollRestoration", zx_utf8(r, "auto"));
  const char *ops[] = {"back",
                       "forward",
                       "go",
                       "pushState",
                       "replaceState",
                       "entries",
                       "updateCurrentEntry",
                       "navigate",
                       "back",
                       "forward",
                       "traverseTo",
                       "reload"};
  for (size_t i = 0; i < sizeof ops / sizeof *ops; i++) {
    ZxValue captures[] = {doc->self, zx_utf8(r, ops[i]), zx_boolean(i >= 5)};
    put(r, i < 5 ? doc->history : doc->navigation, ops[i],
        zx_native_closure(r, history_action, captures, 3));
  }
  /* A page without an address of its own has the origin of the page that made it. */
  ZxValue from = doc->inherited_base.type == ZX_STRING && !doc->opaque_origin
                     ? doc->inherited_base
                     : doc->address;
  put(r, fields, "origin", url_part(r, from, "origin"));
  put(r, fields, "location", url_object(r, doc->self));
  put(r, fields, "history", doc->history);
  put(r, fields, "navigation", doc->navigation);
  put(r, fields, "structuredClone", zx_native_closure(r, structured_clone, NULL, 0));
}
