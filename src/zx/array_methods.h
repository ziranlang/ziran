/* Dense arrays in the ZX runtimes. Keep callback output and sort buffers in the
 * root set because a guest callback can trigger collection or resize its input. */
static long array_offset(ZxRuntime *r, const ZxValue *args, size_t n, size_t index,
                         long fallback) {
  return index < n && args[index].type != ZX_VOID ? integer(r, args[index]) : fallback;
}

static size_t array_bound(long i, size_t length) {
  if (i < 0) {
    size_t distance = (size_t)(-(i + 1)) + 1;
    return distance > length ? 0 : length - distance;
  }
  return (size_t)i > length ? length : (size_t)i;
}

static ZxValue slice_buffer(ZxRuntime *r, ZxValue value, size_t first, size_t length) {
  NumericBuffer *source = as_buffer(value);
  ZxValue ctor = zx_get(r, value, zx_utf8(r, "constructor"));
  ZxRoots roots = {r->roots, &ctor, 1};
  r->roots = &roots;
  if (ctor.type != ZX_VOID) {
    if (!proxy_object(ctor)) {
      property_error(r, "invalid buffer constructor");
    }
    ctor = zx_get(r, ctor, well_known_key(r, "species"));
  }
  ZxValue result;
  if (ctor.type == ZX_VOID || ctor.type == ZX_NULL) {
    result = allocate_buffer(r, length, length, 0, source->shareable);
  } else {
    ZxValue size = zx_number(length);
    ZxValue params[] = {ctor, zx_array(r, &size, 1)};
    result = reflection_builtin(r, ZX_BUILTIN_REFLECT_CONSTRUCT, params, 2);
  }
  r->roots = roots.parent;
  NumericBuffer *dest = as_buffer(result);
  if (!dest || dest->shareable != source->shareable || dest->detached ||
      dest->size < length || dest == source || source->detached ||
      (dest->shared && dest->shared == source->shared)) {
    property_error(r, "invalid ArrayBuffer slice result");
  }
  /* Species construction can resize the source before copying. */
  if (first < source->size) {
    size_t available = source->size - first;
    unsigned char *from = source->shared ? source->shared->data : source->bytes;
    unsigned char *to = dest->shared ? dest->shared->data : dest->bytes;
    memcpy(to, from + first, length < available ? length : available);
  }
  return result;
}

static ZxValue buffer_method(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  ZxValue value = fn.heap->items[0], key = fn.heap->items[1];
  NumericBuffer *b = as_buffer(value);
  if (b->detached) {
    property_error(r, "detached ArrayBuffer");
  }
  size_t size = b->size;
  if (named(key, "slice")) {
    size_t first = array_bound(array_offset(r, args, n, 0, 0), size);
    size_t last = array_bound(array_offset(r, args, n, 1, (long)size), size);
    size_t length = last > first ? last - first : 0;
    return slice_buffer(r, value, first, length);
  }
  int resize = named(key, "resize") || named(key, "grow");
  if (resize ? !b->resizable : !zx_buffer_transferable(value)) {
    property_error(r, "invalid buffer operation");
  }
  double input = n && args[0].type != ZX_VOID ? trunc(property_number(r, args[0]))
                 : resize                     ? 0
                                              : (double)size;
  if (isnan(input)) {
    input = 0;
  }
  if (b->detached) {
    property_error(r, "detached ArrayBuffer");
  }
  size = b->size;
  unsigned char *bytes = b->shared ? b->shared->data : b->bytes;
  int variable = b->resizable && !named(key, "transferToFixedLength");
  if (input < 0 || input > UINT32_MAX || (variable && input > b->maximum) ||
      (b->shareable && input < size)) {
    ZxValue msg = zx_utf8(r, "invalid buffer length");
    zx_throw(r, error_new(r, ZX_BUILTIN_RANGE_ERROR, &msg, 1));
  }
  size_t length = (size_t)input;
  if (resize) {
    if (length < size) {
      memset(bytes + length, 0, size - length);
    }
    b->size = length;
    return zx_void();
  }
  ZxValue result =
      allocate_buffer(r, length, variable ? b->maximum : length, variable, 0);
  memcpy(as_buffer(result)->bytes, bytes, size < length ? size : length);
  zx_buffer_detach(value);
  return result;
}

static int apply_descriptor(ZxRuntime *, ZxValue, ZxValue, ZxValue);
static ZxValue object_tag(ZxRuntime *, ZxValue);

/* Array result methods create own properties. They must not call inherited
 * setters, even when a custom species constructor supplies the result. */
static void create_array_element(ZxRuntime *r, ZxValue array, size_t index,
                                 ZxValue value) {
  if (array.type == ZX_ARRAY && !array.heap->data && index < UINT32_MAX) {
    put_array_index(r, array, index, value);
    return;
  }
  ZxValue keys[] = {zx_utf8(r, "value"), zx_utf8(r, "writable"),
                    zx_utf8(r, "enumerable"), zx_utf8(r, "configurable")};
  ZxValue values[] = {value, zx_boolean(1), zx_boolean(1), zx_boolean(1)};
  ZxValue desc = zx_object(r, keys, values, 4);
  desc.heap->builtin = ZX_NULL_PROTOTYPE;
  if (!apply_descriptor(r, array, zx_text(r, zx_number(index)), desc)) {
    property_error(r, "cannot create array result property");
  }
}

static size_t array_like_length(ZxRuntime *, ZxValue);
static int array_like_has(ZxRuntime *, ZxValue, size_t);
static ZxValue array_like_item(ZxRuntime *, ZxValue, size_t);

static void append_flat(ZxRuntime *r, ZxValue out, ZxValue item, long depth,
                        unsigned nesting, size_t *written) {
  ZxValue live[] = {out, item};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  if (depth <= 0 || !is_array_object(r, item)) {
    if (*written >= 9007199254740991ULL) {
      property_error(r, "flattened array exceeds the maximum safe index");
    }
    create_array_element(r, out, (*written)++, item);
  } else {
    if (nesting >= 512) {
      numeric_range_error(r, "array nesting limit exceeded");
    }
    size_t length = array_like_length(r, item);
    for (size_t i = 0; i < length; i++) {
      if (array_like_has(r, item, i)) {
        append_flat(r, out, array_like_item(r, item, i), depth - 1, nesting + 1,
                    written);
      }
    }
  }
  r->roots = roots.parent;
}

static ZxValue array_callback(ZxRuntime *r, ZxValue callback, ZxValue *args,
                              size_t count) {
  if (callback.heap->builtin >= 0) {
    size_t arity = zx_builtin_arity(callback.heap->builtin);
    if (arity > count) {
      zx_error("array callback requires too many arguments");
    }
    count = arity;
  }
  return zx_call(r, callback, args, count);
}

static size_t array_like_length(ZxRuntime *r, ZxValue obj) {
  if (obj.type == ZX_ARRAY) {
    return array_length(r, obj);
  }
  if (as_view(obj)) {
    return sequence_length(obj);
  }
  double n = trunc(property_number(r, zx_get(r, obj, zx_utf8(r, "length"))));
  if (!(n > 0)) {
    return 0;
  }
  n = fmin(n, 9007199254740991.0);
  return n >= (double)SIZE_MAX ? SIZE_MAX : (size_t)n;
}

static int array_like_has(ZxRuntime *r, ZxValue obj, size_t index) {
  if (as_view(obj)) {
    return index < sequence_length(obj);
  }
  if (obj.type == ZX_STRING) {
    return index < obj.heap->length;
  }
  return zx_has(r, obj, zx_number(index));
}

static ZxValue array_like_item(ZxRuntime *r, ZxValue obj, size_t index) {
  if (as_view(obj)) {
    return index < sequence_length(obj) ? sequence_item(obj, index) : zx_void();
  }
  return zx_get(r, obj, zx_number(index));
}

static ZxValue array_search(ZxRuntime *r, ZxValue v, ZxValue name, const ZxValue *args,
                            size_t n) {
  size_t length = array_like_length(r, v);
  int last = named(name, "lastIndexOf"), includes = named(name, "includes");
  ZxValue wanted = n ? args[0] : zx_void();
  double from = last ? (double)length - 1 : 0;
  if (length && n > 1) {
    from = trunc(property_number(r, args[1]));
    if (isnan(from)) {
      from = 0;
    } else if (from < 0) {
      from += length;
    }
    from = last ? fmin(from, (double)length - 1) : fmax(from, 0);
  }
  for (double i = from; i >= 0 && i < length; i += last ? -1 : 1) {
    if (!includes && !array_like_has(r, v, (size_t)i)) {
      continue;
    }
    ZxValue item = array_like_item(r, v, (size_t)i);
    if (equal(item, wanted) ||
        (includes && item.type == ZX_NUMBER && wanted.type == ZX_NUMBER &&
         isnan(item.number) && isnan(wanted.number))) {
      return includes ? zx_boolean(1) : zx_number(i == 0 ? 0 : i);
    }
  }
  return includes ? zx_boolean(0) : zx_number(-1);
}

static int visit_method(ZxValue name) {
  return named(name, "map") || named(name, "filter") || named(name, "flatMap") ||
         named(name, "some") || named(name, "every") || named(name, "forEach") ||
         named(name, "find") || named(name, "findLast") || named(name, "findIndex") ||
         named(name, "findLastIndex") || named(name, "reduce") ||
         named(name, "reduceRight");
}

static ZxValue array_species_create(ZxRuntime *, ZxValue, size_t);

static ZxValue flat_array_like(ZxRuntime *r, ZxValue source, const ZxValue *args,
                               size_t n) {
  size_t length = array_like_length(r, source), written = 0;
  long depth = array_offset(r, args, n, 0, 1);
  ZxValue output = array_species_create(r, source, 0);
  ZxValue live[] = {source, output};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  for (size_t i = 0; i < length; i++) {
    if (array_like_has(r, source, i)) {
      append_flat(r, output, array_like_item(r, source, i), depth, 0, &written);
    }
  }
  r->roots = roots.parent;
  return output;
}

static ZxValue visit_array(ZxRuntime *r, ZxValue v, ZxValue name, const ZxValue *args,
                           size_t n) {
  size_t length = array_like_length(r, v), start = 0, written = 0;
  if (!n || args[0].type != ZX_FUNCTION) {
    property_error(r, "array callback must be a function");
  }
  bool right = named(name, "reduceRight") || named(name, "findLast") ||
               named(name, "findLastIndex");
  bool reduce = named(name, "reduce") || named(name, "reduceRight");
  bool find = named(name, "find") || named(name, "findLast");
  bool index = named(name, "findIndex") || named(name, "findLastIndex");
  bool every = named(name, "every"), some = named(name, "some");
  bool map = named(name, "map"), flat = named(name, "flatMap"),
       filter = named(name, "filter");
  ZxValue output = zx_void();
  if (reduce) {
    if (n >= 2) {
      output = args[1];
    } else {
      while (start < length &&
             !array_like_has(r, v, right ? length - 1 - start : start)) {
        start++;
      }
      if (start == length) {
        property_error(r, "Reduce of empty array with no initial value");
      }
      output = array_like_item(r, v, right ? length - 1 - start : start);
      start++;
    }
  } else if (map || filter || flat) {
    output = array_species_create(r, v, map ? length : 0);
  } else if (every || some) {
    output = zx_boolean(every);
  } else if (index) {
    output = zx_number(-1);
  }
  ZxValue live[] = {output, zx_void()};
  ZxRoots roots = {r->roots, live, 2};
  r->roots = &roots;
  for (size_t step = start; step < length; step++) {
    size_t i = right ? length - 1 - step : step;
    if (!find && !index && !array_like_has(r, v, i)) {
      continue;
    }
    live[1] = array_like_item(r, v, i);
    ZxValue call[] = {live[0], live[1], zx_number((double)i), v};
    ZxValue result = !reduce && n > 1
                         ? invoke_with_receiver(r, args[0], args[1], call + 1, 3)
                         : array_callback(r, args[0], call + !reduce, reduce ? 4 : 3);
    if (reduce) {
      live[0] = result;
    } else if (map) {
      create_array_element(r, output, i, result);
    } else if (flat) {
      append_flat(r, output, result, 1, 0, &written);
    } else if (filter && zx_truth(result)) {
      create_array_element(r, output, written++, live[1]);
    } else if ((find || index) && zx_truth(result)) {
      live[0] = index ? zx_number((double)i) : live[1];
      break;
    } else if ((every && !zx_truth(result)) || (some && zx_truth(result))) {
      live[0] = zx_boolean(some);
      break;
    }
  }
  r->roots = roots.parent;
  return live[0];
}

static int array_after(ZxRuntime *r, ZxValue a, ZxValue b, ZxValue compare,
                       bool numeric) {
  if (a.type == ZX_VOID || b.type == ZX_VOID) {
    return a.type == ZX_VOID && b.type != ZX_VOID;
  }
  if (compare.type == ZX_FUNCTION) {
    ZxValue pair[] = {a, b};
    ZxValue result = array_callback(r, compare, pair, 2);
    return property_number(r, result) > 0;
  }
  if (numeric) {
    if (big_data(a) && big_data(b)) {
      return big_compare(big_data(a), big_data(b)) > 0;
    }
    if (isnan(a.number) || isnan(b.number)) {
      return isnan(a.number) && !isnan(b.number);
    }
    if (a.number == 0 && b.number == 0) {
      return !signbit(a.number) && signbit(b.number);
    }
    return a.number > b.number;
  }
  ZxValue left = zx_text(r, a);
  ZxRoots roots = {r->roots, &left, 1};
  r->roots = &roots;
  ZxValue right = zx_text(r, b);
  r->roots = roots.parent;
  return zx_truth(zx_binary(r, 10, left, right));
}

/* A stable merge compares a snapshot. Writes by the comparator cannot move or
 * invalidate pending input. Only the original prefix is written back. */
static void delete_array_like(ZxRuntime *, ZxValue, size_t);

static ZxValue sort_array(ZxRuntime *r, ZxValue v, ZxValue compare, bool copy,
                          bool numeric) {
  if (compare.type != ZX_VOID && compare.type != ZX_FUNCTION) {
    property_error(r, "sort comparator must be a function");
  }
  if (!proxy_object(v)) {
    v = reflection_builtin(r, ZX_BUILTIN_OBJECT, &v, 1);
  }
  ZxValue live[] = {heap(r, ZX_ARRAY, 0), zx_void(), v, compare};
  ZxRoots roots = {r->roots, live, 4};
  r->roots = &roots;
  size_t length = array_like_length(r, v);
  if (copy && length > UINT32_MAX) {
    numeric_range_error(r, "invalid array length");
  }
  /* sort skips absent indices. toSorted reads through holes. Grow the snapshot
   * as we go so a sparse receiver's length need not fit in a dense buffer. */
  ZxHeap *items = live[0].heap;
  for (size_t i = 0; i < length; i++) {
    if (copy || array_like_has(r, v, i)) {
      ZxValue item = array_like_item(r, v, i);
      zx_reserve_values(r, items, items->length + 1);
      items->items[items->length++] = item;
    }
  }
  size_t count = items->length;
  live[1] = heap(r, ZX_ARRAY, count);
  for (size_t width = 1; width < count; width *= 2) {
    ZxValue *src = live[0].heap->items, *dest = live[1].heap->items;
    for (size_t first = 0; first < count; first += 2 * width) {
      size_t middle = first + width < count ? first + width : count;
      size_t end = middle + width < count ? middle + width : count;
      size_t left = first, right = middle;
      for (size_t at = first; at < end; at++) {
        if (right < end && (left == middle ||
                            array_after(r, src[left], src[right], compare, numeric))) {
          dest[at] = src[right++];
        } else {
          dest[at] = src[left++];
        }
      }
    }
    ZxValue swap = live[0];
    live[0] = live[1];
    live[1] = swap;
  }
  if (!copy) {
    for (size_t i = 0; i < count; i++) {
      zx_set(r, v, zx_number(i), live[0].heap->items[i]);
    }
    for (size_t i = count; i < length; i++) {
      delete_array_like(r, v, i);
    }
  }
  r->roots = roots.parent;
  return copy ? live[0] : v;
}

static void delete_array_like(ZxRuntime *r, ZxValue obj, size_t index) {
  ZxValue args[] = {obj, zx_number(index)};
  reflection_builtin(r, ZX_BUILTIN_DELETE, args, 2);
}

/* Borrowed methods and arrays with descriptors must observe each Has, Get,
 * Set and Delete, including a final length write when the size is unchanged. */
static ZxValue splice_array_like(ZxRuntime *r, ZxValue obj, ZxValue name,
                                 const ZxValue *args, size_t n) {
  size_t length = array_like_length(r, obj), first = 0, remove = 0;
  int splice = named(name, "splice"), pop = named(name, "pop") || named(name, "shift");
  if (splice) {
    double start = n ? trunc(property_number(r, args[0])) : 0;
    if (start < 0) {
      start += length;
    }
    first = start > 0 ? (size_t)fmin(start, length) : 0;
    double count = n > 1 ? trunc(property_number(r, args[1])) : n ? length - first : 0;
    remove = count > 0 ? (size_t)fmin(count, length - first) : 0;
    if (n > 2) {
      args += 2;
      n -= 2;
    } else {
      n = 0;
    }
  } else if (pop) {
    n = 0;
    remove = length != 0;
    first = named(name, "pop") ? length - remove : 0;
  } else if (named(name, "push")) {
    first = length;
  }
  if (n > 9007199254740991ULL - (length - remove) || n > SIZE_MAX - (length - remove)) {
    property_error(r, "invalid array length");
  }
  size_t size = length - remove + n;
  ZxValue result = splice ? array_species_create(r, obj, remove)
                   : pop  ? (remove ? array_like_item(r, obj, first) : zx_void())
                          : zx_number(size);
  ZxRoots roots = {r->roots, &result, 1};
  r->roots = &roots;
  if (splice) {
    for (size_t i = 0; i < remove; i++) {
      if (array_like_has(r, obj, first + i)) {
        create_array_element(r, result, i, array_like_item(r, obj, first + i));
      }
    }
    zx_set(r, result, zx_utf8(r, "length"), zx_number(remove));
  }
  if (remove != n) {
    size_t tail = length - first - remove;
    for (size_t i = 0; i < tail; i++) {
      size_t offset = first + (n > remove ? tail - 1 - i : i);
      if (array_like_has(r, obj, offset + remove)) {
        zx_set(r, obj, zx_number(offset + n), array_like_item(r, obj, offset + remove));
      } else {
        delete_array_like(r, obj, offset + n);
      }
    }
    for (size_t i = length; i > size; i--) {
      delete_array_like(r, obj, i - 1);
    }
  }
  for (size_t i = 0; i < n; i++) {
    zx_set(r, obj, zx_number(first + i), args[i]);
  }
  zx_set(r, obj, zx_utf8(r, "length"), zx_number(size));
  r->roots = roots.parent;
  return result;
}

static int splice_method(ZxValue name) {
  return named(name, "splice") || named(name, "push") || named(name, "unshift") ||
         named(name, "pop") || named(name, "shift");
}

static ZxValue array_splice(ZxRuntime *r, ZxValue v, size_t first, size_t remove,
                            const ZxValue *insert, size_t count, bool copy) {
  size_t length = v.heap->length, tail = length - first - remove;
  if (count > UINT32_MAX - (length - remove)) {
    numeric_range_error(r, "invalid array length");
  }
  size_t size = length - remove + count;
  ZxValue result = heap(r, ZX_ARRAY, copy ? size : remove);
  if (remove && !copy) {
    memcpy(result.heap->items, v.heap->items + first, remove * sizeof(ZxValue));
  }
  ZxHeap *target = copy ? result.heap : v.heap;
  zx_reserve_values(r, target, size);
  if (copy && first) {
    memcpy(target->items, v.heap->items, first * sizeof(ZxValue));
  }
  if (tail) {
    memmove(target->items + first + count, v.heap->items + first + remove,
            tail * sizeof(ZxValue));
  }
  if (count) {
    memcpy(target->items + first, insert, count * sizeof(ZxValue));
  }
  target->length = size;
  if (copy) {
    for (size_t i = 0; i < size; i++) {
      target->items[i] = array_item(target, i);
    }
  }
  return result;
}

enum IteratorKind {
  ITER_ARRAY = 1,
  ITER_STRING,
  ITER_MAP,
  ITER_SET,
  ITER_REGEXP,
  ITER_WRAPPER,
  ITER_HELPER
};

static ZxValue iterator_object(ZxRuntime *, enum IteratorKind, ZxValue);
static ZxValue iterator_step(ZxRuntime *, int, ZxValue);

/* The iterator observes the source length on each advance. Once exhausted,
 * it must remain exhausted even if the source later grows. */
static ZxValue array_next(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  (void)args;
  (void)count;
  ZxValue *state = fn.heap->items;
  ZxValue source = state[0], index = state[1], mode = state[2], item = zx_void();
  bool done = source.type == ZX_VOID || index.number >= array_like_length(r, source);
  if (done) {
    state[0] = zx_void();
  } else {
    state[1] = zx_number(index.number + 1);
    if (named(mode, "keys")) {
      item = index;
    } else {
      item = array_like_item(r, source, (size_t)index.number);
      if (named(mode, "entries")) {
        ZxValue pair[] = {index, item};
        item = zx_array(r, pair, 2);
      }
    }
  }
  return iterator_step(r, done, item);
}

static ZxValue array_iterator(ZxRuntime *r, ZxValue source, ZxValue mode) {
  ZxValue captures[] = {source, zx_number(0), mode};
  return iterator_object(r, ITER_ARRAY, zx_native_closure(r, array_next, captures, 3));
}

static ZxValue iterator_direct(ZxRuntime *, ZxValue);
static int copy_array_values(ZxRuntime *, ZxValue, ZxValue);
static ZxValue iterator_invoke(ZxRuntime *, ZxValue, ZxValue);
static int iterator_read(ZxRuntime *, ZxValue, ZxValue *);
static void close_records(ZxRuntime *, ZxValue, ZxValue, int, ZxValue);

/* Read the iterator method before construction, and open it afterwards.
 * The result constructor receives a length only for array-like input. */
static ZxValue array_from_fill(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t n) {
  ZxValue *state = fn.heap->items;
  ZxValue source = args[0], mapper = n > 1 ? args[1] : zx_void();
  ZxValue receiver = n > 2 ? args[2] : zx_void();
  ZxValue constructor = state[0];
  int custom =
      is_constructor(r, constructor) && constructor.heap->builtin != ZX_BUILTIN_ARRAY;
  ZxValue method = state[1] = zx_get(r, source, well_known_key(r, "iterator"));
  int iterable = method.type != ZX_VOID && method.type != ZX_NULL;
  if (iterable && method.type != ZX_FUNCTION) {
    property_error(r, "Array.from requires a callable iterator method");
  }
  size_t length = iterable ? 0 : array_like_length(r, source);
  if (!custom && length > UINT32_MAX) {
    ZxValue message = zx_utf8(r, "invalid array length");
    zx_throw(r, error_new(r, ZX_BUILTIN_RANGE_ERROR, &message, 1));
  }
  if (custom) {
    ZxValue size = zx_number(length);
    ZxValue params[] = {constructor, zx_array(r, &size, !iterable)};
    state[2] = reflection_builtin(r, ZX_BUILTIN_REFLECT_CONSTRUCT, params, 2);
  } else {
    state[2] = zx_array(r, NULL, 0);
  }
  ZxValue result = state[2];
  if (iterable) {
    state[3] = iterator_direct(r, iterator_invoke(r, source, method));
    if (!custom && mapper.type == ZX_VOID && copy_array_values(r, state[3], result)) {
      return result;
    }
  }
  size_t i = 0;
  for (;; i++) {
    if (iterable) {
      if (!iterator_read(r, state[3], &state[4])) {
        break;
      }
    } else if (i < length) {
      state[4] = array_like_item(r, source, i);
    } else {
      break;
    }
    ZxValue index = zx_number(i);
    if (mapper.type == ZX_FUNCTION) {
      ZxValue call[] = {state[4], index};
      state[4] = mapper.heap->builtin >= 0
                     ? array_callback(r, mapper, call, 2)
                     : invoke_with_receiver(r, mapper, receiver, call, 2);
    }
    if (custom) {
      ZxValue keys[] = {zx_utf8(r, "value"), zx_utf8(r, "writable"),
                        zx_utf8(r, "enumerable"), zx_utf8(r, "configurable")};
      ZxValue values[] = {state[4], zx_boolean(1), zx_boolean(1), zx_boolean(1)};
      ZxValue spec = zx_object(r, keys, values, 4);
      if (!apply_descriptor(r, result, zx_text(r, index), spec)) {
        property_error(r, "cannot create Array.from result property");
      }
    } else {
      put_array_index(r, result, i, state[4]);
    }
  }
  if (custom) {
    zx_set(r, result, zx_utf8(r, "length"), zx_number(i));
  }
  return result;
}

static ZxValue array_from_constructor(ZxRuntime *r, ZxValue constructor,
                                      const ZxValue *args, size_t n) {
  if (!n || args[0].type == ZX_NULL || args[0].type == ZX_VOID) {
    property_error(r, "Array.from needs a source");
  }
  if (n > 1 && args[1].type != ZX_VOID && args[1].type != ZX_FUNCTION) {
    property_error(r, "Array.from mapper must be a function");
  }
  ZxValue state[5] = {constructor};
  ZxValue fill = zx_native_closure(r, array_from_fill, state, 5), result;
  ZxRoots roots = {r->roots, &fill, 1};
  r->roots = &roots;
  if (!zx_protected_call(r, fill, args, n, &result)) {
    close_records(r, zx_void(), fill.heap->items[3], 1, result);
  }
  r->roots = roots.parent;
  return result;
}

static ZxValue array_from(ZxRuntime *r, const ZxValue *args, size_t n) {
  return array_from_constructor(r, zx_void(), args, n);
}

static int plain_array_chain(ZxRuntime *r);

/* A large new Array(n) starts with just a logical length. A full fill
 * materializes every element, so reserve the dense slots once instead of
 * allocating a property name and descriptor lookup for every index. */
static int fill_new_sparse_array(ZxRuntime *r, ZxValue obj, size_t length,
                                 ZxValue value) {
  if (obj.type != ZX_ARRAY || obj.heap->length || !obj.heap->data ||
      obj.heap->builtin || obj.heap->array_prototype || !length ||
      length > SIZE_MAX / sizeof(ZxValue)) {
    return 0;
  }
  ZxHeap *fields = obj.heap->data;
  if (fields->length != 1 || fields->data || !named(fields->keys[0], "length") ||
      fields->items[0].type != ZX_NUMBER || fields->items[0].number != (double)length ||
      !plain_array_chain(r)) {
    return 0;
  }
  zx_reserve_values(r, obj.heap, length);
  for (size_t i = 0; i < length; ++i) {
    obj.heap->items[i] = value;
  }
  obj.heap->length = length;
  obj.heap->data = NULL;
  return 1;
}

static ZxValue array_range_method(ZxRuntime *r, ZxValue obj, ZxValue name,
                                  const ZxValue *args, size_t n) {
  size_t length = array_like_length(r, obj);
  int fill = named(name, "fill"), copy = named(name, "copyWithin");
  size_t offset = fill || copy;
  size_t to = copy ? array_bound(array_offset(r, args, n, 0, 0), length) : 0;
  size_t start = array_bound(array_offset(r, args, n, offset, 0), length);
  size_t end = n > offset + 1 && args[offset + 1].type != ZX_VOID
                   ? array_bound(integer(r, args[offset + 1]), length)
                   : length;
  if (fill) {
    ZxValue value = n ? args[0] : zx_void();
    if (start == 0 && end == length && fill_new_sparse_array(r, obj, length, value)) {
      return obj;
    }
    /* Bounds conversion can change length, descriptors or prototypes. Check
     * the live array afterward before filling ordinary writable dense slots. */
    if (obj.type == ZX_ARRAY && !obj.heap->data && !obj.heap->builtin &&
        !obj.heap->array_prototype && obj.heap->length == length &&
        plain_array_chain(r)) {
      for (size_t i = start; i < end; i++) {
        obj.heap->items[i] = value;
      }
      return obj;
    }
    for (size_t i = start; i < end; i++) {
      zx_set(r, obj, zx_number(i), value);
    }
    return obj;
  }
  size_t count = end > start ? end - start : 0;
  if (count > length - to) {
    count = length - to;
  }
  ZxValue result = copy ? obj : array_species_create(r, obj, count);
  ZxRoots roots = {r->roots, &result, 1};
  r->roots = &roots;
  int backwards = copy && start < to && to < start + count;
  for (size_t i = 0; i < count; i++) {
    size_t j = backwards ? count - i - 1 : i;
    if (array_like_has(r, obj, start + j)) {
      ZxValue item = array_like_item(r, obj, start + j);
      if (copy) {
        zx_set(r, result, zx_number(to + j), item);
      } else {
        create_array_element(r, result, j, item);
      }
    } else if (copy) {
      delete_array_like(r, result, to + j);
    }
  }
  if (!copy) {
    zx_set(r, result, zx_utf8(r, "length"), zx_number(count));
  }
  r->roots = roots.parent;
  return result;
}

/* Copying methods use ArrayCreate rather than species and read through holes.
 * Validate the result length before reading any indexed properties. */
static ZxValue copy_array_like(ZxRuntime *r, ZxValue obj, ZxValue name,
                               const ZxValue *args, size_t n) {
  size_t length = array_like_length(r, obj), first = 0, remove = 0, count = 0;
  int replace = named(name, "with");
  if (replace) {
    double index = trunc(property_number(r, n ? args[0] : zx_void()));
    if (isnan(index)) {
      index = 0;
    }
    if (index < 0) {
      index += length;
    }
    if (!(index >= 0 && index < length)) {
      numeric_range_error(r, "array replacement index out of range");
    }
    first = (size_t)index;
    remove = count = 1;
  } else {
    first = n ? array_bound(integer(r, args[0]), length) : 0;
    long requested = n > 1 ? integer(r, args[1]) : n ? (long)(length - first) : 0;
    remove = requested > 0 ? array_bound(requested, length - first) : 0;
    count = n > 2 ? n - 2 : 0;
  }
  if (count > 9007199254740991ULL - (length - remove)) {
    property_error(r, "invalid array length");
  }
  size_t size = length - remove + count;
  if (size > UINT32_MAX) {
    numeric_range_error(r, "invalid array length");
  }
  ZxValue result = heap(r, ZX_ARRAY, size);
  ZxRoots roots = {r->roots, &result, 1};
  r->roots = &roots;
  for (size_t i = 0; i < first; i++) {
    result.heap->items[i] = array_like_item(r, obj, i);
  }
  for (size_t i = 0; i < count; i++) {
    result.heap->items[first + i] =
        replace ? (n > 1 ? args[1] : zx_void()) : args[i + 2];
  }
  for (size_t i = first + remove; i < length; i++) {
    result.heap->items[i - remove + count] = array_like_item(r, obj, i);
  }
  r->roots = roots.parent;
  return result;
}

static ZxValue reverse_array_like(ZxRuntime *r, ZxValue obj, int copy) {
  size_t length = array_like_length(r, obj);
  if (copy && length > UINT32_MAX) {
    numeric_range_error(r, "invalid array length");
  }
  ZxValue live[] = {copy ? heap(r, ZX_ARRAY, length) : obj, zx_void(), zx_void()};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  for (size_t lower = 0; lower < (copy ? length : length / 2); lower++) {
    size_t upper = length - lower - 1;
    if (copy) {
      live[0].heap->items[lower] = array_like_item(r, obj, upper);
      continue;
    }
    int has_lower = array_like_has(r, obj, lower);
    if (has_lower) {
      live[1] = array_like_item(r, obj, lower);
    }
    int has_upper = array_like_has(r, obj, upper);
    if (has_upper) {
      live[2] = array_like_item(r, obj, upper);
      zx_set(r, obj, zx_number(lower), live[2]);
    } else if (has_lower) {
      delete_array_like(r, obj, lower);
    }
    if (has_lower) {
      zx_set(r, obj, zx_number(upper), live[1]);
    } else if (has_upper) {
      delete_array_like(r, obj, upper);
    }
  }
  r->roots = roots.parent;
  return live[0];
}

static ZxValue concat_array_like(ZxRuntime *r, ZxValue source, const ZxValue *args,
                                 size_t count) {
  ZxValue result = array_species_create(r, source, 0);
  ZxRoots roots = {r->roots, &result, 1};
  r->roots = &roots;
  size_t written = 0;
  for (size_t i = 0; i <= count; i++) {
    ZxValue item = i ? args[i - 1] : source;
    int spread = 0;
    if (proxy_object(item)) {
      ZxValue flag = zx_get(r, item, well_known_key(r, "isConcatSpreadable"));
      spread = flag.type == ZX_VOID ? is_array_object(r, item) : zx_truth(flag);
    }
    size_t length = spread ? array_like_length(r, item) : 1;
    if (length > SIZE_MAX - written || (double)length + written > 9007199254740991.0) {
      property_error(r, "invalid concatenated length");
    }
    for (size_t j = 0; j < length; ++j) {
      if (!spread || array_like_has(r, item, j)) {
        create_array_element(r, result, written + j,
                             spread ? array_like_item(r, item, j) : item);
      }
    }
    written += length;
  }
  zx_set(r, result, zx_utf8(r, "length"), zx_number(written));
  r->roots = roots.parent;
  return result;
}

static ZxValue array_string_method(ZxRuntime *r, ZxValue receiver, ZxValue name,
                                   const ZxValue *args, size_t n) {
  if (named(name, "join")) {
    return array_join(r, receiver, n ? args[0] : zx_void(), NULL);
  }
  if (named(name, "toLocaleString")) {
    return array_locale_string(r, receiver, args, n);
  }
  ZxValue join = zx_get(r, receiver, zx_utf8(r, "join"));
  return join.type == ZX_FUNCTION ? invoke_with_receiver(r, join, receiver, NULL, 0)
                                  : object_tag(r, receiver);
}

/* A fresh rest array has no own properties. A visible prototype may have
   replaced unshift or installed inherited index accessors. Inspect only raw
   data here. A miss must leave all observable lookup work to the call. */
static int no_index_properties(ZxValue fields) {
  if (fields.type == ZX_VOID) {
    return 1;
  }
  if (fields.type != ZX_OBJECT) {
    return 0;
  }
  for (size_t i = 0; i < fields.heap->length; i++) {
    size_t index;
    if (array_key(fields.heap->keys[i], &index)) {
      return 0;
    }
  }
  return 1;
}

static int plain_array_chain(ZxRuntime *r) {
  ZxValue array = known_prototype(r, "Array"), object = known_prototype(r, "Object");
  if (array.type != ZX_VOID) {
    if (array.type != ZX_ARRAY || array.heap->length || array.heap->array_prototype ||
        !no_index_properties(array_fields(r, array, 0))) {
      return 0;
    }
    ZxValue parent = explicit_parent(r, array);
    if (parent.type != ZX_VOID && parent.type != ZX_NULL && !equal(parent, object)) {
      return 0;
    }
  }
  if (object.type == ZX_VOID) {
    return 1;
  }
  if (!no_index_properties(object)) {
    return 0;
  }
  ZxValue parent = parent_record(object);
  return parent.type == ZX_VOID || parent.type == ZX_NULL;
}

/* Instantiating the ordinary prototypes does not change list operations.
   Inspect their data without calling getters or creating missing prototypes. */
static int default_list_methods(ZxRuntime *r, unsigned op) {
  if (r->prototypes.type != ZX_OBJECT) {
    return 1;
  }
  if (!plain_array_chain(r)) {
    return 0;
  }
  ZxValue array = known_prototype(r, "Array"), object = known_prototype(r, "Object");
  int repeat = op == ZX_GUARD_MUL;
  ZxValue number = repeat ? known_prototype(r, "Number") : zx_void();
  if (number.type == ZX_OBJECT) {
    ZxValue parent = parent_record(number);
    if (parent.type != ZX_VOID && parent.type != ZX_NULL && !equal(parent, object)) {
      return 0;
    }
  }
  ZxValue fields[] = {object, number,
                      array.type == ZX_ARRAY ? array_fields(r, array, 0) : zx_void()};
  int found = array.type == ZX_VOID;
  for (unsigned i = 0; i < 3; ++i) {
    if (fields[i].type != ZX_OBJECT) {
      continue;
    }
    ZxHeap *h = fields[i].heap;
    for (size_t j = 0; j < h->length; ++j) {
      ZxValue key = h->keys[j];
      if (named(key, "$tuple") ||
          (repeat && (named(key, "__mul__") || named(key, "__rmul__"))) ||
          (!repeat && zx_is_symbol(key) &&
           named(symbol_data(key)->description, "Symbol.isConcatSpreadable"))) {
        return 0;
      }
      if (i == 2 && named(key, repeat ? "push" : "concat")) {
        found = !(property_state(r, array, key).flags & PROP_ACCESSOR) &&
                array_intrinsic(r, h->items[j], key);
      }
    }
  }
  return found;
}

/* Lists have value slots, so a shallow copy preserves every element's
   identity. Tuple markers, descriptors, sparse slots and custom prototypes
   require the full operation. No guest code runs between allocation and the
   last copy. */
static inline int zx_dense_list(ZxValue list) {
  if (list.type != ZX_ARRAY || list.heap->data || list.heap->array_prototype ||
      list.heap->builtin) {
    return 0;
  }
  for (size_t i = 0; i < list.heap->length; ++i) {
    if (list.heap->items[i].type == ZX_VOID) {
      return 0;
    }
  }
  return 1;
}

int zx_list_binary(ZxRuntime *r, unsigned op, ZxValue a, ZxValue b, ZxValue *out) {
  if (op == ZX_GUARD_MUL && b.type == ZX_ARRAY) {
    ZxValue swap = a;
    a = b;
    b = swap;
  }
  if (!zx_dense_list(a) || !default_list_methods(r, op)) {
    return 0;
  }
  const size_t max =
      SIZE_MAX / sizeof(ZxValue) < UINT32_MAX ? SIZE_MAX / sizeof(ZxValue) : UINT32_MAX;
  size_t first = a.heap->length, total;
  if (op == ZX_GUARD_ADD) {
    if (!zx_dense_list(b) || first > max || b.heap->length > max - first) {
      return 0;
    }
    total = first + b.heap->length;
  } else {
    if (!zx_range_integer(b) || (first && b.number > (double)(max / first))) {
      return 0;
    }
    total = !first || b.number <= 0 ? 0 : first * (size_t)b.number;
  }
  *out = zx_heap_value(r, ZX_ARRAY, total);
  ZxValue *items = out->heap->items;
  if (first && total) {
    memcpy(items, a.heap->items, first * sizeof *items);
  }
  if (op == ZX_GUARD_ADD) {
    if (total > first) {
      memcpy(items + first, b.heap->items, (total - first) * sizeof *items);
    }
  } else {
    /* Reuse the initialized prefix and double it on every full copy. */
    while (first < total) {
      size_t n = first < total - first ? first : total - first;
      memcpy(items + first, items, n * sizeof *items);
      first += n;
    }
  }
  return 1;
}

int zx_default_prepend(ZxRuntime *r, ZxValue key) {
  if (!named(key, "unshift")) {
    return 0;
  }
  if (r->prototypes.type != ZX_OBJECT) {
    return 1;
  }
  if (!plain_array_chain(r)) {
    return 0;
  }
  ZxValue array = known_prototype(r, "Array");
  if (array.type == ZX_VOID) {
    return 1;
  }
  return !(property_state(r, array, key).flags & PROP_ACCESSOR) &&
         array_intrinsic(r, raw_field(r, array_fields(r, array, 0), key), key);
}

static ZxValue array_method(ZxRuntime *r, ZxValue v, ZxValue name, const ZxValue *args,
                            size_t n) {
  if (named(name, "join") || named(name, "toString") || named(name, "toLocaleString")) {
    return array_string_method(r, v, name, args, n);
  }
  if (named(name, "keys") || named(name, "values") || named(name, "entries")) {
    return array_iterator(r, v, name);
  }
  if (named(name, "with") || named(name, "toSpliced")) {
    return copy_array_like(r, v, name, args, n);
  }
  size_t length = v.heap->length;
  if (template_array(v) &&
      (named(name, "push") || named(name, "unshift") || named(name, "shift") ||
       named(name, "pop") || named(name, "splice") || named(name, "reverse") ||
       named(name, "fill") || named(name, "copyWithin"))) {
    property_error(r, "cannot modify a frozen template array");
  }
  /* push and unshift have no index coercions or species callbacks that
     can change the prototype chain after the check. */
  if (splice_method(name) &&
      (v.heap->data || v.heap->array_prototype || (!n && named(name, "splice")) ||
       ((known_prototype(r, "Array").type != ZX_VOID ||
         known_prototype(r, "Object").type != ZX_VOID) &&
        (!(named(name, "push") || named(name, "unshift")) || !plain_array_chain(r))))) {
    return splice_array_like(r, v, name, args, n);
  }
  if (named(name, "push") || named(name, "unshift")) {
    if (n > UINT32_MAX - length) {
      numeric_range_error(r, "invalid array length");
    }
    if (n) {
      zx_reserve_values(r, v.heap, length + n);
      size_t offset = named(name, "push") ? length : 0;
      if (!offset && length) {
        memmove(v.heap->items + n, v.heap->items, length * sizeof(ZxValue));
      }
      memcpy(v.heap->items + offset, args, n * sizeof(ZxValue));
      v.heap->length += n;
    }
    return zx_number((double)v.heap->length);
  }
  if (!n && (named(name, "pop") || named(name, "shift"))) {
    if (!length) {
      return zx_void();
    }
    bool shift = named(name, "shift");
    ZxValue result = array_item(v.heap, shift ? 0 : length - 1);
    if (shift && length > 1) {
      memmove(v.heap->items, v.heap->items + 1, (length - 1) * sizeof(ZxValue));
    }
    v.heap->length--;
    return result;
  }
  if (n && named(name, "splice")) {
    size_t first = array_bound(integer(r, args[0]), length);
    long requested = n > 1 ? array_offset(r, args, n, 1, 0) : (long)(length - first);
    size_t remove = requested > 0 ? array_bound(requested, length - first) : 0;
    return array_splice(r, v, first, remove, n > 2 ? args + 2 : NULL, n > 2 ? n - 2 : 0,
                        false);
  }
  if (n == 1 && named(name, "at")) {
    long i = integer(r, args[0]);
    if (i < 0) {
      i += (long)length;
    }
    if (i < 0 || (size_t)i >= length) {
      return zx_void();
    }
    return array_item(v.heap, i);
  }
  if (named(name, "includes") || named(name, "indexOf") || named(name, "lastIndexOf")) {
    return array_search(r, v, name, args, n);
  }
  if (named(name, "slice") || named(name, "copyWithin") || named(name, "fill")) {
    return array_range_method(r, v, name, args, n);
  }
  if (named(name, "reverse") || named(name, "toReversed")) {
    return reverse_array_like(r, v, named(name, "toReversed"));
  }
  if (named(name, "sort") || named(name, "toSorted")) {
    return sort_array(r, v, n ? args[0] : zx_void(), named(name, "toSorted"), false);
  }
  if (named(name, "concat")) {
    return concat_array_like(r, v, args, n);
  }
  if (named(name, "flat")) {
    return flat_array_like(r, v, args, n);
  }
  if (visit_method(name)) {
    return visit_array(r, v, name, args, n);
  }
  zx_error("unsupported array method");
}

static ZxValue typed_static(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  return typed_create(r, 0, (int)fn.heap->items[0].number, zx_void(), args, n);
}

/* TypedArray.from collects iterables before constructing the destination.
 * Array-like inputs instead expose each indexed read during the mapping loop.
 * Keep the original length even when mapping or conversion resizes a view. */
static ZxValue typed_create(ZxRuntime *r, int kind, int op, ZxValue ctor,
                            const ZxValue *args, size_t n) {
  if (!kind && ctor.type != ZX_FUNCTION) {
    property_error(r, "expected a typed array constructor");
  }
  ZxValue source = n ? args[0] : zx_void();
  ZxValue mapper = n > 1 && op == ZX_TA_FROM ? args[1] : zx_void();
  if (mapper.type != ZX_VOID && mapper.type != ZX_FUNCTION) {
    property_error(r, "typed array mapper must be a function");
  }
  ZxValue live[4] = {zx_void(), zx_void(), zx_void(), zx_void()};
  ZxRoots roots = {r->roots, live, 4};
  r->roots = &roots;
  size_t length = n;
  if (op == ZX_TA_FROM) {
    if (source.type == ZX_NULL || source.type == ZX_VOID) {
      property_error(r, "TypedArray.from needs a source");
    }
    ZxValue method = zx_get(r, source, well_known_key(r, "iterator"));
    if (method.type != ZX_VOID && method.type != ZX_NULL) {
      live[0] = iterator_direct(r, iterator_invoke(r, source, method));
      source = live[1] = zx_array(r, NULL, 0);
      while (iterator_read(r, live[0], &live[2])) {
        put_array_index(r, source, source.heap->length, live[2]);
      }
    }
    length = array_like_length(r, source);
  }
  if (kind) {
    live[3] = allocate_view(r, kind, length);
  } else {
    ZxValue size = zx_number(length);
    ZxValue params[] = {ctor, zx_array(r, &size, 1)};
    live[3] = reflection_builtin(r, ZX_BUILTIN_REFLECT_CONSTRUCT, params, 2);
  }
  NumericView *dest = as_view(live[3]);
  if (!dest || !refresh_view(dest) || dest->length < length) {
    property_error(r, "expected a typed array of sufficient length");
  }
  for (size_t i = 0; i < length; i++) {
    live[2] = op == ZX_TA_OF ? args[i] : array_like_item(r, source, i);
    if (mapper.type == ZX_FUNCTION) {
      ZxValue params[] = {live[2], zx_number(i)};
      live[2] =
          mapper.heap->builtin >= 0
              ? array_callback(r, mapper, params, 2)
              : invoke_with_receiver(r, mapper, n > 2 ? args[2] : zx_void(), params, 2);
    }
    view_write(dest, i, live[2]);
  }
  r->roots = roots.parent;
  return live[3];
}

static ZxValue typed_method(ZxRuntime *r, ZxValue value, ZxValue name,
                            const ZxValue *args, size_t n) {
  NumericView *view = as_view(value);
  if (!refresh_view(view) && !named(name, "subarray")) {
    property_error(r, "out-of-bounds typed array");
  }
  size_t length = view->length;
  if (view->kind == ZX_TA_U8) {
    if ((!n && named(name, "toHex")) || (n <= 1 && named(name, "toBase64"))) {
      return encode_bytes(r, view, named(name, "toHex"), n ? args[0] : zx_void());
    }
    if (named(name, "setFromHex") || named(name, "setFromBase64")) {
      return decode_view(r, view, named(name, "setFromHex"), args, n);
    }
  }
  if (!n && named(name, "valueOf")) {
    return value;
  }
  if ((n == 1 || n == 2) && named(name, "set")) {
    set_view(r, view, n == 2 ? buffer_index(r, args[1]) : 0, args[0]);
    return zx_void();
  }
  if (n <= 2 && (named(name, "subarray") || named(name, "slice"))) {
    size_t start = array_bound(array_offset(r, args, n, 0, 0), length);
    size_t end = array_bound(array_offset(r, args, n, 1, (long)length), length);
    size_t count = end > start ? end - start : 0;
    if (named(name, "subarray")) {
      ZxValue result = new_view(r, view->kind, view->buffer,
                                view->initial_offset + start * view->width, count);
      as_view(result)->tracking = view->tracking && (n < 2 || args[1].type == ZX_VOID);
      return result;
    }
    ZxValue copy = allocate_view(r, view->kind, count);
    if (count && !refresh_view(view)) {
      property_error(r, "out-of-bounds typed array");
    }
    if (count && start < view->length) {
      if (count > view->length - start) {
        count = view->length - start;
      }
      memcpy(view_bytes(as_view(copy)), view_bytes(view) + start * view->width,
             count * view->width);
    }
    return copy;
  }
  if ((n == 1 && named(name, "at")) || (n == 2 && named(name, "with"))) {
    long index = integer(r, args[0]);
    if (index < 0) {
      index += (long)length;
    }
    if (n == 1) {
      return view_read(view, (size_t)index);
    }
    ZxValue replacement = view_value(view, args[1]);
    if (!refresh_view(view) || index < 0 || (size_t)index >= view->length) {
      numeric_range_error(r, "typed array replacement index out of range");
    }
    ZxValue copy = allocate_view(r, view->kind, length);
    NumericView *dest = as_view(copy);
    for (size_t i = 0; i < length; i++) {
      view_write(dest, i, i == (size_t)index ? replacement : view_read(view, i));
    }
    return copy;
  }
  if (named(name, "fill")) {
    ZxValue fill = view_value(view, n ? args[0] : zx_void());
    ZxRoots roots = {r->roots, &fill, 1};
    r->roots = &roots;
    size_t start = array_bound(array_offset(r, args, n, 1, 0), length);
    size_t end = array_bound(array_offset(r, args, n, 2, (long)length), length);
    if (!refresh_view(view)) {
      property_error(r, "out-of-bounds typed array");
    }
    for (size_t i = start; i < end && i < view->length; i++) {
      view_write(view, i, fill);
    }
    r->roots = roots.parent;
    return value;
  }
  if (named(name, "copyWithin") && n >= 2 && n <= 3) {
    size_t to = array_bound(integer(r, args[0]), length);
    size_t start = array_bound(integer(r, args[1]), length);
    size_t end = array_bound(array_offset(r, args, n, 2, (long)length), length);
    size_t count = end > start ? end - start : 0;
    if (count > length - to) {
      count = length - to;
    }
    memmove(view_bytes(view) + to * view->width, view_bytes(view) + start * view->width,
            count * view->width);
    return value;
  }
  if (!n && (named(name, "reverse") || named(name, "toReversed"))) {
    ZxValue result =
        named(name, "reverse") ? value : allocate_view(r, view->kind, length);
    NumericView *target = as_view(result);
    for (size_t i = 0; i < (length + 1) / 2; i++) {
      unsigned char saved[8];
      size_t low = i * view->width, high = (length - i - 1) * view->width;
      memcpy(saved, view_bytes(view) + low, view->width);
      memmove(view_bytes(target) + low, view_bytes(view) + high, view->width);
      memcpy(view_bytes(target) + high, saved, view->width);
    }
    return result;
  }
  if (n <= 1 && (named(name, "sort") || named(name, "toSorted"))) {
    ZxValue sorted =
        sort_array(r, view_snapshot(r, view), n ? args[0] : zx_void(), true, true);
    ZxValue result = named(name, "sort") ? value : allocate_view(r, view->kind, length);
    set_view(r, as_view(result), 0, sorted);
    return result;
  }
  if ((named(name, "join") && n <= 1) || (!n && named(name, "toString"))) {
    return array_join(r, value, n ? args[0] : zx_void(), NULL);
  }
  if (n && n <= 2 &&
      (named(name, "includes") || named(name, "indexOf") ||
       named(name, "lastIndexOf"))) {
    return array_method(r, view_snapshot(r, view), name, args, n);
  }
  if ((n == 1 && (named(name, "map") || named(name, "filter") || named(name, "some") ||
                  named(name, "every") || named(name, "forEach") ||
                  named(name, "find") || named(name, "findLast") ||
                  named(name, "findIndex") || named(name, "findLastIndex"))) ||
      (n && n <= 2 && (named(name, "reduce") || named(name, "reduceRight")))) {
    ZxValue result = visit_array(r, value, name, args, n);
    if (named(name, "filter") || named(name, "map")) {
      ZxValue out = allocate_view(r, view->kind, result.heap->length);
      set_view(r, as_view(out), 0, result);
      return out;
    }
    return result;
  }
  zx_error("unsupported typed array method");
}

static ZxValue view_intrinsic(ZxRuntime *r, ZxValue value, ZxValue name,
                              const ZxValue *args, size_t n) {
  if (named(name, "toLocaleString")) {
    return array_locale_string(r, value, args, n);
  }
  if (!n && (named(name, "entries") || named(name, "keys") || named(name, "values"))) {
    return array_iterator(r, value, name);
  }
  return typed_method(r, value, name, args, n);
}

static ZxValue generic_array_method(ZxRuntime *r, ZxValue receiver, ZxValue name,
                                    const ZxValue *args, size_t n) {
  if (named(name, "flat")) {
    return flat_array_like(r, receiver, args, n);
  }
  if (named(name, "join") || named(name, "toString") || named(name, "toLocaleString")) {
    return array_string_method(r, receiver, name, args, n);
  }
  if (named(name, "with") || named(name, "toSpliced")) {
    return copy_array_like(r, receiver, name, args, n);
  }
  if (named(name, "slice") || named(name, "copyWithin") || named(name, "fill")) {
    return array_range_method(r, receiver, name, args, n);
  }
  if (named(name, "reverse") || named(name, "toReversed")) {
    return reverse_array_like(r, receiver, named(name, "toReversed"));
  }
  if (named(name, "concat")) {
    return concat_array_like(r, receiver, args, n);
  }
  if (splice_method(name)) {
    return splice_array_like(r, receiver, name, args, n);
  }
  if (visit_method(name)) {
    return visit_array(r, receiver, name, args, n);
  }
  if (named(name, "includes") || named(name, "indexOf") || named(name, "lastIndexOf")) {
    return array_search(r, receiver, name, args, n);
  }
  if (named(name, "entries") || named(name, "keys") || named(name, "values")) {
    return array_iterator(r, receiver, name);
  }
  return zx_method(r, receiver, name, args, n);
}

static ZxValue call_sequence_method(ZxRuntime *r, ZxValue fn, ZxValue receiver,
                                    const ZxValue *args, size_t n) {
  ZxValue name = fn.heap->items[1];
  int kind = (int)fn.heap->items[2].number;
  if (receiver.type == ZX_VOID || receiver.type == ZX_NULL) {
    property_error(r, "missing method receiver");
  }
  /* A borrowed method must not look up its name again on the receiver. */
  if (kind == ZX_USERDATA && as_view(receiver)) {
    return view_intrinsic(r, receiver, name, args, n);
  }
  if (kind == ZX_ARRAY && receiver.type == ZX_ARRAY) {
    return array_method(r, receiver, name, args, n);
  }
  if (kind == ZX_ARRAY && (named(name, "sort") || named(name, "toSorted"))) {
    return sort_array(r, receiver, n ? args[0] : zx_void(), named(name, "toSorted"),
                      false);
  }
  if (kind == ZX_ARRAY && receiver.type != ZX_ARRAY) {
    receiver = reflection_builtin(r, ZX_BUILTIN_OBJECT, &receiver, 1);
    ZxRoots roots = {r->roots, &receiver, 1};
    r->roots = &roots;
    ZxValue result = generic_array_method(r, receiver, name, args, n);
    r->roots = roots.parent;
    return result;
  }
  if (kind == ZX_STRING && !named(name, "toString") && !named(name, "valueOf")) {
    receiver = zx_text(r, receiver);
  } else if (receiver.type == ZX_OBJECT && receiver.heap->data) {
    receiver = ((ObjectIndex *)receiver.heap->data)->boxed;
  }
  if (receiver.type != kind) {
    property_error(r, "incompatible method receiver");
  }
  ZxRoots roots = {r->roots, &receiver, 1};
  r->roots = &roots;
  ZxValue result = kind == ZX_STRING ? zx_method_intrinsic(r, receiver, name, args, n)
                                     : zx_method(r, receiver, name, args, n);
  r->roots = roots.parent;
  return result;
}
