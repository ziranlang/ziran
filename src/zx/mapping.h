/* Private portable ordered-map protocol. Included after collections.h.
 * Native closures, not fields supplied by a guest, carry authority. */
enum {
  M_OWNER,
  M_TABLE,
  M_NATIVE,
  M_SEEN,
  M_GET,
  M_PUT,
  M_SYNC,
  M_KEYS,
  M_HASH,
  M_EQUAL,
  M_EQUAL_CONTEXT,
  M_EQUAL_FALLBACK,
  M_GET_BRIDGE,
  M_PUT_BRIDGE,
  M_CAPTURES
};

static ZxValue mapping_policy(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static ZxValue mapping_member(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static ZxValue mapping_dispatch(ZxRuntime *, ZxValue, const ZxValue *, size_t);

/* Read only an own, ordinary data field. Unrelated descriptors (such as the
 * adapter's size accessor) do not change that field's semantics. */
static ZxValue *mapping_field(ZxValue object, ZxValue key, int write) {
  if (object.type != ZX_OBJECT || (key.type != ZX_STRING && !zx_is_symbol(key)) ||
      named(key, "__proto__")) {
    return NULL;
  }
  const ObjectIndex *info = object.heap->data;
  if (info && info->descriptors.type != ZX_VOID) {
    ZxValue state = info->descriptors;
    if (state.type != ZX_OBJECT) {
      return NULL;
    }
    const ZxValue *flags = NULL;
    for (size_t i = 0; i < state.heap->length; ++i) {
      if (equal(state.heap->keys[i], key)) {
        flags = state.heap->items + i;
        break;
      }
    }
    if (flags &&
        (flags->type != ZX_ARRAY || flags->heap->length != 3 || flags->heap->data ||
         flags->heap->array_prototype || flags->heap->items[0].type != ZX_NUMBER ||
         ((int)flags->heap->items[0].number & PROP_ACCESSOR) ||
         (write && !((int)flags->heap->items[0].number & PROP_WRITE)))) {
      return NULL;
    }
  }
  for (size_t i = 0; i < object.heap->length; ++i) {
    if (equal(object.heap->keys[i], key)) {
      return object.heap->items + i;
    }
  }
  return NULL;
}

static ZxValue *mapping_named(ZxValue object, const char *key, int write) {
  if (object.type != ZX_OBJECT) {
    return NULL;
  }
  for (size_t i = 0; i < object.heap->length; ++i) {
    if (named(object.heap->keys[i], key)) {
      return mapping_field(object, object.heap->keys[i], write);
    }
  }
  return NULL;
}

static int mapping_string_clean(ZxRuntime *r) {
  ZxValue object = known_prototype(r, "Object"), string = known_prototype(r, "String");
  ZxValue prototypes[] = {object, string};
  for (unsigned i = 0; i < 2; ++i) {
    ZxValue prototype = prototypes[i];
    if (prototype.type == ZX_VOID) {
      continue;
    }
    if (prototype.type != ZX_OBJECT) {
      return 0;
    }
    const ObjectIndex *info = prototype.heap->data;
    if (info && info->prototype.type != ZX_VOID && info->prototype.type != ZX_NULL &&
        !same_value(info->prototype, object)) {
      return 0;
    }
    for (size_t j = 0; j < prototype.heap->length; ++j) {
      ZxValue key = prototype.heap->keys[j];
      if (named(key, "__hash__") || named(key, "__eq__") || named(key, "__ne__") ||
          named(key, "$type") || named(key, "$tuple") || named(key, "$genericBase")) {
        return 0;
      }
    }
  }
  if (string.type != ZX_VOID) {
    const ZxValue *point = mapping_named(string, "codePointAt", 0);
    const ZxValue *symbol = mapping_named(r->well_known_symbols, "iterator", 0);
    const ZxValue *iterator = symbol ? mapping_field(string, *symbol, 0) : NULL;
    if (!point || !native_function_is(r, *point, bound_sequence_call) ||
        point->heap->length != 3 || !named(point->heap->items[1], "codePointAt") ||
        point->heap->items[2].type != ZX_NUMBER ||
        point->heap->items[2].number != ZX_STRING || !iterator ||
        !native_function_is(r, *iterator, iterator_call) ||
        iterator->heap->length != 1 || !named(iterator->heap->items[0], "String")) {
      return 0;
    }
  }
  ZxValue prototype = known_prototype(r, "StringIterator");
  if (prototype.type != ZX_VOID) {
    const ZxValue *next = mapping_named(prototype, "next", 0);
    if (!next || !native_function_is(r, *next, iterator_call) ||
        next->heap->length != 1 || next->heap->items[0].type != ZX_NUMBER ||
        next->heap->items[0].number != ITER_STRING) {
      return 0;
    }
  }
  return 1;
}

static int mapping_same_field(ZxValue object, ZxValue key, ZxValue expected) {
  const ZxValue *value = mapping_field(object, key, 0);
  return value && same_value(*value, expected);
}

/* The FNV input is Unicode code points, matching the portable frontend's
 * string iterator, including lone surrogates. Empty strings hash to zero. */
static uint32_t mapping_string_hash(ZxValue key) {
  uint32_t hash = key.heap->length ? UINT32_C(2166136261) : 0;
  for (size_t i = 0; i < key.heap->length; ++i) {
    uint32_t code = key.heap->text[i];
    if (code >= 0xd800 && code <= 0xdbff && i + 1 < key.heap->length) {
      uint32_t low = key.heap->text[i + 1];
      if (low >= 0xdc00 && low <= 0xdfff) {
        code = 0x10000 + ((code - 0xd800) << 10) + low - 0xdc00;
        ++i;
      }
    }
    hash = (hash ^ code) * UINT32_C(16777619);
  }
  return hash;
}

static int mapping_policy_is(ZxRuntime *r, ZxValue fn, unsigned mode) {
  return native_function_is(r, fn, mapping_policy) && fn.heap->length == 2 &&
         fn.heap->items[0].type == ZX_NUMBER && fn.heap->items[0].number == mode &&
         fn.heap->items[1].type == ZX_FUNCTION;
}

static ZxValue mapping_policy(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  unsigned mode = (unsigned)fn.heap->items[0].number;
  if (!mode && n == 1 && args[0].type == ZX_STRING && mapping_string_clean(r)) {
    return zx_number(mapping_string_hash(args[0]));
  }
  if (mode == 1 && n == 2 && args[0].type == ZX_STRING && args[1].type == ZX_STRING &&
      mapping_string_clean(r)) {
    return zx_boolean(equal(args[0], args[1]));
  }
  return zx_call(r, fn.heap->items[1], args, n);
}

static int mapping_array(ZxValue value) {
  return value.type == ZX_ARRAY && !value.heap->data && !value.heap->array_prototype;
}

/* Native Map methods must still be the original runtime-owned functions.
 * Checking names chooses an operation; checking the native entry authorizes it. */
static int mapping_map_method(ZxRuntime *r, ZxValue map, const char *name) {
  if (zx_collection_kind(map) != ZX_BUILTIN_MAP || map.heap->items[2].type != ZX_VOID) {
    return 0;
  }
  ZxValue prototype = map.heap->items[1];
  const ZxValue *method = mapping_named(prototype, name, 0);
  return method && native_function_is(r, *method, collection_method) &&
         method->heap->length == 2 && method->heap->items[0].type == ZX_NUMBER &&
         method->heap->items[0].number == ZX_BUILTIN_MAP &&
         named(method->heap->items[1], name);
}

/* A bounded exact probe of the Records layout. This also detects changed
 * slots, cached hashes and aliases instead of assuming a mirror is genuine. */
static ZxValue *mapping_probe(ZxValue table, ZxValue key) {
  ZxValue *slots = mapping_named(table, "slots", 0);
  ZxValue *capacity = mapping_named(table, "capacity", 0);
  if (!slots || !mapping_array(*slots) || !capacity || capacity->type != ZX_NUMBER ||
      capacity->number < 8 || capacity->number > 256 ||
      (unsigned)capacity->number != capacity->number) {
    return NULL;
  }
  size_t size = (size_t)capacity->number, mask = size - 1;
  if ((size & mask) || slots->heap->length > size) {
    return NULL;
  }
  uint64_t bits = mapping_string_hash(key), perturb = bits;
  size_t at = (size_t)bits & mask;
  for (size_t i = 0; i < size + 16; ++i) {
    if (at >= slots->heap->length) {
      return NULL;
    }
    ZxValue entry = slots->heap->items[at];
    if (entry.type == ZX_VOID) {
      return NULL;
    }
    if (entry.type != ZX_NULL) {
      ZxValue *stored = mapping_named(entry, "key", 0);
      ZxValue *hash = mapping_named(entry, "hash", 0);
      if (!stored || stored->type != ZX_STRING || !hash || hash->type != ZX_NUMBER) {
        return NULL;
      }
      if (equal(*stored, key) && hash->number == bits) {
        return mapping_named(entry, "value", 1);
      }
    }
    perturb >>= 5;
    at = (at * 5 + 1 + (size_t)perturb) & mask;
  }
  return NULL;
}

/* No callbacks, allocations or property dispatch occur between this proof
 * and retirement. Missing/new/non-string keys remain on ordinary execution. */
static int mapping_ready(ZxRuntime *r, ZxValue cap) {
  if (r->depth >= 500 || r->lua_debug_event || r->heap_count > r->next_collection ||
      (r->next_collection_bytes && r->allocation_bytes >= r->next_collection_bytes) ||
      !mapping_string_clean(r) || !mapping_array(cap) ||
      cap.heap->length != M_CAPTURES) {
    return 0;
  }
  ZxValue *c = cap.heap->items;
  if (!mapping_array(c[M_KEYS]) || c[M_KEYS].heap->length != 8 ||
      !mapping_policy_is(r, c[M_HASH], 0) ||
      !mapping_policy_is(r, c[M_EQUAL_FALLBACK], 1)) {
    return 0;
  }
  const ZxValue *keys = c[M_KEYS].heap->items;
  unsigned indices[] = {M_TABLE, M_NATIVE, M_SEEN, M_SYNC, M_GET_BRIDGE, M_PUT_BRIDGE};
  for (unsigned i = 0; i < 6; ++i) {
    if (!mapping_same_field(c[M_OWNER], keys[i], c[indices[i]])) {
      return 0;
    }
  }
  const ZxValue *syncing = mapping_field(c[M_OWNER], keys[6], 1);
  if (!syncing || zx_truth(*syncing)) {
    return 0;
  }
  if (!mapping_same_field(c[M_TABLE], keys[7], c[M_HASH])) {
    return 0;
  }
  ZxValue *equal_fn = mapping_named(c[M_TABLE], "equal", 0);
  ZxValue *context = mapping_named(c[M_TABLE], "equal-context", 0);
  ZxValue *fallback = mapping_named(c[M_EQUAL_CONTEXT], "fallback", 0);
  ZxValue *order = mapping_named(c[M_TABLE], "order", 0);
  if (!equal_fn || !same_value(*equal_fn, c[M_EQUAL]) || !context ||
      !same_value(*context, c[M_EQUAL_CONTEXT]) || !fallback ||
      !same_value(*fallback, c[M_EQUAL_FALLBACK]) ||
      !mapping_named(c[M_EQUAL_CONTEXT], "truth", 0) ||
      !mapping_named(c[M_EQUAL_CONTEXT], "notimplemented", 0) || !order ||
      !mapping_array(*order) || order->heap->length > 128) {
    return 0;
  }
  if (!mapping_map_method(r, c[M_NATIVE], "has") ||
      !mapping_map_method(r, c[M_NATIVE], "entries") ||
      !mapping_map_method(r, c[M_NATIVE], "set") ||
      !mapping_map_method(r, c[M_SEEN], "get") ||
      !mapping_map_method(r, c[M_SEEN], "set")) {
    return 0;
  }
  const ZxValue *next = mapping_named(known_prototype(r, "MapIterator"), "next", 0);
  if (!next || !native_function_is(r, *next, iterator_call) ||
      next->heap->length != 1 || next->heap->items[0].type != ZX_NUMBER ||
      next->heap->items[0].number != ITER_MAP) {
    return 0;
  }
  Collection *native = c[M_NATIVE].heap->data, *seen = c[M_SEEN].heap->data;
  size_t live = 0;
  for (size_t i = 0; i < order->heap->length; ++i) {
    ZxValue entry = order->heap->items[i];
    ZxValue *active = mapping_named(entry, "live", 0);
    if (!active || active->type != ZX_BOOLEAN) {
      return 0;
    }
    if (!active->number) {
      continue;
    }
    for (size_t j = 0; j < i; ++j) {
      if (same_value(order->heap->items[j], entry)) {
        return 0;
      }
    }
    ZxValue *key = mapping_named(entry, "key", 0);
    ZxValue *value = mapping_named(entry, "value", 1);
    ZxValue *hash = mapping_named(entry, "hash", 0);
    if (!key || key->type != ZX_STRING || !value || !hash || hash->type != ZX_NUMBER ||
        hash->number != mapping_string_hash(*key) ||
        mapping_probe(c[M_TABLE], *key) != value) {
      return 0;
    }
    CollectionEntry *n = collection_find(native, *key),
                    *s = collection_find(seen, *key);
    if (!n || !s || !same_value(s->value, entry) || !same_value(n->value, *value)) {
      return 0;
    }
    ++live;
  }
  return live == native->size && live == seen->size;
}

static ZxValue mapping_member(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t n) {
  ZxValue cap = fn.heap->items[0];
  int write = fn.heap->items[1].number != 0;
  ZxValue *c = cap.heap->items;
  if (n == (size_t)(write ? 2 : 1) || (!write && n == 2)) {
    if (args[0].type == ZX_STRING && mapping_ready(r, cap)) {
      ZxValue *slot = zx_map_slot(c[M_NATIVE], args[0]);
      ZxValue *entry = mapping_probe(c[M_TABLE], args[0]);
      if (slot && entry) {
        if (write) {
          *slot = *entry = args[1];
          return zx_null();
        }
        return *slot;
      }
    }
  }
  return zx_call(r, c[write ? M_PUT : M_GET], args, n);
}

static ZxValue mapping_dispatch(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                size_t n) {
  int write = fn.heap->items[1].number != 0;
  if (n == (size_t)(write ? 3 : 4) && zx_collection_kind(args[0]) == ZX_BUILTIN_MAP &&
      (write || named(args[1], "get"))) {
    Collection *map = args[0].heap->data;
    ZxValue cap = map->mapping_bridge;
    if (mapping_ready(r, cap)) {
      ZxValue call = cap.heap->items[write ? M_PUT_BRIDGE : M_GET_BRIDGE];
      return zx_call(r, call, args + (write ? 1 : 2), 2);
    }
  }
  return zx_call(r, fn.heap->items[0], args, n);
}

static ZxValue mapping_builtin(ZxRuntime *r, const ZxValue *args, size_t n) {
  if (n != 2 || args[0].type != ZX_NUMBER || args[0].number < 0 ||
      !(args[0].number <= 4) || (unsigned)args[0].number != args[0].number ||
      !mapping_array(args[1])) {
    property_error(r, "invalid ordered-map protocol");
  }
  unsigned operation = (unsigned)args[0].number;
  ZxValue payload = args[1];
  if (operation == 4 && payload.heap->length == 4) {
    ZxValue *p = payload.heap->items;
    ZxValue *method = mapping_named(p[0], "get", 0);
    if (!method || !native_function_is(r, *method, mapping_member) ||
        method->heap->length != 2 || method->heap->items[1].type != ZX_NUMBER ||
        method->heap->items[1].number != 0 ||
        zx_collection_kind(p[1]) != ZX_BUILTIN_MAP ||
        zx_collection_kind(p[2]) != ZX_BUILTIN_MAP) {
      return p[0];
    }
    ZxValue cap = method->heap->items[0];
    if (!mapping_array(cap) || cap.heap->length != M_CAPTURES ||
        !same_value(cap.heap->items[M_OWNER], p[0])) {
      return p[0];
    }
    cap.heap->items[M_NATIVE] = p[1];
    cap.heap->items[M_SEEN] = p[2];
    cap.heap->items[M_SYNC] = p[3];
    Collection *map = p[1].heap->data;
    if (map->mapping_bridge.type == ZX_VOID && !map->mapping_ambiguous) {
      map->mapping_bridge = cap;
    } else if (!same_value(map->mapping_bridge, cap)) {
      map->mapping_bridge = zx_void();
      map->mapping_ambiguous = 1;
    }
    return p[0];
  }
  if (operation <= 1 && payload.heap->length == 1 &&
      payload.heap->items[0].type == ZX_FUNCTION) {
    ZxValue captures[] = {args[0], payload.heap->items[0]};
    return zx_native_closure(r, mapping_policy, captures, 2);
  }
  if (operation == 3 && payload.heap->length == 2 &&
      payload.heap->items[0].type == ZX_FUNCTION &&
      payload.heap->items[1].type == ZX_BOOLEAN) {
    return zx_native_closure(r, mapping_dispatch, payload.heap->items, 2);
  }
  if (operation != 2 || payload.heap->length != 8) {
    property_error(r, "invalid map bridge");
  }
  ZxValue *p = payload.heap->items;
  if (!mapping_array(p[M_KEYS]) || p[M_KEYS].heap->length != 8) {
    return p[M_OWNER];
  }
  for (unsigned i = 0; i < 8; ++i) {
    if (p[M_KEYS].heap->items[i].type != ZX_STRING) {
      return p[M_OWNER];
    }
  }
  ZxValue *get_slot = mapping_field(p[M_OWNER], p[M_KEYS].heap->items[4], 1);
  ZxValue *put_slot = mapping_field(p[M_OWNER], p[M_KEYS].heap->items[5], 1);
  if (!get_slot || !put_slot || !same_value(*get_slot, p[M_GET]) ||
      !same_value(*put_slot, p[M_PUT]) || p[M_GET].type != ZX_FUNCTION ||
      p[M_PUT].type != ZX_FUNCTION) {
    return p[M_OWNER];
  }
  ZxValue *hash = mapping_named(p[M_TABLE], "hash", 0);
  ZxValue *equal_fn = mapping_named(p[M_TABLE], "equal", 0);
  ZxValue *context = mapping_named(p[M_TABLE], "equal-context", 0);
  ZxValue *fallback = context ? mapping_named(*context, "fallback", 0) : NULL;
  if (!hash || !equal_fn || !context || !fallback || !mapping_policy_is(r, *hash, 0) ||
      !mapping_policy_is(r, *fallback, 1)) {
    return p[M_OWNER];
  }
  ZxValue captures[M_CAPTURES] = {0};
  memcpy(captures, p, 8 * sizeof *p);
  captures[M_KEYS] = zx_array(r, p[M_KEYS].heap->items, 8);
  captures[M_HASH] = *hash;
  captures[M_EQUAL] = *equal_fn;
  captures[M_EQUAL_CONTEXT] = *context;
  captures[M_EQUAL_FALLBACK] = *fallback;
  ZxValue cap = zx_array(r, captures, M_CAPTURES);
  ZxRoots roots = {r->roots, &cap, 1};
  r->roots = &roots;
  for (unsigned i = 0; i < 2; ++i) {
    ZxValue bound[] = {cap, zx_number(i)};
    ZxValue method = zx_native_closure(r, mapping_member, bound, 2);
    cap.heap->items[M_GET_BRIDGE + i] = method;
    *mapping_field(cap.heap->items[M_OWNER], cap.heap->items[M_KEYS].heap->items[4 + i],
                   1) = method;
  }
  r->roots = roots.parent;
  return p[M_OWNER];
}

/* External entry points used by frame tracing. No heap pointer is stored in
 * a reusable plan; this invocation's Map keeps the private state rooted. */
int zx_mapping_binding(ZxRuntime *r, ZxValue fn, ZxValue map, int write) {
  if (!native_function_is(r, fn, mapping_dispatch) || fn.heap->length != 2 ||
      fn.heap->items[0].type != ZX_FUNCTION || fn.heap->items[1].type != ZX_BOOLEAN ||
      !!fn.heap->items[1].number != !!write ||
      zx_collection_kind(map) != ZX_BUILTIN_MAP) {
    return 0;
  }
  ZxValue cap = ((Collection *)map.heap->data)->mapping_bridge;
  return mapping_ready(r, cap) && same_value(cap.heap->items[M_NATIVE], map);
}

unsigned zx_mapping_prefix(ZxValue map, const ZxHeap *source, size_t cursor,
                           unsigned limit) {
  if (cursor >= source->length) {
    return 0;
  }
  size_t available = source->length - cursor;
  unsigned count = 0;
  while (count < limit && count < available) {
    ZxValue key = source->items[cursor + count];
    if (key.type != ZX_STRING) {
      break;
    }
    ZxValue *slot = zx_map_slot(map, key);
    if (!slot || slot->type != ZX_NUMBER) {
      break;
    }
    ++count;
  }
  return count;
}

void zx_mapping_finish(ZxValue map) {
  ZxValue cap = ((Collection *)map.heap->data)->mapping_bridge;
  ZxValue *c = cap.heap->items;
  const ZxValue *order = mapping_named(c[M_TABLE], "order", 0);
  for (size_t i = 0; i < order->heap->length; ++i) {
    ZxValue entry = order->heap->items[i];
    const ZxValue *active = mapping_named(entry, "live", 0);
    if (!active->number) {
      continue;
    }
    const ZxValue *key = mapping_named(entry, "key", 0);
    ZxValue *value = mapping_named(entry, "value", 1);
    *value = *zx_map_slot(map, *key);
  }
}
