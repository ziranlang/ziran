#include "dom_classes.h"

/* Event initializers use their interface's dictionary, ignoring extra keys. */
static const char *const event_classes[] = {
    "Event",           "KeyboardEvent", "PointerEvent",        "MouseEvent",
    "DragEvent",       "MessageEvent",  "HashChangeEvent",     "PopStateEvent",
    "PageRevealEvent", "PageSwapEvent", "PageTransitionEvent", "CommandEvent",
    "ToggleEvent",     "StorageEvent",  "TrackEvent",          "CustomEvent",
    "SubmitEvent"};

static ZxValue init_field(ZxRuntime *r, ZxValue init, const char *name,
                          ZxValue initial) {
  ZxValue value = init.type == ZX_OBJECT ? field(r, init, name) : zx_void();
  if (value.type == ZX_VOID) {
    return initial;
  }
  if (initial.type == ZX_STRING) {
    return zx_text(r, value);
  }
  if (initial.type == ZX_BOOLEAN) {
    return zx_boolean(zx_truth(value));
  }
  return value;
}

static ZxValue stop_propagation(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)args;
  (void)count;
  put(r, fn.heap->items[0], "cancelBubble", zx_boolean(1));
  return zx_void();
}

static ZxValue new_event(ZxRuntime *r, const char *interface, ZxValue name,
                         ZxValue init) {
  ZxValue event = zx_object(r, NULL, NULL, 0), empty = zx_utf8(r, "");
  put(r, event, "type", zx_text(r, name));
  put(r, event, "target", zx_null());
  put(r, event, "currentTarget", zx_null());
  put(r, event, "eventPhase", zx_number(0));
  put(r, event, "isTrusted", zx_boolean(0));
  put(r, event, "defaultPrevented", zx_boolean(0));
  put(r, event, "timeStamp",
      zx_number(monotonic_ms() - host_state(r).heap->items[3].number));
  put(r, event, "cancelBubble", zx_boolean(0));
  put(r, event, "stopPropagation", zx_native_closure(r, stop_propagation, &event, 1));
  put(r, event, "preventDefault", zx_native_closure(r, cancel_event, &event, 1));

  const struct {
    const char *classes, *name;
    ZxValue initial;
  } attributes[] = {
      {NULL, "cancelable", zx_boolean(0)},
      {NULL, "bubbles", zx_boolean(0)},
      {NULL, "composed", zx_boolean(0)},
      {"HashChangeEvent", "oldURL", empty},
      {"HashChangeEvent", "newURL", empty},
      {"PopStateEvent", "state", zx_null()},
      {"PageTransitionEvent", "persisted", zx_boolean(0)},
      {"PageSwapEvent PageRevealEvent", "viewTransition", zx_null()},
      {"PageSwapEvent", "activation", zx_null()},
      {"ToggleEvent", "oldState", empty},
      {"ToggleEvent", "newState", empty},
      {"CommandEvent", "command", empty},
      {"MessageEvent ToggleEvent CommandEvent", "source", zx_null()},
      {"MessageEvent", "origin", empty},
      {"MessageEvent", "lastEventId", empty},
      {"MessageEvent", "data", zx_null()},
      {"StorageEvent", "key", zx_null()},
      {"StorageEvent", "storageArea", zx_null()},
      {"StorageEvent", "oldValue", zx_null()},
      {"StorageEvent", "newValue", zx_null()},
      {"StorageEvent", "url", empty},
      {"SubmitEvent", "submitter", zx_null()},
      {"TrackEvent", "track", zx_null()},
      {"DragEvent", "dataTransfer", zx_null()},
      {"KeyboardEvent", "key", empty},
      {"KeyboardEvent", "code", empty},
      {"PointerEvent", "pointerType", empty},
      {"KeyboardEvent MouseEvent DragEvent PointerEvent", "altKey", zx_boolean(0)},
      {"KeyboardEvent MouseEvent DragEvent PointerEvent", "ctrlKey", zx_boolean(0)},
      {"KeyboardEvent MouseEvent DragEvent PointerEvent", "metaKey", zx_boolean(0)},
      {"KeyboardEvent MouseEvent DragEvent PointerEvent", "shiftKey", zx_boolean(0)},
      {"CustomEvent", "detail", zx_null()},
      {"MouseEvent DragEvent PointerEvent", "button", zx_number(0)},
      {"MouseEvent DragEvent PointerEvent", "buttons", zx_number(0)},
      {"MouseEvent DragEvent PointerEvent", "clientX", zx_number(0)},
      {"MouseEvent DragEvent PointerEvent", "clientY", zx_number(0)}};

  for (size_t i = 0; i < sizeof attributes / sizeof *attributes; i++) {
    if (!attributes[i].classes || token_in(attributes[i].classes, interface)) {
      const char *key = attributes[i].name;
      put(r, event, key, init_field(r, init, key, attributes[i].initial));
    }
  }
  if (!strcmp(interface, "MessageEvent")) {
    put(r, event, "ports", init_field(r, init, "ports", zx_array(r, NULL, 0)));
  }
  if (!strcmp(interface, "BeforeUnloadEvent")) {
    put(r, event, "returnValue", empty);
  }
  ZxValue fields = class_fields(r);
  if (fields.type == ZX_OBJECT) {
    ZxValue parent = class_prototype(r, fields, interface);
    link_parent(r, event,
                parent.type == ZX_OBJECT ? parent
                                         : class_prototype(r, fields, "Event"));
  }
  return event;
}

static ZxValue event_constructor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                 size_t count) {
  char interface[64];
  member_name(fn.heap->items[0], interface);
  if (!count) {
    dom_exception(r, "TypeError", "event type required");
  }
  return new_event(r, interface, args[0], count > 1 ? args[1] : zx_void());
}

static ZxValue create_event(ZxRuntime *r, ZxValue name) {
  char requested[64];
  member_name(name, requested);
  if (!strcasecmp(requested, "BeforeUnloadEvent")) {
    return new_event(r, "BeforeUnloadEvent", zx_utf8(r, ""), zx_void());
  }
  for (size_t i = 0; i < sizeof event_classes / sizeof *event_classes; i++) {
    if (!strcasecmp(requested, event_classes[i])) {
      return new_event(r, event_classes[i], zx_utf8(r, ""), zx_void());
    }
  }
  dom_exception(r, "NotSupportedError", "unknown event type");
}

/* A listener record contains the callback plus capture, once and removal flags.
 * Snapshots retain the records themselves to observe removals during dispatch. */
static ZxValue event_listen(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  if (count < 2 || args[1].type != ZX_FUNCTION) {
    return zx_void();
  }
  ZxValue registry = fn.heap->items[0], key = zx_text(r, args[0]);
  ZxValue listeners = zx_get(r, registry, key);
  int remove = zx_truth(fn.heap->items[1]);
  if (listeners.type == ZX_VOID) {
    if (remove) {
      return zx_void();
    }
    listeners = zx_array(r, NULL, 0);
    zx_set(r, registry, key, listeners);
  }
  ZxValue options = count > 2 ? args[2] : zx_void();
  int capture = options.type == ZX_OBJECT ? zx_truth(field(r, options, "capture"))
                                          : zx_truth(options);
  for (size_t i = 0; i < listeners.heap->length; i++) {
    ZxValue *record = listeners.heap->items[i].heap->items;
    if (record[0].heap == args[1].heap && zx_truth(record[1]) == capture) {
      if (remove) {
        record[3] = zx_boolean(1);
        remove_index(listeners, i);
      }
      return zx_void();
    }
  }
  if (!remove) {
    int once = options.type == ZX_OBJECT && zx_truth(field(r, options, "once"));
    ZxValue record[] = {args[1], zx_boolean(capture), zx_boolean(once), zx_boolean(0)};
    push(r, listeners, zx_array(r, record, 4));
  }
  return zx_void();
}

/* Keeps the place of an element's handler property among the listeners of TYPE: it runs
 * where it was first set. */
static void place_handler(ZxRuntime *r, Node *node, ZxValue type, int set) {
  if (node->listeners.type == ZX_VOID) {
    node->listeners = zx_object(r, NULL, NULL, 0);
  }
  ZxValue list = zx_get(r, node->listeners, type);
  if (list.type == ZX_VOID) {
    list = zx_array(r, NULL, 0);
    zx_set(r, node->listeners, type, list);
  }
  for (size_t i = 0; i < list.heap->length; i++) {
    ZxValue *record = list.heap->items[i].heap->items;
    if (record[0].type == ZX_VOID) {
      if (!set) {
        record[3] = zx_boolean(1);
        remove_index(list, i);
      }
      return;
    }
  }
  if (set) {
    ZxValue record[] = {zx_void(), zx_boolean(0), zx_boolean(0), zx_boolean(0)};
    push(r, list, zx_array(r, record, 4));
  }
}

/* Runs the function in the property "on" + the type of EVENT, if HANDLERS has one. */
static void run_handler(ZxRuntime *r, ZxValue target, ZxValue handlers, ZxValue event,
                        int phase) {
  ZxValue key = zx_join_strings(r, zx_utf8(r, "on"), field(r, event, "type"));
  ZxValue callback = handlers.type == ZX_OBJECT ? zx_get(r, handlers, key) : zx_void();
  if (callback.type != ZX_FUNCTION) {
    return;
  }
  put(r, event, "currentTarget", target);
  put(r, event, "eventPhase", zx_number(phase));
  ZxValue result = zx_call_this(r, callback, target, &event, 1);
  if (result.type == ZX_BOOLEAN && !zx_truth(result) &&
      zx_truth(field(r, event, "cancelable"))) {
    put(r, event, "defaultPrevented", zx_boolean(1));
  }
}

static void run_listeners(ZxRuntime *r, ZxValue target, ZxValue registry,
                          ZxValue handlers, ZxValue event, int phase, int capture) {
  if (registry.type != ZX_OBJECT) {
    return;
  }
  ZxValue list = zx_get(r, registry, field(r, event, "type"));
  if (list.type != ZX_ARRAY) {
    return;
  }
  ZxValue snapshot = zx_array(r, list.heap->items, list.heap->length);
  ZxRoots roots = {r->roots, &snapshot, 1};
  r->roots = &roots;
  put(r, event, "currentTarget", target);
  put(r, event, "eventPhase", zx_number(phase));
  for (size_t i = 0; i < snapshot.heap->length; i++) {
    ZxValue entry = snapshot.heap->items[i], *record = entry.heap->items;
    if (zx_truth(record[3]) || zx_truth(record[1]) != capture) {
      continue;
    }
    if (record[0].type == ZX_VOID) {
      run_handler(r, target, handlers, event, phase);
      continue;
    }
    if (zx_truth(record[2])) {
      record[3] = zx_boolean(1);
      for (size_t j = 0; j < list.heap->length; j++) {
        if (list.heap->items[j].heap == entry.heap) {
          remove_index(list, j);
          break;
        }
      }
    }
    zx_call_this(r, record[0], target, &event, 1);
  }
  r->roots = roots.parent;
}

static int dispatch_event(ZxRuntime *r, ZxValue target, ZxValue listeners,
                          ZxValue event) {
  if (event.type != ZX_OBJECT || field(r, event, "type").type != ZX_STRING) {
    dom_exception(r, "TypeError", "event required");
  }
  ZxValue type = field(r, event, "type");
  if (!type.heap->length || field(r, event, "eventPhase").number != 0) {
    dom_exception(r, "InvalidStateError", "event not dispatchable");
  }
  ZxValue path = zx_array(r, NULL, 0);
  Node *node = zx_userdata_data(target, &node_class);
  if (node) {
    for (Node *n = node; n; n = parent(n)) {
      push(r, path, n->self);
    }
  } else {
    push(r, path, target);
  }
  ZxValue live[] = {path, event, listeners};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  put(r, event, "target", target);
  for (size_t i = path.heap->length; i > 0; i--) {
    ZxValue current = path.heap->items[i - 1];
    run_listeners(r, current, node ? unwrap(current)->listeners : listeners, zx_void(),
                  event, i == 1 ? 2 : 1, 1);
    if (zx_truth(field(r, event, "cancelBubble"))) {
      break;
    }
  }
  for (size_t i = 0; i < path.heap->length; i++) {
    if (zx_truth(field(r, event, "cancelBubble")) ||
        (i && !zx_truth(field(r, event, "bubbles")))) {
      break;
    }
    ZxValue current = path.heap->items[i];
    Node *owner = node ? unwrap(current) : NULL;
    ZxValue handlers = owner ? owner->handlers : current;
    if (handlers.type == ZX_USERDATA &&
        !strcmp(handlers.heap->userdata_class->name, "Window")) {
      handlers = handlers.heap->items[0].heap->items[1];
    }
    run_listeners(r, current, owner ? owner->listeners : listeners, handlers, event,
                  i ? 3 : 2, 0);
    if (!owner) {
      run_handler(r, current, handlers, event, 2);
    }
  }
  put(r, event, "currentTarget", zx_null());
  put(r, event, "eventPhase", zx_number(0));
  put(r, event, "cancelBubble", zx_boolean(0));
  r->roots = roots.parent;
  return !zx_truth(field(r, event, "defaultPrevented"));
}

static ZxValue target_dispatch(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  if (!count) {
    dom_exception(r, "TypeError", "event required");
  }
  return zx_boolean(dispatch_event(r, fn.heap->items[0], fn.heap->items[1], args[0]));
}

static ZxValue listener_method(ZxRuntime *r, ZxValue target, ZxValue registry,
                               const char *name) {
  if (!strcmp(name, "dispatchEvent")) {
    ZxValue pair[] = {target, registry};
    return zx_native_closure(r, target_dispatch, pair, 2);
  }
  ZxValue pair[] = {registry, zx_boolean(!strcmp(name, "removeEventListener"))};
  return zx_native_closure(r, event_listen, pair, 2);
}

static ZxValue event_target(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)fn;
  (void)args;
  (void)count;
  ZxValue target = zx_object(r, NULL, NULL, 0), registry = zx_object(r, NULL, NULL, 0);
  const char *ops[] = {"addEventListener", "removeEventListener", "dispatchEvent"};
  for (size_t i = 0; i < 3; i++) {
    put(r, target, ops[i], listener_method(r, target, registry, ops[i]));
  }
  return target;
}

static ZxValue watcher_call(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)args;
  (void)count;
  ZxValue watcher = fn.heap->items[0], active = fn.heap->items[1];
  int action = (int)fn.heap->items[2].number;
  if (!zx_truth(active.heap->items[0])) {
    return zx_void();
  }
  if (action == 0) {
    ZxValue event = new_event(r, "Event", zx_utf8(r, "cancel"), zx_void());
    zx_call(r, field(r, watcher, "dispatchEvent"), &event, 1);
    if (!zx_truth(active.heap->items[0])) {
      return zx_void();
    }
  }
  active.heap->items[0] = zx_boolean(0);
  if (action != 2) {
    ZxValue event = new_event(r, "Event", zx_utf8(r, "close"), zx_void());
    zx_call(r, field(r, watcher, "dispatchEvent"), &event, 1);
  }
  return zx_void();
}

static ZxValue close_watcher(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  ZxValue watcher = event_target(r, fn, args, count), initial = zx_boolean(1),
          active = zx_array(r, &initial, 1);
  const char *ops[] = {"requestClose", "close", "destroy"};
  for (int i = 0; i < 3; i++) {
    ZxValue items[] = {watcher, active, zx_number(i)};
    put(r, watcher, ops[i], zx_native_closure(r, watcher_call, items, 3));
  }
  return watcher;
}

static void init_events(ZxRuntime *r, ZxValue fields) {
  for (size_t i = 0; i < sizeof event_classes / sizeof *event_classes; i++) {
    ZxValue key = zx_utf8(r, event_classes[i]);
    zx_set(r, fields, key, zx_native_closure(r, event_constructor, &key, 1));
  }
  put(r, fields, "EventTarget", zx_native_closure(r, event_target, NULL, 0));
  put(r, fields, "CloseWatcher", zx_native_closure(r, close_watcher, NULL, 0));
}
