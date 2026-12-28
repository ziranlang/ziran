/* Keep the storage of each WebAssembly object off its public property list.
 * Methods on the realm's prototype check the receiver before reading it. */
enum { WASM_MEMORY, WASM_GLOBAL, WASM_TABLE };

enum { WASM_I32, WASM_I64, WASM_F32, WASM_F64, WASM_EXTERNREF, WASM_ANYFUNC };

enum {
  WASM_KIND,
  WASM_DATA,
  WASM_TYPE,
  WASM_LIMIT,
  WASM_WIDE,
  WASM_SIZE,
  WASM_MUTABLE,
  WASM_SHARED,
  WASM_SLOTS
};

enum {
  WASM_BUFFER,
  WASM_GROW_MEMORY,
  WASM_VALUE,
  WASM_WRITE,
  WASM_LENGTH,
  WASM_GROW_TABLE,
  WASM_SET,
  WASM_GET
};

static ZxValue wasm_constructor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  (void)fn;
  (void)args;
  (void)count;
  dom_exception(r, "TypeError", "Please use the 'new' operator.");
}

static ZxValue wasm_bigint(ZxRuntime *r, ZxValue input) {
  ZxValue value = number_primitive(r, input);
  if (value.type == ZX_NUMBER) {
    dom_exception(r, "TypeError", "Expected a BigInt");
  }
  return zx_call(r, zx_builtin(r, ZX_BUILTIN_BIGINT), &value, 1);
}

static ZxValue wasm_size_value(ZxRuntime *r, double size, int wide) {
  ZxValue value = zx_number(size);
  return wide ? zx_call(r, zx_builtin(r, ZX_BUILTIN_BIGINT), &value, 1) : value;
}

/* Address conversion precedes bounds checking. A 64-bit address must first
 * pass ToBigInt. Every index that can fit in the host storage is exact here. */
static double wasm_index(ZxRuntime *r, ZxValue input, int wide) {
  if (wide) {
    /* UINT64_MAX rounds to 2^64 as a Number. Check the unsigned range
     * exactly while both operands are still BigInts. */
    ZxValue args[] = {zx_number(64), wasm_bigint(r, input)};
    ZxValue narrowed = zx_call(r, zx_builtin(r, ZX_BUILTIN_BIGINT_AS_UINT_N), args, 2);
    if (!zx_truth(zx_binary(r, 6 /* === */, args[1], narrowed))) {
      dom_exception(r, "TypeError", "Invalid WebAssembly index");
    }
    return zx_call(r, zx_builtin(r, ZX_BUILTIN_NUMBER), &narrowed, 1).number;
  }
  double n = webidl_number(r, input).number;
  if (!isfinite(n) || n < 0 || n >= 0x1p32) {
    dom_exception(r, "TypeError", "Invalid WebAssembly index");
  }
  return trunc(n);
}

static int wasm_type(ZxRuntime *r, ZxValue name, int table) {
  static const char *const types[] = {"i32", "i64",       "f32",
                                      "f64", "externref", "anyfunc"};
  ZxValue text = zx_text(r, name);
  for (int i = table ? WASM_EXTERNREF : WASM_I32; i <= WASM_ANYFUNC; i++) {
    if (zx_same_value(text, zx_utf8(r, types[i]))) {
      return i;
    }
  }
  dom_exception(r, "TypeError", "Invalid WebAssembly value type");
}

static ZxValue wasm_value(ZxRuntime *r, int type, ZxValue value, int missing) {
  if (type == WASM_EXTERNREF) {
    return value;
  }
  if (type == WASM_ANYFUNC) {
    if (!missing && value.type != ZX_NULL) {
      dom_exception(r, "TypeError", "Expected a WebAssembly function or null");
    }
    return zx_null();
  }
  if (type == WASM_I64) {
    if (missing) {
      return wasm_size_value(r, 0, 1);
    }
    ZxValue args[] = {zx_number(64), wasm_bigint(r, value)};
    return zx_call(r, zx_builtin(r, ZX_BUILTIN_BIGINT_AS_INT_N), args, 2);
  }
  if (missing) {
    return zx_number(0);
  }
  ZxValue number = webidl_number(r, value);
  if (type == WASM_I32) {
    double n = signed_long(r, number);
    return zx_number(n == 0 ? 0 : n);
  }
  return type == WASM_F32 ? zx_number((float)number.number) : number;
}

/* Tables store traced references. Limit allocation before converting an
 * untrusted length to size_t or growing the backing array. */
enum { WASM_TABLE_LIMIT = 10000000, WASM_PAGE_BYTES = 65536 };

static ZxValue wasm_construct(ZxRuntime *r, ZxValue ctor, ZxValue arguments) {
  const ZxValue *args = arguments.heap->items;
  size_t count = arguments.heap->length;
  if (!count || !webidl_object(args[0])) {
    dom_exception(r, "TypeError", "Expected a WebAssembly descriptor");
  }
  int kind = (int)ctor.heap->items[0].number;
  ZxValue desc = args[0], value = count > 1 ? args[1] : zx_void();
  ZxValue slots[WASM_SLOTS] = {0};
  ZxRoots roots = {r->roots, slots, WASM_SLOTS};
  r->roots = &roots;
  slots[WASM_KIND] = zx_number(kind);
  if (kind == WASM_GLOBAL) {
    slots[WASM_MUTABLE] = zx_boolean(zx_truth(field(r, desc, "mutable")));
    int type = wasm_type(r, field(r, desc, "value"), 0);
    slots[WASM_TYPE] = zx_number(type);
    slots[WASM_DATA] = wasm_value(
        r, type, value, count < 2 || (type < WASM_EXTERNREF && value.type == ZX_VOID));
  } else {
    int table = kind == WASM_TABLE;
    int type = table ? wasm_type(r, field(r, desc, "element"), 1) : 0;
    ZxValue address = field(r, desc, "address");
    if (address.type != ZX_VOID) {
      address = zx_text(r, address);
    }
    int wide = zx_same_value(address, zx_utf8(r, "i64"));
    if (!wide && address.type != ZX_VOID &&
        !zx_same_value(address, zx_utf8(r, "i32"))) {
      dom_exception(r, "TypeError", "Invalid WebAssembly address type");
    }
    slots[WASM_WIDE] = zx_boolean(wide);
    double initial = wasm_index(r, field(r, desc, "initial"), wide);
    ZxValue maximum = field(r, desc, "maximum");
    double limit = maximum.type == ZX_VOID ? INFINITY : wasm_index(r, maximum, wide);
    if (initial > limit) {
      dom_exception(r, "RangeError", "WebAssembly maximum below initial size");
    }
    if (table) {
      if (initial > WASM_TABLE_LIMIT) {
        dom_exception(r, "RangeError", "WebAssembly table too large");
      }
      slots[WASM_TYPE] = zx_number(type);
      slots[WASM_LIMIT] = zx_number(fmin(limit, WASM_TABLE_LIMIT));
      ZxValue fill = wasm_value(r, type, value, value.type == ZX_VOID);
      ZxValue entries = slots[WASM_DATA] = zx_array(r, NULL, (size_t)initial);
      for (size_t i = 0; i < entries.heap->length; i++) {
        entries.heap->items[i] = fill;
      }
    } else {
      int shared = zx_truth(field(r, desc, "shared"));
      double max_pages = wide ? 0x1p48 : 65536;
      if ((shared && maximum.type == ZX_VOID) || initial > max_pages ||
          (maximum.type != ZX_VOID && limit > max_pages)) {
        dom_exception(r, "TypeError", "Invalid WebAssembly memory limits");
      }
      if (initial > UINT32_MAX / WASM_PAGE_BYTES) {
        dom_exception(r, "RangeError", "WebAssembly memory too large");
      }
      slots[WASM_SHARED] = zx_boolean(shared);
      slots[WASM_LIMIT] = zx_number(fmin(limit, UINT32_MAX / WASM_PAGE_BYTES));
      slots[WASM_SIZE] = zx_number(initial);
      slots[WASM_DATA] =
          zx_linear_buffer(r, zx_void(), (size_t)initial * WASM_PAGE_BYTES, shared);
    }
  }
  const char *name = kind == WASM_GLOBAL  ? "WebAssembly.Global"
                     : kind == WASM_TABLE ? "WebAssembly.Table"
                                          : "WebAssembly.Memory";
  ZxValue init[] = {zx_void(), host_state(r).heap->items[HOST_WASM_KEY],
                    zx_utf8(r, name), zx_array(r, slots, WASM_SLOTS),
                    field(r, ctor, "prototype")};
  ZxValue result = zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_SET), init, 5);
  r->roots = roots.parent;
  return result;
}

static ZxValue wasm_member(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  (void)fn;
  (void)count;
  int op = (int)args[0].number;
  int kind = op <= WASM_GROW_MEMORY ? WASM_MEMORY
             : op <= WASM_WRITE     ? WASM_GLOBAL
                                    : WASM_TABLE;
  ZxValue *call = args[1].heap->items;
  size_t n = args[1].heap->length - 1;
  ZxValue keys[] = {call[0], host_state(r).heap->items[HOST_WASM_KEY]};
  ZxValue state = zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), keys, 2);
  if (state.type != ZX_ARRAY || state.heap->items[WASM_KIND].number != kind) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  ZxValue *slots = state.heap->items;
  if (op == WASM_BUFFER || op == WASM_VALUE) {
    return slots[WASM_DATA];
  }
  if (op == WASM_WRITE) {
    if (!zx_truth(slots[WASM_MUTABLE]) || !n) {
      dom_exception(r, "TypeError", "Expected a mutable WebAssembly global and value");
    }
    slots[WASM_DATA] = wasm_value(r, (int)slots[WASM_TYPE].number, call[1], 0);
    return zx_void();
  }
  int wide = zx_truth(slots[WASM_WIDE]);
  if (op == WASM_LENGTH) {
    return wasm_size_value(r, slots[WASM_DATA].heap->length, wide);
  }
  if (!n) {
    dom_exception(r, "TypeError", "Missing WebAssembly index");
  }
  /* Conversion may itself call grow. Use the size after conversion. */
  double index = wasm_index(r, call[1], wide);
  if (op == WASM_GROW_MEMORY) {
    double old = slots[WASM_SIZE].number;
    if (index > slots[WASM_LIMIT].number - old) {
      dom_exception(r, "RangeError", "WebAssembly memory maximum exceeded");
    }
    slots[WASM_DATA] =
        zx_linear_buffer(r, slots[WASM_DATA], (size_t)(old + index) * WASM_PAGE_BYTES,
                         zx_truth(slots[WASM_SHARED]));
    slots[WASM_SIZE] = zx_number(old + index);
    return wasm_size_value(r, old, wide);
  }
  ZxValue entries = slots[WASM_DATA];
  size_t old = entries.heap->length;
  if (op != WASM_GROW_TABLE && index >= old) {
    dom_exception(r, "RangeError", "WebAssembly table index out of range");
  }
  if (op == WASM_GET) {
    return entries.heap->items[(size_t)index];
  }
  ZxValue item =
      wasm_value(r, (int)slots[WASM_TYPE].number, n > 1 ? call[2] : zx_void(), n < 2);
  if (op == WASM_SET) {
    entries.heap->items[(size_t)index] = item;
    return zx_void();
  }
  if (index > slots[WASM_LIMIT].number - old) {
    dom_exception(r, "RangeError", "WebAssembly table maximum exceeded");
  }
  for (size_t i = 0; i < (size_t)index; i++) {
    zx_array_push(r, entries, item);
  }
  return wasm_size_value(r, old, wide);
}

static ZxValue wasm_interface(ZxRuntime *r, ZxValue wasm, const char *name, int kind) {
  ZxValue slot = zx_number(kind);
  ZxValue ctor = zx_native_closure(r, wasm_constructor, &slot, 1);
  put(r, wasm, name, ctor);
  give_prototype(r, ctor,
                 zx_join_strings(r, zx_utf8(r, "WebAssembly."), zx_utf8(r, name)));
  define_hidden(r, ctor, "name", zx_utf8(r, name), 0);
  define_with(r, ctor, zx_utf8(r, "length"), property_of(r, zx_number(1), 0, 0));
  return field(r, ctor, "prototype");
}

static void memory_globals(ZxRuntime *r, ZxValue fields) {
  ZxValue wasm = zx_object(r, NULL, NULL, 0);
  put(r, fields, "WebAssembly", wasm);
  ZxValue proto = wasm_interface(r, wasm, "Memory", WASM_MEMORY);
  webidl_getter(r, proto, "buffer", wasm_member, WASM_BUFFER);
  put(r, proto, "grow",
      receiver_function(r, wasm_member, zx_number(WASM_GROW_MEMORY), "grow", 1));
  proto = wasm_interface(r, wasm, "Global", WASM_GLOBAL);
  put(r, proto, "valueOf",
      receiver_function(r, wasm_member, zx_number(WASM_VALUE), "valueOf", 0));
  ZxValue desc = zx_object(r, NULL, NULL, 0);
  put(r, desc, "get",
      receiver_function(r, wasm_member, zx_number(WASM_VALUE), "get value", 0));
  put(r, desc, "set",
      receiver_function(r, wasm_member, zx_number(WASM_WRITE), "set value", 1));
  put(r, desc, "enumerable", zx_boolean(1));
  put(r, desc, "configurable", zx_boolean(1));
  define_with(r, proto, zx_utf8(r, "value"), desc);
  proto = wasm_interface(r, wasm, "Table", WASM_TABLE);
  webidl_getter(r, proto, "length", wasm_member, WASM_LENGTH);
  static const char *const names[] = {"grow", "set", "get"};
  for (int i = 0; i < 3; i++) {
    put(r, proto, names[i],
        receiver_function(r, wasm_member, zx_number(WASM_GROW_TABLE + i), names[i], 1));
  }
}
