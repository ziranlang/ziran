static void webidl_getter(ZxRuntime *r, ZxValue proto, const char *name, ZxNative entry,
                          int slot) {
  char title[48];
  snprintf(title, sizeof title, "get %s", name);
  ZxValue desc = zx_object(r, NULL, NULL, 0);
  put(r, desc, "get", receiver_function(r, entry, zx_number(slot), title, 0));
  put(r, desc, "enumerable", zx_boolean(1));
  put(r, desc, "configurable", zx_boolean(1));
  define_with(r, proto, zx_utf8(r, name), desc);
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
