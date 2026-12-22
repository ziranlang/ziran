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

static ZxValue structured_clone(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)fn;
  if (!count) {
    dom_exception(r, "TypeError", "structuredClone requires a value");
  }
  ZxValue list = count > 1 && args[1].type == ZX_OBJECT ? field(r, args[1], "transfer")
                                                        : zx_void();
  if (list.type == ZX_VOID) {
    return clone_value(r, args[0]);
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
  /* Serialize the whole graph successfully before detaching any input. */
  ZxValue copy = clone_value(r, args[0]);
  for (size_t i = 0; i < list.heap->length; i++) {
    zx_buffer_detach(list.heap->items[i]);
  }
  return copy;
}

static ZxValue entry_state(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)args;
  (void)count;
  return clone_value(r, fn.heap->items[0].heap->items[0]);
}

static void set_current_entry(ZxRuntime *r, Node *doc, ZxValue entry) {
  put(r, doc->navigation, "currentEntry", entry);
  put(r, doc->navigation, "canGoBack", zx_boolean(doc->index > 0));
  put(r, doc->navigation, "canGoForward",
      zx_boolean(doc->index + 1 < doc->entries.heap->length));
}

static ZxValue history_entry(ZxRuntime *r, Node *doc, ZxValue url, ZxValue state,
                             int replace) {
  ZxValue entries = doc->entries;
  if (!replace && entries.heap->length) {
    entries.heap->length = ++doc->index;
  }
  ZxValue entry = zx_object(r, NULL, NULL, 0), initial = zx_void();
  ZxValue nav_state = zx_array(r, &initial, 1);
  put(r, entry, "getState", zx_native_closure(r, entry_state, &nav_state, 1));
  put(r, entry, "url", url);
  put(r, entry, "index", zx_number((double)doc->index));
  put(r, entry, "sameDocument", zx_boolean(1));
  ZxValue data[] = {entry, state, nav_state};
  zx_set(r, entries, zx_number((double)doc->index), zx_array(r, data, 3));
  doc->address = url;
  put(r, doc->history, "length", zx_number((double)entries.heap->length));
  put(r, doc->history, "state", clone_value(r, state));
  set_current_entry(r, doc, entry);
  return entry;
}

static void notify_handler(ZxRuntime *r, ZxValue target, const char *key,
                           ZxValue event) {
  ZxValue callback = field(r, target, key);
  if (callback.type == ZX_FUNCTION) {
    put(r, event, "target", target);
    put(r, event, "currentTarget", target);
    put(r, event, "type", zx_utf8(r, key + 2));
    ZxRoots roots = {r->roots, &event, 1};
    r->roots = &roots;
    zx_call(r, callback, &event, 1);
    put(r, event, "currentTarget", zx_null());
    r->roots = roots.parent;
  }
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
  ZxValue event = zx_object(r, NULL, NULL, 0);
  put(r, event, "oldURL", old);
  put(r, event, "newURL", url);
  notify_handler(r, doc->window, "onhashchange", event);
}

static void navigate_fragment(ZxRuntime *r, Node *doc, ZxValue url) {
  check_same_document(r, doc, url);
  ZxValue old = doc->address;
  if (zx_same_value(old, url)) {
    return;
  }
  history_entry(r, doc, url, zx_null(), 0);
  scroll_fragment(r, doc);
  hash_change(r, doc, old, url);
}

#include "dom_navigation.h"

static ZxValue history_action(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  Node *doc = unwrap(fn.heap->items[0]);
  char op[64];
  member_name(fn.heap->items[1], op);
  ZxValue entries = doc->entries, old = doc->address;
  if (!strcmp(op, "entries")) {
    ZxValue result = zx_array(r, NULL, 0);
    for (size_t i = 0; i < entries.heap->length; i++) {
      push(r, result, entries.heap->items[i].heap->items[0]);
    }
    return result;
  }
  if (!strcmp(op, "updateCurrentEntry")) {
    if (!count) {
      zx_error("missing state");
    }
    ZxValue state = entries.heap->items[doc->index].heap->items[2];
    state.heap->items[0] = clone_value(r, field(r, args[0], "state"));
    return zx_void();
  }
  if (!strcmp(op, "navigate")) {
    if (!count) {
      zx_error("missing navigation URL");
    }
    return navigate_document(r, doc, fn.heap->items[2], args[0]);
  }
  if (token_in("pushState replaceState", op)) {
    if (count < 2) {
      zx_error("history state and title required");
    }
    ZxValue url = count > 2 && args[2].type != ZX_NULL && args[2].type != ZX_VOID
                      ? resolve_url(r, args[2], old)
                      : old;
    check_same_document(r, doc, url);
    history_entry(r, doc, url, clone_value(r, args[0]), !strcmp(op, "replaceState"));
    return zx_void();
  }
  double delta = !strcmp(op, "back")      ? -1
                 : !strcmp(op, "forward") ? 1
                 : count                  ? trunc(args[0].number)
                                          : 0;
  double next = (double)doc->index + delta;
  if (delta && next >= 0 && next < (double)entries.heap->length) {
    doc->index = (size_t)next;
    ZxValue *record = entries.heap->items[doc->index].heap->items;
    doc->address = field(r, record[0], "url");
    set_current_entry(r, doc, record[0]);
    ZxValue state = clone_value(r, record[1]);
    put(r, doc->history, "state", state);
    ZxValue event = zx_object(r, NULL, NULL, 0);
    put(r, event, "state", state);
    ZxRoots roots = {r->roots, &old, 1};
    r->roots = &roots;
    notify_handler(r, doc->window, "onpopstate", event);
    hash_change(r, doc, old, doc->address);
    r->roots = roots.parent;
  }
  return zx_void();
}

static void init_history(ZxRuntime *r, Node *doc, ZxValue fields) {
  doc->history = zx_object(r, NULL, NULL, 0);
  doc->navigation = zx_object(r, NULL, NULL, 0);
  doc->entries = zx_array(r, NULL, 0);
  ZxValue entry = history_entry(r, doc, document_url(r, doc), zx_null(), 0);
  ZxValue activation = zx_object(r, NULL, NULL, 0);
  put(r, activation, "entry", entry);
  put(r, activation, "from", zx_null());
  put(r, doc->navigation, "activation", activation);
  put(r, doc->history, "scrollRestoration", zx_utf8(r, "auto"));
  const char *ops[] = {"back",
                       "forward",
                       "go",
                       "pushState",
                       "replaceState",
                       "entries",
                       "updateCurrentEntry",
                       "navigate"};
  for (size_t i = 0; i < sizeof ops / sizeof *ops; i++) {
    ZxValue captures[] = {doc->self, zx_utf8(r, ops[i]), zx_void()};
    if (!strcmp(ops[i], "navigate")) {
      ZxValue pending = zx_void();
      captures[2] = zx_array(r, &pending, 1);
    }
    put(r, i < 5 ? doc->history : doc->navigation, ops[i],
        zx_native_closure(r, history_action, captures, 3));
  }
  put(r, fields, "origin", url_part(r, doc->address, "origin"));
  put(r, fields, "location", url_object(r, doc->self));
  put(r, fields, "history", doc->history);
  put(r, fields, "navigation", doc->navigation);
  put(r, fields, "structuredClone", zx_native_closure(r, structured_clone, NULL, 0));
}
