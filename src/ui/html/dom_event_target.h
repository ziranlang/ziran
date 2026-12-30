#include "dom_classes.h"
#include "dom_event_classes.h"

static void script_error(ZxRuntime *, Node *, ZxValue);
static ZxValue window_eval(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static int send_click(ZxRuntime *, Node *, ZxValue);

/* What runs for the events of a target: its listeners by the type of the event, and the
 * object with its `on` properties. */
typedef struct {
  Node *node;   /* the target itself, or the document of a window */
  int page;     /* a node or a window, whose properties have places in the lists */
  int handlers; /* run the `on` property outside the listener list */
  ZxValue registry, store;
} EventSite;

static EventSite event_site(ZxRuntime *r, ZxValue target) {
  Node *node = zx_userdata_data(target, &node_class);
  if (node) {
    if (node->listeners.type == ZX_VOID) {
      node->listeners = zx_object(r, NULL, NULL, 0);
    }
    if (node->handlers.type == ZX_VOID) {
      node->handlers = zx_object(r, NULL, NULL, 0);
    }
    return (EventSite){node, 1, 1, node->listeners, node->handlers};
  }
  if (target.type == ZX_USERDATA) {
    if (!is_event_part(r, target, "EventTarget")) {
      dom_exception(r, "TypeError", "Illegal invocation");
    }
    ZxValue access = target.heap->items[0];
    if (access.type != ZX_FUNCTION || access.heap->length < 2) {
      dom_exception(r, "TypeError", "Illegal invocation");
    }
    ZxValue *kept = access.heap->items;
    if (!strcmp(target.heap->userdata_class->name, "Window")) {
      node = unwrap(kept[0]);
      return (EventSite){node, 1, 1, node->window_listeners, kept[1]};
    }
    target = kept[1]; /* Ports and offscreen canvases keep their listener store here. */
  }
  ZxValue registry = hidden_state(r, target), name;
  if (registry.type != ZX_OBJECT) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  /* What a program itself makes with `new EventTarget` has no such properties. */
  name = zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_NAME), &target, 1);
  return (EventSite){NULL, 0,
                     !zx_same_value(name, zx_utf8(r, "EventTarget")) &&
                         !zx_same_value(name, zx_utf8(r, "FileReader")) &&
                         !zx_same_value(name, zx_utf8(r, "FontFaceSet")) &&
                         !zx_same_value(name, zx_utf8(r, "XMLHttpRequest")) &&
                         !zx_same_value(name, zx_utf8(r, "XMLHttpRequestUpload")) &&
                         !zx_same_value(name, zx_utf8(r, "OffscreenCanvas")) &&
                         !zx_same_value(name, zx_utf8(r, "ScreenOrientation")) &&
                         !zx_same_value(name, zx_utf8(r, "VisualViewport")) &&
                         !zx_same_value(name, zx_utf8(r, "MediaQueryList")),
                     registry, target};
}

/* Listeners are lists of the callback, whether it captures, runs once, was removed and
 * is passive, and the signal that removes it. One without a callback is the place of
 * the `on` property, which runs where it was first set. */
enum {
  LISTENER_CALLBACK,
  LISTENER_CAPTURE,
  LISTENER_ONCE,
  LISTENER_REMOVED,
  LISTENER_PASSIVE,
  LISTENER_SIGNAL,
  LISTENER_SLOTS
};

static void watch_network(ZxRuntime *, ZxValue);

static ZxValue listener_list(ZxRuntime *r, ZxValue registry, ZxValue type, int make) {
  ZxValue list = zx_get(r, registry, type);
  if (list.type != ZX_ARRAY && make) {
    list = zx_array(r, NULL, 0);
    zx_set(r, registry, type, list);
    watch_network(r, type);
  }
  return list.type == ZX_ARRAY ? list : zx_void();
}

static void drop_listener(ZxValue list, ZxValue *record) {
  record[LISTENER_REMOVED] = zx_boolean(1);
  for (size_t i = 0; i < list.heap->length; i++) {
    if (list.heap->items[i].heap->items == record) {
      remove_index(list, i);
      return;
    }
  }
}

/* Keeps the place of the property for TYPE among the listeners in REGISTRY, or takes it
 * away. An attribute that the page came with was there FIRST. */
static void place_handler(ZxRuntime *r, ZxValue registry, ZxValue type, int set,
                          int first) {
  ZxValue list = listener_list(r, registry, type, set);
  for (size_t i = 0; list.type == ZX_ARRAY && i < list.heap->length; i++) {
    ZxValue *record = list.heap->items[i].heap->items;
    if (record[LISTENER_CALLBACK].type == ZX_VOID) {
      if (!set) {
        drop_listener(list, record);
      }
      return;
    }
  }
  if (set) {
    ZxValue record[LISTENER_SLOTS] = {zx_void(),     zx_boolean(0), zx_boolean(0),
                                      zx_boolean(0), zx_boolean(0), zx_void()};
    ZxValue made = zx_array(r, record, LISTENER_SLOTS);
    push(r, list, made);
    for (size_t i = list.heap->length - 1; first && i > 0; i--) {
      list.heap->items[i] = list.heap->items[i - 1];
      list.heap->items[i - 1] = made;
    }
  }
}

/* Whether a window has the property NAME for events, as its body shows it. */
static int window_has_handler(const char *name) {
  static const HtmlNode body = {.type = HTML_ELEMENT, .name = "body"};
  HtmlAttribute attr = {.name = name};
  /* Clipboard events bubble to window, but its oncopy/oncut/onpaste properties
   * are ordinary expandos, not event handlers. */
  return !strncmp(name, "on", 2) && !token_in("oncopy oncut onpaste", name) &&
         html_event_handler(&body, &attr).target != HTML_NO_HANDLER &&
         handler_exposed(name);
}

static ZxValue handler_value(ZxValue value) {
  return value.type == ZX_FUNCTION || value.type == ZX_OBJECT ||
                 value.type == ZX_USERDATA || value.type == ZX_ARRAY
             ? value
             : zx_null();
}

enum {
  QUERY_DOCUMENT,
  QUERY_MEDIA,
  QUERY_TARGET,
  QUERY_MATCH,
  QUERY_HANDLER,
  QUERY_LIST
};

static ZxValue watch_viewport(ZxRuntime *, Node *, ZxValue);
static void watch_display(ZxRuntime *, ZxValue, ZxValue, ZxValue);

/* Sets the property NAME of NODE for its events, or that of its window. */
static void set_handler(ZxRuntime *r, Node *node, const char *name, ZxValue value) {
  ZxValue target = window_handler(node, name) ? node_window(node) : node->self;
  if (target.type != ZX_USERDATA) {
    target = node->self;
  }
  EventSite site = event_site(r, target);
  value = handler_value(value);
  if (window_handler(node, name) && !strcmp(name, "onresize") &&
      value.type == ZX_FUNCTION) {
    watch_viewport(r, site.node, zx_void());
  }
  zx_set(r, site.store, zx_utf8(r, name), value);
  place_handler(r, site.registry, zx_utf8(r, handler_type(name)), value.type != ZX_NULL,
                0);
}

static int runs_scripts(Node *doc) {
  if (doc->html.type != HTML_DOCUMENT || doc->window.type != ZX_USERDATA) {
    return 0;
  }
  const char *sandbox =
      doc->frame.type == ZX_USERDATA ? attribute(unwrap(doc->frame), "sandbox") : NULL;
  return !sandbox || token_in(sandbox, "allow-scripts");
}

/* The property NAME of NODE for its events: what a script has set, or the text of the
 * attribute as a function. */
static ZxValue node_handler(ZxRuntime *r, Node *node, const char *name) {
  ZxValue window = window_handler(node, name) ? node_window(node) : zx_void();
  EventSite site = event_site(r, window.type == ZX_USERDATA ? window : node->self);
  ZxValue key = zx_utf8(r, name);
  if (zx_has(r, site.store, key)) {
    return handler_value(zx_get(r, site.store, key));
  }
  const char *text = attribute(node, name);
  Node *doc = tree_root(node);
  if (doc->html.type != HTML_DOCUMENT) {
    doc = unwrap(host_state(r).heap->items[0]);
  }
  if (!text || !runs_scripts(doc)) {
    return zx_null();
  }
  ZxValue source = zx_join_strings(r, zx_utf8(r, "function "), key), result;
  source = zx_join_strings(r, source, zx_utf8(r, "(event) {\n"));
  source = zx_join_strings(r, source, zx_utf8(r, text));
  source = zx_join_strings(r, source, zx_utf8(r, "\n}"));
  if (!zx_protected_call(r, zx_native_closure(r, window_eval, &doc->self, 1), &source,
                         1, &result)) {
    script_error(r, doc, result);
    result = zx_null();
  }
  zx_set(r, site.store, key, result);
  return result;
}

/* A script has changed the attribute NAME of NODE, which replaces the property. */
static void handler_attribute(ZxRuntime *r, Node *node, const char *name) {
  if (strncasecmp(name, "on", 2) != 0 || !supports_handler(node, name)) {
    return;
  }
  ZxValue target = window_handler(node, name) ? node_window(node) : node->self;
  if (target.type == ZX_USERDATA) {
    EventSite site = event_site(r, target);
    zx_object_delete(r, site.store, zx_utf8(r, name));
    place_handler(r, site.registry, zx_utf8(r, handler_type(name)),
                  attribute(node, name) != NULL, 0);
  }
}

/* The body of a document whose attributes give its window handlers. */
static Node *page_body(Node *doc) {
  Node *html = first(doc);
  while (html && !element_in(html, "html")) {
    html = next(html);
  }
  Node *body = html ? first(html) : NULL;
  while (body && !element_in(body, "body frameset")) {
    body = next(body);
  }
  return body;
}

/* The element whose attribute gives SITE its property NAME, or nothing. */
static Node *handler_element(const EventSite *site, int window, const char *name) {
  Node *node = window ? page_body(site->node) : site->node;
  return node && node->html.type == HTML_ELEMENT && attribute(node, name) &&
                 supports_handler(node, name) && window_handler(node, name) == window
             ? node
             : NULL;
}

/* A signal keeps its state on the listener registry so an event with the
 * same name as a signal property cannot overwrite it. */
enum { SIGNAL_REASON, SIGNAL_SOURCES, SIGNAL_DEPENDENTS, SIGNAL_FIELDS };

static ZxValue signal_data(ZxRuntime *r, ZxValue signal) {
  return hidden_state(r, hidden_state(r, signal));
}

/* The same default applies to listener registrations and on... properties. */
static int default_passive(const EventSite *site, const char *type) {
  if (!site->page || !token_in("touchstart touchmove wheel mousewheel", type)) {
    return 0;
  }
  Node *node = site->node;
  if (!node || node->html.type == HTML_DOCUMENT) {
    return 1;
  }
  Node *doc = tree_root(node);
  return doc->html.type == HTML_DOCUMENT &&
         ((element_in(node, "html") && node->html.parent == &doc->html) ||
          page_body(doc) == node);
}

/* addEventListener and removeEventListener; the function keeps the target. */
static ZxValue event_listen(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  int remove = zx_truth(fn.heap->items[1]);
  const char *method = remove ? "removeEventListener" : "addEventListener";
  need_arguments(r, "EventTarget", method, count, 2);
  if (args[1].type == ZX_VOID || args[1].type == ZX_NULL) {
    return zx_void();
  }
  if (handler_value(args[1]).type == ZX_NULL) {
    failed(r, "TypeError", "EventTarget", method,
           "parameter 2 is not of type 'Object'.");
  }
  ZxValue options = count > 2 ? args[2] : zx_void(), passive = zx_void(),
          signal = zx_void();
  int own = options.type == ZX_OBJECT, once = 0,
      capture = zx_truth(own ? field(r, options, "capture") : options);
  if (own && !remove) {
    once = zx_truth(field(r, options, "once"));
    passive = field(r, options, "passive");
    signal = field(r, options, "signal");
    ZxValue data = signal_data(r, signal);
    if (signal.type != ZX_VOID && data.type != ZX_ARRAY) {
      failed(r, "TypeError", "EventTarget", method,
             "Failed to read the 'signal' property from 'AddEventListenerOptions': "
             "Failed to convert value to 'AbortSignal'.");
    }
    if (signal.type != ZX_VOID && data.heap->items[SIGNAL_REASON].type != ZX_VOID) {
      return zx_void();
    }
  }
  EventSite site = event_site(r, fn.heap->items[0]);
  ZxValue type = zx_text(r, args[0]);
  ZxValue list = listener_list(r, site.registry, type, !remove);
  for (size_t i = 0; list.type == ZX_ARRAY && i < list.heap->length; i++) {
    ZxValue *record = list.heap->items[i].heap->items;
    if (record[LISTENER_CALLBACK].type == args[1].type &&
        record[LISTENER_CALLBACK].heap == args[1].heap &&
        zx_truth(record[LISTENER_CAPTURE]) == capture) {
      if (remove) {
        drop_listener(list, record);
      }
      return zx_void();
    }
  }
  if (remove) {
    return zx_void();
  }
  if (passive.type == ZX_VOID && site.page) {
    char *name = zx_to_utf8(r, type);
    passive = zx_boolean(default_passive(&site, name));
    free(name);
  }
  ZxValue record[LISTENER_SLOTS] = {
      args[1],       zx_boolean(capture),           zx_boolean(once),
      zx_boolean(0), zx_boolean(zx_truth(passive)), signal};
  push(r, list, zx_array(r, record, LISTENER_SLOTS));
  if (site.page && !zx_userdata_data(fn.heap->items[0], &node_class) &&
      zx_same_value(type, zx_utf8(r, "resize"))) {
    watch_viewport(r, site.node, zx_void());
  } else if (!site.page && site.registry.heap->data &&
             (zx_same_value(type, zx_utf8(r, "change")) ||
              zx_same_value(type, zx_utf8(r, "resize")))) {
    ZxValue key[] = {site.registry, host_state(r).heap->items[HOST_QUERY_KEY]};
    ZxValue state = zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), key, 2);
    if (state.type == ZX_ARRAY) {
      if (zx_same_value(type, zx_utf8(r, "change"))) {
        watch_viewport(r, unwrap(state.heap->items[QUERY_DOCUMENT]), state);
      }
    } else {
      watch_display(r, site.store, site.registry, type);
    }
  }
  return zx_void();
}

/* Calls the listener or handler CALLBACK of TARGET. What it throws goes to the window,
 * or in a worker to *LOST. */
static void call_listener(ZxRuntime *r, const EventSite *site, ZxValue callback,
                          ZxValue target, ZxValue event, ZxValue state, int handler,
                          ZxValue *lost) {
  ZxValue *values = state.heap->items, *host = host_state(r).heap->items;
  ZxValue receiver = target, outer = host[HOST_EVENT], error, args[5] = {event};
  size_t count = 1;
  char *type = zx_to_utf8(r, values[EVENT_TYPE]);
  int class = (int)values[EVENT_CLASS].number,
      global = site->page ? !zx_userdata_data(target, &node_class)
                          : target.heap == host[HOST_SCOPE].heap,
      failure = handler && global && !strcmp(type, "error") &&
                event_class_is(class, "ErrorEvent"),
      leaving = handler && !strcmp(type, "beforeunload") &&
                event_class_is(class, "BeforeUnloadEvent");
  free(type);
  if (failure) {
    /* The window's own handler for errors takes their parts. */
    static const char *const parts[] = {"message", "filename", "lineno", "colno",
                                        "error"};
    for (count = 0; count < 5; count++) {
      args[count] = known_part(state, parts[count]);
    }
  }
  Node *node = zx_userdata_data(target, &node_class);
  host[HOST_EVENT] =
      node && tree_root(node)->shadow_host.type == ZX_USERDATA ? zx_void() : event;
  ZxValue live[] = {outer, callback, event, state, target};
  ZxRoots roots = {r->roots, live, 5};
  r->roots = &roots;
  int ok = 1;
  if (callback.type != ZX_FUNCTION) {
    ZxValue get[] = {callback, zx_utf8(r, "handleEvent"), callback};
    receiver = callback;
    ok =
        zx_protected_call(r, zx_builtin(r, ZX_BUILTIN_PROPERTY_GET), get, 3, &callback);
    if (ok && callback.type != ZX_FUNCTION) {
      ok = 0;
      callback = dom_error(r, "TypeError",
                           "Failed to execute 'handleEvent' on 'EventListener': The "
                           "provided callback is not callable.");
    }
    error = callback;
  }
  if (ok) {
    ZxValue call[] = {callback, receiver, zx_array(r, args, count)};
    ok = zx_protected_call(r, zx_builtin(r, ZX_BUILTIN_CALL_THIS), call, 3, &error);
  }
  r->roots = roots.parent;
  host_state(r).heap->items[HOST_EVENT] = outer;
  if (!ok) {
    Node *doc = site->node ? tree_root(site->node) : NULL;
    if (!doc || doc->window.type != ZX_USERDATA) {
      doc = zx_userdata_data(host[0], &node_class);
    }
    if (doc) {
      script_error(r, doc, error);
    } else if (lost->type == ZX_VOID) {
      *lost = error;
    }
  } else if (leaving && error.type != ZX_VOID && error.type != ZX_NULL) {
    values[EVENT_PREVENTED] = zx_boolean(1);
    if (!zx_truth(known_part(state, "returnValue"))) {
      set_part(r, event, "returnValue", zx_text(r, error));
    }
  } else if (handler && error.type == ZX_BOOLEAN && zx_truth(error) == failure) {
    prevent_event(state);
  }
}

/* Runs the listeners of TARGET for one of the two ways of an event. */
static void run_listeners(ZxRuntime *r, ZxValue target, ZxValue event, ZxValue state,
                          int capture, ZxValue *lost) {
  ZxValue *values = state.heap->items, type = values[EVENT_TYPE];
  EventSite site = event_site(r, target);
  ZxValue key = zx_join_strings(r, zx_utf8(r, "on"), type);
  char name[64];
  member_name(key, name);
  int window = site.page && !zx_userdata_data(target, &node_class);
  if (site.page && !strncmp(name, "onwebkit", 8)) {
    char lower[64];
    for (size_t i = 0; i <= strlen(name); i++) {
      lower[i] = (char)html_ascii_lower((unsigned char)name[i]);
    }
    if (!strcmp(handler_type(lower), name + 2)) {
      strcpy(name, lower);
      key = zx_utf8(r, name);
    } else {
      /* A lowercase event still reaches addEventListener, never the mixed-case
         attribute handler, including one parsed before the first dispatch. */
      name[0] = 0;
    }
  }
  Node *element = site.page && *name ? handler_element(&site, window, name) : NULL;
  if (element && !zx_has(r, site.store, key)) {
    place_handler(r, site.registry, type, 1, 1);
  }
  ZxValue list = listener_list(r, site.registry, type, 0);
  ZxValue snapshot = list.type == ZX_ARRAY
                         ? zx_array(r, list.heap->items, list.heap->length)
                         : zx_void();
  ZxValue live[] = {snapshot, key, list};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  values[EVENT_CURRENT] = target;
  for (size_t i = 0; snapshot.type == ZX_ARRAY && i < snapshot.heap->length; i++) {
    ZxValue *record = snapshot.heap->items[i].heap->items;
    ZxValue callback = record[LISTENER_CALLBACK], signal = record[LISTENER_SIGNAL];
    if (signal.type != ZX_VOID &&
        signal_data(r, signal).heap->items[SIGNAL_REASON].type != ZX_VOID &&
        !zx_truth(record[LISTENER_REMOVED])) {
      drop_listener(list, record);
    }
    if (zx_truth(record[LISTENER_REMOVED]) ||
        zx_truth(record[LISTENER_CAPTURE]) != capture) {
      continue;
    }
    int handler = callback.type == ZX_VOID;
    if (handler) {
      callback = element ? node_handler(r, element, name)
                         : handler_value(zx_get(r, site.store, key));
      if (callback.type != ZX_FUNCTION) {
        continue;
      }
    } else if (zx_truth(record[LISTENER_ONCE])) {
      drop_listener(list, record);
    }
    values[EVENT_PASSIVE] = handler ? zx_boolean(default_passive(&site, name + 2))
                                    : record[LISTENER_PASSIVE];
    call_listener(r, &site, callback, target, event, state, handler, lost);
    values[EVENT_PASSIVE] = zx_boolean(0);
    if (zx_truth(values[EVENT_HALTED])) {
      break;
    }
  }
  if (!site.page && site.handlers && !capture && !zx_truth(values[EVENT_HALTED])) {
    ZxValue callback = zx_get(r, site.store, key);
    if (callback.type == ZX_FUNCTION) {
      call_listener(r, &site, callback, target, event, state, 1, lost);
    }
  }
  r->roots = roots.parent;
}

/* OBJECT as TARGET may see it: what is inside a shadow root that TARGET is not in is
 * its host. */
static ZxValue seen_from(ZxValue object, ZxValue target) {
  Node *node = zx_userdata_data(object, &node_class),
       *from = zx_userdata_data(target, &node_class);
  while (node) {
    Node *root = tree_root(node);
    if (root->shadow_host.type != ZX_USERDATA ||
        (from && shadow_includes(root, from))) {
      return node->self;
    }
    node = unwrap(root->shadow_host);
  }
  return object;
}

/* The targets on the way of an event to TARGET, from the inside out. Each has the
 * object after it that the event seems to happen to, if it changes there. */
static ZxValue event_path(ZxRuntime *r, ZxValue target, ZxValue state,
                          ZxValue related) {
  ZxValue path = zx_array(r, NULL, 0), seen = target;
  Node *node = zx_userdata_data(target, &node_class);
  char *type = zx_to_utf8(r, state.heap->items[EVENT_TYPE]);
  int loading = !strcmp(type, "load"),
      composed = zx_truth(state.heap->items[EVENT_COMPOSED]);
  free(type);
  push(r, path, target);
  /* A trusted Window load has the document as its legacy target. Scripts
   * dispatching their own load event keep the ordinary event path. */
  if (loading && !node && zx_truth(state.heap->items[EVENT_TRUSTED])) {
    Node *doc = zx_userdata_data(host_state(r).heap->items[0], &node_class);
    if (doc && doc->window.type == ZX_USERDATA && doc->window.heap == target.heap) {
      seen = doc->self;
    }
  }
  push(r, path, seen);
  Node *origin = node ? tree_root(node) : NULL;
  while (node) {
    ZxValue up;
    Node *slot = assigned_slot(node);
    if (node->html.type == HTML_DOCUMENT) {
      up = loading ? zx_void() : node->window;
    } else if (node->shadow_host.type == ZX_USERDATA) {
      up = composed || node != origin ? node->shadow_host : zx_void();
    } else {
      up = slot ? slot->self : parent(node) ? parent(node)->self : zx_void();
    }
    if (up.type != ZX_USERDATA) {
      break;
    }
    node = zx_userdata_data(up, &node_class);
    int same = !node || shadow_includes(tree_root(unwrap(seen)), node);
    if (!same) {
      if (related.type == ZX_USERDATA && seen_from(related, up).heap == up.heap) {
        break;
      }
      seen = up;
    }
    push(r, path, up);
    push(r, path, same ? zx_void() : up);
  }
  return path;
}

/* Sends EVENT to TARGET and the objects around it, or to those that PARENTS lists.
 * Whether nothing prevented it. */
/* The events of the user that a page's performance.eventCounts counts. */
static const char *const counted_events[] = {"auxclick",
                                             "beforeinput",
                                             "click",
                                             "compositionend",
                                             "compositionstart",
                                             "compositionupdate",
                                             "contextmenu",
                                             "dblclick",
                                             "dragend",
                                             "dragenter",
                                             "dragleave",
                                             "dragover",
                                             "dragstart",
                                             "drop",
                                             "gotpointercapture",
                                             "input",
                                             "keydown",
                                             "keypress",
                                             "keyup",
                                             "lostpointercapture",
                                             "mousedown",
                                             "mouseenter",
                                             "mouseleave",
                                             "mouseout",
                                             "mouseover",
                                             "mouseup",
                                             "pointercancel",
                                             "pointerdown",
                                             "pointerenter",
                                             "pointerleave",
                                             "pointerout",
                                             "pointerover",
                                             "pointerup",
                                             "touchcancel",
                                             "touchend",
                                             "touchstart"};

enum { COUNTED_EVENTS = sizeof counted_events / sizeof *counted_events };

/* The counts of the page DOC, in the order above. */
static ZxValue *event_tally(ZxRuntime *r, Node *doc) {
  ZxValue tally = field(r, doc->self, "[[event counts]]");
  if (tally.type != ZX_ARRAY) {
    ZxValue none[COUNTED_EVENTS];
    for (int i = 0; i < COUNTED_EVENTS; i++) {
      none[i] = zx_number(0);
    }
    tally = zx_array(r, none, COUNTED_EVENTS);
    put(r, doc->self, "[[event counts]]", tally);
  }
  return tally.heap->items;
}

static void count_event(ZxRuntime *r, ZxValue target, ZxValue type) {
  Node *node = zx_userdata_data(target, &node_class);
  char name[24];
  if (!node || type.type != ZX_STRING || type.heap->length >= sizeof name) {
    return;
  }
  member_name(type, name);
  for (int i = 0; i < COUNTED_EVENTS; i++) {
    if (!strcmp(name, counted_events[i])) {
      ZxValue doc = tree_document(node);
      Node *page = node->html.type == HTML_DOCUMENT ? node
                   : doc.type == ZX_USERDATA        ? unwrap(doc)
                                                    : NULL;
      if (page) {
        event_tally(r, page)[i].number++;
      }
      return;
    }
  }
}

/* { counts: [[type, count], …], interactions } */
static ZxValue event_counts(ZxRuntime *r, Node *doc) {
  ZxValue out = zx_object(r, NULL, NULL, 0), list = zx_array(r, NULL, 0);
  double interactions = 0;
  for (int i = 0; i < COUNTED_EVENTS; i++) {
    double count = event_tally(r, doc)[i].number;
    ZxValue pair[] = {zx_utf8(r, counted_events[i]), zx_number(count)};
    push(r, list, zx_array(r, pair, 2));
    if (token_in("pointerup keyup", counted_events[i])) {
      interactions += count;
    }
  }
  put(r, out, "counts", list);
  put(r, out, "interactions", zx_number(interactions));
  return out;
}

static int dispatch_along(ZxRuntime *r, ZxValue target, ZxValue event,
                          ZxValue parents) {
  ZxValue state = event_state(r, event), *values = state.heap->items;
  EventPart part;
  int owner, other = event_slot((int)values[EVENT_CLASS].number, "relatedTarget", &part,
                                &owner);
  ZxValue related = other ? values[other] : zx_null();
  if (zx_truth(values[EVENT_TRUSTED])) {
    count_event(r, target, values[EVENT_TYPE]);
  }
  if (related.type == ZX_USERDATA && related.heap != target.heap &&
      seen_from(related, target).heap == target.heap) {
    return 1; /* It happens inside of the target. */
  }
  layout_touched(r);
  values[EVENT_RUNNING] = zx_boolean(1);
  ZxValue path = event_path(r, target, state, related), lost = zx_void();
  for (size_t i = 0; parents.type == ZX_ARRAY && i < parents.heap->length; i++) {
    push(r, path, parents.heap->items[i]);
    push(r, path, zx_void());
  }
  values[EVENT_PATH] = path;
  ZxValue live[] = {path, event, state, target, related, lost};
  ZxRoots roots = {r->roots, live, 6};
  r->roots = &roots;
  size_t length = path.heap->length;
  for (int capture = 1; capture >= 0; capture--) {
    for (size_t n = 0; n < length && !zx_truth(values[EVENT_STOPPED]); n += 2) {
      size_t i = capture ? length - 2 - n : n, seen = i;
      int inside = path.heap->items[i + 1].type != ZX_VOID;
      if (!capture && !inside && !zx_truth(values[EVENT_BUBBLES])) {
        continue;
      }
      while (path.heap->items[seen + 1].type == ZX_VOID) {
        seen -= 2;
      }
      values[EVENT_TARGET] = path.heap->items[seen + 1];
      values[EVENT_PHASE] = zx_number(inside ? 2 : capture ? 1 : 3);
      if (other) {
        values[other] = seen_from(related, path.heap->items[i]);
      }
      run_listeners(r, path.heap->items[i], event, state, capture, &live[5]);
    }
  }
  Node *last = zx_userdata_data(values[EVENT_TARGET], &node_class);
  if (last && tree_root(last)->shadow_host.type == ZX_USERDATA) {
    values[EVENT_TARGET] = zx_null(); /* It stays a secret of the shadow tree. */
    if (other) {
      values[other] = zx_null();
    }
  }
  values[EVENT_CURRENT] = zx_null();
  values[EVENT_PHASE] = zx_number(0);
  values[EVENT_PATH] = zx_void();
  int class = (int)values[EVENT_CLASS].number;
  if (event_class_is(class, "InputEvent")) {
    values[event_slot(class, "targetRanges", &part, &owner)] = zx_null();
  }
  values[EVENT_STOPPED] = values[EVENT_HALTED] = values[EVENT_RUNNING] = zx_boolean(0);
  r->roots = roots.parent;
  if (live[5].type != ZX_VOID) {
    zx_throw(r, live[5]);
  }
  return !zx_truth(values[EVENT_PREVENTED]);
}

static int dispatch_event(ZxRuntime *r, ZxValue target, ZxValue event) {
  return dispatch_along(r, target, event, zx_void());
}

/* Runs as a task: sends the event of FN to its target. */
static ZxValue event_task(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)args;
  (void)count;
  dispatch_event(r, fn.heap->items[0], fn.heap->items[1]);
  return zx_void();
}

static void queue_event(ZxRuntime *r, ZxValue target, ZxValue event) {
  ZxValue pair[] = {target, event};
  queue_task(r, zx_native_closure(r, event_task, pair, 2), zx_array(r, NULL, 0), 0, 0,
             0);
}

/* target.dispatchEvent(event) */
static ZxValue target_dispatch(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t count) {
  static const char *const type = "EventTarget", *const method = "dispatchEvent";
  need_arguments(r, type, method, count, 1);
  ZxValue state = event_state(r, args[0]);
  if (state.type != ZX_ARRAY) {
    failed(r, "TypeError", type, method, "parameter 1 is not of type 'Event'.");
  }
  ZxValue *values = state.heap->items;
  if (!zx_truth(values[EVENT_READY]) || zx_truth(values[EVENT_RUNNING])) {
    failed(r, "InvalidStateError", type, method,
           zx_truth(values[EVENT_RUNNING]) ? "The event is already being dispatched."
                                           : "The event provided is uninitialized.");
  }
  values[EVENT_TRUSTED] = zx_boolean(0);
  Node *node = zx_userdata_data(fn.heap->items[0], &node_class);
  if (node && event_class_is((int)values[EVENT_CLASS].number, "MouseEvent") &&
      zx_same_value(values[EVENT_TYPE], zx_utf8(r, "click"))) {
    return zx_boolean(send_click(r, node, args[0]));
  }
  return zx_boolean(dispatch_event(r, fn.heap->items[0], args[0]));
}

/* A method of EventTarget for TARGET. */
static ZxValue listener_method(ZxRuntime *r, ZxValue target, const char *name) {
  ZxValue pair[] = {target, zx_boolean(!strcmp(name, "removeEventListener"))};
  return zx_native_closure(
      r, !strcmp(name, "dispatchEvent") ? target_dispatch : event_listen, pair, 2);
}

/* Gives a global object the methods of its own, which work without a receiver. */
static void own_listener_methods(ZxRuntime *r, ZxValue target, ZxValue fields) {
  const char *ops[] = {"addEventListener", "removeEventListener", "dispatchEvent"};
  for (size_t i = 0; i < 3; i++) {
    put(r, fields, ops[i], listener_method(r, target, ops[i]));
  }
}

/* An object of the class NAME that takes events. */
static ZxValue target_object(ZxRuntime *r, const char *name) {
  ZxValue registry = zx_object(r, NULL, NULL, 0), fields = class_fields(r);
  ZxValue parent =
      fields.type == ZX_OBJECT ? class_prototype(r, fields, "EventTarget") : zx_void();
  if (parent.type == ZX_OBJECT) {
    return with_state(r, name, registry, parent);
  }
  ZxValue target = zx_object(r, NULL, NULL, 0);
  ZxValue args[] = {target, events_of(r)[EVENTS_KEY], zx_utf8(r, name), registry};
  zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_SET), args, 4);
  own_listener_methods(r, target, target);
  return target;
}

static ZxValue event_target(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)fn;
  (void)args;
  (void)count;
  return target_object(r, "EventTarget");
}

static int watcher_active(ZxValue active) {
  ZxValue data = active.heap->items[1];
  return zx_truth(active.heap->items[0]) &&
         (data.type != ZX_ARRAY || data.heap->items[SIGNAL_REASON].type == ZX_VOID);
}

static ZxValue watcher_call(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)args;
  (void)count;
  ZxValue watcher = fn.heap->items[0], active = fn.heap->items[1];
  int action = (int)fn.heap->items[2].number;
  if (!watcher_active(active)) {
    return zx_void();
  }
  if (action == 0) {
    dispatch_event(r, watcher, new_event(r, "Event", "cancel"));
    if (!watcher_active(active)) {
      return zx_void();
    }
  }
  active.heap->items[0] = zx_boolean(0);
  if (action != 2) {
    dispatch_event(r, watcher, new_event(r, "Event", "close"));
  }
  return zx_void();
}

static ZxValue close_watcher(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)fn;
  ZxValue signal =
      count && args[0].type == ZX_OBJECT ? field(r, args[0], "signal") : zx_void();
  ZxValue data = signal_data(r, signal);
  if (signal.type != ZX_VOID && data.type != ZX_ARRAY) {
    dom_exception(r, "TypeError", "Expected an AbortSignal");
  }
  ZxValue initial[] = {zx_boolean(1), data};
  ZxValue watcher = target_object(r, "CloseWatcher"), active = zx_array(r, initial, 2);
  const char *ops[] = {"requestClose", "close", "destroy"};
  for (int i = 0; i < 3; i++) {
    ZxValue items[] = {watcher, active, zx_number(i)};
    put(r, watcher, ops[i], zx_native_closure(r, watcher_call, items, 3));
  }
  return watcher;
}

static ZxValue element_constructor(ZxRuntime *, ZxValue, const ZxValue *, size_t);

static void init_events(ZxRuntime *r, ZxValue fields) {
  put(r, fields, "MessagePort", zx_native_closure(r, element_constructor, NULL, 0));
  put(r, fields, "AbortSignal", zx_native_closure(r, element_constructor, NULL, 0));
  put(r, fields, "EventTarget", zx_native_closure(r, event_target, NULL, 0));
  put(r, fields, "CloseWatcher", zx_native_closure(r, close_watcher, NULL, 0));
}

/* The classes of the events of a worker, which has them from its first script on. A
 * window makes its own when it needs them. */
static void worker_event_classes(ZxRuntime *r) {
  const char *const names[] = {"CustomEvent", "MessageEvent",  "ErrorEvent",
                               "CloseEvent",  "ProgressEvent", "PromiseRejectionEvent"};
  for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
    event_prototype(r, event_class_named(names[i]));
  }
}
