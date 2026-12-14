/* Both an ordinary proxy and a callable proxy own the same pair of strong
 * references. Revocation releases the pair, including for existing closures. */
typedef struct {
  ZxValue target, handler;
  /* Revocation clears the references, but does not remove [[Construct]]. */
  int constructible;
} ProxyData;

static void proxy_trace(void *data, void (*mark)(ZxValue)) {
  ProxyData *state = data;
  mark(state->target);
  mark(state->handler);
}

static const ZxClass proxy_class = {"Proxy", free, proxy_trace};

static ProxyData *proxy_data(ZxValue proxy) {
  if (proxy.type == ZX_FUNCTION && proxy.heap->builtin == ZX_HEAP_NATIVE &&
      proxy.heap->function_properties) {
    proxy = *proxy.heap->function_properties;
  }
  return zx_userdata_data(proxy, &proxy_class);
}

static ZxValue revoke_proxy(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  (void)r;
  (void)args;
  (void)n;
  ZxValue *proxy = fn.heap->items;
  if (proxy->type != ZX_VOID) {
    ProxyData *state = proxy_data(*proxy);
    *proxy = state->target = state->handler = zx_void();
  }
  return zx_void();
}

static ZxValue proxy_access(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  (void)fn;
  ZxValue result = reflection_builtin(
      r, n == 3 ? ZX_BUILTIN_REFLECT_SET : ZX_BUILTIN_REFLECT_GET, args, n);
  if (n == 3 && !zx_truth(result)) {
    property_error(r, "proxy rejected assignment");
  }
  return result;
}

static ZxValue proxy_invoke(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  ZxValue params[] = {fn, zx_void(), zx_array(r, args, n)};
  return proxy_reflect(r, ZX_BUILTIN_REFLECT_APPLY, params, 3);
}

/* The public constructor has no prototype property. Keep it separate from
 * the implicit construction builtin used by older images. */
static ZxValue proxy_constructor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                 size_t n) {
  (void)fn;
  (void)args;
  (void)n;
  property_error(r, "Proxy requires new");
}

static ZxValue proxy_intrinsic(ZxRuntime *r) {
  ZxValue ctor = zx_native_closure(r, proxy_constructor, NULL, 0);
  put_field(r, r->prototypes, zx_utf8(r, "ProxyConstructor"), ctor);
  ZxValue fields = function_fields(r, ctor, 1);
  builtin_field(r, fields, "length", zx_number(2), PROP_CONFIG);
  builtin_field(r, fields, "name", zx_utf8(r, "Proxy"), PROP_CONFIG);
  builtin_field(r, fields, "revocable", zx_builtin(r, ZX_BUILTIN_REVOCABLE),
                PROP_WRITE | PROP_CONFIG);
  return ctor;
}

static ZxValue proxy_new(ZxRuntime *r, int id, const ZxValue *args, size_t n) {
  if (n < 2 || !proxy_object(args[0]) || !proxy_object(args[1])) {
    property_error(r, "invalid proxy target or handler");
  }
  ProxyData *state = allocate(sizeof *state);
  state->target = args[0];
  state->handler = args[1];
  state->constructible = is_constructor(r, args[0]);
  ZxValue proxy =
      zx_userdata(r, &proxy_class, state, zx_native_closure(r, proxy_access, NULL, 0));
  if (args[0].type == ZX_FUNCTION) {
    proxy = zx_native_closure(r, proxy_invoke, &proxy, 1);
    proxy.heap->function_properties = proxy.heap->items;
  }
  if (id == ZX_BUILTIN_PROXY) {
    return proxy;
  }
  ZxValue keys[] = {zx_utf8(r, "proxy"), zx_utf8(r, "revoke")};
  ZxValue revoke = zx_native_closure(r, revoke_proxy, &proxy, 1);
  ZxValue fields = function_fields(r, revoke, 1);
  builtin_field(r, fields, "length", zx_number(0), PROP_CONFIG);
  builtin_field(r, fields, "name", zx_utf8(r, ""), PROP_CONFIG);
  ZxValue values[] = {proxy, revoke};
  return zx_object(r, keys, values, 2);
}

static int has_key(ZxValue keys, ZxValue key, size_t length) {
  for (size_t i = 0; i < length; i++) {
    if (equal(keys.heap->items[i], key)) {
      return 1;
    }
  }
  return 0;
}

static void validate_keys(ZxRuntime *r, ZxValue target, ZxValue result) {
  if (result.type != ZX_ARRAY) {
    property_error(r, "ownKeys must return a list of keys");
  }
  size_t count = result.heap->length;
  for (size_t i = 0; i < count; i++) {
    ZxValue key = result.heap->items[i];
    if ((key.type != ZX_STRING && !zx_is_symbol(key)) || has_key(result, key, i)) {
      property_error(r, "invalid or duplicate proxy key");
    }
  }
  ZxValue keys = all_keys(r, target);
  if (!extensible(r, target) && count != keys.heap->length) {
    property_error(r, "inconsistent proxy key count");
  }
  for (size_t i = 0; i < keys.heap->length; i++) {
    ZxValue key = keys.heap->items[i];
    if (has_key(result, key, count)) {
      continue;
    }
    ZxValue desc = get_descriptor(r, target, key);
    if (!extensible(r, target) || !zx_truth(read_field(r, desc, "configurable"))) {
      property_error(r, "proxy omitted a required key");
    }
  }
}

static ZxValue check_trap_result(ZxRuntime *r, int id, ZxValue *params,
                                 ZxValue result) {
  ZxValue target = params[0], key = params[1];
  int success = zx_truth(result);
  if (id == ZX_BUILTIN_REFLECT_APPLY) {
    return result;
  }
  if (id == ZX_BUILTIN_REFLECT_CONSTRUCT) {
    if (!proxy_object(result)) {
      property_error(r, "construct trap must return an object");
    }
    return result;
  }
  if (id == ZX_BUILTIN_REFLECT_KEYS) {
    validate_keys(r, target, result);
    return result;
  }
  if (id == ZX_BUILTIN_REFLECT_PROTOTYPE) {
    if ((result.type != ZX_NULL && !proxy_object(result)) ||
        (!extensible(r, target) &&
         !equal(result,
                reflection_builtin(r, ZX_BUILTIN_REFLECT_PROTOTYPE, &target, 1)))) {
      property_error(r, "invalid prototype trap result");
    }
    return result;
  }
  if (id == ZX_BUILTIN_REFLECT_SET_PROTOTYPE || id == ZX_BUILTIN_REFLECT_EXTENSIBLE ||
      id == ZX_BUILTIN_REFLECT_PREVENT) {
    if ((id == ZX_BUILTIN_REFLECT_EXTENSIBLE && success != extensible(r, target)) ||
        (id == ZX_BUILTIN_REFLECT_PREVENT && success && extensible(r, target)) ||
        (id == ZX_BUILTIN_REFLECT_SET_PROTOTYPE && success && !extensible(r, target) &&
         !equal(key,
                reflection_builtin(r, ZX_BUILTIN_REFLECT_PROTOTYPE, &target, 1)))) {
      property_error(r, "proxy violates target extensibility");
    }
    return zx_boolean(success);
  }
  if ((id == ZX_BUILTIN_REFLECT_DEFINE || id == ZX_BUILTIN_REFLECT_DELETE) &&
      !success) {
    return zx_boolean(0);
  }
  if (id == ZX_BUILTIN_REFLECT_DESCRIPTOR && result.type != ZX_VOID &&
      !proxy_object(result)) {
    property_error(r, "expected a property descriptor object");
  }
  ZxValue desc = get_descriptor(r, target, key);
  int exists = desc.type != ZX_VOID;
  int fixed = exists && !zx_truth(read_field(r, desc, "configurable"));
  if (id == ZX_BUILTIN_REFLECT_DESCRIPTOR || id == ZX_BUILTIN_REFLECT_DEFINE) {
    if (id == ZX_BUILTIN_REFLECT_DESCRIPTOR && result.type == ZX_VOID) {
      if (fixed || (exists && !extensible(r, target))) {
        property_error(r, "cannot hide a protected property");
      }
      return result;
    }
    /* Read a trap's descriptor only once. Complete missing attributes before
     * checking the reported property against the actual target. */
    ZxValue live[] = {desc, params[2], zx_object(r, NULL, NULL, 0), zx_void()};
    ZxRoots roots = {r->roots, live, 4};
    r->roots = &roots;
    int can_extend = extensible(r, target);
    if (id == ZX_BUILTIN_REFLECT_DESCRIPTOR) {
      live[1] = convert_descriptor(r, result);
      live[3] = zx_object(r, NULL, NULL, 0);
      apply_descriptor(r, live[3], key, live[1]);
      live[3] = get_descriptor(r, live[3], key);
      live[1] = live[3];
    }
    if (exists) {
      apply_descriptor(r, live[2], key, live[0]);
    }
    if ((!exists && !can_extend) || !apply_descriptor(r, live[2], key, live[1])) {
      property_error(r, "incompatible proxy descriptor");
    }
    if (!fixed && own_field(r, live[1], zx_utf8(r, "configurable")) &&
        !zx_truth(read_field(r, live[1], "configurable"))) {
      property_error(r, "cannot report a new non-configurable property");
    }
    /* A trap can only report the writable-to-read-only transition after
     * making it on the non-configurable target property itself. */
    ZxValue writable = zx_utf8(r, "writable");
    if (fixed && zx_truth(raw_field(r, desc, writable)) &&
        own_field(r, live[1], writable) && !zx_truth(raw_field(r, live[1], writable))) {
      property_error(r, "cannot report a writable target property as read-only");
    }
    r->roots = roots.parent;
    return id == ZX_BUILTIN_REFLECT_DEFINE ? zx_boolean(1) : live[3];
  }
  if ((id == ZX_BUILTIN_REFLECT_HAS && !success) ||
      (id == ZX_BUILTIN_REFLECT_DELETE && success)) {
    if (fixed || (exists && !extensible(r, target))) {
      property_error(r, "cannot conceal a protected property");
    }
  }
  if (fixed &&
      (id == ZX_BUILTIN_REFLECT_GET || (id == ZX_BUILTIN_REFLECT_SET && success))) {
    int get = id == ZX_BUILTIN_REFLECT_GET;
    if (has_field(r, desc, "value")) {
      if (!zx_truth(read_field(r, desc, "writable")) &&
          !same_value(read_field(r, desc, "value"), get ? result : params[2])) {
        property_error(r, "inconsistent value for immutable property");
      }
    } else if (read_field(r, desc, get ? "get" : "set").type == ZX_VOID &&
               (!get || result.type != ZX_VOID)) {
      property_error(r, "missing accessor on non-configurable property");
    }
  }
  return id == ZX_BUILTIN_REFLECT_GET ? result : zx_boolean(success);
}

static ZxValue proxy_reflect(ZxRuntime *r, int id, const ZxValue *args, size_t n) {
  ProxyData *state = proxy_data(args[0]);
  if (state->handler.type == ZX_VOID) {
    property_error(r, "operation on a revoked proxy");
  }
  ZxValue live[] = {state->target,  zx_void(), zx_void(), zx_void(),
                    state->handler, zx_void(), zx_void()};
  ZxRoots roots = {r->roots, live, 7};
  r->roots = &roots;
  for (size_t i = 1; i < n && i < 4; i++) {
    live[i] = args[i];
  }
  if (id == ZX_BUILTIN_REFLECT_GET || id == ZX_BUILTIN_REFLECT_SET ||
      id == ZX_BUILTIN_REFLECT_HAS || id == ZX_BUILTIN_REFLECT_DELETE ||
      id == ZX_BUILTIN_REFLECT_DESCRIPTOR || id == ZX_BUILTIN_REFLECT_DEFINE) {
    live[1] = property_key(r, live[1]);
  }
  if ((id == ZX_BUILTIN_REFLECT_GET && n == 2) ||
      (id == ZX_BUILTIN_REFLECT_SET && n == 3) ||
      (id == ZX_BUILTIN_REFLECT_CONSTRUCT && n == 2)) {
    live[n++] = args[0];
  }
  const char *name = id == ZX_BUILTIN_REFLECT_CONSTRUCT
                         ? "construct"
                         : reflect_names[id - ZX_BUILTIN_REFLECT_GET];
  live[5] = read_field(r, live[4], name);
  if (live[5].type == ZX_VOID || live[5].type == ZX_NULL) {
    live[6] = id == ZX_BUILTIN_REFLECT_DEFINE
                  ? zx_boolean(apply_descriptor(r, live[0], live[1], live[2]))
                  : reflect_operation(r, id, live, n);
  } else {
    if (live[5].type != ZX_FUNCTION) {
      property_error(r, "non-callable proxy trap");
    }
    size_t arity = id == ZX_BUILTIN_REFLECT_GET || id == ZX_BUILTIN_REFLECT_CONSTRUCT
                       ? 3
                   : id == ZX_BUILTIN_REFLECT_SET ? 4
                                                  : n;
    if (id == ZX_BUILTIN_REFLECT_DEFINE) {
      /* Keep the internal descriptor separate from the trap's mutable copy. */
      ZxValue spec = live[2];
      live[2] = zx_object(r, spec.heap->keys, spec.heap->items, spec.heap->length);
      live[6] = invoke_with_receiver(r, live[5], live[4], live, arity);
      live[2] = spec;
    } else {
      live[6] = invoke_with_receiver(r, live[5], live[4], live, arity);
    }
    live[6] = check_trap_result(r, id, live, live[6]);
  }
  r->roots = roots.parent;
  return live[6];
}

/* OrdinarySetWithOwnDescriptor uses the receiver's internal methods, even
 * when the proxy supplying the receiver has no set trap of its own. */
static int write_proxy_receiver(ZxRuntime *r, ZxValue receiver, ZxValue key,
                                ZxValue value) {
  ZxValue current = get_descriptor(r, receiver, key);
  if (current.type != ZX_VOID && !zx_truth(read_field(r, current, "writable"))) {
    return 0;
  }
  ZxValue spec = zx_object(r, NULL, NULL, 0);
  spec.heap->builtin = ZX_NULL_PROTOTYPE;
  put_field(r, spec, zx_utf8(r, "value"), value);
  if (current.type == ZX_VOID) {
    put_field(r, spec, zx_utf8(r, "writable"), zx_boolean(1));
    put_field(r, spec, zx_utf8(r, "enumerable"), zx_boolean(1));
    put_field(r, spec, zx_utf8(r, "configurable"), zx_boolean(1));
  }
  return apply_descriptor(r, receiver, key, spec);
}

static int is_proxy(ZxValue value) {
  return proxy_data(value) != NULL;
}

static ZxValue proxy_own_keys(ZxRuntime *r, ZxValue obj, int symbols, int hidden) {
  ZxValue live[] = {proxy_reflect(r, ZX_BUILTIN_REFLECT_KEYS, &obj, 1),
                    zx_array(r, NULL, 0)};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  for (size_t i = 0; i < live[0].heap->length; i++) {
    ZxValue key = live[0].heap->items[i];
    if (zx_is_symbol(key) != symbols) {
      continue;
    }
    if (!hidden) {
      ZxValue args[] = {obj, key};
      ZxValue desc = proxy_reflect(r, ZX_BUILTIN_REFLECT_DESCRIPTOR, args, 2);
      if (desc.type == ZX_VOID || !zx_truth(read_field(r, desc, "enumerable"))) {
        continue;
      }
    }
    zx_set(r, live[1], zx_number(live[1].heap->length), key);
  }
  r->roots = roots.parent;
  return live[1];
}
