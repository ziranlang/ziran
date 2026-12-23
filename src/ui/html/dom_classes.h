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
  zx_call(r, zx_builtin(r, ZX_BUILTIN_OBJECT_DEFINE), args, 3);
}

static const char *class_parent(const char *name) {
  size_t length = strlen(name);
  if (token_in("PointerEvent DragEvent", name)) {
    return "MouseEvent";
  }
  if (length > 5 && !strcmp(name + length - 5, "Event")) {
    return "Event";
  }
  return token_in("AudioWorkletNode BroadcastChannel CloseWatcher EventSource "
                  "OfflineAudioContext SharedWorker WebSocket Worker",
                  name)
             ? "EventTarget"
             : NULL;
}

static void give_prototype(ZxRuntime *r, ZxValue constructor, ZxValue name) {
  ZxValue proto = zx_object(r, NULL, NULL, 0);
  define_hidden(r, proto, "constructor", constructor, 1);
  define_hidden(r, constructor, "prototype", proto, 0);
  define_hidden(r, constructor, "name", name, 0);
}

static void init_classes(ZxRuntime *r, ZxValue fields) {
  ZxValue parser = zx_builtin(r, ZX_BUILTIN_DOM_PARSER);
  if (field(r, parser, "prototype").type == ZX_VOID) {
    give_prototype(r, parser, zx_utf8(r, "DOMParser"));
  }
  ZxValue names = zx_call(r, zx_builtin(r, ZX_BUILTIN_OBJECT_KEYS), &fields, 1);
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
        link_parent(r, class_prototype(r, fields, name),
                    class_prototype(r, fields, class_parent(name)));
      }
    }
  }
}
