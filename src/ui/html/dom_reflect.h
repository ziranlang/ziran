/* WindowProxy and Location have immutable prototypes. Each accessor captures
 * its owner, ordinary properties, descriptor flags and per-realm prototype.
 * Reflected access still goes through the original receiver and origin checks. */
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
         ((next & PROPERTY_WRITE) || !zx_truth(zx_binary(r, 6, value, old))))) {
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

static ZxValue reflect_call(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  char op[64];
  member_name(fn.heap->items[0], op);
  ZxValue target = count ? args[0] : zx_void();
  const ZxClass *cls = target.type == ZX_USERDATA ? target.heap->userdata_class : NULL;
  int window = cls && !strcmp(cls->name, "Window");
  int location = cls && !strcmp(cls->name, "Location");
  if (!window && !location && target.type != ZX_OBJECT && target.type != ZX_ARRAY) {
    dom_exception(r, "TypeError", "unsupported reflection target");
  }
  ZxValue accessor = window || location ? target.heap->items[0] : zx_void();
  ZxValue fields = window || location ? accessor.heap->items[1] : target;
  int isolated = window && cross_origin_window(r, unwrap(accessor.heap->items[0]));
  const char *members = isolated   ? cross_members
                        : window   ? window_members
                        : location ? location_members
                                   : "";
  if (!strcmp(op, "ownKeys")) {
    if (target.type == ZX_ARRAY) {
      ZxValue result = zx_array(r, NULL, 0);
      for (size_t i = 0; i < target.heap->length; i++) {
        push(r, result, zx_text(r, zx_number((double)i)));
      }
      push(r, result, zx_utf8(r, "length"));
      return result;
    }
    return reflect_keys(r, members, isolated ? zx_void() : fields);
  }
  if (token_in("setPrototypeOf getPrototypeOf preventExtensions isExtensible", op)) {
    if (!window && !location) {
      zx_error("ordinary object prototype and extensibility changes are unsupported");
    }
    ZxValue proto = isolated ? zx_null() : accessor.heap->items[3];
    if (!strcmp(op, "getPrototypeOf")) {
      return proto;
    }
    if (!strcmp(op, "setPrototypeOf")) {
      return zx_boolean(count > 1 && zx_truth(zx_binary(r, 6, args[1], proto)));
    }
    return zx_boolean(!strcmp(op, "isExtensible"));
  }
  ZxValue key = zx_text(r, count > 1 ? args[1] : zx_void());
  ZxValue value = count > 2 ? args[2] : zx_void();
  char name[64];
  member_name(key, name);
  int intrinsic = token_in(members, name);
  if (isolated && (!intrinsic || token_in("set defineProperty deleteProperty", op))) {
    dom_exception(r, "SecurityError", "sandboxed frame has an opaque origin");
  }
  if (!strcmp(op, "get")) {
    return zx_get(r, target, key);
  }
  if (!strcmp(op, "has")) {
    return zx_boolean(intrinsic || zx_has(r, fields, key) ||
                      (window && zx_has(r, target, key)));
  }
  int flags = intrinsic            ? PROPERTY_ENUM
              : window || location ? property_flags(r, accessor.heap->items[2], key)
                                   : PROPERTY_DEFAULT;
  if (!strcmp(op, "getOwnPropertyDescriptor")) {
    if (!intrinsic && !zx_has(r, fields, key)) {
      return zx_void();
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
  if (!strcmp(op, "set")) {
    if (!(flags & PROPERTY_WRITE) && !(location && token_in("href hash", name))) {
      return zx_boolean(0);
    }
    zx_set(r, target, key, value);
    return zx_boolean(1);
  }
  if (!strcmp(op, "deleteProperty")) {
    if (!(flags & PROPERTY_CONFIG)) {
      return zx_boolean(0);
    }
    zx_object_delete(r, fields, key);
    if (window || location) {
      zx_object_delete(r, accessor.heap->items[2], key);
    }
    return zx_boolean(1);
  }
  if (!window && !location) {
    zx_error("ordinary object property descriptors are unsupported");
  }
  return zx_boolean(!intrinsic && define_expando(r, accessor, key, value));
}

static ZxValue illegal_constructor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                   size_t count) {
  (void)fn;
  (void)args;
  (void)count;
  dom_exception(r, "TypeError", "Illegal constructor");
}

static void init_reflection(ZxRuntime *r, ZxValue fields, ZxValue window) {
  ZxValue reflect = zx_object(r, NULL, NULL, 0);
  const char *const methods[] = {"get",
                                 "set",
                                 "has",
                                 "getOwnPropertyDescriptor",
                                 "ownKeys",
                                 "defineProperty",
                                 "deleteProperty",
                                 "getPrototypeOf",
                                 "setPrototypeOf",
                                 "isExtensible",
                                 "preventExtensions"};
  for (size_t i = 0; i < sizeof methods / sizeof *methods; i++) {
    ZxValue name = zx_utf8(r, methods[i]);
    zx_set(r, reflect, name, zx_native_closure(r, reflect_call, &name, 1));
  }
  put(r, fields, "Reflect", reflect);
  ZxValue object = zx_object(r, NULL, NULL, 0);
  put(r, object, "getOwnPropertyDescriptor",
      field(r, reflect, "getOwnPropertyDescriptor"));
  put(r, fields, "Object", object);
  ZxValue targets[] = {window, field(r, fields, "location")};
  for (size_t i = 0; i < 2; i++) {
    ZxValue props = zx_object(r, NULL, NULL, 0);
    ZxValue ctor = zx_native_closure(r, illegal_constructor, &props, 1);
    ctor.heap->function_properties = ctor.heap->items;
    ZxValue proto = targets[i].heap->items[0].heap->items[3];
    put(r, props, "prototype", proto);
    put(r, proto, "constructor", ctor);
    put(r, fields, targets[i].heap->userdata_class->name, ctor);
  }
}
