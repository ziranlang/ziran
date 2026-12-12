/* Identity, description and registry membership are independent. A Symbol.for
 * entry and a well-known symbol can have exactly the same description. */
typedef struct {
  ZxValue description;
  int registered;
} SymbolData;

static void symbol_trace(void *data, void (*mark)(ZxValue)) {
  mark(((SymbolData *)data)->description);
}

static const ZxClass symbol_class = {"Symbol", free, symbol_trace};

static SymbolData *symbol_data(ZxValue value) {
  return zx_userdata_data(value, &symbol_class);
}

int zx_is_symbol(ZxValue value) {
  return symbol_data(value) != NULL;
}

static ZxValue symbol_text(ZxRuntime *r, ZxValue value) {
  ZxValue description = symbol_data(value)->description;
  ZxValue text = zx_utf8(r, "Symbol(");
  if (description.type != ZX_VOID) {
    text = zx_binary(r, 0, text, description);
  }
  return zx_binary(r, 0, text, zx_utf8(r, ")"));
}

static ZxValue symbol_method(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  (void)args;
  (void)n;
  ZxValue self = fn.heap->items[0];
  return named(fn.heap->items[1], "valueOf") ? self : symbol_text(r, self);
}

static ZxValue symbol_access(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  (void)fn;
  if (n != 2) {
    zx_error("cannot assign to a symbol");
  }
  if (named(args[1], "description")) {
    return symbol_data(args[0])->description;
  }
  if (named(args[1], "valueOf") || named(args[1], "toString")) {
    return zx_native_closure(r, symbol_method, args, 2);
  }
  return zx_void();
}

static ZxValue symbol_builtin(ZxRuntime *r, int id, const ZxValue *args, size_t n) {
  ZxValue key = n ? args[0] : zx_void();
  if (id == ZX_BUILTIN_SYMBOL_KEY_FOR) {
    SymbolData *data = symbol_data(key);
    if (!data) {
      zx_error("Symbol.keyFor requires a symbol");
    }
    return data->registered ? data->description : zx_void();
  }
  /* The JS host uses the public Node resource-management protocol. These
   * keys participate in Symbol.for/keyFor and are ineligible as weak keys. */
  if (id == ZX_BUILTIN_WELL_KNOWN_SYMBOL &&
      (named(key, "dispose") || named(key, "asyncDispose"))) {
    key = zx_binary(r, 0, zx_utf8(r, "nodejs."), key);
    id = ZX_BUILTIN_SYMBOL_FOR;
  }
  int registered = id == ZX_BUILTIN_SYMBOL_FOR;
  ZxValue *registry = registered                           ? &r->symbol_registry
                      : id == ZX_BUILTIN_WELL_KNOWN_SYMBOL ? &r->well_known_symbols
                                                           : NULL;
  if (key.type != ZX_VOID || registry) {
    key = zx_text(r, key);
  }
  if (registry) {
    if (registry->type == ZX_VOID) {
      *registry = zx_object(r, NULL, NULL, 0);
    }
    ZxValue existing = zx_get(r, *registry, key);
    if (existing.type != ZX_VOID) {
      return existing;
    }
  }
  SymbolData *data = allocate(sizeof *data);
  data->description = id == ZX_BUILTIN_WELL_KNOWN_SYMBOL
                          ? zx_binary(r, 0, zx_utf8(r, "Symbol."), key)
                          : key;
  data->registered = registered;
  ZxValue value =
      zx_userdata(r, &symbol_class, data, zx_native_closure(r, symbol_access, NULL, 0));
  if (registry) {
    zx_set(r, *registry, key, value);
  }
  return value;
}

static ZxValue own_symbols(ZxRuntime *r, ZxValue object) {
  if (object.type == ZX_NULL || object.type == ZX_VOID) {
    zx_error("expected an object");
  }
  ZxValue result = zx_array(r, NULL, 0);
  if (object.type == ZX_OBJECT) {
    for (size_t i = 0; i < object.heap->length; i++) {
      ZxValue key = object.heap->keys[i];
      if (zx_is_symbol(key)) {
        zx_set(r, result, zx_number(result.heap->length), key);
      }
    }
  }
  return result;
}
