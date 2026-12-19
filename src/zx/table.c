#include "lua_fast.h"
#include "small_heap.h"
#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

/* Lua tables: an array part for the keys 1..length and an open-addressing hash
   part for every other key. Assigning nil keeps a dead key in its slot so that
   next() can continue a traversal that clears fields. */

static void *allocate(size_t size) {
  void *p = calloc(1, size ? size : 1);
  if (!p) {
    zx_error("out of memory");
  }
  return p;
}

static ZxTable *table_of(ZxValue table) {
  return table.heap->data;
}

/* A small sequence, its descriptor and initial buckets share one block.
   The descriptor follows the fixed inline span and never moves, even when
   either backing store grows. Large arrays can grow via realloc directly. */
typedef struct {
  ZxTable table;
  ZxTableNode nodes[];
} TableBody;

ZxValue zx_table(ZxRuntime *r, size_t array, size_t hash) {
  const size_t header = sizeof(FixedHeap) + sizeof(TableBody);
  if (!array && !hash) {
    array = 2;
  }
  if (array > (SIZE_MAX - header) / sizeof(ZxValue)) {
    zx_error("table size overflow");
  }
  size_t bytes = header + array * sizeof(ZxValue);
  size_t capacity = hash ? 4 : 0;
  size_t limit = (SIZE_MAX - bytes) / sizeof(ZxTableNode);
  while (capacity / 2 < hash) {
    if (capacity > limit / 2) {
      zx_error("table size overflow");
    }
    capacity *= 2;
  }
  if (capacity > limit) {
    zx_error("table size overflow");
  }
  size_t buckets = capacity * sizeof(ZxTableNode);
  size_t slots = array <= 8 ? array : 0;
  size_t size = header + slots * sizeof(ZxValue) + buckets;
  FixedHeap *storage = zx_heap_block(r, size, size);
  TableBody *body = (TableBody *)(storage->items + slots);
  ZxHeap *heap = &storage->header;
  heap->type = ZX_TABLE;
  heap->next = r->heap;
  r->heap = heap;
  r->heap_count++;
  r->allocation_bytes += bytes + buckets;
  heap->data = &body->table;
  body->table.nodes = capacity ? body->nodes : NULL;
  body->table.capacity = capacity;
  if (array) {
    heap->items = slots ? storage->items : allocate(array * sizeof(ZxValue));
    heap->capacity = array;
  }
  return (ZxValue){ZX_TABLE, .heap = heap};
}

size_t zx_table_live_bytes(const ZxHeap *heap) {
  const ZxTable *t = heap->data;
  return sizeof(TableBody) + t->capacity * sizeof(ZxTableNode) +
         heap->capacity * sizeof(ZxValue);
}

void zx_table_release(ZxHeap *heap) {
  ZxTable *t = heap->data;
  if (t && t->nodes != ((TableBody *)t)->nodes) {
    free(t->nodes);
  }
}

static ZxValue lookup_units(ZxValue table, uint16_t *text, size_t length) {
  /* Raw lookup only compares the key and never retains it. */
  ZxHeap key = {.type = ZX_STRING, .length = length, .text = text};
  return zx_table_get(table, (ZxValue){ZX_STRING, .heap = &key});
}

static int collectable(ZxValue value) {
  return value.type != ZX_STRING && zx_is_reference(value) && value.heap;
}

/* Collectable weak entries are cleared after tracing all strong references. */
void zx_table_mark(ZxHeap *heap, void (*mark)(ZxValue), ZxHeap **weak) {
  ZxTable *t = heap->data;
  mark(t->metatable);
  int weak_keys = 0, weak_values = 0;
  if (t->metatable.type == ZX_TABLE) {
    uint16_t name[] = {'_', '_', 'm', 'o', 'd', 'e'};
    ZxValue mode = lookup_units(t->metatable, name, 6);
    if (mode.type == ZX_STRING) {
      for (size_t i = 0; i < mode.heap->length; i++) {
        weak_keys |= mode.heap->text[i] == 'k';
        weak_values |= mode.heap->text[i] == 'v';
      }
    }
  }
  if (weak_keys || weak_values) {
    heap->next_weak = *weak;
    *weak = heap;
  }
  for (size_t i = 0; i < heap->length; i++) {
    if (!weak_values || !collectable(heap->items[i])) {
      mark(heap->items[i]);
    }
  }
  for (size_t i = 0; i < t->capacity; i++) {
    ZxTableNode *node = &t->nodes[i];
    if (node->key.type == ZX_VOID) {
      continue;
    }
    if (!weak_keys || !collectable(node->key)) {
      mark(node->key);
    }
    if (!weak_values || !collectable(node->value)) {
      mark(node->value);
    }
  }
}

void zx_table_clear_weak(ZxHeap *weak) {
  for (ZxHeap *heap = weak; heap; heap = heap->next_weak) {
    ZxTable *t = heap->data;
    for (size_t i = 0; i < heap->length; i++) {
      if (collectable(heap->items[i]) && !heap->items[i].heap->mark) {
        heap->items[i] = zx_void();
      }
    }
    for (size_t i = 0; i < t->capacity; i++) {
      ZxTableNode *node = &t->nodes[i];
      if (node->key.type == ZX_VOID) {
        continue;
      }
      if ((collectable(node->key) && !node->key.heap->mark) ||
          (collectable(node->value) && !node->value.heap->mark)) {
        node->value = zx_void();
        if (collectable(node->key) && !node->key.heap->mark) {
          node->key = (ZxValue){ZX_CELL, .heap = NULL};
        }
      }
    }
  }
}

static int array_index(ZxValue key, size_t *index) {
  if (key.type != ZX_NUMBER) {
    return 0;
  }
  double n = key.number;
  if (!(n >= 1) || n >= (double)SIZE_MAX + 1.0 || floor(n) != n) {
    return 0;
  }
  *index = (size_t)n;
  return 1;
}

static uint64_t hash_value(ZxValue key) {
  switch (key.type) {
  case ZX_NUMBER: {
    double n = key.number == 0 ? 0 : key.number;
    uint64_t bits;
    memcpy(&bits, &n, sizeof bits);
    bits ^= bits >> 33;
    bits *= 0xff51afd7ed558ccdull;
    bits ^= bits >> 33;
    return bits;
  }
  case ZX_BOOLEAN:
    return key.number ? 0x9e3779b97f4a7c15ull : 0x7f4a7c159e3779b9ull;
  case ZX_STRING:
    return zx_property_hash(key.heap);
  default: {
    uintptr_t p = (uintptr_t)key.heap;
    return (uint64_t)(p >> 4) * 0x9e3779b97f4a7c15ull;
  }
  }
}

int zx_lua_raw_equal(ZxValue a, ZxValue b) {
  if (a.type == ZX_NULL) {
    a.type = ZX_VOID;
  }
  if (b.type == ZX_NULL) {
    b.type = ZX_VOID;
  }
  if (a.type != b.type) {
    return 0;
  }
  switch (a.type) {
  case ZX_VOID:
    return 1;
  case ZX_NUMBER:
  case ZX_BOOLEAN:
    return a.number == b.number;
  case ZX_STRING:
    if (a.heap == b.heap) {
      return 1;
    }
    return a.heap->length == b.heap->length &&
           !memcmp(a.heap->text, b.heap->text, a.heap->length * sizeof *a.heap->text);
  default:
    return a.heap == b.heap;
  }
}

static ZxTableNode *find_node(ZxTable *t, ZxValue key) {
  if (!t->capacity) {
    return NULL;
  }
  size_t mask = t->capacity - 1, i = (size_t)hash_value(key) & mask;
  for (;;) {
    ZxTableNode *node = &t->nodes[i];
    if (node->key.type == ZX_VOID) {
      return NULL;
    }
    if ((key.type == ZX_STRING && node->key.type == ZX_STRING &&
         node->key.heap == key.heap) ||
        zx_lua_raw_equal(node->key, key)) {
      return node;
    }
    i = (i + 1) & mask;
  }
}

/* A hint is local to one pass over a collection. Compare the actual key in
   every row so insertion order, collisions and rehashing cannot change the
   result. The caller holds no slots across VM calls or table mutations. */
ZxValue *zx_table_field_slot(ZxValue row, ZxValue key, size_t *hint) {
  ZxTable *table = table_of(row);
  if (*hint < table->capacity && key.type == ZX_STRING &&
      table->nodes[*hint].key.type == ZX_STRING &&
      table->nodes[*hint].key.heap == key.heap) {
    return &table->nodes[*hint].value;
  }
  ZxTableNode *node = find_node(table, key);
  if (!node) {
    return NULL;
  }
  *hint = (size_t)(node - table->nodes);
  return &node->value;
}

/* Only called with a fresh table of live string keys and numeric values. */
ZxValue zx_table_duplicate_record(ZxRuntime *r, ZxValue row) {
  ZxTable *src = table_of(row);
  ZxValue result = zx_table(r, 0, src->used);
  ZxTable *dst = table_of(result);
  if (dst->capacity != src->capacity) {
    zx_error("record shape changed");
  }
  dst->used = src->used;
  memcpy(dst->nodes, src->nodes, src->capacity * sizeof *src->nodes);
  return result;
}

static void insert_node(ZxTable *t, ZxValue key, ZxValue value);

static void rehash(ZxTable *t, size_t live) {
  size_t capacity = 4;
  while (capacity < (live + 1) * 2) {
    capacity *= 2;
  }
  ZxTableNode *old = t->nodes;
  size_t old_capacity = t->capacity;
  t->nodes = allocate(capacity * sizeof *t->nodes);
  t->capacity = capacity;
  t->used = 0;
  for (size_t i = 0; i < old_capacity; i++) {
    if (old[i].key.type != ZX_VOID && old[i].value.type != ZX_VOID) {
      insert_node(t, old[i].key, old[i].value);
    }
  }
  if (old != ((TableBody *)t)->nodes) {
    free(old);
  }
}

static void insert_node(ZxTable *t, ZxValue key, ZxValue value) {
  if ((t->used + 1) * 4 > t->capacity * 3) {
    size_t live = 0;
    for (size_t i = 0; i < t->capacity; i++) {
      live += t->nodes[i].key.type != ZX_VOID && t->nodes[i].value.type != ZX_VOID;
    }
    rehash(t, live);
  }
  size_t mask = t->capacity - 1, i = (size_t)hash_value(key) & mask;
  while (t->nodes[i].key.type != ZX_VOID) {
    i = (i + 1) & mask;
  }
  t->nodes[i].key = key;
  t->nodes[i].value = value;
  t->used++;
}

ZxValue zx_table_get(ZxValue table, ZxValue key) {
  size_t index;
  if (array_index(key, &index) && index <= table.heap->length) {
    return table.heap->items[index - 1];
  }
  if (key.type == ZX_VOID || key.type == ZX_NULL) {
    return zx_void();
  }
  ZxTableNode *node = find_node(table_of(table), key);
  return node ? node->value : zx_void();
}

ZxValue zx_table_get_text(ZxRuntime *r, ZxValue table, const char *key) {
  /* Registry fields and metamethods are short ASCII names. */
  uint16_t units[32];
  size_t n = 0;
  while (key[n] && n < sizeof units / sizeof *units && (unsigned char)key[n] < 128) {
    units[n] = (unsigned char)key[n];
    n++;
  }
  return key[n] ? zx_table_get(table, zx_utf8(r, key)) : lookup_units(table, units, n);
}

void zx_table_set(ZxRuntime *r, ZxValue table, ZxValue key, ZxValue value) {
  if (key.type == ZX_VOID || key.type == ZX_NULL) {
    zx_error("table index is nil");
  }
  if (key.type == ZX_NUMBER && isnan(key.number)) {
    zx_error("table index is NaN");
  }
  if (value.type == ZX_NULL) {
    value = zx_void();
  }
  ZxHeap *heap = table.heap;
  ZxTable *t = table_of(table);
  size_t index;
  if (array_index(key, &index)) {
    if (index <= heap->length) {
      heap->items[index - 1] = value;
      return;
    }
    if (index == heap->length + 1 && value.type != ZX_VOID) {
      if (!zx_table_dense_end(heap)) {
        ZxTableNode *stale = find_node(t, key);
        if (stale) {
          stale->value = zx_void();
        }
      }
      zx_reserve_values(r, heap, index);
      heap->items[heap->length++] = value;
      while (!zx_table_dense_end(heap)) {
        ZxTableNode *next = find_node(t, zx_number((double)heap->length + 1));
        if (!next || next->value.type == ZX_VOID) {
          break;
        }
        zx_reserve_values(r, heap, heap->length + 1);
        heap->items[heap->length++] = next->value;
        next->value = zx_void();
      }
      return;
    }
    if (value.type != ZX_VOID && index > heap->table_sparse_end) {
      heap->table_sparse_end = index < UINT32_MAX ? (uint32_t)index : UINT32_MAX;
    }
  }
  if (key.type == ZX_NUMBER && key.number == 0) {
    key.number = 0;
  }
  ZxTableNode *node = find_node(t, key);
  if (node) {
    node->value = value;
  } else if (value.type != ZX_VOID) {
    insert_node(t, key, value);
  }
}

/* A fresh dense table can accept a complete consecutive span in one growth.
   The caller fills every slot before the table escapes; the loop leaves its
   final iteration to the interpreter, so the reserve includes one extra. */
ZxValue *zx_table_append_span(ZxRuntime *r, ZxValue table, size_t first,
                              size_t count) {
  if (table.type != ZX_TABLE || table.heap->length + 1 != first ||
      !zx_table_dense_end(table.heap) || table_of(table)->metatable.type != ZX_VOID ||
      count >= SIZE_MAX - table.heap->length) {
    return NULL;
  }
  zx_reserve_values(r, table.heap, table.heap->length + count + 1);
  ZxValue *out = table.heap->items + table.heap->length;
  table.heap->length += count;
  return out;
}

size_t zx_table_length(ZxValue table) {
  ZxHeap *heap = table.heap;
  size_t length = heap->length;
  if (length && heap->items[length - 1].type == ZX_VOID) {
    size_t low = 0, high = length;
    while (high - low > 1) {
      size_t middle = (low + high) / 2;
      if (heap->items[middle - 1].type == ZX_VOID) {
        high = middle;
      } else {
        low = middle;
      }
    }
    return low;
  }
  if (zx_table_dense_end(heap)) {
    return length;
  }
  ZxTable *t = table_of(table);
  size_t i = length;
  for (;;) {
    ZxTableNode *node = find_node(t, zx_number((double)i + 1));
    if (!node || node->value.type == ZX_VOID) {
      return i;
    }
    i++;
  }
}

int zx_table_next(ZxValue table, ZxValue *key, ZxValue *value) {
  ZxHeap *heap = table.heap;
  ZxTable *t = table_of(table);
  size_t start = 0, index;
  if (key->type == ZX_VOID) {
    start = 0;
  } else if (array_index(*key, &index) && index <= heap->length) {
    start = index;
  } else {
    ZxTableNode *node = find_node(t, *key);
    if (!node) {
      zx_error("invalid key to 'next'");
    }
    start = heap->length + (size_t)(node - t->nodes) + 1;
  }
  for (size_t i = start; i < heap->length; i++) {
    if (heap->items[i].type != ZX_VOID) {
      *key = zx_number((double)i + 1);
      *value = heap->items[i];
      return 1;
    }
  }
  size_t first = start > heap->length ? start - heap->length : 0;
  for (size_t i = first; i < t->capacity; i++) {
    if (t->nodes[i].key.type != ZX_VOID && t->nodes[i].value.type != ZX_VOID) {
      *key = t->nodes[i].key;
      *value = t->nodes[i].value;
      return 1;
    }
  }
  return 0;
}

ZxValue zx_table_metatable(ZxValue table) {
  return table_of(table)->metatable;
}

void zx_table_set_metatable(ZxValue table, ZxValue metatable) {
  table_of(table)->metatable = metatable;
}

/* TypeScript reads Lua tables as records and zero-based sequences: index 0
   is Lua key 1, and length is the sequence border unless the table has its
   own length field. Byte strings are returned as UTF-16 text. */
static ZxValue typescript_key(ZxRuntime *r, ZxValue key) {
  if (key.type == ZX_NUMBER) {
    return zx_number(key.number + 1);
  }
  return key.type == ZX_STRING ? zx_lua_bytes(r, key) : key;
}

ZxValue zx_table_read(ZxRuntime *r, ZxValue table, ZxValue key) {
  ZxValue value = zx_table_get(table, typescript_key(r, key));
  if (value.type == ZX_VOID && key.type == ZX_STRING && key.heap->length == 6) {
    static const char length[] = "length";
    int match = 1;
    for (size_t i = 0; i < 6; i++) {
      match = match && key.heap->text[i] == (unsigned char)length[i];
    }
    if (match) {
      return zx_number((double)zx_table_length(table));
    }
  }
  return value.type == ZX_STRING ? zx_lua_text(r, value) : value;
}

void zx_table_write(ZxRuntime *r, ZxValue table, ZxValue key, ZxValue value) {
  zx_table_set(r, table, typescript_key(r, key), value);
}
