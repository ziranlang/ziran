/* A compiled body with an explicit receiver or an arguments binding has
 * private parameters. Keep those out of the callable's public signature. */
static ZxValue restricted_function_property(ZxRuntime *r, ZxValue fn,
                                            const ZxValue *args, size_t n) {
  (void)fn;
  (void)args;
  (void)n;
  property_error(r, "restricted strict mode function property");
  return zx_void();
}

static ZxValue strict_arguments(ZxRuntime *r, const ZxValue *args, size_t n) {
  ZxValue object = zx_object(r, NULL, NULL, 0);
  for (size_t i = 0; i < n; i++) {
    zx_set(r, object, zx_number(i), args[i]);
  }
  ZxValue length = zx_utf8(r, "length"), callee = zx_utf8(r, "callee");
  put_field(r, object, length, zx_number(n));
  save_state(r, object, length, (PropertyState){.flags = PROP_WRITE | PROP_CONFIG});
  ZxValue deny = zx_native_closure(r, restricted_function_property, NULL, 0);
  put_field(r, object, callee, zx_void());
  save_state(r, object, callee, (PropertyState){PROP_ACCESSOR, deny, deny});
  return object;
}

static int native_function_is(ZxRuntime *r, ZxValue fn, ZxNative entry) {
  return fn.type == ZX_FUNCTION && fn.heap->builtin == ZX_HEAP_NATIVE &&
         fn.heap->function < r->native_count &&
         r->natives[fn.heap->function].function == entry;
}

static ZxValue invoke_with_receiver(ZxRuntime *, ZxValue, ZxValue, const ZxValue *,
                                    size_t);

static ZxValue call_wrapped_function(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                     size_t n) {
  return invoke_with_receiver(r, fn, zx_void(), args, n);
}

static ZxValue call_bound_function(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                   size_t n) {
  ZxValue *saved = fn.heap->items;
  size_t count = saved[2].heap->length;
  if (!count) {
    return invoke_with_receiver(r, saved[0], saved[1], args, n);
  }
  if (n > SIZE_MAX - count) {
    property_error(r, "too many bound arguments");
  }
  ZxValue combined = heap(r, ZX_ARRAY, count + n);
  memcpy(combined.heap->items, saved[2].heap->items, count * sizeof *args);
  if (n) {
    memcpy(combined.heap->items + count, args, n * sizeof *args);
  }
  ZxRoots roots = {r->roots, &combined, 1};
  r->roots = &roots;
  ZxValue result =
      invoke_with_receiver(r, saved[0], saved[1], combined.heap->items, count + n);
  r->roots = roots.parent;
  return result;
}

static ZxValue invoke_with_receiver(ZxRuntime *r, ZxValue fn, ZxValue receiver,
                                    const ZxValue *args, size_t n) {
  if (!native_function_is(r, fn, call_wrapped_function)) {
    return zx_call(r, fn, args, n);
  }
  ZxValue *saved = fn.heap->items;
  ZxFunction *body = &r->program.functions[saved[0].heap->function];
  size_t first = zx_truth(saved[1]), last = body->arity - zx_truth(saved[2]);
  ZxValue frame = heap(r, ZX_ARRAY, body->arity);
  ZxRoots roots = {r->roots, &frame, 1};
  r->roots = &roots;
  if (first) {
    frame.heap->items[0] = receiver;
  }
  for (size_t i = first; i < last; i++) {
    frame.heap->items[i] = i - first < n ? args[i - first] : zx_void();
  }
  if (last < body->arity) {
    frame.heap->items[last] = strict_arguments(r, args, n);
  }
  ZxValue result = zx_call(r, saved[0], frame.heap->items, body->arity);
  r->roots = roots.parent;
  return result;
}

static ZxValue function_method(ZxRuntime *r, ZxValue method, const ZxValue *args,
                               size_t n) {
  ZxValue fn = method.heap->items[0], key = method.heap->items[1];
  ZxValue receiver = n ? args[0] : zx_void();
  const ZxValue *params = n ? args + 1 : NULL;
  size_t count = n ? n - 1 : 0;
  if (named(key, "bind")) {
    ZxValue captures[] = {fn, receiver, zx_array(r, params, count)};
    return zx_native_closure(r, call_bound_function, captures, 3);
  }
  if (named(key, "toString")) {
    ZxValue name = zx_get(r, fn, zx_utf8(r, "name"));
    return zx_binary(r, 0, zx_binary(r, 0, zx_utf8(r, "function "), name),
                     zx_utf8(r, "() { [native code] }"));
  }
  if (named(key, "call")) {
    return invoke_with_receiver(r, fn, receiver, params, count);
  }
  if (!count || params[0].type == ZX_NULL || params[0].type == ZX_VOID) {
    return invoke_with_receiver(r, fn, receiver, NULL, 0);
  }
  ZxValue list = params[0];
  if (list.type == ZX_ARRAY) {
    return invoke_with_receiver(r, fn, receiver, list.heap->items, list.heap->length);
  }
  if (list.type != ZX_OBJECT && list.type != ZX_USERDATA) {
    property_error(r, "apply requires an array-like object");
  }
  ZxValue length = zx_get(r, list, zx_utf8(r, "length"));
  double size = length.type == ZX_VOID ? 0 : zx_builtin_number(r, &length, 1).number;
  if (size > 65535) {
    property_error(r, "too many applied arguments");
  }
  size_t total = size > 0 ? (size_t)size : 0;
  ZxValue values = heap(r, ZX_ARRAY, total);
  ZxRoots roots = {r->roots, &values, 1};
  r->roots = &roots;
  for (size_t i = 0; i < total; i++) {
    values.heap->items[i] = zx_get(r, list, zx_number(i));
  }
  ZxValue result = invoke_with_receiver(r, fn, receiver, values.heap->items, total);
  r->roots = roots.parent;
  return result;
}

static ZxValue function_member(ZxRuntime *r, ZxValue fn, ZxValue key) {
  if (named(key, "arguments") || named(key, "caller")) {
    return restricted_function_property(r, fn, NULL, 0);
  }
  if (named(key, "apply") || named(key, "call") || named(key, "bind") ||
      named(key, "toString")) {
    ZxValue captures[] = {fn, key};
    return zx_native_closure(r, function_method, captures, 2);
  }
  if (object_method_name(key)) {
    return object_member(r, fn, key);
  }
  if (native_function_is(r, fn, call_bound_function)) {
    if (named(key, "name")) {
      return zx_binary(r, 0, zx_utf8(r, "bound "), zx_get(r, fn.heap->items[0], key));
    }
    if (named(key, "length")) {
      return zx_number(fmax(0, zx_get(r, fn.heap->items[0], key).number -
                                   fn.heap->items[2].heap->length));
    }
    return zx_void();
  }
  int wrapped = native_function_is(r, fn, call_wrapped_function);
  ZxValue raw = wrapped ? fn.heap->items[0] : fn;
  if (raw.heap->builtin != ZX_HEAP_CLOSURE) {
    return zx_void();
  }
  ZxFunction *body = &r->program.functions[raw.heap->function];
  if (named(key, "name")) {
    ZxValue name = r->program.strings[body->name];
    return named(name, "<lambda>") ? zx_utf8(r, "") : name;
  }
  if (named(key, "length")) {
    return wrapped ? fn.heap->items[3] : zx_number(body->arity);
  }
  if (named(key, "prototype")) {
    if (named(r->program.strings[body->name], "<lambda>") ||
        body->result == ZX_RESULT_ASYNC) {
      return zx_void();
    }
    if (!raw.heap->closure_prototype) {
      ZxValue constructor = zx_utf8(r, "constructor");
      ZxValue prototype = zx_object(r, &constructor, &fn, 1);
      save_state(r, prototype, constructor,
                 (PropertyState){.flags = PROP_WRITE | PROP_CONFIG});
      raw.heap->closure_prototype = prototype.heap;
    }
    return (ZxValue){ZX_OBJECT, 0, raw.heap->closure_prototype};
  }
  return zx_void();
}
