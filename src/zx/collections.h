/* Insertion order is independent of the hash buckets. A deleted slot is
 * skipped by live iterators. Reinserting a key appends a new slot. */
typedef struct {
  ZxValue key, value, token;
  size_t next;
  int live;
} CollectionEntry;

typedef struct Collection Collection;

struct Collection {
  CollectionEntry *entries;
  size_t *buckets, capacity, used, size;
  int kind;
  ZxValue cleanup;
  /* Private ordered-map adapter; never exposed as a guest property. */
  ZxValue mapping_bridge;
  int mapping_ambiguous;
  Collection *weak_next;
};

static void collection_free(void *data) {
  Collection *c = data;
  free(c->entries);
  free(c->buckets);
  free(c);
}

static void collection_trace(void *data, void (*mark)(ZxValue)) {
  Collection *c = data;
  mark(c->cleanup);
  mark(c->mapping_bridge);
  for (size_t i = 0; i < c->used; i++) {
    CollectionEntry *e = &c->entries[i];
    if (!e->live) {
      continue;
    }
    if (c->kind == ZX_BUILTIN_MAP || c->kind == ZX_BUILTIN_SET) {
      mark(e->key);
      mark(e->value);
    } else if (c->kind == ZX_BUILTIN_FINALIZATION_REGISTRY) {
      mark(e->value);
    }
  }
}

static const ZxClass collection_classes[] = {
    {"Map", collection_free, collection_trace},
    {"Set", collection_free, collection_trace},
    {"WeakMap", collection_free, collection_trace},
    {"WeakSet", collection_free, collection_trace},
    {"WeakRef", collection_free, collection_trace},
    {"FinalizationRegistry", collection_free, collection_trace}};

int zx_collection_kind(ZxValue value) {
  if (value.type == ZX_USERDATA) {
    for (size_t i = 0; i < sizeof collection_classes / sizeof *collection_classes;
         i++) {
      if (value.heap->userdata_class == &collection_classes[i]) {
        return ZX_BUILTIN_MAP + (int)i;
      }
    }
  }
  return 0;
}

ZxValue zx_collection_new(ZxRuntime *r, int kind) {
  if (kind < ZX_BUILTIN_MAP || kind > ZX_BUILTIN_FINALIZATION_REGISTRY) {
    zx_error("invalid collection kind");
  }
  Collection *c = allocate(sizeof *c);
  c->kind = kind;
  const ZxClass *cls = &collection_classes[kind - ZX_BUILTIN_MAP];
  ZxValue result = zx_userdata(r, cls, c, zx_void());
  result.heap->items[1] = intrinsic_prototype(r, zx_utf8(r, cls->name));
  return result;
}

static size_t collection_hash(ZxValue key) {
  if (key.type == ZX_STRING) {
    return zx_property_hash(key.heap);
  }
  /* SameValueZero folds both signs of zero and all NaN payloads. */
  uint64_t bits = 0;
  if (zx_is_reference(key)) {
    bits = big_data(key) ? big_low64(big_data(key)) : (uintptr_t)key.heap;
  } else if (key.type == ZX_NUMBER && key.number != 0 && !isnan(key.number)) {
    memcpy(&bits, &key.number, sizeof bits);
  }
  bits ^= (unsigned)key.type;
  bits ^= bits >> 33;
  bits *= UINT64_C(0xff51afd7ed558ccd);
  return (size_t)(bits ^ (bits >> 33));
}

static int same_key(ZxValue a, ZxValue b) {
  return equal(a, b) || (a.type == ZX_NUMBER && b.type == ZX_NUMBER &&
                         isnan(a.number) && isnan(b.number));
}

static CollectionEntry *collection_find(Collection *c, ZxValue key) {
  if (!c->size) {
    return NULL;
  }
  /* A dense integer key often coincides with its insertion ordinal. Test
     the actual live key, since deletions and mixed keys break that relation. */
  if (key.type == ZX_NUMBER && key.number >= 0 && key.number < c->used &&
      (size_t)key.number == key.number) {
    CollectionEntry *e = c->entries + (size_t)key.number;
    if (e->live && e->key.type == ZX_NUMBER && e->key.number == key.number) {
      return e;
    }
  }
  if (!c->buckets) {
    return NULL;
  }
  size_t at = c->buckets[collection_hash(key) & (c->capacity - 1)];
  while (at) {
    CollectionEntry *e = &c->entries[at - 1];
    if (e->live && same_key(e->key, key)) {
      return e;
    }
    at = e->next;
  }
  return NULL;
}

/* Return presence separately. A missing key still has to raise the language's
   own exception and a present undefined value is a successful lookup. */
ZxValue *zx_map_slot(ZxValue receiver, ZxValue key) {
  if (zx_collection_kind(receiver) != ZX_BUILTIN_MAP) {
    return NULL;
  }
  CollectionEntry *entry = collection_find(receiver.heap->data, key);
  return entry ? &entry->value : NULL;
}

int zx_collection_size(ZxValue receiver, double *out) {
  int kind = zx_collection_kind(receiver);
  if ((kind != ZX_BUILTIN_MAP && kind != ZX_BUILTIN_SET) ||
      receiver.heap->items[2].type != ZX_VOID) {
    return 0;
  }
  *out = (double)((Collection *)receiver.heap->data)->size;
  return 1;
}

int zx_map_read(ZxValue receiver, ZxValue key, ZxValue *out) {
  ZxValue *slot = zx_map_slot(receiver, key);
  if (!slot) {
    return 0;
  }
  *out = *slot;
  return 1;
}

static void collection_delete(Collection *c, CollectionEntry *e) {
  e->live = 0;
  e->key = e->value = e->token = zx_void();
  c->size--;
}

static void collection_append(Collection *c, ZxValue key, ZxValue value,
                              ZxValue token) {
  int grow = c->used == c->capacity;
  if (grow) {
    if (c->capacity > SIZE_MAX / 2 / sizeof(CollectionEntry)) {
      zx_error("collection too large");
    }
    size_t capacity = c->capacity ? c->capacity * 2 : 8;
    CollectionEntry *entries = realloc(c->entries, capacity * sizeof *entries);
    if (!entries) {
      zx_error("out of memory");
    }
    c->entries = entries;
    c->capacity = capacity;
  }
  /* While every live key is its insertion ordinal, the insertion array is
     already a complete index. On the first mismatch, including reinsertion
     into a deleted position, index all live entries in one pass. */
  if (!c->buckets && key.type == ZX_NUMBER && key.number == c->used) {
    c->entries[c->used++] = (CollectionEntry){key, value, token, 0, 1};
    c->size++;
    return;
  }
  if (grow || !c->buckets) {
    size_t capacity = c->capacity;
    CollectionEntry *entries = c->entries;
    size_t *buckets = allocate(capacity * sizeof *buckets);
    for (size_t i = 0; i < c->used; i++) {
      if (!entries[i].live) {
        continue;
      }
      size_t slot = collection_hash(entries[i].key) & (capacity - 1);
      entries[i].next = buckets[slot];
      buckets[slot] = i + 1;
    }
    free(c->buckets);
    c->buckets = buckets;
  }
  size_t slot = collection_hash(key) & (c->capacity - 1);
  c->entries[c->used] = (CollectionEntry){key, value, token, c->buckets[slot], 1};
  c->buckets[slot] = ++c->used;
  c->size++;
}

/* The trace has checked the receiver class. A store may append within
   reserved space. Never move the entries or run user code during a batch. */
ZxValue *zx_map_number(const ZxHeap *h, double index, int *inserted) {
  Collection *c = h->data;
  ZxValue key = {ZX_NUMBER, .number = index == 0 ? 0 : index};
  CollectionEntry *e = collection_find(c, key);
  if (e) {
    return &e->value;
  }
  if (!inserted || c->used == c->capacity || (!c->buckets && index != c->used)) {
    return NULL;
  }
  collection_append(c, key, (ZxValue){ZX_NUMBER, .number = 0}, (ZxValue){0});
  *inserted = 1;
  return &c->entries[c->used - 1].value;
}

/* No other mutation can have occurred after the last complete store. Its
   insertion is still the bucket head and the final insertion-order entry. */
void zx_map_undo_insert(ZxHeap *h) {
  Collection *c = h->data;
  CollectionEntry *e = c->entries + --c->used;
  if (c->buckets) {
    c->buckets[collection_hash(e->key) & (c->capacity - 1)] = e->next;
  }
  --c->size;
}

static int weak_key(ZxValue key) {
  return key.type == ZX_OBJECT || key.type == ZX_ARRAY || key.type == ZX_FUNCTION ||
         (key.type == ZX_USERDATA && !big_data(key) &&
          (!symbol_data(key) || !symbol_data(key)->registered));
}

void zx_collection_insert(ZxValue receiver, ZxValue key, ZxValue value) {
  if (!zx_collection_kind(receiver)) {
    zx_error("invalid collection receiver");
  }
  Collection *c = receiver.heap->data;
  if (c->kind >= ZX_BUILTIN_WEAK_MAP && !weak_key(key)) {
    zx_error("a weak reference requires an object");
  }
  if (key.type == ZX_NUMBER && key.number == 0) {
    key = zx_number(0);
  }
  if (c->kind == ZX_BUILTIN_SET) {
    value = key;
  }
  if (c->kind == ZX_BUILTIN_WEAK_SET || c->kind == ZX_BUILTIN_WEAK_REF) {
    value = zx_void();
  }
  CollectionEntry *e = collection_find(c, key);
  if (e) {
    e->value = value;
  } else {
    collection_append(c, key, value, zx_void());
  }
}

int zx_collection_next(ZxValue receiver, size_t *cursor, ZxValue *key, ZxValue *value) {
  int kind = zx_collection_kind(receiver);
  if (kind != ZX_BUILTIN_MAP && kind != ZX_BUILTIN_SET) {
    return 0;
  }
  Collection *c = receiver.heap->data;
  while (*cursor < c->used) {
    CollectionEntry *e = &c->entries[(*cursor)++];
    if (!e->live) {
      continue;
    }
    *key = e->key;
    *value = e->value;
    return 1;
  }
  return 0;
}

static ZxValue collection_advance(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                  size_t count) {
  (void)args;
  (void)count;
  ZxValue *state = fn.heap->items;
  size_t cursor = (size_t)state[1].number;
  ZxValue key, value, item = zx_void();
  int more = zx_collection_next(state[0], &cursor, &key, &value);
  if (more) {
    state[1] = zx_number(cursor);
    ZxValue pair[] = {key, value};
    item = named(state[2], "keys")     ? key
           : named(state[2], "values") ? value
                                       : zx_array(r, pair, 2);
  } else {
    state[0] = zx_void();
  }
  return iterator_step(r, !more, item);
}

static ZxValue collection_iterator(ZxRuntime *r, ZxValue source, ZxValue mode) {
  ZxValue captures[] = {source, zx_number(0), mode};
  int kind = zx_collection_kind(source) == ZX_BUILTIN_MAP ? ITER_MAP : ITER_SET;
  return iterator_object(r, kind,
                         zx_native_closure(r, collection_advance, captures, 3));
}

static ZxValue read_field(ZxRuntime *, ZxValue, const char *);
static ZxValue iterator_open(ZxRuntime *, ZxValue, int);
static ZxValue iterator_direct(ZxRuntime *, ZxValue);
static int iterator_read(ZxRuntime *, ZxValue, ZxValue *);
static ZxValue iterator_close(ZxRuntime *, ZxValue);

enum { SL_OTHER, SL_HAS, SL_KEYS, SL_OUT, SL_RECORD, SL_VALUE, SL_COUNT };

static int set_like_has(ZxRuntime *r, ZxValue *live, ZxValue key) {
  live[SL_VALUE] = key;
  return zx_truth(
      invoke_with_receiver(r, live[SL_HAS], live[SL_OTHER], &live[SL_VALUE], 1));
}

static void set_like_keys(ZxRuntime *r, ZxValue *live) {
  ZxValue iterator = invoke_with_receiver(r, live[SL_KEYS], live[SL_OTHER], NULL, 0);
  if (!proxy_object(iterator)) {
    property_error(r, "set-like keys must return an object");
  }
  live[SL_RECORD] = iterator_direct(r, iterator);
}

static ZxValue set_copy(ZxRuntime *r, Collection *c) {
  ZxValue out = zx_collection_new(r, ZX_BUILTIN_SET);
  for (size_t i = 0; i < c->used; i++) {
    if (c->entries[i].live) {
      zx_collection_insert(out, c->entries[i].key, c->entries[i].key);
    }
  }
  return out;
}

static void set_remove(ZxValue set, ZxValue key) {
  Collection *c = set.heap->data;
  CollectionEntry *e = collection_find(c, key);
  if (e) {
    collection_delete(c, e);
  }
}

/* GetSetRecord reads size, has and keys from any set-like argument, then
 * each operation consults the argument through those methods. */
static ZxValue set_like_operation(ZxRuntime *r, ZxValue receiver, ZxValue mode,
                                  ZxValue other) {
  ZxValue live[SL_COUNT] = {other};
  ZxRoots roots = {r->roots, live, SL_COUNT};
  r->roots = &roots;
  if (!proxy_object(other)) {
    property_error(r, "expected a set-like object");
  }
  double size = property_number(r, read_field(r, other, "size"));
  if (isnan(size)) {
    property_error(r, "set-like size is not a number");
  }
  size = trunc(size);
  if (size < 0) {
    numeric_range_error(r, "set-like size is negative");
  }
  live[SL_HAS] = read_field(r, other, "has");
  if (live[SL_HAS].type != ZX_FUNCTION) {
    property_error(r, "set-like has is not callable");
  }
  live[SL_KEYS] = read_field(r, other, "keys");
  if (live[SL_KEYS].type != ZX_FUNCTION) {
    property_error(r, "set-like keys is not callable");
  }
  Collection *a = receiver.heap->data;
  int small = (double)a->size <= size;
  ZxValue result = zx_void(), next;
  if (named(mode, "isSubsetOf") || (named(mode, "isDisjointFrom") && small)) {
    int subset = named(mode, "isSubsetOf");
    result = zx_boolean(!(subset && (double)a->size > size));
    for (size_t i = 0; zx_truth(result) && i < a->used; i++) {
      if (a->entries[i].live && set_like_has(r, live, a->entries[i].key) != subset) {
        result = zx_boolean(0);
      }
    }
  } else if (named(mode, "isSupersetOf") || named(mode, "isDisjointFrom")) {
    int superset = named(mode, "isSupersetOf");
    result = zx_boolean(!(superset && (double)a->size < size));
    if (zx_truth(result)) {
      set_like_keys(r, live);
      while (iterator_read(r, live[SL_RECORD], &next)) {
        if ((collection_find(a, next) != NULL) != superset) {
          iterator_close(r, live[SL_RECORD]);
          result = zx_boolean(0);
          break;
        }
      }
    }
  } else if (named(mode, "intersection") && small) {
    live[SL_OUT] = zx_collection_new(r, ZX_BUILTIN_SET);
    for (size_t i = 0; i < a->used; i++) {
      if (a->entries[i].live) {
        ZxValue key = a->entries[i].key;
        if (set_like_has(r, live, key)) {
          zx_collection_insert(live[SL_OUT], key, key);
        }
      }
    }
    result = live[SL_OUT];
  } else if (named(mode, "difference") && small) {
    live[SL_OUT] = set_copy(r, a);
    for (size_t i = 0; i < a->used; i++) {
      if (a->entries[i].live && set_like_has(r, live, a->entries[i].key)) {
        set_remove(live[SL_OUT], a->entries[i].key);
      }
    }
    result = live[SL_OUT];
  } else {
    int intersection = named(mode, "intersection"),
        difference = named(mode, "difference"), combine = named(mode, "union");
    live[SL_OUT] = intersection ? zx_collection_new(r, ZX_BUILTIN_SET) : set_copy(r, a);
    set_like_keys(r, live);
    while (iterator_read(r, live[SL_RECORD], &next)) {
      if (next.type == ZX_NUMBER && next.number == 0) {
        next = zx_number(0);
      }
      live[SL_VALUE] = next;
      int here = collection_find(a, next) != NULL;
      if (combine || (intersection && here)) {
        zx_collection_insert(live[SL_OUT], next, next);
      } else if (difference && here) {
        set_remove(live[SL_OUT], next);
      } else if (!combine && !intersection && !difference) {
        if (here) {
          set_remove(live[SL_OUT], next);
        } else {
          zx_collection_insert(live[SL_OUT], next, next);
        }
      }
    }
    result = live[SL_OUT];
  }
  r->roots = roots.parent;
  return result;
}

static ZxValue set_operation(ZxRuntime *r, ZxValue receiver, ZxValue mode,
                             ZxValue other) {
  int kind = zx_collection_kind(other);
  if (kind != ZX_BUILTIN_SET && kind != ZX_BUILTIN_MAP) {
    return set_like_operation(r, receiver, mode, other);
  }
  Collection *a = receiver.heap->data, *b = other.heap->data;
  int subset = named(mode, "isSubsetOf"), superset = named(mode, "isSupersetOf"),
      disjoint = named(mode, "isDisjointFrom"),
      intersection = named(mode, "intersection");
  if ((subset && a->size > b->size) || (superset && b->size > a->size)) {
    return zx_boolean(0);
  }
  if (superset || ((intersection || disjoint) && b->size < a->size)) {
    Collection *swap = a;
    a = b;
    b = swap;
  }
  int test = subset || superset || disjoint;
  int combine = named(mode, "union"), symmetric = named(mode, "symmetricDifference");
  ZxValue out = test ? zx_void() : zx_collection_new(r, ZX_BUILTIN_SET);
  for (size_t i = 0; i < a->used; i++) {
    if (!a->entries[i].live) {
      continue;
    }
    ZxValue key = a->entries[i].key;
    int present = collection_find(b, key) != NULL;
    if (test) {
      if (disjoint ? present : !present) {
        return zx_boolean(0);
      }
    } else if (combine || (intersection ? present : !present)) {
      zx_collection_insert(out, key, key);
    }
  }
  if (test) {
    return zx_boolean(1);
  }
  if (combine || symmetric) {
    for (size_t i = 0; i < b->used; i++) {
      if (!b->entries[i].live) {
        continue;
      }
      ZxValue key = b->entries[i].key;
      if (!collection_find(a, key)) {
        zx_collection_insert(out, key, key);
      }
    }
  }
  return out;
}

static ZxValue collection_method(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                 size_t count) {
  return collection_dispatch(r, fn, zx_void(), args, count);
}

/* Resolve an own data method without allocation, accessors or prototype walks.
   Prototype methods carry descriptors for their standard attributes, so the
   stricter descriptor-free record guard is insufficient here. */
int zx_trace_map_method(ZxRuntime *r, ZxValue receiver, ZxValue key, int write) {
  if (r->depth >= 504 || r->lua_debug_event ||
      zx_collection_kind(receiver) != ZX_BUILTIN_MAP ||
      receiver.heap->items[2].type != ZX_VOID || !named(key, write ? "set" : "get")) {
    return 0;
  }
  ZxValue prototype = receiver.heap->items[1];
  if (prototype.type != ZX_OBJECT) {
    return 0;
  }
  const ObjectIndex *info = prototype.heap->data;
  if (info && info->descriptors.type != ZX_VOID) {
    if (info->descriptors.type != ZX_OBJECT) {
      return 0;
    }
    const ObjectIndex *states = info->descriptors.heap->data;
    if (states && states->descriptors.type != ZX_VOID) {
      return 0;
    }
    const ZxValue *state = zx_plain_field(info->descriptors, key);
    if (state && (state->type != ZX_ARRAY || state->heap->length != 3 ||
                  state->heap->items[0].type != ZX_NUMBER ||
                  ((int)state->heap->items[0].number & PROP_ACCESSOR))) {
      return 0;
    }
  }
  for (size_t i = 0; i < prototype.heap->length; ++i) {
    if (!equal(prototype.heap->keys[i], key)) {
      continue;
    }
    ZxValue method = prototype.heap->items[i];
    return native_function_is(r, method, collection_method) &&
           method.heap->length == 2 && method.heap->items[0].type == ZX_NUMBER &&
           method.heap->items[0].number == ZX_BUILTIN_MAP &&
           equal(method.heap->items[1], key);
  }
  return 0;
}

static ZxValue collection_dispatch(ZxRuntime *r, ZxValue fn, ZxValue receiver,
                                   const ZxValue *args, size_t count) {
  if (zx_collection_kind(receiver) != (int)fn.heap->items[0].number) {
    property_error(r, "incompatible collection receiver");
  }
  ZxValue mode = fn.heap->items[1];
  Collection *c = receiver.heap->data;
  ZxValue key = count ? args[0] : zx_void(), value = count > 1 ? args[1] : zx_void();
  if (named(mode, "size")) {
    return zx_number(c->size);
  }
  if (named(mode, "register")) {
    ZxValue token = count > 2 ? args[2] : zx_void();
    if (!weak_key(key) || equal(key, value) ||
        (token.type != ZX_VOID && !weak_key(token))) {
      property_error(r, "invalid finalization registration");
    }
    collection_append(c, key, value, token);
    return zx_void();
  }
  if (named(mode, "unregister")) {
    if (!weak_key(key)) {
      property_error(r, "invalid unregister token");
    }
    size_t before = c->size;
    for (size_t i = 0; i < c->used; i++) {
      CollectionEntry *e = &c->entries[i];
      if (e->live && equal(e->token, key)) {
        collection_delete(c, e);
      }
    }
    return zx_boolean(before != c->size);
  }
  if (named(mode, "deref")) {
    return c->size ? c->entries[0].key : zx_void();
  }
  if (named(mode, "entries") || named(mode, "keys") || named(mode, "values")) {
    return collection_iterator(r, receiver, mode);
  }
  if (named(mode, "clear")) {
    for (size_t i = 0; i < c->used; i++) {
      if (c->entries[i].live) {
        collection_delete(c, &c->entries[i]);
      }
    }
    return zx_void();
  }
  if (named(mode, "forEach")) {
    if (key.type != ZX_FUNCTION) {
      property_error(r, "forEach requires a callback");
    }
    size_t cursor = 0;
    ZxValue call[] = {zx_void(), zx_void(), receiver};
    while (zx_collection_next(receiver, &cursor, &call[1], &call[0])) {
      array_callback(r, key, call, 3);
    }
    return zx_void();
  }
  if (named(mode, "add") || named(mode, "set")) {
    if ((c->kind == ZX_BUILTIN_WEAK_MAP || c->kind == ZX_BUILTIN_WEAK_SET) &&
        !weak_key(key)) {
      property_error(r, "invalid weak collection key");
    }
    zx_collection_insert(receiver, key, value);
    return receiver;
  }
  CollectionEntry *e = collection_find(c, key);
  if (named(mode, "has")) {
    return zx_boolean(e != NULL);
  }
  if (named(mode, "delete")) {
    if (e) {
      collection_delete(c, e);
    }
    return zx_boolean(e != NULL);
  }
  if (named(mode, "get")) {
    return e ? e->value : zx_void();
  }
  int computed = named(mode, "getOrInsertComputed");
  if (computed || named(mode, "getOrInsert")) {
    if (computed && value.type != ZX_FUNCTION) {
      property_error(r, "expected a callable initializer");
    }
    if (c->kind == ZX_BUILTIN_WEAK_MAP && !weak_key(key)) {
      property_error(r, "invalid weak collection key");
    }
    if (e) {
      return e->value;
    }
    if (computed) {
      if (key.type == ZX_NUMBER && key.number == 0) {
        key = zx_number(0);
      }
      value = invoke_with_receiver(r, value, zx_void(), &key, 1);
    }
    zx_collection_insert(receiver, key, value);
    return value;
  }
  return set_operation(r, receiver, mode, key);
}

/* Methods are shared by the prototype. Each checks the internal slots of
 * the receiver supplied at the call site, including borrowed methods. */
static void initialize_collection(ZxRuntime *r, ZxValue proto, int kind) {
  enum {
    MAP = 1,
    SET = 2,
    WEAK_MAP = 4,
    WEAK_SET = 8,
    REF = 16,
    REGISTRY = 32,
    MAPS = MAP | WEAK_MAP,
    SETS = SET | WEAK_SET,
    ITERABLE = MAP | SET
  };

  static const struct {
    const char *name;
    unsigned kinds, arity;
  } methods[] = {{"get", MAPS, 1},           {"set", MAPS, 2},
                 {"getOrInsert", MAPS, 2},   {"getOrInsertComputed", MAPS, 2},
                 {"add", SETS, 1},           {"has", MAPS | SETS, 1},
                 {"delete", MAPS | SETS, 1}, {"clear", ITERABLE, 0},
                 {"forEach", ITERABLE, 1},   {"keys", MAP, 0},
                 {"values", ITERABLE, 0},    {"entries", ITERABLE, 0},
                 {"union", SET, 1},          {"difference", SET, 1},
                 {"intersection", SET, 1},   {"symmetricDifference", SET, 1},
                 {"isDisjointFrom", SET, 1}, {"isSubsetOf", SET, 1},
                 {"isSupersetOf", SET, 1},   {"deref", REF, 0},
                 {"register", REGISTRY, 2},  {"unregister", REGISTRY, 1}};

  const unsigned mask = 1u << (kind - ZX_BUILTIN_MAP);
  const int flags = PROP_CONFIG | PROP_WRITE;
  if (mask & ITERABLE) {
    ZxValue key = zx_utf8(r, "size");
    ZxValue capture[] = {zx_number(kind), key};
    ZxValue get = zx_native_closure(r, collection_method, capture, 2);
    ZxValue fields = function_fields(r, get, 1);
    builtin_field(r, fields, "name", zx_utf8(r, "get size"), PROP_CONFIG);
    builtin_field(r, fields, "length", zx_number(0), PROP_CONFIG);
    put_field(r, proto, key, zx_void());
    save_state(r, proto, key,
               (PropertyState){.flags = PROP_CONFIG | PROP_ACCESSOR, .get = get});
  }
  for (size_t i = 0; i < sizeof methods / sizeof *methods; i++) {
    if (!(methods[i].kinds & mask)) {
      continue;
    }
    ZxValue capture[] = {zx_number(kind), zx_utf8(r, methods[i].name)};
    ZxValue fn = zx_native_closure(r, collection_method, capture, 2);
    ZxValue fields = function_fields(r, fn, 1);
    builtin_field(r, fields, "name", capture[1], PROP_CONFIG);
    builtin_field(r, fields, "length", zx_number(methods[i].arity), PROP_CONFIG);
    builtin_field(r, proto, methods[i].name, fn, flags);
    if ((mask == SET && named(capture[1], "values")) ||
        (mask == MAP && named(capture[1], "entries"))) {
      if (mask == SET) {
        builtin_field(r, proto, "keys", fn, flags);
      }
      ZxValue key = well_known_key(r, "iterator");
      put_field(r, proto, key, fn);
      save_state(r, proto, key, (PropertyState){.flags = flags});
    }
  }
}

/* Keep the record reachable across a protected call. iterator_read marks it
 * done on a failed step, so only errors processing a yielded item close it. */
static ZxValue collection_fill(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                               size_t n) {
  (void)n;
  int id = (int)fn.heap->items[0].number;
  ZxValue out = args[0], method = args[1], record = args[2];
  Collection *c = out.heap->data;
  ZxValue item[3] = {zx_void()};
  ZxRoots roots = {r->roots, item, 3};
  r->roots = &roots;
  size_t index = 0;
  while (iterator_read(r, record, &item[0])) {
    if (id == ZX_BUILTIN_MAP_GROUP_BY) {
      ZxValue call[] = {item[0], zx_number(index++)};
      item[1] = array_callback(r, method, call, 2);
      CollectionEntry *entry = collection_find(c, item[1]);
      ZxValue bucket = entry ? entry->value : zx_array(r, NULL, 0);
      if (!entry) {
        zx_collection_insert(out, item[1], bucket);
      }
      put_array_index(r, bucket, bucket.heap->length, item[0]);
    } else if (id == ZX_BUILTIN_MAP || id == ZX_BUILTIN_WEAK_MAP) {
      if (!proxy_object(item[0])) {
        property_error(r, "expected a key-value pair");
      }
      item[1] = zx_get(r, item[0], zx_utf8(r, "0"));
      item[2] = zx_get(r, item[0], zx_utf8(r, "1"));
      invoke_with_receiver(r, method, out, item + 1, 2);
    } else {
      invoke_with_receiver(r, method, out, item, 1);
    }
  }
  r->roots = roots.parent;
  return out;
}

static void collection_input(ZxRuntime *r, int id, const ZxValue *args, size_t n) {
  ZxValue input = n ? args[0] : zx_void();
  if (id == ZX_BUILTIN_WEAK_REF && !weak_key(input)) {
    property_error(r, "a weak reference requires an object or unregistered symbol");
  }
  if (id == ZX_BUILTIN_FINALIZATION_REGISTRY && input.type != ZX_FUNCTION) {
    property_error(r, "expected a finalizer");
  }
}

static ZxValue collection_create(ZxRuntime *r, int id, ZxValue prototype,
                                 const ZxValue *args, size_t n) {
  collection_input(r, id, args, n);
  ZxValue input = n ? args[0] : zx_void();
  int group = id == ZX_BUILTIN_MAP_GROUP_BY;
  ZxValue out = zx_collection_new(r, group ? ZX_BUILTIN_MAP : id);
  /* Get the adder from the resolved newTarget prototype before iteration. */
  if (proxy_object(prototype)) {
    out.heap->items[1] = prototype;
  }
  Collection *c = out.heap->data;
  if (id == ZX_BUILTIN_FINALIZATION_REGISTRY) {
    c->cleanup = input;
    return out;
  }
  if (id == ZX_BUILTIN_WEAK_REF) {
    zx_collection_insert(out, input, zx_void());
    return out;
  }
  if (!group && (input.type == ZX_NULL || input.type == ZX_VOID)) {
    return out;
  }
  if (group && (n < 2 || args[1].type != ZX_FUNCTION)) {
    property_error(r, "Map.groupBy requires a callback");
  }
  ZxValue live[] = {out, zx_void(), zx_void()};
  ZxRoots roots = {r->roots, live, 3};
  r->roots = &roots;
  if (group) {
    live[1] = args[1];
  } else {
    int map = id == ZX_BUILTIN_MAP || id == ZX_BUILTIN_WEAK_MAP;
    live[1] = zx_get(r, out, zx_utf8(r, map ? "set" : "add"));
    if (live[1].type != ZX_FUNCTION) {
      property_error(r, "collection adder is not callable");
    }
  }
  live[2] = iterator_open(r, input, 1);
  ZxValue kind = zx_number(id), result;
  ZxValue fill = zx_native_closure(r, collection_fill, &kind, 1);
  if (!zx_protected_call(r, fill, live, 3, &result)) {
    close_records(r, zx_void(), live[2], 1, result);
  }
  r->roots = roots.parent;
  return result;
}

static ZxValue collection_builtin(ZxRuntime *r, int id, const ZxValue *args, size_t n) {
  if (id >= ZX_BUILTIN_MAP && id <= ZX_BUILTIN_FINALIZATION_REGISTRY) {
    property_error(r, "collection constructor requires new");
  }
  return collection_create(r, id, zx_void(), args, n);
}

/* Iterate ephemerons to a fixed point: a weak map's value is reachable only
 * while its key is independently reachable. Finalizer targets and tokens are
 * weak, but the held value remains strong until cleanup runs. */
static void collection_mark_values(Collection *list, void (*mark)(ZxValue)) {
  for (Collection *c = list; c; c = c->weak_next) {
    if (c->kind != ZX_BUILTIN_WEAK_MAP) {
      continue;
    }
    for (size_t i = 0; i < c->used; i++) {
      CollectionEntry *e = &c->entries[i];
      if (e->live && e->key.heap->mark) {
        mark(e->value);
      }
    }
  }
}

static void collection_clear_weak(ZxRuntime *r, Collection *list, ZxValue *queue) {
  for (Collection *c = list; c; c = c->weak_next) {
    for (size_t i = 0; i < c->used; i++) {
      CollectionEntry *e = &c->entries[i];
      if (!e->live) {
        continue;
      }
      if (e->token.heap && !e->token.heap->mark) {
        e->token = zx_void();
      }
      if (e->key.heap->mark) {
        continue;
      }
      if (c->kind == ZX_BUILTIN_FINALIZATION_REGISTRY) {
        if (queue->type == ZX_VOID) {
          *queue = zx_array(r, NULL, 0);
        }
        zx_set(r, *queue, zx_number(queue->heap->length), c->cleanup);
        zx_set(r, *queue, zx_number(queue->heap->length), e->value);
      }
      collection_delete(c, e);
    }
  }
}

static void collection_cleanup(ZxRuntime *r, ZxValue queue) {
  if (queue.type == ZX_VOID) {
    return;
  }
  ZxRoots roots = {r->roots, &queue, 1};
  r->roots = &roots;
  for (size_t i = 0; i < queue.heap->length; i += 2) {
    ZxValue *pair = queue.heap->items + i;
#ifndef ZX_NO_ASYNC
    zx_async_call(r, pair[0], pair + 1, 1);
#else
    ZxValue result;
    zx_protected_call(r, pair[0], pair + 1, 1, &result);
#endif
  }
  r->roots = roots.parent;
}
