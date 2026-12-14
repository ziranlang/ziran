/* Promise methods keep their identity on the intrinsic prototype. Their
 * receiver comes from the call site, including calls made through a proxy. */
static ZxValue promise_method(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  return promise_invoke(r, fn.heap->items[0], zx_void(), args, n);
}

int zx_intrinsic_promise_constructor(ZxRuntime *r, ZxValue ctor) {
  return ctor.type == ZX_FUNCTION &&
         (equal(ctor, zx_builtin(r, ZX_BUILTIN_PROMISE)) ||
          equal(ctor, known_prototype(r, "PromiseConstructor")));
}

static ZxValue promise_resolve_as(ZxRuntime *r, ZxValue ctor, ZxValue value) {
  if (zx_intrinsic_promise_constructor(r, ctor)) {
    return zx_promise_builtin(r, ZX_BUILTIN_PROMISE_RESOLVE, &value, 1);
  }
  return promise_static(r, ZX_BUILTIN_PROMISE_RESOLVE, ctor, &value, 1);
}

static ZxValue promise_passthrough(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                   size_t n) {
  (void)args;
  (void)n;
  if (zx_truth(fn.heap->items[1])) {
    zx_throw(r, fn.heap->items[0]);
  }
  return fn.heap->items[0];
}

static ZxValue promise_cleanup(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t n) {
  ZxValue *slots = fn.heap->items;
  ZxValue result = zx_call(r, slots[0], NULL, 0);
  ZxRoots roots = {r->roots, &result, 1};
  r->roots = &roots;
  result = promise_resolve_as(r, slots[1], result);
  ZxValue saved[] = {n ? args[0] : zx_void(), slots[2]};
  ZxValue then = read_field(r, result, "then");
  ZxValue thunk = zx_native_closure(r, promise_passthrough, saved, 2);
  result = invoke_with_receiver(r, then, result, &thunk, 1);
  r->roots = roots.parent;
  return result;
}

static ZxValue promise_species(ZxRuntime *r, ZxValue receiver) {
  ZxValue ctor = read_field(r, receiver, "constructor");
  if (ctor.type != ZX_VOID) {
    if (!proxy_object(ctor)) {
      property_error(r, "invalid promise constructor");
    }
    ZxValue species = zx_get(r, ctor, well_known_key(r, "species"));
    if (species.type == ZX_FUNCTION) {
      return species;
    }
    if (species.type != ZX_NULL && species.type != ZX_VOID) {
      property_error(r, "invalid promise species");
    }
  }
  return zx_builtin(r, ZX_BUILTIN_PROMISE);
}

static ZxValue promise_invoke(ZxRuntime *r, ZxValue method, ZxValue receiver,
                              const ZxValue *args, size_t n) {
  ZxValue first = n ? args[0] : zx_void();
  if (named(method, "then")) {
    if (!zx_is_promise(receiver)) {
      property_error(r, "Promise.then requires a promise");
    }
    ZxValue ctor = promise_species(r, receiver);
    ZxValue second = n > 1 ? args[1] : zx_void();
    if (zx_intrinsic_promise_constructor(r, ctor)) {
      return zx_promise_react(r, receiver, first, second);
    }
    ZxValue cap = promise_capability(r, ctor);
    ZxRoots roots = {r->roots, &cap, 1};
    r->roots = &roots;
    ZxValue chain = zx_promise_react(r, receiver, first, second);
    zx_promise_react(r, chain, read_field(r, cap, "resolve"),
                     read_field(r, cap, "reject"));
    r->roots = roots.parent;
    return read_field(r, cap, "promise");
  }
  ZxValue pair[] = {zx_void(), first};
  ZxRoots roots = {r->roots, pair, 2};
  r->roots = &roots;
  if (named(method, "finally")) {
    if (!proxy_object(receiver)) {
      property_error(r, "Promise.finally requires an object");
    }
    ZxValue ctor = promise_species(r, receiver);
    pair[0] = first;
    if (first.type == ZX_FUNCTION) {
      ZxValue slots[] = {first, ctor, zx_boolean(0)};
      pair[0] = zx_native_closure(r, promise_cleanup, slots, 3);
      slots[2] = zx_boolean(1);
      pair[1] = zx_native_closure(r, promise_cleanup, slots, 3);
    }
  }
  if (receiver.type == ZX_VOID || receiver.type == ZX_NULL) {
    property_error(r, "missing promise receiver");
  }
  ZxValue then = read_field(r, receiver, "then");
  if (then.type != ZX_FUNCTION) {
    property_error(r, "then is not callable");
  }
  ZxValue result = invoke_with_receiver(r, then, receiver, pair, 2);
  r->roots = roots.parent;
  return result;
}

/* The initial remaining count of one keeps a synchronous thenable from
 * completing the group before the input iterator has been exhausted. */
enum { PG_RESOLVE, PG_REJECT, PG_MODE, PG_REMAINING, PG_VALUES, PG_ITERATOR, PG_SIZE };

static void promise_group_finish(ZxRuntime *r, ZxValue *slots) {
  if (--slots[PG_REMAINING].number ||
      slots[PG_MODE].number == ZX_BUILTIN_PROMISE_RACE) {
    return;
  }
  if (slots[PG_MODE].number == ZX_BUILTIN_PROMISE_ANY) {
    ZxValue args[] = {slots[PG_VALUES], zx_utf8(r, "All promises were rejected")};
    ZxValue error = zx_call(r, zx_builtin(r, ZX_BUILTIN_AGGREGATE_ERROR), args, 2);
    zx_call(r, slots[PG_REJECT], &error, 1);
  } else {
    zx_call(r, slots[PG_RESOLVE], &slots[PG_VALUES], 1);
  }
}

static ZxValue promise_element(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t n) {
  ZxValue *saved = fn.heap->items;
  ZxValue *called = saved[2].heap->items;
  if (zx_truth(*called)) {
    return zx_void();
  }
  *called = zx_boolean(1);
  ZxValue *slots = saved[0].heap->items;
  ZxValue value = n ? args[0] : zx_void();
  if (slots[PG_MODE].number == ZX_BUILTIN_PROMISE_ALL_SETTLED) {
    int ok = zx_truth(saved[3]);
    ZxValue keys[] = {zx_utf8(r, "status"), zx_utf8(r, ok ? "value" : "reason")};
    ZxValue values[] = {zx_utf8(r, ok ? "fulfilled" : "rejected"), value};
    value = zx_object(r, keys, values, 2);
  }
  if (slots[PG_VALUES].type == ZX_ARRAY) {
    zx_set(r, slots[PG_VALUES], saved[1], value);
  } else {
    put_field(r, slots[PG_VALUES], saved[1], value);
  }
  promise_group_finish(r, slots);
  return zx_void();
}

static ZxValue perform_promise_group(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                     size_t n) {
  (void)n;
  ZxValue group = fn.heap->items[0], *slots = group.heap->items;
  int mode = (int)slots[PG_MODE].number, keyed = slots[PG_VALUES].type == ZX_OBJECT;
  ZxValue ctor = args[0], input = args[1];
  ZxValue live[] = {read_field(r, ctor, "resolve"), zx_void(), zx_void(), zx_void(),
                    zx_void()};
  ZxRoots roots = {r->roots, live, 5};
  r->roots = &roots;
  if (live[0].type != ZX_FUNCTION) {
    property_error(r, "promise resolve is not callable");
  }
  if (keyed) {
    if (!proxy_object(input)) {
      property_error(r, "keyed promise combinator requires an object");
    }
    live[1] = all_keys(r, input);
  } else {
    slots[PG_ITERATOR] = iterator_open(r, input, 1);
  }
  for (size_t i = 0;; i++) {
    ZxValue key = zx_number(i);
    if (keyed) {
      if (i == live[1].heap->length) {
        break;
      }
      key = live[1].heap->items[i];
      if (!enumerable_own(r, input, key)) {
        continue;
      }
      put_field(r, slots[PG_VALUES], key, zx_void());
      live[2] = zx_get(r, input, key);
    } else if (!iterator_read(r, slots[PG_ITERATOR], &live[2])) {
      break;
    }
    live[2] = invoke_with_receiver(r, live[0], ctor, &live[2], 1);
    live[3] = slots[PG_RESOLVE];
    live[4] = slots[PG_REJECT];
    if (mode != ZX_BUILTIN_PROMISE_RACE) {
      ZxValue saved[] = {group, key, zx_cell(r, zx_boolean(0)), zx_boolean(1)};
      if (mode != ZX_BUILTIN_PROMISE_ANY) {
        live[3] = zx_native_closure(r, promise_element, saved, 4);
      }
      if (mode != ZX_BUILTIN_PROMISE_ALL) {
        saved[3] = zx_boolean(0);
        live[4] = zx_native_closure(r, promise_element, saved, 4);
      }
      slots[PG_REMAINING].number++;
    }
    if (live[2].type == ZX_VOID || live[2].type == ZX_NULL) {
      property_error(r, "promise resolve returned no object");
    }
    ZxValue then = read_field(r, live[2], "then");
    if (then.type != ZX_FUNCTION) {
      property_error(r, "then is not callable");
    }
    invoke_with_receiver(r, then, live[2], live + 3, 2);
  }
  promise_group_finish(r, slots);
  r->roots = roots.parent;
  return zx_void();
}

static ZxValue promise_combine(ZxRuntime *r, int mode, ZxValue ctor, ZxValue input,
                               int keyed) {
  ZxValue live[] = {promise_capability(r, ctor), zx_void(), zx_void()};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  ZxValue slots[PG_SIZE] = {read_field(r, live[0], "resolve"),
                            read_field(r, live[0], "reject"),
                            zx_number(mode),
                            zx_number(1),
                            keyed ? zx_object(r, NULL, NULL, 0) : zx_array(r, NULL, 0),
                            zx_void()};
  live[1] = zx_array(r, slots, PG_SIZE);
  ZxValue perform = zx_native_closure(r, perform_promise_group, live + 1, 1);
  ZxValue args[] = {ctor, input};
  if (!zx_protected_call(r, perform, args, 2, &live[2])) {
    ZxValue record = live[1].heap->items[PG_ITERATOR];
    if (record.type == ZX_ARRAY && record.heap->items[0].type != ZX_VOID) {
      ZxValue ignored;
      zx_protected_call(r, zx_native_closure(r, close_record, NULL, 0), &record, 1,
                        &ignored);
    }
    zx_call(r, slots[PG_REJECT], live + 2, 1);
  }
  r->roots = roots.parent;
  return read_field(r, live[0], "promise");
}

static ZxValue promise_keyed(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  return promise_combine(r, (int)fn.heap->items[0].number, zx_void(),
                         n ? args[0] : zx_void(), 1);
}

ZxValue zx_promise_combine(ZxRuntime *r, int id, ZxValue input) {
  return promise_combine(r, id, zx_builtin(r, ZX_BUILTIN_PROMISE), input, 0);
}

static ZxValue promise_static(ZxRuntime *r, int id, ZxValue ctor, const ZxValue *args,
                              size_t n) {
  ZxValue value = n ? args[0] : zx_void();
  if (id == ZX_BUILTIN_PROMISE_RESOLVE && proxy_object(ctor) && zx_is_promise(value) &&
      equal(read_field(r, value, "constructor"), ctor)) {
    return value;
  }
  if (id >= ZX_BUILTIN_PROMISE_ALL && id <= ZX_BUILTIN_PROMISE_RACE) {
    return promise_combine(r, id, ctor, value, 0);
  }
  ZxValue cap = promise_capability(r, ctor);
  ZxRoots roots = {r->roots, &cap, 1};
  r->roots = &roots;
  int ok = id != ZX_BUILTIN_PROMISE_REJECT;
  if (id == ZX_BUILTIN_PROMISE_TRY) {
    ok = zx_protected_call(r, value, n ? args + 1 : NULL, n ? n - 1 : 0, &value);
  }
  zx_call(r, read_field(r, cap, ok ? "resolve" : "reject"), &value, 1);
  r->roots = roots.parent;
  return read_field(r, cap, "promise");
}

static ZxValue promise_then_reader(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                   size_t n) {
  (void)args;
  (void)n;
  return read_field(r, fn.heap->items[0], "then");
}

/* Resolving with an object reads its then property once. A getter that
 * throws rejects instead of escaping the resolve call. Returns 2 for a
 * promise using the intrinsic then, 1 for another callable then, 0 for a
 * plain value and -1 when reading then threw (the error is in *then). */
int zx_promise_thenable(ZxRuntime *r, ZxValue value, ZxValue *then) {
  if (value.type != ZX_OBJECT && value.type != ZX_FUNCTION && value.type != ZX_ARRAY &&
      value.type != ZX_USERDATA) {
    return 0;
  }
  ZxValue reader = zx_native_closure(r, promise_then_reader, &value, 1);
  ZxRoots roots = {r->roots, &reader, 1};
  r->roots = &roots;
  int ok = zx_protected_call(r, reader, NULL, 0, then);
  r->roots = roots.parent;
  if (!ok) {
    return -1;
  }
  if (then->type != ZX_FUNCTION) {
    return 0;
  }
  if (zx_is_promise(value) && native_function_is(r, *then, promise_method) &&
      named(then->heap->items[0], "then")) {
    return 2;
  }
  return 1;
}

ZxValue zx_call_receiver(ZxRuntime *r, ZxValue fn, ZxValue receiver,
                         const ZxValue *args, size_t n) {
  return invoke_with_receiver(r, fn, receiver, args, n);
}
