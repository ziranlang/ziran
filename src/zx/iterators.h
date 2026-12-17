/* A record holds the iterator and the next method read when it was opened.
 * Its return method is looked up only when the consumer closes it. */
static ZxValue read_field(ZxRuntime *, ZxValue, const char *);
static ZxValue all_keys(ZxRuntime *, ZxValue);
static int enumerable_own(ZxRuntime *, ZxValue, ZxValue);

static ZxValue iterator_step(ZxRuntime *r, int done, ZxValue item) {
  ZxValue keys[] = {zx_utf8(r, "value"), zx_utf8(r, "done")};
  ZxValue values[] = {item, zx_boolean(done)};
  return zx_object(r, keys, values, 2);
}

static int iterator_instance(ZxRuntime *r, ZxValue value) {
  ZxValue proto = intrinsic_prototype(r, zx_utf8(r, "Iterator"));
  while (proxy_object(value)) {
    value = object_prototype(r, value);
    if (equal(value, proto)) {
      return 1;
    }
  }
  return 0;
}

static ZxValue iterator_invoke(ZxRuntime *r, ZxValue source, ZxValue method) {
  if (method.type != ZX_FUNCTION) {
    property_error(r, "iterator method is not callable");
  }
  ZxValue live[] = {source, method};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  ZxValue result = invoke_with_receiver(r, method, source, NULL, 0);
  r->roots = roots.parent;
  return result;
}

static ZxValue iterator_direct(ZxRuntime *r, ZxValue source) {
  if (!proxy_object(source)) {
    property_error(r, "expected an iterator object");
  }
  ZxRoots roots = {r->roots, &source, 1};
  r->roots = &roots;
  ZxValue record[] = {source, read_field(r, source, "next")};
  r->roots = roots.parent;
  return zx_array(r, record, 2);
}

static ZxValue iterator_open(ZxRuntime *r, ZxValue value, int require_iterable) {
  if (!proxy_object(value) && value.type != ZX_STRING) {
    property_error(r, "expected an iterable or iterator");
  }
  ZxRoots roots = {r->roots, &value, 1};
  r->roots = &roots;
  ZxValue open = zx_get(r, value, well_known_key(r, "iterator"));
  if (require_iterable || (open.type != ZX_VOID && open.type != ZX_NULL)) {
    value = iterator_invoke(r, value, open);
  }
  ZxValue result = iterator_direct(r, value);
  r->roots = roots.parent;
  return result;
}

static ZxValue iterator_return(ZxRuntime *r, ZxValue source) {
  ZxValue finish = read_field(r, source, "return");
  if (finish.type == ZX_VOID || finish.type == ZX_NULL) {
    return iterator_step(r, 1, zx_void());
  }
  return iterator_invoke(r, source, finish);
}

static ZxValue iterator_close(ZxRuntime *r, ZxValue record) {
  ZxValue source = record.heap->items[0];
  if (source.type == ZX_VOID) {
    return zx_void();
  }
  record.heap->items[0] = zx_void();
  ZxRoots roots = {r->roots, &source, 1};
  r->roots = &roots;
  ZxValue result = iterator_return(r, source);
  r->roots = roots.parent;
  if (!proxy_object(result)) {
    property_error(r, "iterator return must return an object");
  }
  return result;
}

/* Mark the record done before calling guest code. If next, done or value
 * throws, IteratorClose must skip this record while unwinding the others. */
static int iterator_read(ZxRuntime *r, ZxValue record, ZxValue *value) {
  ZxValue live[] = {record.heap->items[0], zx_void()};
  if (live[0].type == ZX_VOID) {
    return 0;
  }
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  record.heap->items[0] = zx_void();
  live[1] = iterator_invoke(r, live[0], record.heap->items[1]);
  if (!proxy_object(live[1])) {
    property_error(r, "iterator next must return an object");
  }
  int more = !zx_truth(read_field(r, live[1], "done"));
  if (more) {
    if (value) {
      *value = read_field(r, live[1], "value");
    }
    record.heap->items[0] = live[0];
  }
  r->roots = roots.parent;
  return more;
}

static const struct {
  const char *name, *tag;
} iterator_kinds[] = {
    [ITER_ARRAY] = {"ArrayIterator", "Array Iterator"},
    [ITER_STRING] = {"StringIterator", "String Iterator"},
    [ITER_MAP] = {"MapIterator", "Map Iterator"},
    [ITER_SET] = {"SetIterator", "Set Iterator"},
    [ITER_REGEXP] = {"RegExpStringIterator", "RegExp String Iterator"},
    [ITER_WRAPPER] = {"WrapForValidIterator", NULL},
    [ITER_HELPER] = {"IteratorHelper", "Iterator Helper"}};

/* Internal state is traced with the object. All helpers inherit the same
 * next and return functions, including helpers created by Iterator.concat. */
static ZxValue iterator_object(ZxRuntime *r, enum IteratorKind kind, ZxValue state) {
  ZxValue object = zx_object(r, NULL, NULL, 0);
  ObjectIndex *info = object_info(r, object);
  info->prototype = intrinsic_prototype(r, zx_utf8(r, iterator_kinds[kind].name));
  info->iterator_kind = kind;
  info->iterator_state = state.heap;
  return object;
}

static ZxValue iterator_wrapper(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t n) {
  (void)args;
  ZxValue record = fn.heap->items[0];
  /* Wrappers forward results unmodified. Consumers validate them on use. */
  ZxValue source = record.heap->items[0];
  return n ? iterator_return(r, source)
           : iterator_invoke(r, source, record.heap->items[1]);
}

static ZxValue iterator_from(ZxRuntime *r, ZxValue source) {
  ZxValue record = iterator_open(r, source, 0);
  ZxRoots roots = {r->roots, &record, 1};
  r->roots = &roots;
  ZxValue result = record.heap->items[0];
  if (!iterator_instance(r, result)) {
    result = iterator_object(r, ITER_WRAPPER,
                             zx_native_closure(r, iterator_wrapper, &record, 1));
  }
  r->roots = roots.parent;
  return result;
}

static ZxValue string_iterator_next(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                    size_t n) {
  (void)args;
  (void)n;
  ZxValue text = fn.heap->items[0];
  size_t index = (size_t)fn.heap->items[1].number;
  if (text.type == ZX_VOID || index >= text.heap->length) {
    fn.heap->items[0] = zx_void();
    return iterator_step(r, 1, zx_void());
  }
  size_t width = zx_text_pair_at(text.heap->text, text.heap->length, index) ? 2 : 1;
  fn.heap->items[1].number += width;
  return iterator_step(r, 0, zx_string(r, text.heap->text + index, width));
}

enum {
  ITER_SOURCE,
  ITER_METHOD,
  ITER_ARGUMENT,
  ITER_INDEX,
  ITER_INNER,
  ITER_ITEM,
  ITER_BUFFER,
  ITER_OPTION,
  ITER_BUSY,
  ITER_SIZE
};

static ZxValue helper_advance(ZxRuntime *, ZxValue, const ZxValue *, size_t);

static ZxValue iterator_helper(ZxRuntime *r, ZxValue source, ZxValue name,
                               ZxValue argument, ZxValue option) {
  ZxValue state[ITER_SIZE] = {source, name, argument, zx_number(0)};
  state[ITER_OPTION] = option;
  ZxValue next = zx_native_closure(r, helper_advance, state, ITER_SIZE);
  return iterator_object(r, ITER_HELPER, next);
}

static ZxValue close_record(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  (void)fn;
  (void)n;
  return iterator_close(r, args[0]);
}

/* Close nested and joint iterators in reverse order. An existing exception
 * takes precedence over any later error obtained while closing. */
static void close_records(ZxRuntime *r, ZxValue records, ZxValue outer, int abrupt,
                          ZxValue error) {
  ZxValue live[] = {records, outer, error, zx_native_closure(r, close_record, NULL, 0)};
  ZxRoots roots = {r->roots, live, 4};
  r->roots = &roots;
  size_t count = records.type == ZX_ARRAY ? records.heap->length : 0;
  for (size_t i = count + 1; i; i--) {
    ZxValue record = i == 1 ? outer : records.heap->items[i - 2];
    if (record.type == ZX_ARRAY && record.heap->items[0].type != ZX_VOID) {
      ZxValue result;
      if (!zx_protected_call(r, live[3], &record, 1, &result) && !abrupt) {
        abrupt = 1;
        live[2] = result;
      }
    }
  }
  r->roots = roots.parent;
  if (abrupt) {
    zx_throw(r, live[2]);
  }
}

static void helper_close(ZxRuntime *r, ZxValue *state, int abrupt, ZxValue error) {
  ZxValue source = state[ITER_SOURCE], inner = state[ITER_INNER];
  ZxValue name = state[ITER_METHOD], records = zx_void();
  if (named(name, "zip") || named(name, "zipKeyed")) {
    records = source;
    source = zx_void();
  } else if (named(name, "concat")) {
    source = inner;
  } else if (inner.type == ZX_ARRAY) {
    records = zx_array(r, &inner, 1);
  }
  state[ITER_SOURCE] = state[ITER_INNER] = zx_void();
  close_records(r, records, source, abrupt, error);
}

static ZxValue zip_next(ZxRuntime *r, ZxValue *state) {
  ZxValue records = state[ITER_SOURCE], keys = state[ITER_ARGUMENT];
  int keyed = keys.type == ZX_ARRAY, longest = named(state[ITER_OPTION], "longest");
  int strict = named(state[ITER_OPTION], "strict"), any = 0, missing = 0;
  ZxValue row = state[ITER_ITEM] =
      keyed ? zx_object(r, NULL, NULL, 0) : zx_array(r, NULL, 0);
  if (keyed) {
    row.heap->builtin = ZX_NULL_PROTOTYPE;
  }
  for (size_t i = 0; i < records.heap->length; i++) {
    ZxValue item = zx_void();
    if (iterator_read(r, records.heap->items[i], &item)) {
      any = 1;
    } else if (longest) {
      item = state[ITER_BUFFER].heap->items[i];
    } else if (strict) {
      missing = 1;
    } else {
      helper_close(r, state, 0, zx_void());
      return iterator_step(r, 1, zx_void());
    }
    if (missing && any) {
      property_error(r, "iterators have different lengths");
    }
    if (keyed) {
      put_field(r, row, keys.heap->items[i], item);
    } else {
      put_array_index(r, row, i, item);
    }
  }
  return iterator_step(r, !any, any ? row : zx_void());
}

static ZxValue helper_advance(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  (void)n;
  ZxValue *state = fn.heap->items, name = state[ITER_METHOD];
  if (zx_truth(args[0])) {
    helper_close(r, state, 0, zx_void());
    return iterator_step(r, 1, zx_void());
  }
  ZxValue source = state[ITER_SOURCE];
  if (named(name, "zip") || named(name, "zipKeyed")) {
    return zip_next(r, state);
  }
  if (named(name, "chunks") || named(name, "windows")) {
    int windows = named(name, "windows");
    size_t size = (size_t)state[ITER_ARGUMENT].number;
    ZxValue buffer = state[ITER_BUFFER];
    if (buffer.type == ZX_VOID || !windows) {
      buffer = state[ITER_BUFFER] = zx_array(r, NULL, 0);
    } else if (buffer.heap->length == size) {
      memmove(buffer.heap->items, buffer.heap->items + 1, (size - 1) * sizeof(ZxValue));
      buffer.heap->length--;
      state[ITER_INDEX] = zx_number(1);
    }
    while (buffer.heap->length < size) {
      ZxValue item;
      if (!iterator_read(r, source, &item)) {
        state[ITER_SOURCE] = zx_void();
        if (!buffer.heap->length ||
            (windows && (state[ITER_INDEX].number ||
                         !named(state[ITER_OPTION], "allow-partial")))) {
          return iterator_step(r, 1, zx_void());
        }
        break;
      }
      put_array_index(r, buffer, buffer.heap->length, item);
    }
    return iterator_step(
        r, 0, windows ? zx_array(r, buffer.heap->items, buffer.heap->length) : buffer);
  }
  for (;;) {
    if (state[ITER_INNER].type != ZX_VOID) {
      if (iterator_read(r, state[ITER_INNER], &state[ITER_ITEM])) {
        return iterator_step(r, 0, state[ITER_ITEM]);
      }
      state[ITER_INNER] = zx_void();
    }
    if (named(name, "concat")) {
      size_t index = (size_t)state[ITER_INDEX].number;
      if (index == source.heap->length) {
        break;
      }
      state[ITER_INDEX].number += 2;
      ZxValue *pair = source.heap->items + index;
      state[ITER_INNER] = iterator_direct(r, iterator_invoke(r, pair[0], pair[1]));
      continue;
    }
    if (named(name, "take") && state[ITER_ARGUMENT].number == 0) {
      iterator_close(r, source);
      break;
    }
    int dropping = named(name, "drop") && state[ITER_ARGUMENT].number > 0;
    if (!iterator_read(r, source, dropping ? NULL : &state[ITER_ITEM])) {
      break;
    }
    if (dropping) {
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
        if (!proxy_object(mapped)) {
          property_error(r, "flatMap callback must return an object");
        }
        state[ITER_INNER] = iterator_open(r, mapped, 0);
        continue;
      } else {
        state[ITER_ITEM] = mapped;
      }
    }
    return iterator_step(r, 0, state[ITER_ITEM]);
  }
  return iterator_step(r, 1, zx_void());
}

static ZxValue helper_resume(ZxRuntime *r, ZxValue fn, int finish) {
  ZxValue *state = fn.heap->items;
  if (zx_truth(state[ITER_BUSY])) {
    property_error(r, "iterator is already executing");
  }
  if (state[ITER_SOURCE].type == ZX_VOID) {
    return iterator_step(r, 1, zx_void());
  }
  /* An unstarted helper completes before closing its inputs. After the first
   * yield, return() instead resumes execution and must reject reentry. */
  state[ITER_BUSY] = zx_boolean(!finish || state[ITER_BUSY].type != ZX_VOID);
  ZxValue result, closing = zx_boolean(finish);
  int ok = zx_protected_call(r, fn, &closing, 1, &result);
  state[ITER_BUSY] = zx_boolean(0);
  state[ITER_ITEM] = zx_void();
  if (!ok) {
    helper_close(r, state, 1, result);
  }
  if (zx_truth(read_field(r, result, "done"))) {
    state[ITER_SOURCE] = state[ITER_ARGUMENT] = state[ITER_BUFFER] = zx_void();
  }
  return result;
}

/* Each consumer starts with a record whose next slot is still empty. Validate
 * arguments and coerce the separator or limit before the observable Get. */
static ZxValue iterator_consume(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t n) {
  ZxValue record = fn.heap->items[0], name = fn.heap->items[1];
  ZxValue arg = n ? args[0] : zx_void(), option = n > 1 ? args[1] : zx_void();
  int chunks = named(name, "chunks"), windows = named(name, "windows");
  int limit = named(name, "take") || named(name, "drop");
  int includes = named(name, "includes"), join = named(name, "join");
  int array = named(name, "toArray");
  double skip = 0;
  int range_error = 0;
  if (chunks || windows) {
    if (arg.type != ZX_NUMBER || !isfinite(arg.number) ||
        trunc(arg.number) != arg.number) {
      property_error(r, "expected an integral iterator size");
    }
    range_error = arg.number < 1 || arg.number > UINT32_MAX;
    if (!range_error && windows && option.type != ZX_VOID &&
        !named(option, "only-full") && !named(option, "allow-partial")) {
      property_error(r, "invalid undersized window mode");
    }
  } else if (limit) {
    arg = zx_number(trunc(property_number(r, arg)));
    range_error = isnan(arg.number) || arg.number < 0 ||
                  (isfinite(arg.number) && arg.number > 9007199254740991.);
  } else if (includes) {
    if (option.type != ZX_VOID) {
      if (option.type != ZX_NUMBER || trunc(option.number) != option.number) {
        property_error(r, "expected an integral skip count");
      }
      skip = option.number;
      range_error = skip < 0 || (isfinite(skip) && skip > 9007199254740991.);
    }
  } else if (join) {
    arg = arg.type == ZX_VOID ? zx_utf8(r, ",") : zx_text(r, arg);
  } else if (!array && arg.type != ZX_FUNCTION) {
    property_error(r, "iterator callback must be a function");
  }
  if (range_error) {
    ZxValue message = zx_utf8(r, "invalid iterator limit");
    zx_throw(r, error_new(r, ZX_BUILTIN_RANGE_ERROR, &message, 1));
  }
  int reduce = named(name, "reduce"), every = named(name, "every"),
      some = named(name, "some"), find = named(name, "find");
  ZxValue live[] = {reduce                      ? option
                    : every || some || includes ? zx_boolean(every)
                                                : zx_void(),
                    zx_void(), arg, record.heap->items[0]};
  ZxRoots roots = {r->roots, live, 4};
  r->roots = &roots;
  record.heap->items[0] = zx_void();
  record.heap->items[1] = read_field(r, live[3], "next");
  record.heap->items[0] = live[3];
  if (limit || chunks || windows || named(name, "map") || named(name, "flatMap") ||
      named(name, "filter")) {
    r->roots = roots.parent;
    return iterator_helper(r, record, name, arg, option);
  }
  if (array || join) {
    live[0] = zx_array(r, NULL, 0);
  }
  size_t index = 0;
  while (iterator_read(r, record, &live[1])) {
    if (array || join) {
      ZxValue item = live[1];
      if (join) {
        item = item.type == ZX_VOID || item.type == ZX_NULL ? zx_utf8(r, "")
                                                            : zx_text(r, item);
      }
      put_array_index(r, live[0], index, item);
    } else if (includes) {
      if (index >= skip && same_key(live[1], arg)) {
        iterator_close(r, record);
        live[0] = zx_boolean(1);
        break;
      }
    } else if (reduce && !index && n < 2) {
      live[0] = live[1];
    } else {
      ZxValue inputs[] = {live[0], live[1], zx_number(index)};
      ZxValue result = array_callback(r, arg, inputs + !reduce, reduce ? 3 : 2);
      if (reduce) {
        live[0] = result;
      } else if ((every && !zx_truth(result)) || ((some || find) && zx_truth(result))) {
        live[0] = find ? live[1] : zx_boolean(some);
        iterator_close(r, record);
        break;
      }
    }
    index++;
  }
  if (join) {
    live[0] = array_join(r, live[0], arg, NULL);
  }
  if (reduce && !index && n < 2) {
    property_error(r, "reduce of empty iterator with no initial value");
  }
  r->roots = roots.parent;
  return live[0];
}

static ZxValue iterator_concat(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t n) {
  (void)fn;
  ZxValue pairs = zx_array(r, NULL, 0);
  ZxRoots roots = {r->roots, &pairs, 1};
  r->roots = &roots;
  for (size_t i = 0; i < n; i++) {
    if (!proxy_object(args[i])) {
      property_error(r, "Iterator.concat expects iterable objects");
    }
    ZxValue method = zx_get(r, args[i], well_known_key(r, "iterator"));
    if (method.type != ZX_FUNCTION) {
      property_error(r, "Iterator.concat expects an iterator method");
    }
    put_array_index(r, pairs, 2 * i, args[i]);
    put_array_index(r, pairs, 2 * i + 1, method);
  }
  r->roots = roots.parent;
  return iterator_helper(r, pairs, zx_utf8(r, "concat"), zx_void(), zx_void());
}

/* Open all inputs at construction time. The resulting helper pulls one row
 * per next() and tracks exhaustion independently for longest mode. */
static ZxValue zip_open(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  ZxValue *state = fn.heap->items;
  ZxValue records = state[0], name = state[1], input = n ? args[0] : zx_void();
  ZxValue options = n > 1 ? args[1] : zx_void();
  if (!proxy_object(input) || (options.type != ZX_VOID && !proxy_object(options))) {
    property_error(r, "expected zip inputs and options to be objects");
  }
  int keyed = named(name, "zipKeyed");
  ZxValue live[6] = {0};
  ZxRoots roots = {r->roots, live, 6};
  r->roots = &roots;
  ZxValue mode = live[0] =
      options.type == ZX_VOID ? zx_void() : read_field(r, options, "mode");
  int longest = named(mode, "longest");
  if (mode.type != ZX_VOID && !named(mode, "shortest") && !longest &&
      !named(mode, "strict")) {
    property_error(r, "invalid zip mode");
  }
  ZxValue padding = live[1] = longest ? read_field(r, options, "padding") : zx_void();
  if (padding.type != ZX_VOID && !proxy_object(padding)) {
    property_error(r, "zip padding must be an object");
  }
  ZxValue keys = live[2] = keyed ? zx_array(r, NULL, 0) : zx_void();
  if (keyed) {
    live[3] = all_keys(r, input);
  } else {
    state[2] = iterator_open(r, input, 1);
  }
  for (size_t i = 0;; i++) {
    if (keyed) {
      if (i == live[3].heap->length) {
        break;
      }
      ZxValue key = live[3].heap->items[i];
      if (!enumerable_own(r, input, key)) {
        continue;
      }
      live[4] = zx_get(r, input, key);
      if (live[4].type == ZX_VOID) {
        continue;
      }
      put_array_index(r, keys, keys.heap->length, key);
    } else if (!iterator_read(r, state[2], &live[4])) {
      break;
    }
    if (!proxy_object(live[4])) {
      property_error(r, "zip input must be an object");
    }
    put_array_index(r, records, records.heap->length, iterator_open(r, live[4], 0));
  }
  if (longest) {
    live[5] = heap(r, ZX_ARRAY, records.heap->length);
    if (padding.type != ZX_VOID) {
      if (!keyed) {
        state[2] = iterator_open(r, padding, 1);
      }
      for (size_t i = 0; i < records.heap->length; i++) {
        if (keyed) {
          live[5].heap->items[i] = zx_get(r, padding, keys.heap->items[i]);
        } else if (!iterator_read(r, state[2], &live[5].heap->items[i])) {
          break;
        }
      }
      if (!keyed) {
        iterator_close(r, state[2]);
      }
    }
  }
  ZxValue result = iterator_helper(r, records, name, keys, mode);
  object_info(r, result)->iterator_state->items[ITER_BUFFER] = live[5];
  r->roots = roots.parent;
  return result;
}

static ZxValue iterator_zip(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  ZxValue state[] = {zx_array(r, NULL, 0), fn.heap->items[0], zx_void()};
  ZxValue open = zx_native_closure(r, zip_open, state, 3), result;
  ZxRoots roots = {r->roots, &open, 1};
  r->roots = &roots;
  if (!zx_protected_call(r, open, args, n, &result)) {
    close_records(r, state[0], open.heap->items[2], 1, result);
  }
  r->roots = roots.parent;
  return result;
}

#ifndef ZX_NO_ASYNC
static ZxValue iterator_async_dispose(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                      size_t n) {
  (void)fn;
  (void)n;
  ZxValue method = read_field(r, args[0], "return");
  if (method.type != ZX_VOID && method.type != ZX_NULL) {
    zx_await(r, iterator_invoke(r, args[0], method));
  }
  return zx_void();
}
#endif

static ZxValue iterator_dispatch(ZxRuntime *r, ZxValue source, ZxValue name,
                                 const ZxValue *args, size_t n) {
  if (name.type == ZX_ARRAY) {
    ZxValue *accessor = name.heap->items;
    if (!zx_truth(accessor[3])) {
      return accessor[2];
    }
    if (!proxy_object(source) || equal(source, accessor[0])) {
      property_error(r, "invalid Iterator prototype setter receiver");
    }
    ZxValue fields = property_storage(r, source, 1), value = n ? args[0] : zx_void();
    if (source.type == ZX_ARRAY) {
      fields = array_fields(r, source, 1);
    }
    if (fields.type != ZX_OBJECT) {
      property_error(r, "invalid Iterator prototype setter receiver");
    }
    if (own_field(r, fields, accessor[1])) {
      zx_set(r, source, accessor[1], value);
    } else {
      put_field(r, fields, accessor[1], value);
    }
    return zx_void();
  }
  if (named(name, "iterator") || named(name, "asyncIterator")) {
    return source;
  }
  if (named(name, "asyncDispose")) {
#ifndef ZX_NO_ASYNC
    return zx_async_start(r, zx_native_closure(r, iterator_async_dispose, NULL, 0),
                          &source, 1);
#else
    zx_error("async disposal requires the async runtime");
#endif
  }
  if (named(name, "dispose")) {
    ZxValue close = read_field(r, source, "return");
    if (close.type != ZX_VOID && close.type != ZX_NULL) {
      iterator_invoke(r, source, close);
    }
    return zx_void();
  }
  if (named(name, "String")) {
    if (source.type == ZX_VOID || source.type == ZX_NULL) {
      property_error(r, "missing string iterator receiver");
    }
    ZxValue state[] = {zx_text(r, source), zx_number(0)};
    return iterator_object(r, ITER_STRING,
                           zx_native_closure(r, string_iterator_next, state, 2));
  }
  if (named(name, "Map") || named(name, "Set")) {
    int map = named(name, "Map");
    if (zx_collection_kind(source) != (map ? ZX_BUILTIN_MAP : ZX_BUILTIN_SET)) {
      property_error(r, "incompatible collection iterator receiver");
    }
    return collection_iterator(r, source, zx_utf8(r, map ? "entries" : "values"));
  }
  if (!proxy_object(source)) {
    property_error(r, "expected an iterator object");
  }
  /* The sign selects next or return. The magnitude identifies the required
   * internal slots even if guest code has since changed the prototype. */
  if (name.type == ZX_NUMBER) {
    int kind = (int)fabs(name.number), finish = name.number < 0;
    ObjectIndex *info = source.type == ZX_OBJECT ? source.heap->data : NULL;
    if (!info || info->iterator_kind != kind || !info->iterator_state) {
      property_error(r, "invalid iterator receiver");
    }
    ZxValue state = {ZX_FUNCTION, .heap = info->iterator_state};
    return kind == ITER_HELPER ? helper_resume(r, state, finish)
                               : zx_call(r, state, &name, finish);
  }
  ZxValue initial[] = {source, zx_void()};
  ZxValue params[] = {zx_array(r, initial, 2), name};
  ZxValue consume = zx_native_closure(r, iterator_consume, params, 2), result;
  ZxRoots roots = {r->roots, &consume, 1};
  r->roots = &roots;
  if (!zx_protected_call(r, consume, args, n, &result)) {
    close_records(r, zx_void(), params[0], 1, result);
  }
  r->roots = roots.parent;
  return result;
}

static ZxValue iterator_call(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  return iterator_dispatch(r, zx_void(), fn.heap->items[0], args, n);
}

static ZxValue *array_values_state(ZxRuntime *r, ZxValue next, ZxValue iterator) {
  ObjectIndex *info = iterator.type == ZX_OBJECT ? iterator.heap->data : NULL;
  if (!info || info->iterator_kind != ITER_ARRAY || !info->iterator_state ||
      !native_function_is(r, next, iterator_call) || next.heap->length != 1 ||
      next.heap->items[0].type != ZX_NUMBER ||
      next.heap->items[0].number != ITER_ARRAY || r->depth >= 508 ||
      r->lua_debug_event) {
    return NULL;
  }
  ZxValue *state = info->iterator_state->items;
  if (state[0].type != ZX_ARRAY || !named(state[2], "values")) {
    return NULL;
  }
  return state;
}

/* The batch keeps this cursor rooted through its iterator register. Only
   dense items are read, without allocation or guest calls. */
ZxValue *zx_iterator_values(ZxRuntime *r, ZxValue next, ZxValue iterator) {
  ZxValue *state = array_values_state(r, next, iterator);
  if (!state || state[0].heap->data || state[0].heap->array_prototype ||
      state[1].number >= state[0].heap->length) {
    return NULL;
  }
  return state;
}

/* Array.from has already opened the iterator and saved next. A plain dense
   suffix cannot call user code. Validate it in full before consuming even
   one item, and leave an externally held iterator permanently exhausted. */
static int copy_array_values(ZxRuntime *r, ZxValue record, ZxValue result) {
  ZxValue *pair = record.heap->items;
  ZxValue *state = array_values_state(r, pair[1], pair[0]);
  if (!state) {
    return 0;
  }
  const ZxHeap *source = state[0].heap;
  if (source->data || source->array_prototype || state[1].number > source->length) {
    return 0;
  }
  size_t first = (size_t)state[1].number;
  for (size_t i = first; i < source->length; ++i) {
    if (source->items[i].type == ZX_VOID) {
      return 0;
    }
  }
  size_t count = source->length - first;
  if (count) {
    zx_reserve_values(r, result.heap, count);
    memcpy(result.heap->items, source->items + first, count * sizeof(ZxValue));
    result.heap->length = count;
  }
  state[0] = pair[0] = zx_void();
  return 1;
}

/* Only a built-in array values iterator can consume the element here. A miss
   leaves its cursor untouched, including when the value itself is undefined.
   The full IteratorStep path owns exhaustion, accessors and custom methods. */
ZxValue zx_iterator_value(ZxRuntime *r, ZxValue next, ZxValue iterator) {
  ZxValue *state = array_values_state(r, next, iterator);
  if (!state) {
    return zx_void();
  }
  const ZxValue *item = zx_guard_element(state[0].heap, state[1].number);
  if (!item) {
    return zx_void();
  }
  state[1].number += 1;
  return *item;
}

static ZxValue iterator_constructor(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                    size_t n) {
  (void)fn;
  (void)args;
  (void)n;
  property_error(r, "Iterator is an abstract constructor");
  return zx_void();
}

static ZxValue iterator_function(ZxRuntime *r, ZxNative method, ZxValue operation,
                                 const char *name, int length) {
  ZxValue fn = zx_native_closure(r, method, &operation, 1);
  ZxValue fields = function_fields(r, fn, 1);
  builtin_field(r, fields, "name", zx_utf8(r, name), PROP_CONFIG);
  builtin_field(r, fields, "length", zx_number(length), PROP_CONFIG);
  return fn;
}

static void iterator_symbol(ZxRuntime *r, ZxValue proto, const char *key,
                            const char *operation) {
  char label[48];
  snprintf(label, sizeof label, "[Symbol.%s]", key);
  ZxValue property = well_known_key(r, key);
  put_field(r, proto, property,
            iterator_function(r, iterator_call, zx_utf8(r, operation), label, 0));
  save_state(r, proto, property, (PropertyState){.flags = PROP_WRITE | PROP_CONFIG});
}

static void iterator_accessor(ZxRuntime *r, ZxValue proto, ZxValue property,
                              const char *label, ZxValue initial) {
  ZxValue slots[] = {proto, property, initial, zx_boolean(0)};
  char name[48];
  snprintf(name, sizeof name, "get %s", label);
  ZxValue get = iterator_function(r, iterator_call, zx_array(r, slots, 4), name, 0);
  slots[3] = zx_boolean(1);
  snprintf(name, sizeof name, "set %s", label);
  ZxValue set = iterator_function(r, iterator_call, zx_array(r, slots, 4), name, 1);
  put_field(r, proto, property, zx_void());
  save_state(r, proto, property,
             (PropertyState){PROP_ACCESSOR | PROP_CONFIG, get, set});
}

static ZxValue iterator_intrinsic(ZxRuntime *r, ZxValue name, ZxValue object) {
  const int method = PROP_WRITE | PROP_CONFIG;
  if (named(name, "IteratorConstructor")) {
    ZxValue ctor = zx_native_closure(r, iterator_constructor, &object, 1);
    ctor.heap->function_properties = ctor.heap->items;
    put_field(r, r->prototypes, name, ctor);
    builtin_field(r, object, "name", zx_utf8(r, "Iterator"), PROP_CONFIG);
    builtin_field(r, object, "length", zx_number(0), PROP_CONFIG);
    builtin_field(r, object, "prototype",
                  intrinsic_prototype(r, zx_utf8(r, "Iterator")), 0);
    ZxValue from = zx_builtin(r, ZX_BUILTIN_ITERATOR_FROM);
    ZxValue fields = function_fields(r, from, 1);
    builtin_field(r, fields, "name", zx_utf8(r, "from"), PROP_CONFIG);
    builtin_field(r, fields, "length", zx_number(1), PROP_CONFIG);
    builtin_field(r, object, "from", from, method);
    const char *statics[] = {"concat", "zip", "zipKeyed"};
    for (size_t i = 0; i < 3; i++) {
      const char *key = statics[i];
      builtin_field(r, object, key,
                    iterator_function(r, i ? iterator_zip : iterator_concat,
                                      zx_utf8(r, key), key, i != 0),
                    method);
    }
    return ctor;
  }
  const char *const methods[] = {"chunks",  "windows",  "drop",    "take",
                                 "some",    "every",    "find",    "forEach",
                                 "reduce",  "map",      "flatMap", "filter",
                                 "toArray", "includes", "join",    NULL};
  for (size_t i = 0; methods[i]; i++) {
    const char *key = methods[i];
    int length = strcmp(key, "toArray") && strcmp(key, "join");
    builtin_field(r, object, key,
                  iterator_function(r, iterator_call, zx_utf8(r, key), key, length),
                  method);
  }
  iterator_symbol(r, object, "iterator", "iterator");
  iterator_symbol(r, object, "dispose", "dispose");
  iterator_accessor(r, object, zx_utf8(r, "constructor"), "constructor",
                    intrinsic_prototype(r, zx_utf8(r, "IteratorConstructor")));
  iterator_accessor(r, object, well_known_key(r, "toStringTag"), "[Symbol.toStringTag]",
                    zx_utf8(r, "Iterator"));
  return object;
}

static int initialize_iterator_prototype(ZxRuntime *r, ZxValue name, ZxValue proto) {
  if (named(name, "AsyncIterator")) {
    iterator_symbol(r, proto, "asyncIterator", "asyncIterator");
    iterator_symbol(r, proto, "asyncDispose", "asyncDispose");
    return 1;
  }
  if (named(name, "String") || named(name, "Map") || named(name, "Set")) {
    iterator_symbol(r, proto, "iterator",
                    named(name, "String") ? "String"
                    : named(name, "Map")  ? "Map"
                                          : "Set");
    return 0;
  }
  for (size_t i = 1; i < sizeof iterator_kinds / sizeof *iterator_kinds; i++) {
    if (!named(name, iterator_kinds[i].name)) {
      continue;
    }
    object_info(r, proto)->prototype = intrinsic_prototype(r, zx_utf8(r, "Iterator"));
    if (iterator_kinds[i].tag) {
      ZxValue key = well_known_key(r, "toStringTag");
      put_field(r, proto, key, zx_utf8(r, iterator_kinds[i].tag));
      save_state(r, proto, key, (PropertyState){.flags = PROP_CONFIG});
    }
    builtin_field(r, proto, "next",
                  iterator_function(r, iterator_call, zx_number(i), "next", 0),
                  PROP_WRITE | PROP_CONFIG);
    if (i == ITER_HELPER || i == ITER_WRAPPER) {
      builtin_field(
          r, proto, "return",
          iterator_function(r, iterator_call, zx_number(-(int)i), "return", 0),
          PROP_WRITE | PROP_CONFIG);
    }
    return 1;
  }
  return 0;
}
