/* One prototype per realm. Private keys distinguish the interfaces, even when
 * an accessor is called across frames or installed on a different object. */
static ZxValue webidl_interface(ZxRuntime *r, ZxValue scope, const char *name) {
  ZxValue type = zx_native_closure(r, illegal_constructor, NULL, 0);
  put(r, scope, name, type);
  give_prototype(r, type, zx_utf8(r, name));
  return field(r, type, "prototype");
}

static ZxValue webidl_instance(ZxRuntime *r, int key, const char *name, ZxValue state,
                               ZxValue proto) {
  ZxValue args[] = {zx_void(), host_state(r).heap->items[key], zx_utf8(r, name), state,
                    proto};
  return zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_SET), args, 5);
}

/* Event targets share their listener registry with a private, branded record. */
static ZxValue webidl_target(ZxRuntime *r, int key, const char *name, ZxValue data,
                             ZxValue proto) {
  ZxValue registry = own_fields(r);
  ZxValue args[] = {registry, host_state(r).heap->items[key], zx_utf8(r, "Object"),
                    data};
  zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_SET), args, 4);
  return with_state(r, name, registry, proto);
}

static ZxValue webidl_state(ZxRuntime *r, ZxValue object, int key) {
  ZxValue args[] = {object, host_state(r).heap->items[key]};
  ZxValue state = zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), args, 2);
  if (state.type == ZX_VOID) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  return state;
}

static void webidl_accessor(ZxRuntime *r, ZxValue proto, const char *name,
                            ZxNative entry, ZxValue slot) {
  char title[48];
  snprintf(title, sizeof title, "get %s", name);
  ZxValue desc = zx_object(r, NULL, NULL, 0);
  put(r, desc, "get", receiver_function(r, entry, slot, title, 0));
  put(r, desc, "enumerable", zx_boolean(1));
  put(r, desc, "configurable", zx_boolean(1));
  define_with(r, proto, zx_utf8(r, name), desc);
}

static void webidl_getter(ZxRuntime *r, ZxValue proto, const char *name, ZxNative entry,
                          int slot) {
  webidl_accessor(r, proto, name, entry, zx_number(slot));
}

static int webidl_symbol_or_bigint(ZxValue value) {
  return zx_is_symbol(value) || (value.type == ZX_USERDATA &&
                                 !strcmp(value.heap->userdata_class->name, "BigInt"));
}

static int webidl_object(ZxValue value) {
  return value.type == ZX_OBJECT || value.type == ZX_ARRAY ||
         value.type == ZX_FUNCTION ||
         (value.type == ZX_USERDATA && !webidl_symbol_or_bigint(value));
}

/* Number() accepts BigInt. Web IDL excludes it after conversion, including
 * when a user-defined hook returns it. Invoke each conversion hook once. */
static ZxValue number_primitive(ZxRuntime *r, ZxValue value) {
  if (!webidl_object(value)) {
    return value;
  }
  ZxValue method = zx_get(r, value, well_known(r, "toPrimitive"));
  if (method.type != ZX_VOID && method.type != ZX_NULL) {
    if (method.type != ZX_FUNCTION) {
      dom_exception(r, "TypeError", "Expected a callable conversion hook.");
    }
    ZxValue hint = zx_utf8(r, "number");
    ZxValue result = zx_call_this(r, method, value, &hint, 1);
    if (!webidl_object(result)) {
      return result;
    }
  } else {
    const char *names[] = {"valueOf", "toString"};
    for (int i = 0; i < 2; i++) {
      method = field(r, value, names[i]);
      if (method.type == ZX_FUNCTION) {
        ZxValue result = zx_call_this(r, method, value, NULL, 0);
        if (!webidl_object(result)) {
          return result;
        }
      }
    }
  }
  dom_exception(r, "TypeError", "Cannot convert object to a primitive.");
}

static ZxValue webidl_number(ZxRuntime *r, ZxValue value) {
  value = number_primitive(r, value);
  if (webidl_symbol_or_bigint(value)) {
    dom_exception(r, "TypeError", "Cannot convert to a double.");
  }
  return zx_call(r, zx_builtin(r, ZX_BUILTIN_NUMBER), &value, 1);
}

static uint32_t webidl_uint32(ZxRuntime *r, ZxValue value) {
  double n = webidl_number(r, value).number;
  if (!isfinite(n)) {
    return 0;
  }
  n = fmod(trunc(n), 4294967296.0);
  return (uint32_t)(n < 0 ? n + 4294967296.0 : n);
}
