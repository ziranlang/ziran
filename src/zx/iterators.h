/* Iterator helpers pull one value at a time. The helper's closure owns its
 * source, callback, position and (for flatMap) the current inner iterator. */
static ZxValue iterator_from(ZxRuntime *r, ZxValue source) {
  if (source.type == ZX_OBJECT && source.heap->builtin == ZX_ARRAY_ITERATOR) {
    return source;
  }
  int collection = zx_collection_kind(source);
  if (collection == ZX_BUILTIN_MAP || collection == ZX_BUILTIN_SET) {
    return collection_iterator(
        r, source, zx_utf8(r, collection == ZX_BUILTIN_MAP ? "entries" : "values"));
  }
  if (source.type == ZX_STRING) {
    source = array_from(r, &source, 1);
  }
  if (source.type == ZX_ARRAY || as_view(source)) {
    return array_iterator(r, source, zx_utf8(r, "values"));
  }
  if (source.type == ZX_OBJECT) {
    ZxValue key = zx_utf8(r, "next"), next = zx_get(r, source, key);
    if (next.type == ZX_FUNCTION) {
      ZxValue wrapper = zx_object(r, &key, &next, 1);
      ZxValue close = zx_utf8(r, "return");
      ZxValue finish = zx_get(r, source, close);
      if (finish.type == ZX_FUNCTION) {
        zx_set(r, wrapper, close, finish);
      }
      wrapper.heap->builtin = ZX_ARRAY_ITERATOR;
      return wrapper;
    }
  }
  zx_error("Iterator.from requires an iterable or iterator");
}

static int iterator_pull(ZxRuntime *r, ZxValue source, ZxValue *value) {
  ZxValue next = zx_get(r, source, zx_utf8(r, "next"));
  ZxValue resume = zx_void();
  ZxValue result = zx_call(r, next, &resume, 1);
  if (zx_truth(zx_get(r, result, zx_utf8(r, "done")))) {
    return 0;
  }
  *value = zx_get(r, result, zx_utf8(r, "value"));
  return 1;
}

static ZxValue iterator_step(ZxRuntime *r, int done, ZxValue item) {
  ZxValue keys[] = {zx_utf8(r, "done"), zx_utf8(r, "value")};
  ZxValue values[] = {zx_boolean(done), item};
  return zx_object(r, keys, values, 2);
}

enum {
  ITER_SOURCE,
  ITER_METHOD,
  ITER_ARGUMENT,
  ITER_INDEX,
  ITER_INNER,
  ITER_ITEM,
  ITER_BUSY
};

static ZxValue helper_next(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  (void)args;
  (void)n;
  ZxValue *state = fn.heap->items;
  ZxValue name = state[ITER_METHOD];
  if (zx_truth(state[ITER_BUSY])) {
    zx_error("iterator is already executing");
  }
  state[ITER_BUSY] = zx_boolean(1);
  int done = 1;
  while (state[ITER_SOURCE].type != ZX_VOID) {
    if (state[ITER_INNER].type != ZX_VOID) {
      if (iterator_pull(r, state[ITER_INNER], &state[ITER_ITEM])) {
        done = 0;
        break;
      }
      state[ITER_INNER] = zx_void();
    }
    if (named(name, "concat")) {
      size_t index = (size_t)state[ITER_INDEX].number;
      if (index == state[ITER_SOURCE].heap->length) {
        break;
      }
      state[ITER_INDEX].number++;
      state[ITER_INNER] = iterator_from(r, state[ITER_SOURCE].heap->items[index]);
      continue;
    }
    if (named(name, "chunks")) {
      state[ITER_ITEM] = zx_array(r, NULL, 0);
      size_t length = 0;
      while (length < state[ITER_ARGUMENT].number) {
        ZxValue item;
        if (!iterator_pull(r, state[ITER_SOURCE], &item)) {
          state[ITER_SOURCE] = zx_void();
          break;
        }
        zx_set(r, state[ITER_ITEM], zx_number(length++), item);
      }
      done = length == 0;
      break;
    }
    if (named(name, "take") && state[ITER_ARGUMENT].number == 0) {
      break;
    }
    if (!iterator_pull(r, state[ITER_SOURCE], &state[ITER_ITEM])) {
      break;
    }
    if (named(name, "drop") && state[ITER_ARGUMENT].number > 0) {
      state[ITER_ARGUMENT].number--;
      continue;
    }
    if (named(name, "take")) {
      state[ITER_ARGUMENT].number--;
    }
    if (state[ITER_ARGUMENT].type == ZX_FUNCTION) {
      ZxValue inputs[] = {state[ITER_ITEM], state[ITER_INDEX]};
      state[ITER_INDEX].number++;
      ZxValue mapped = array_callback(r, state[ITER_ARGUMENT], inputs, 2);
      if (named(name, "filter")) {
        if (!zx_truth(mapped)) {
          continue;
        }
      } else if (named(name, "flatMap")) {
        if (mapped.type == ZX_STRING) {
          zx_error("flatMap callback must return an object");
        }
        state[ITER_INNER] = iterator_from(r, mapped);
        continue;
      } else {
        state[ITER_ITEM] = mapped;
      }
    }
    done = 0;
    break;
  }
  ZxValue result = iterator_step(r, done, done ? zx_void() : state[ITER_ITEM]);
  if (done) {
    state[ITER_SOURCE] = state[ITER_ARGUMENT] = zx_void();
  }
  state[ITER_BUSY] = state[ITER_ITEM] = zx_void();
  return result;
}

static ZxValue iterator_call(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  ZxValue source = fn.heap->items[0], name = fn.heap->items[1];
  ZxValue arg = n ? args[0] : zx_void();
  if (named(name, "toArray")) {
    return array_from(r, &source, 1);
  }
  if (zx_is_symbol(name) && equal(name, well_known_key(r, "dispose"))) {
    ZxValue close = zx_get(r, source, zx_utf8(r, "return"));
    if (close.type == ZX_FUNCTION) {
      zx_call(r, close, NULL, 0);
    }
    return zx_void();
  }
  int chunks = named(name, "chunks");
  int limit = chunks || named(name, "drop") || named(name, "take");
  if (limit) {
    if (arg.type != ZX_NUMBER || isnan(arg.number) || trunc(arg.number) < 0 ||
        (chunks && (arg.number < 1 || arg.number > UINT32_MAX ||
                    trunc(arg.number) != arg.number))) {
      ZxValue message = zx_utf8(r, "invalid iterator limit");
      zx_throw(r, error_new(r, ZX_BUILTIN_RANGE_ERROR, &message, 1));
    }
    arg = zx_number(trunc(arg.number));
  } else if (arg.type != ZX_FUNCTION) {
    zx_error("iterator callback must be a function");
  }
  if (limit || named(name, "map") || named(name, "flatMap") || named(name, "filter")) {
    ZxValue state[] = {source,    name,      arg,      zx_number(0),
                       zx_void(), zx_void(), zx_void()};
    ZxValue next =
        zx_native_closure(r, helper_next, state, sizeof state / sizeof *state);
    ZxValue key = zx_utf8(r, "next"), helper = zx_object(r, &key, &next, 1);
    helper.heap->builtin = ZX_ARRAY_ITERATOR;
    return helper;
  }
  int reduce = named(name, "reduce"), every = named(name, "every"),
      some = named(name, "some"), find = named(name, "find");
  ZxValue live[] = {reduce && n > 1 ? args[1]
                    : every || some ? zx_boolean(every)
                                    : zx_void(),
                    zx_void()};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  size_t index = 0;
  while (iterator_pull(r, source, &live[1])) {
    if (reduce && !index && n < 2) {
      live[0] = live[1];
    } else {
      ZxValue inputs[] = {live[0], live[1], zx_number(index)};
      ZxValue result = array_callback(r, arg, inputs + !reduce, reduce ? 3 : 2);
      if (reduce) {
        live[0] = result;
      } else if ((every && !zx_truth(result)) || ((some || find) && zx_truth(result))) {
        live[0] = find ? live[1] : zx_boolean(some);
        break;
      }
    }
    index++;
  }
  r->roots = roots.parent;
  if (reduce && !index && n < 2) {
    ZxValue message = zx_utf8(r, "reduce of empty iterator with no initial value");
    zx_throw(r, error_new(r, ZX_BUILTIN_TYPE_ERROR, &message, 1));
  }
  return live[0];
}

static ZxValue iterator_access(ZxRuntime *r, ZxValue source, ZxValue key) {
  if (zx_is_symbol(key) && equal(key, well_known_key(r, "dispose"))) {
    ZxValue captures[] = {source, key};
    return zx_native_closure(r, iterator_call, captures, 2);
  }
  static const char *const methods[] = {"chunks", "some",    "every", "find", "forEach",
                                        "reduce", "drop",    "take",  "map",  "flatMap",
                                        "filter", "toArray", NULL};
  for (size_t i = 0; methods[i]; i++) {
    if (named(key, methods[i])) {
      ZxValue captures[] = {source, key};
      return zx_native_closure(r, iterator_call, captures, 2);
    }
  }
  return zx_void();
}

static ZxValue iterator_concat(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t n) {
  (void)fn;
  for (size_t i = 0; i < n; i++) {
    if (args[i].type != ZX_OBJECT && args[i].type != ZX_ARRAY) {
      property_error(r, "Iterator.concat expects iterable objects");
    }
  }
  ZxValue state[] = {zx_array(r, args, n),
                     zx_utf8(r, "concat"),
                     zx_void(),
                     zx_number(0),
                     zx_void(),
                     zx_void(),
                     zx_void()};
  ZxValue next = zx_native_closure(r, helper_next, state, sizeof state / sizeof *state);
  ZxValue key = zx_utf8(r, "next"), result = zx_object(r, &key, &next, 1);
  result.heap->builtin = ZX_ARRAY_ITERATOR;
  return result;
}

static void iterator_intrinsic(ZxRuntime *r, ZxValue name, ZxValue object) {
  int method = PROP_WRITE | PROP_CONFIG;
  if (named(name, "IteratorConstructor")) {
    builtin_field(r, object, "prototype",
                  intrinsic_prototype(r, zx_utf8(r, "Iterator")), 0);
    builtin_field(r, object, "from", zx_builtin(r, ZX_BUILTIN_ITERATOR_FROM), method);
    builtin_field(r, object, "concat", zx_native_closure(r, iterator_concat, NULL, 0),
                  method);
    return;
  }
  const char *const methods[] = {"chunks", "drop",    "take",   "some", "every",
                                 "find",   "forEach", "reduce", "map",  "flatMap",
                                 "filter", "toArray", NULL};
  for (size_t i = 0; methods[i]; i++) {
    builtin_field(r, object, methods[i],
                  iterator_access(r, object, zx_utf8(r, methods[i])), method);
  }
  ZxValue dispose = well_known_key(r, "dispose");
  put_field(r, object, dispose, iterator_access(r, object, dispose));
  save_state(r, object, dispose, (PropertyState){.flags = method});
}
