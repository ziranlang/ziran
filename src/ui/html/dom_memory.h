/* Keep the storage of each WebAssembly object off its public property list.
 * Methods on the realm's prototype check the receiver before reading it. */
enum { WASM_MEMORY, WASM_GLOBAL, WASM_TABLE, WASM_TAG, WASM_EXCEPTION, WASM_ERROR };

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
  WASM_JS_TAG,
  WASM_TRACE,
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
  WASM_GET,
  WASM_GET_ARG,
  WASM_IS,
  WASM_STACK
};

/* Start with a language Error so the internal brand, message, cause and
 * captured frames have the same semantics as other native errors. */
static ZxValue wasm_error(ZxRuntime *r, ZxValue ctor, const ZxValue *args,
                          size_t count) {
  ZxValue error = zx_call(r, zx_builtin(r, ZX_BUILTIN_ERROR), args, count);
  ZxRoots roots = {r->roots, &error, 1};
  r->roots = &roots;
  link_parent(r, error, field(r, ctor, "prototype"));
  ZxValue trace = field(r, error, "stack");
  if (trace.type == ZX_STRING && trace.heap->length >= 5 &&
      zx_same_value(text_slice(r, trace, 0, 5), zx_utf8(r, "Error"))) {
    ZxValue title = ctor.heap->items[1];
    ZxValue suffix = text_slice(r, trace, 5, trace.heap->length);
    put(r, error, "stack", zx_join_strings(r, title, suffix));
  }
  r->roots = roots.parent;
  return error;
}

static ZxValue wasm_constructor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t count) {
  if (fn.heap->items[0].number == WASM_ERROR) {
    return wasm_error(r, fn, args, count);
  }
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

/* Exception tags are compared by identity, never by parameter signature. */
static ZxValue wasm_state(ZxRuntime *r, ZxValue value, int kind) {
  ZxValue keys[] = {value, host_state(r).heap->items[HOST_WASM_KEY]};
  ZxValue state = zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_GET), keys, 2);
  if (state.type != ZX_ARRAY || state.heap->items[WASM_KIND].number != kind) {
    dom_exception(r, "TypeError", "Incompatible WebAssembly receiver");
  }
  return state;
}

/* V8 accepts array-like payloads and limits tag signatures to 1000 parameters. */
static size_t wasm_parameter_count(ZxRuntime *r, ZxValue list) {
  if (!webidl_object(list)) {
    dom_exception(r, "TypeError", "Expected a WebAssembly parameter list");
  }
  double n = webidl_number(r, field(r, list, "length")).number;
  if (!(n >= 0 && n <= 1000 && n == trunc(n))) {
    dom_exception(r, "TypeError", "Invalid WebAssembly parameter count");
  }
  return (size_t)n;
}

enum { WASM_V128 = WASM_ANYFUNC + 1, WASM_EXNREF };

static void wasm_tag(ZxRuntime *r, ZxValue *slots, ZxValue desc) {
  ZxValue list = slots[WASM_DATA] = field(r, desc, "parameters");
  size_t n = wasm_parameter_count(r, list);
  ZxValue types = slots[WASM_TYPE] = zx_array(r, NULL, n);
  for (size_t i = 0; i < n; i++) {
    ZxValue name = zx_text(r, zx_get(r, list, zx_number(i)));
    int type = zx_same_value(name, zx_utf8(r, "v128"))     ? WASM_V128
               : zx_same_value(name, zx_utf8(r, "exnref")) ? WASM_EXNREF
                                                           : wasm_type(r, name, 0);
    types.heap->items[i] = zx_number(type);
  }
  slots[WASM_DATA] = zx_void();
}

static void wasm_exception(ZxRuntime *r, ZxValue *slots, ZxValue tag, ZxValue values,
                           ZxValue options) {
  ZxValue state = wasm_state(r, tag, WASM_TAG);
  if (zx_truth(state.heap->items[WASM_JS_TAG])) {
    dom_exception(r, "TypeError", "Cannot construct with JSTag");
  }
  ZxValue types = state.heap->items[WASM_TYPE];
  size_t n = wasm_parameter_count(r, values);
  if (n != types.heap->length) {
    dom_exception(r, "TypeError", "Incorrect WebAssembly payload length");
  }
  slots[WASM_TYPE] = tag;
  ZxValue payload = slots[WASM_DATA] = zx_array(r, NULL, n);
  for (size_t i = 0; i < n; i++) {
    int type = (int)types.heap->items[i].number;
    ZxValue v = zx_get(r, values, zx_number(i));
    if (type == WASM_V128 || type == WASM_EXNREF) {
      dom_exception(r, "TypeError",
                    "Cannot convert this WebAssembly value from JavaScript");
    }
    payload.heap->items[i] = wasm_value(r, type, v, 0);
  }
  if (options.type != ZX_VOID && options.type != ZX_NULL) {
    if (!webidl_object(options)) {
      dom_exception(r, "TypeError", "Invalid WebAssembly exception options");
    }
    if (zx_truth(field(r, options, "traceStack"))) {
      ZxValue error = zx_call(r, zx_builtin(r, ZX_BUILTIN_ERROR), NULL, 0);
      slots[WASM_TRACE] = field(r, error, "stack");
    }
  }
}

static ZxValue wasm_exception_member(ZxRuntime *r, int op, ZxValue *slots,
                                     ZxValue *call, size_t n) {
  if (op == WASM_STACK) {
    return slots[WASM_TRACE];
  }
  if (!n) {
    dom_exception(r, "TypeError", "Missing WebAssembly tag");
  }
  wasm_state(r, call[1], WASM_TAG);
  int same = zx_same_value(slots[WASM_TYPE], call[1]);
  if (op == WASM_IS) {
    return zx_boolean(same);
  }
  if (!same || n < 2) {
    dom_exception(r, "TypeError", "Expected the exception's tag and argument index");
  }
  double index = wasm_index(r, call[2], 0);
  ZxValue payload = slots[WASM_DATA];
  if (index >= payload.heap->length) {
    dom_exception(r, "RangeError", "WebAssembly argument index out of range");
  }
  return payload.heap->items[(size_t)index];
}

static ZxValue wasm_construct(ZxRuntime *r, ZxValue ctor, ZxValue arguments) {
  const ZxValue *args = arguments.heap->items;
  size_t count = arguments.heap->length;
  int kind = (int)ctor.heap->items[0].number;
  if (kind == WASM_ERROR) {
    return wasm_error(r, ctor, args, count);
  }
  if (!count || !webidl_object(args[0])) {
    dom_exception(r, "TypeError", "Expected a WebAssembly descriptor");
  }
  ZxValue desc = args[0], value = count > 1 ? args[1] : zx_void();
  ZxValue slots[WASM_SLOTS] = {0};
  ZxRoots roots = {r->roots, slots, WASM_SLOTS};
  r->roots = &roots;
  slots[WASM_KIND] = zx_number(kind);
  if (kind == WASM_TAG) {
    wasm_tag(r, slots, desc);
  } else if (kind == WASM_EXCEPTION) {
    wasm_exception(r, slots, desc, value, count > 2 ? args[2] : zx_void());
  } else if (kind == WASM_GLOBAL) {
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
  static const char *const names[] = {"WebAssembly.Memory", "WebAssembly.Global",
                                      "WebAssembly.Table", "WebAssembly.Tag",
                                      "WebAssembly.Exception"};
  const char *name = names[kind];
  ZxValue init[] = {zx_void(), host_state(r).heap->items[HOST_WASM_KEY],
                    zx_utf8(r, name), zx_array(r, slots, WASM_SLOTS),
                    field(r, ctor, "prototype")};
  ZxValue result = zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_SET), init, 5);
  if (kind == WASM_EXCEPTION && slots[WASM_TRACE].type != ZX_VOID) {
    define_hidden(r, result, "stack", slots[WASM_TRACE], 1);
  }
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
             : op <= WASM_GET       ? WASM_TABLE
                                    : WASM_EXCEPTION;
  ZxValue *call = args[1].heap->items;
  size_t n = args[1].heap->length - 1;
  ZxValue *slots = wasm_state(r, call[0], kind).heap->items;
  if (kind == WASM_EXCEPTION) {
    return wasm_exception_member(r, op, slots, call, n);
  }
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
  define_with(r, ctor, zx_utf8(r, "length"),
              property_of(r, zx_number(kind == WASM_EXCEPTION ? 2 : 1), 0, 0));
  return field(r, ctor, "prototype");
}

static void wasm_error_class(ZxRuntime *r, ZxValue wasm, const char *name) {
  ZxValue captures[] = {zx_number(WASM_ERROR), zx_utf8(r, name)};
  ZxValue ctor = zx_native_closure(r, wasm_constructor, captures, 2);
  define_hidden(r, wasm, name, ctor, 1);
  ZxValue proto = zx_object(r, NULL, NULL, 0);
  define_hidden(r, ctor, "prototype", proto, 0);
  define_hidden(r, ctor, "name", zx_utf8(r, name), 0);
  define_with(r, ctor, zx_utf8(r, "length"), property_of(r, zx_number(1), 0, 0));
  define_hidden(r, proto, "constructor", ctor, 1);
  define_hidden(r, proto, "name", zx_utf8(r, name), 1);
  define_hidden(r, proto, "message", zx_utf8(r, ""), 1);
  ZxValue error = zx_builtin(r, ZX_BUILTIN_ERROR);
  ZxValue pair[] = {ctor, error};
  zx_call(r, zx_builtin(r, ZX_BUILTIN_PARENT_SET), pair, 2);
  link_parent(r, proto, field(r, error, "prototype"));
}

/* JSTag belongs to this realm. It can be compared but not used to wrap
 * arbitrary JavaScript values in a WebAssembly.Exception. */
static void wasm_exception_globals(ZxRuntime *r, ZxValue wasm) {
  ZxValue proto = wasm_interface(r, wasm, "Tag", WASM_TAG);
  ZxValue slots[WASM_SLOTS] = {0};
  slots[WASM_KIND] = zx_number(WASM_TAG);
  slots[WASM_JS_TAG] = zx_boolean(1);
  ZxValue init[] = {zx_void(), host_state(r).heap->items[HOST_WASM_KEY],
                    zx_utf8(r, "WebAssembly.Tag"), zx_array(r, slots, WASM_SLOTS),
                    proto};
  define_hidden(r, wasm, "JSTag",
                zx_call(r, zx_builtin(r, ZX_BUILTIN_STATE_SET), init, 5), 0);
  proto = wasm_interface(r, wasm, "Exception", WASM_EXCEPTION);
  put(r, proto, "getArg",
      receiver_function(r, wasm_member, zx_number(WASM_GET_ARG), "getArg", 2));
  put(r, proto, "is", receiver_function(r, wasm_member, zx_number(WASM_IS), "is", 1));
  webidl_getter(r, proto, "stack", wasm_member, WASM_STACK);
  const char *names[] = {"CompileError", "LinkError", "RuntimeError"};
  for (int i = 0; i < 3; i++) {
    wasm_error_class(r, wasm, names[i]);
  }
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
  wasm_exception_globals(r, wasm);
}
