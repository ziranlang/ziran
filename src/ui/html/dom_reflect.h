/* WindowProxy and Location have immutable prototypes. Each accessor captures
 * its owner, ordinary properties, descriptor flags and per-realm prototype.
 * Their object internal methods keep the original receiver and origin checks. */
static int cross_origin_window(ZxRuntime *r, Node *doc) {
  Node *active = zx_userdata_data(host_state(r).heap->items[0], &node_class);
  return active != doc && (doc->isolated || (active && active->isolated));
}

static const char window_members[] =
    "window self globalThis frames document frameElement parent top closed length "
    "innerWidth innerHeight scrollY pageYOffset";
static const char cross_members[] =
    "self window frames parent top closed length then postMessage";
static const char location_members[] = "href origin hash search pathname host hostname "
                                       "port protocol ancestorOrigins toString toJSON";

enum {
  PROPERTY_WRITE = 1,
  PROPERTY_ENUM = 2,
  PROPERTY_CONFIG = 4,
  PROPERTY_DEFAULT = 7
};

static int property_flags(ZxRuntime *r, ZxValue descriptors, ZxValue key) {
  ZxValue flags = zx_get(r, descriptors, key);
  return flags.type == ZX_NUMBER ? (int)flags.number : PROPERTY_DEFAULT;
}

static void write_expando(ZxRuntime *r, ZxValue accessor, ZxValue key, ZxValue value) {
  if (property_flags(r, accessor.heap->items[2], key) & PROPERTY_WRITE) {
    zx_set(r, accessor.heap->items[1], key, value);
  }
}

static int define_expando(ZxRuntime *r, ZxValue accessor, ZxValue key, ZxValue desc) {
  ZxValue fields = accessor.heap->items[1], descriptors = accessor.heap->items[2];
  if (desc.type != ZX_OBJECT) {
    dom_exception(r, "TypeError", "expected a property descriptor");
  }
  if (zx_has(r, desc, zx_utf8(r, "get")) || zx_has(r, desc, zx_utf8(r, "set"))) {
    zx_error("accessor property definitions are unsupported");
  }
  int present = zx_has(r, fields, key);
  int flags = present ? property_flags(r, descriptors, key) : 0;
  int next = flags;
  const char *const names[] = {"writable", "enumerable", "configurable"};
  for (unsigned i = 0; i < 3; i++) {
    ZxValue attr = zx_utf8(r, names[i]);
    if (zx_has(r, desc, attr)) {
      next = (next & ~(1 << i)) | (zx_truth(zx_get(r, desc, attr)) << i);
    }
  }
  ZxValue old = zx_get(r, fields, key);
  ZxValue value = zx_has(r, desc, zx_utf8(r, "value")) ? field(r, desc, "value") : old;
  if (present && !(flags & PROPERTY_CONFIG)) {
    if (((next ^ flags) & (PROPERTY_ENUM | PROPERTY_CONFIG)) ||
        (!(flags & PROPERTY_WRITE) &&
         ((next & PROPERTY_WRITE) || !zx_same_value(value, old)))) {
      return 0;
    }
  }
  zx_set(r, descriptors, key, zx_number(next));
  zx_set(r, fields, key, value);
  return 1;
}

static ZxValue reflect_keys(ZxRuntime *r, const char *members, ZxValue fields) {
  ZxValue result = zx_array(r, NULL, 0);
  while (*members) {
    size_t length = strcspn(members, " ");
    push(r, result, zx_utf8_bytes(r, members, length));
    members += length;
    members += strspn(members, " ");
  }
  if (fields.type == ZX_OBJECT) {
    for (size_t i = 0; i < fields.heap->length; i++) {
      push(r, result, fields.heap->keys[i]);
    }
  }
  return result;
}

static ZxValue reflected_getter(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  ZxValue target = fn.heap->items[0];
  if (count && (args[0].type != ZX_USERDATA ||
                args[0].heap->userdata_class != target.heap->userdata_class)) {
    dom_exception(r, "TypeError", "incompatible receiver");
  }
  return zx_get(r, count ? args[0] : target, fn.heap->items[1]);
}

static ZxValue cached_getter(ZxRuntime *r, ZxValue target, ZxValue key) {
  ZxValue descriptors = target.heap->items[0].heap->items[2];
  ZxValue getter = zx_get(r, descriptors, key);
  if (getter.type != ZX_FUNCTION) {
    ZxValue captures[] = {target, key, zx_object(r, NULL, NULL, 0)};
    getter = zx_native_closure(r, reflected_getter, captures, 3);
    getter.heap->function_properties = getter.heap->items + 2;
    put(r, captures[2], "call", getter);
    zx_set(r, descriptors, key, getter);
  }
  return getter;
}

static int late_member(const char *);

/* The object operations of a WindowProxy or Location. */
static ZxValue window_operation(ZxRuntime *r, int operation, const ZxValue *args,
                                size_t count) {
  ZxValue target = args[0];
  int window = !strcmp(target.heap->userdata_class->name, "Window");
  ZxValue accessor = target.heap->items[0];
  ZxValue fields = accessor.heap->items[1];
  int isolated = window && cross_origin_window(r, unwrap(accessor.heap->items[0]));
  const char *members = isolated ? cross_members
                        : window ? window_members
                                 : location_members;
  if (operation == ZX_OPERATION_OWN_KEYS) {
    return reflect_keys(r, members, isolated ? zx_void() : fields);
  }
  if (operation >= ZX_OPERATION_PARENT &&
      operation <= ZX_OPERATION_PREVENT_EXTENSIONS) {
    ZxValue proto = isolated ? zx_null() : accessor.heap->items[3];
    if (operation == ZX_OPERATION_PARENT) {
      return proto;
    }
    if (operation == ZX_OPERATION_SET_PARENT) {
      return zx_boolean(count > 1 && zx_same_value(args[1], proto));
    }
    return zx_boolean(operation == ZX_OPERATION_EXTENSIBLE);
  }
  if (operation == ZX_OPERATION_CALL || operation == ZX_OPERATION_CONSTRUCT) {
    dom_exception(r, "TypeError", "a window is not callable");
  }
  ZxValue key = zx_text(r, count > 1 ? args[1] : zx_void());
  ZxValue value = count > 2 ? args[2] : zx_void();
  char name[64];
  member_name(key, name);
  int intrinsic = token_in(members, name);
  int changes = operation == ZX_OPERATION_SET || operation == ZX_OPERATION_DEFINE ||
                operation == ZX_OPERATION_DELETE;
  if (isolated && (!intrinsic || changes)) {
    dom_exception(r, "SecurityError", "sandboxed frame has an opaque origin");
  }
  if (operation == ZX_OPERATION_GET) {
    return zx_get(r, target, key);
  }
  if (operation == ZX_OPERATION_HAS) {
    return zx_boolean(intrinsic || zx_has(r, fields, key) ||
                      (window && (late_member(name) || zx_has(r, target, key))));
  }
  int flags =
      intrinsic ? PROPERTY_ENUM : property_flags(r, accessor.heap->items[2], key);
  if (operation == ZX_OPERATION_OWN_PROPERTY) {
    if (!intrinsic && !zx_has(r, fields, key)) {
      if (!window || !late_member(name)) {
        return zx_void();
      }
      value = zx_get(r, target, key); /* This makes it. */
      flags = property_flags(r, accessor.heap->items[2], key);
    }
    ZxValue desc = zx_object(r, NULL, NULL, 0);
    if (intrinsic && !token_in("postMessage then toString toJSON", name)) {
      put(r, desc, "get", cached_getter(r, target, key));
      put(r, desc, "set", zx_void());
    } else {
      put(r, desc, "value", zx_get(r, target, key));
      put(r, desc, "writable", zx_boolean(flags & PROPERTY_WRITE));
    }
    put(r, desc, "enumerable", zx_boolean(flags & PROPERTY_ENUM));
    put(r, desc, "configurable", zx_boolean(flags & PROPERTY_CONFIG));
    return desc;
  }
  if (operation == ZX_OPERATION_SET) {
    if (!(flags & PROPERTY_WRITE) && !(!window && token_in("href hash", name))) {
      return zx_boolean(0);
    }
    zx_set(r, target, key, value);
    return zx_boolean(1);
  }
  if (operation == ZX_OPERATION_DELETE) {
    if (!(flags & PROPERTY_CONFIG)) {
      return zx_boolean(0);
    }
    zx_object_delete(r, fields, key);
    zx_object_delete(r, accessor.heap->items[2], key);
    return zx_boolean(1);
  }
  return zx_boolean(!intrinsic && define_expando(r, accessor, key, value));
}

static int element_construct(ZxRuntime *, ZxValue, ZxValue, ZxValue *);
static int style_operation(ZxRuntime *, int, const ZxValue *, size_t, ZxValue *);
static int sheets_operation(ZxRuntime *, int, const ZxValue *, size_t, ZxValue *);
static Node *active_document(ZxRuntime *);
static int node_class_of(Node *);
static const char *class_name_of(Node *);
static ZxValue node_prototype(ZxRuntime *, Node *, int);
static ZxValue derived_object(ZxRuntime *, ZxValue, ZxValue, ZxValue);

/* The prototype of an object of the host, or nothing. */
static ZxValue object_parent(ZxRuntime *r, ZxValue object) {
  Node *node = zx_userdata_data(object, &node_class);
  if (list_class(object) >= 0) {
    return list_prototype(r, object);
  }
  return object.heap->items[1].type != ZX_VOID || !node
             ? object.heap->items[1]
             : node_prototype(r, active_document(r), node_class_of(node));
}

static int host_object_method(ZxRuntime *r, int operation, const ZxValue *args,
                              size_t count, ZxValue *result) {
  if (operation == ZX_OPERATION_CONSTRUCT && args[0].type == ZX_FUNCTION) {
    if (element_construct(r, args[0], args[2], result)) {
      return 1;
    }
    if (args[0].heap == args[2].heap) {
      return 0;
    }
    *result = derived_object(r, args[0], args[1], args[2]);
    return 1;
  }
  if (args[0].type != ZX_USERDATA) {
    return 0;
  }
  const char *name = args[0].heap->userdata_class->name;
  if (strcmp(name, "Window") && strcmp(name, "Location")) {
    if (args[0].heap->builtin != ZX_USERDATA_ACCESSOR) {
      return 0;
    }
    if (operation == ZX_OPERATION_PARENT) {
      *result = object_parent(r, args[0]);
      return result->type != ZX_VOID;
    }
    int list = list_class(args[0]);
    if (list == STYLE_DECLARATION) {
      return style_operation(r, operation, args, count, result);
    }
    if (list > STYLE_DECLARATION) {
      return sheets_operation(r, operation, args, count, result);
    }
    return list < 0 || list >= ATTRIBUTE
               ? 0
               : (list == STRING_MAP ? dataset_operation
                  : list == NAMED_NODE_MAP
                      ? attributes_operation
                      : list_operation)(r, operation, args, count, result);
  }
  *result = window_operation(r, operation, args, count);
  return 1;
}

static ZxValue illegal_constructor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                   size_t count) {
  (void)fn;
  (void)args;
  (void)count;
  dom_exception(r, "TypeError", "Illegal constructor");
}

/* Whether a value is a window or a location of any document; FN holds one. */
static ZxValue host_instance(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                             size_t count) {
  (void)r;
  return zx_boolean(count && args[0].type == ZX_USERDATA &&
                    !strcmp(args[0].heap->userdata_class->name,
                            fn.heap->items[0].heap->userdata_class->name));
}

static void init_host_constructors(ZxRuntime *r, ZxValue fields, ZxValue window) {
  ZxValue targets[] = {window, field(r, fields, "location")};
  for (size_t i = 0; i < 2; i++) {
    ZxValue props = zx_object(r, NULL, NULL, 0);
    ZxValue ctor = zx_native_closure(r, illegal_constructor, &props, 1);
    ctor.heap->function_properties = ctor.heap->items;
    ZxValue proto = targets[i].heap->items[0].heap->items[3];
    put(r, props, "name", zx_utf8(r, targets[i].heap->userdata_class->name));
    put(r, props, "prototype", proto);
    put(r, props, "@@hasInstance", zx_native_closure(r, host_instance, &targets[i], 1));
    put(r, proto, "constructor", ctor);
    ZxValue parent[] = {targets[i].heap->items[0].heap->items[1], proto};
    zx_call(r, zx_builtin(r, ZX_BUILTIN_PARENT_SET), parent, 2);
    put(r, fields, targets[i].heap->userdata_class->name, ctor);
  }
}
