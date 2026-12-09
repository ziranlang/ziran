#include "heap.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Lua tables: an array part for the keys 1..length and an open-addressing hash
   part for every other key. Assigning nil keeps a dead key in its slot so that
   next() can continue a traversal that clears fields. */

typedef struct {
  ZxValue key, value;
} ZxTableNode;

typedef struct {
  ZxTableNode *nodes;
  size_t capacity, used;
  ZxValue metatable;
} ZxTable;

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

ZxValue zx_table(ZxRuntime *r, size_t array, size_t hash) {
  ZxValue value = zx_heap_value(r, ZX_TABLE, array);
  value.heap->length = 0;
  ZxTable *t = allocate(sizeof *t);
  value.heap->data = t;
  if (hash) {
    size_t capacity = 4;
    while (capacity < hash * 2) {
      capacity *= 2;
    }
    t->nodes = allocate(capacity * sizeof *t->nodes);
    t->capacity = capacity;
  }
  return value;
}

void zx_table_release(ZxHeap *heap) {
  ZxTable *t = heap->data;
  if (t) {
    free(t->nodes);
    free(t);
  }
}

/* Tables whose metatable has __mode "k" or "v" hold their keys or values
   weakly, as in Lua 5.1. Collectable entries not reached otherwise are
   cleared after marking; strings, numbers and booleans are never cleared. */
static ZxHeap **weak_tables;
static size_t weak_count, weak_capacity;

static int weak_mode(ZxTable *t, char which) {
  if (t->metatable.type != ZX_TABLE) {
    return 0;
  }
  ZxTable *meta = t->metatable.heap->data;
  static const uint16_t name[] = {'_', '_', 'm', 'o', 'd', 'e'};
  for (size_t i = 0; i < meta->capacity; i++) {
    ZxValue key = meta->nodes[i].key, value = meta->nodes[i].value;
    if (key.type == ZX_STRING && key.heap->length == 6 &&
        !memcmp(key.heap->text, name, sizeof name) && value.type == ZX_STRING) {
      for (size_t k = 0; k < value.heap->length; k++) {
        if (value.heap->text[k] == (uint16_t)which) {
          return 1;
        }
      }
    }
  }
  return 0;
}

static int collectable(ZxValue value) {
  return value.heap && value.type != ZX_STRING;
}

void zx_table_mark(ZxHeap *heap, void (*mark)(ZxValue)) {
  ZxTable *t = heap->data;
  mark(t->metatable);
  int weak_keys = weak_mode(t, 'k'), weak_values = weak_mode(t, 'v');
  if (weak_keys || weak_values) {
    if (weak_count == weak_capacity) {
      weak_capacity = weak_capacity ? weak_capacity * 2 : 16;
      weak_tables = realloc(weak_tables, weak_capacity * sizeof *weak_tables);
      if (!weak_tables) {
        zx_error("out of memory");
      }
    }
    weak_tables[weak_count++] = heap;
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

void zx_table_clear_weak(void) {
  for (size_t w = 0; w < weak_count; w++) {
    ZxHeap *heap = weak_tables[w];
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
          node->key = (ZxValue){ZX_CELL, 0, NULL};
        }
      }
    }
  }
  weak_count = 0;
}

static int array_index(ZxValue key, size_t *index) {
  if (key.type != ZX_NUMBER) {
    return 0;
  }
  double n = key.number;
  if (!(n >= 1) || n > (double)SIZE_MAX || floor(n) != n) {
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
  case ZX_STRING: {
    uint64_t hash = 1469598103934665603ull;
    for (size_t i = 0; i < key.heap->length; i++) {
      hash = (hash ^ key.heap->text[i]) * 1099511628211ull;
    }
    return hash;
  }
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
    if (zx_lua_raw_equal(node->key, key)) {
      return node;
    }
    i = (i + 1) & mask;
  }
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
  free(old);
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

static void array_reserve(ZxHeap *heap, size_t length) {
  if (length <= heap->capacity) {
    return;
  }
  size_t capacity = heap->capacity ? heap->capacity * 2 : 4;
  while (capacity < length) {
    capacity *= 2;
  }
  ZxValue *items = realloc(heap->items, capacity * sizeof *items);
  if (!items) {
    zx_error("out of memory");
  }
  memset(items + heap->capacity, 0, (capacity - heap->capacity) * sizeof *items);
  heap->items = items;
  heap->capacity = capacity;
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
  return zx_table_get(table, zx_utf8(r, key));
}

void zx_table_set(ZxRuntime *r, ZxValue table, ZxValue key, ZxValue value) {
  (void)r;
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
      ZxTableNode *stale = find_node(t, key);
      if (stale) {
        stale->value = zx_void();
      }
      array_reserve(heap, index);
      heap->items[heap->length++] = value;
      for (;;) {
        ZxTableNode *next = find_node(t, zx_number((double)heap->length + 1));
        if (!next || next->value.type == ZX_VOID) {
          break;
        }
        array_reserve(heap, heap->length + 1);
        heap->items[heap->length++] = next->value;
        next->value = zx_void();
      }
      return;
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
