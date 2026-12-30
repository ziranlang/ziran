static ZxValue method(ZxRuntime *, Node *, ZxValue);
static ZxValue read_node(ZxRuntime *, Node *, const char *, ZxValue);
static int call_node(ZxRuntime *, Node *, const char *, const ZxValue *, size_t,
                     ZxValue *);
static ZxValue attr_method(ZxRuntime *, ZxValue, const char *, const ZxValue *, size_t);
static ZxValue selection_method(ZxRuntime *, ZxValue, const char *, const ZxValue *,
                                size_t);
static ZxValue walk_method(ZxRuntime *, ZxValue, const char *, const ZxValue *, size_t);
static ZxValue style_method(ZxRuntime *, ZxValue, const char *, const ZxValue *,
                            size_t);
static ZxValue sheets_method(ZxRuntime *, ZxValue, const char *, const ZxValue *,
                             size_t);
static ZxValue attributes_method(ZxRuntime *, ZxValue, const char *, const ZxValue *,
                                 size_t);
static ZxValue listener_method(ZxRuntime *, ZxValue, const char *);
static ZxValue hidden_state(ZxRuntime *, ZxValue);
static ZxValue event_method(ZxRuntime *, ZxValue, const char *, const ZxValue *,
                            size_t);

/* The prototypes of the classes that a page or a worker constructs with `new`. A
 * subclass inherits from them, and what the host makes itself has them too. */
static ZxValue class_fields(ZxRuntime *r) {
  ZxValue document = host_state(r).heap->items[0];
  if (document.type != ZX_USERDATA) {
    return host_state(r).heap->items[HOST_SCOPE];
  }
  ZxValue window = unwrap(document)->window;
  return window.type == ZX_USERDATA ? window.heap->items[0].heap->items[1] : zx_void();
}

static ZxValue class_prototype(ZxRuntime *r, ZxValue fields, const char *name) {
  ZxValue constructor = field(r, fields, name);
  return constructor.type == ZX_FUNCTION ? field(r, constructor, "prototype")
                                         : zx_void();
}

static void define_hidden(ZxRuntime *r, ZxValue object, const char *name, ZxValue value,
                          int changes) {
  ZxValue desc = zx_object(r, NULL, NULL, 0);
  ZxValue args[] = {object, zx_utf8(r, name), desc};
  put(r, desc, "value", value);
  put(r, desc, "writable", zx_boolean(changes));
  put(r, desc, "configurable", zx_boolean(changes || !strcmp(name, "name")));
  zx_call(r, zx_builtin(r, ZX_BUILTIN_PROPERTY_DEFINE), args, 3);
}

static const char *class_parent(const char *name) {
  if (!strcmp(name, "PerformanceNavigationTiming")) {
    return "PerformanceResourceTiming";
  }
  if (token_in("PerformanceMark PerformanceMeasure PerformanceResourceTiming", name)) {
    return "PerformanceEntry";
  }
  if (token_in("AudioContext OfflineAudioContext", name)) {
    return "BaseAudioContext";
  }
  if (token_in("AudioDestinationNode AudioWorkletNode", name)) {
    return "AudioNode";
  }
  if (token_in("XMLHttpRequest XMLHttpRequestUpload", name)) {
    return "XMLHttpRequestEventTarget";
  }
  if (!strcmp(name, "File")) {
    return "Blob";
  }
  if (!strcmp(name, "HTMLButtonElement")) {
    return "HTMLElement";
  }
  return token_in(
             "AbortSignal AudioNode BaseAudioContext BroadcastChannel CloseWatcher "
             "EventSource FileReader MessagePort Navigation NavigationHistoryEntry "
             "OffscreenCanvas Performance "
             "Screen ScreenOrientation VisualViewport SharedWorker VTTCue "
             "WebSocket Worker XMLHttpRequestEventTarget",
             name)
             ? "EventTarget"
             : NULL;
}

static ZxValue well_known(ZxRuntime *r, const char *name) {
  ZxValue text = zx_utf8(r, name);
  return zx_call(r, zx_builtin(r, ZX_BUILTIN_WELL_KNOWN_SYMBOL), &text, 1);
}

static void give_prototype(ZxRuntime *r, ZxValue constructor, ZxValue name) {
  ZxValue proto = zx_object(r, NULL, NULL, 0), live[] = {proto, constructor, name};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  define_hidden(r, proto, "constructor", constructor, 1);
  define_hidden(r, constructor, "prototype", proto, 0);
  define_hidden(r, constructor, "name", name, 0);
  /* `String(object)` then says "[object Event]". */
  ZxValue desc = zx_object(r, NULL, NULL, 0);
  ZxValue tag[] = {proto, well_known(r, "toStringTag"), desc};
  put(r, desc, "value", name);
  put(r, desc, "configurable", zx_boolean(1));
  zx_call(r, zx_builtin(r, ZX_BUILTIN_PROPERTY_DEFINE), tag, 3);
  r->roots = roots.parent;
}

static ZxValue own_function(ZxRuntime *r, ZxValue object, ZxValue key) {
  ZxValue pair[] = {object, key};
  ZxValue found = zx_call(r, zx_builtin(r, ZX_BUILTIN_OBJECT_DESCRIPTOR), pair, 2);
  return found.type == ZX_OBJECT ? field(r, found, "value") : zx_void();
}

/* A method of a prototype. The host's objects bring their own functions, which work
 * without a receiver; a class that overrides one reaches the original here. */
static ZxValue shared_method(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)count;
  ZxValue key = args[0], object = args[1].heap->items[0], found = zx_void();
  Node *node = zx_userdata_data(object, &node_class);
  char name[64];
  member_name(key, name);
  if (node && !strcmp(name, "toString")) {
    return link_part(r, node, "href");
  }
  int list = list_class(object);
  if (list >= 0 && list < STRING_MAP) {
    return (list == TOKEN_LIST ? token_method : list_method)(
        r, object, name, args[1].heap->items + 1, args[1].heap->length - 1);
  }
  if (list == DOM_RANGE || list == DOM_SELECTION || list == CARET_POSITION) {
    return selection_method(r, object, name, args[1].heap->items + 1,
                            args[1].heap->length - 1);
  }
  if (list == STYLE_DECLARATION) {
    return style_method(r, object, name, args[1].heap->items + 1,
                        args[1].heap->length - 1);
  }
  if (list > STYLE_DECLARATION) {
    return sheets_method(r, object, name, args[1].heap->items + 1,
                         args[1].heap->length - 1);
  }
  if (list >= NAMED_NODE_MAP) {
    return (list == NAMED_NODE_MAP ? attributes_method
            : list == ATTRIBUTE    ? attr_method
                                : walk_method)(r, object, name, args[1].heap->items + 1,
                                               args[1].heap->length - 1);
  }
  if (node) {
    ZxValue result;
    if (call_node(r, node, name, args[1].heap->items + 1, args[1].heap->length - 1,
                  &result)) {
      return result;
    }
    found = strcmp(name, "getSVGDocument")            ? read_node(r, node, name, key)
            : element_in(node, "iframe object embed") ? method(r, node, key)
                                                      : zx_void();
  } else if (object.type == ZX_OBJECT) {
    ZxValue state = hidden_state(r, object);
    if (state.type == ZX_ARRAY) {
      return event_method(r, state, name, args[1].heap->items + 1,
                          args[1].heap->length - 1);
    }
    found = state.type == ZX_OBJECT &&
                    token_in("addEventListener removeEventListener dispatchEvent", name)
                ? listener_method(r, object, name)
                : own_function(r, object, key);
  } else if (object.type == ZX_USERDATA) {
    found = field(r, object, name);
  }
  if (found.type != ZX_FUNCTION) {
    /* EventTarget operations belong to their defining window, even when
     * borrowed by a receiver in another frame. The child error constructor
     * is installed after the shared prototypes. */
    if (fn.heap->length) {
      ZxValue ctor = field(r, fn.heap->items[0], "TypeError");
      if (ctor.type == ZX_FUNCTION) {
        ZxValue message = zx_utf8(r, "Illegal invocation");
        zx_throw(r, zx_call(r, ctor, &message, 1));
      }
    }
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  return zx_call(r, found, args[1].heap->items + 1, args[1].heap->length - 1);
}

/* The function NAME for the prototype of a class of the host. */
static ZxValue shared_function(ZxRuntime *r, const char *name) {
  ZxValue data[] = {zx_native_closure(r, shared_method, NULL, 0), zx_utf8(r, name),
                    zx_utf8(r, name), zx_number(0)};
  return zx_call(r, zx_builtin(r, ZX_BUILTIN_RECEIVER_FUNCTION), data, 4);
}

static void share_methods(ZxRuntime *r, ZxValue proto, const char *names) {
  /* A worklet has no events. */
  while (proto.type == ZX_OBJECT && *names) {
    size_t length = strcspn(names, " ");
    char name[64];
    snprintf(name, sizeof name, "%.*s", (int)length, names);
    define_hidden(r, proto, name, shared_function(r, name), 1);
    names += length + (names[length] == ' ');
  }
}

/* The attributes of KEY in the first class that has it between PROTO and the host's
 * own prototype END, or nothing. */
static ZxValue class_descriptor(ZxRuntime *r, ZxValue proto, ZxValue end, ZxValue key) {
  while (proto.type == ZX_OBJECT && proto.heap != end.heap && zx_has(r, proto, key)) {
    ZxValue pair[] = {proto, key};
    ZxValue found = zx_call(r, zx_builtin(r, ZX_BUILTIN_OBJECT_DESCRIPTOR), pair, 2);
    if (found.type == ZX_OBJECT) {
      return found;
    }
    proto = zx_call(r, zx_builtin(r, ZX_BUILTIN_GET_PROTOTYPE_OF), &proto, 1);
  }
  return zx_void();
}

/* An object of a class that extends one of the host's: the functions that the class has
 * itself replace those of the object. */
static ZxValue derived_object(ZxRuntime *r, ZxValue target, ZxValue list,
                              ZxValue type) {
  ZxValue object = zx_call(r, target, list.heap->items, list.heap->length);
  if (object.type != ZX_OBJECT) {
    return object;
  }
  ZxRoots roots = {r->roots, &object, 1};
  r->roots = &roots;
  ZxValue proto = field(r, type, "prototype"), end = field(r, target, "prototype");
  ZxValue names = zx_call(r, zx_builtin(r, ZX_BUILTIN_PROPERTY_KEYS), &object, 1);
  for (size_t i = 0; i < names.heap->length; i++) {
    ZxValue key = names.heap->items[i];
    if (class_descriptor(r, proto, end, key).type != ZX_VOID) {
      zx_object_delete(r, object, key);
    }
  }
  r->roots = roots.parent;
  return object;
}

/* The names at the top of a script that starts, each with the functions that read and
 * write a let, const or class. If another script has one of these already, the script
 * does not start. */
static ZxValue declare_names(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  ZxValue names = fn.heap->items[0];
  for (size_t i = 0; i + 2 < count; i += 3) {
    if (zx_has(r, names, args[i])) {
      char *name = zx_to_utf8(r, args[i]), message[256];
      snprintf(message, sizeof message, "Identifier '%s' has already been declared",
               name);
      free(name);
      dom_exception(r, "SyntaxError", message);
    }
  }
  for (size_t i = 0; i + 2 < count; i += 3) {
    if (args[i + 1].type != ZX_VOID) {
      ZxValue desc = zx_object(r, NULL, NULL, 0), define[] = {names, args[i], desc};
      put(r, desc, "get", args[i + 1]);
      put(r, desc, "set", args[i + 2]);
      zx_call(r, zx_builtin(r, ZX_BUILTIN_PROPERTY_DEFINE), define, 3);
    }
  }
  return zx_void();
}

static void init_signal_interface(ZxRuntime *, ZxValue);

static void init_classes(ZxRuntime *r, ZxValue fields) {
  ZxValue shared =
      zx_call(r, zx_builtin(r, ZX_BUILTIN_OBJECT_CREATE), (ZxValue[]){zx_null()}, 1);
  define_hidden(r, fields, "[[Names]]", shared, 0);
  define_hidden(r, fields, "[[Declare]]",
                zx_native_closure(r, declare_names, &shared, 1), 0);
  ZxValue names = zx_call(r, zx_builtin(r, ZX_BUILTIN_PROPERTY_KEYS), &fields, 1);
  for (int link = 0; link < 2; link++) {
    for (size_t i = 0; i < names.heap->length; i++) {
      ZxValue key = names.heap->items[i], value = zx_get(r, fields, key);
      char name[64];
      member_name(key, name);
      if (value.type != ZX_FUNCTION ||
          token_in("Array Function Location Symbol Window", name) ||
          !zx_truth(zx_call(r, zx_builtin(r, ZX_BUILTIN_IS_CONSTRUCTOR), &value, 1))) {
        continue;
      }
      if (!link) {
        if (field(r, value, "prototype").type != ZX_VOID) {
          continue; /* The language's own, such as Error. */
        }
        give_prototype(r, value, key);
      } else if (class_parent(name)) {
        ZxValue parent = field(r, fields, class_parent(name));
        link_parent(r, class_prototype(r, fields, name), field(r, parent, "prototype"));
        ZxValue pair[] = {value, parent};
        zx_call(r, zx_builtin(r, ZX_BUILTIN_PARENT_SET), pair, 2);
      }
    }
  }
  if (field(r, fields, "EventTarget").type == ZX_FUNCTION) {
    share_methods(r, class_prototype(r, fields, "MessagePort"),
                  "postMessage start close");
    init_signal_interface(r, fields);
  }
  ZxValue proto = class_prototype(r, fields, "EventTarget");
  if (proto.type == ZX_OBJECT) {
    const char *ops[] = {"addEventListener", "removeEventListener", "dispatchEvent"};
    for (int i = 0; i < 3; i++) {
      ZxValue key = zx_utf8(r, ops[i]);
      ZxValue data[] = {zx_native_closure(r, shared_method, &fields, 1), key, key,
                        zx_number(i == 2 ? 1 : 2)};
      define_hidden(r, proto, ops[i],
                    zx_call(r, zx_builtin(r, ZX_BUILTIN_RECEIVER_FUNCTION), data, 4),
                    1);
    }
  }
}
