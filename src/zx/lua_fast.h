#ifndef ZIRAN_ZX_LUA_FAST_H
#define ZIRAN_ZX_LUA_FAST_H

#include "heap.h"
#include "lua_ops.h"
#include "lua_scalar.h"
#include "closure.h"
#include <math.h>
#include <string.h>

/* Shared by the interpreter and the generated C instruction bodies. Only
   complete an operation here when no conversion or metamethod can run. */
typedef struct {
  ZxValue key, value;
} ZxTableNode;

typedef struct {
  ZxTableNode *nodes;
  size_t capacity, used;
  ZxValue metatable;
} ZxTable;

/* String fields and nonpositive keys cannot collide with a sequence append.
   Migration consumes every live numeric hash key up through heap->length.
   A deletion or a rehash can leave the bound conservatively high. */
static inline int zx_table_dense_end(const ZxHeap *heap) {
  return heap->table_sparse_end != UINT32_MAX && heap->table_sparse_end <= heap->length;
}

/* Raw table lookup for byte keys. Image literals and library keys can be
   distinct strings. A missing field leaves metamethod dispatch to the caller. */
static inline ZxValue zx_lua_byte_field(ZxValue object, ZxValue key) {
  ZxTable *table = object.heap->data;
  uint32_t hash = key.heap->property_hash;
  if (!table->capacity || !hash) {
    return zx_table_get(object, key);
  }
  size_t mask = table->capacity - 1;
  for (size_t i = hash & mask;; i = (i + 1) & mask) {
    ZxTableNode *node = &table->nodes[i];
    if (node->key.type == ZX_VOID) {
      return (ZxValue){0};
    }
    if (node->key.type != ZX_STRING) {
      continue;
    }
    ZxHeap *stored = node->key.heap;
    if (stored == key.heap ||
        (stored->property_hash == hash && stored->length == key.heap->length &&
         !memcmp(stored->text, key.heap->text,
                 stored->length * sizeof *stored->text))) {
      return node->value;
    }
  }
}

static inline ZxValue zx_lua_fetch(ZxRuntime *r, ZxValue object, ZxValue key,
                                   uint32_t name) {
  if (object.type == ZX_TABLE) {
    ZxHeap *heap = object.heap;
    if (key.type == ZX_NUMBER && key.number >= 1 && key.number <= heap->length) {
      size_t index = (size_t)key.number;
      if ((double)index == key.number && heap->items[index - 1].type != ZX_VOID) {
        return heap->items[index - 1];
      }
    } else if (key.type == ZX_STRING && key.heap->builtin == ZX_HEAP_BYTES) {
      ZxValue value = zx_lua_byte_field(object, key);
      if (value.type != ZX_VOID ||
          ((ZxTable *)heap->data)->metatable.type != ZX_TABLE) {
        return value;
      }
    }
  }
  return zx_lua_index_named(r, object, key, name);
}

/* Replacing an existing slot bypasses __newindex even with a metatable.
   For a new slot we must also exclude sparse keys that the general setter
   would migrate into the array, and leave all growth to that setter. */
static inline void zx_lua_store(ZxRuntime *r, ZxValue object, ZxValue key,
                                ZxValue value) {
  if (object.type == ZX_TABLE && key.type == ZX_NUMBER && key.number >= 1) {
    ZxHeap *heap = object.heap;
    ZxTable *table = heap->data;
    if (key.number <= heap->length) {
      size_t index = (size_t)key.number;
      if ((double)index == key.number && (table->metatable.type != ZX_TABLE ||
                                          heap->items[index - 1].type != ZX_VOID)) {
        heap->items[index - 1] = value.type == ZX_NULL ? (ZxValue){0} : value;
        return;
      }
    } else if (heap->length < heap->capacity &&
               key.number == (double)(heap->length + 1) && zx_table_dense_end(heap) &&
               table->metatable.type != ZX_TABLE && value.type != ZX_VOID &&
               value.type != ZX_NULL) {
      heap->items[heap->length++] = value;
      return;
    }
  }
  zx_lua_set_index(r, object, key, value);
}

static inline ZxValue zx_lua_test(ZxValue value) {
  int truth = value.type != ZX_VOID && value.type != ZX_NULL &&
              (value.type != ZX_BOOLEAN || value.number != 0);
  return (ZxValue){ZX_BOOLEAN, .number = truth};
}

static inline ZxValue zx_lua_prefix(ZxRuntime *r, unsigned op, ZxValue value) {
  if (op == ZX_LUA_NOT) {
    return (ZxValue){ZX_BOOLEAN, .number = !zx_lua_test(value).number};
  }
  if (op == ZX_LUA_LEN && value.type == ZX_STRING &&
      value.heap->builtin == ZX_HEAP_BYTES) {
    return (ZxValue){ZX_NUMBER, .number = (double)value.heap->length};
  }
  if (op == ZX_LUA_LEN && value.type == ZX_TABLE) {
    ZxHeap *heap = value.heap;
    if (zx_table_dense_end(heap) &&
        (!heap->length || heap->items[heap->length - 1].type != ZX_VOID)) {
      return (ZxValue){ZX_NUMBER, .number = (double)heap->length};
    }
  }
  if (op == ZX_LUA_UNM && value.type == ZX_NUMBER) {
    return (ZxValue){ZX_NUMBER, .number = -value.number};
  }
  return zx_lua_unary(r, op, value);
}

static inline ZxValue zx_lua_numeric(ZxRuntime *r, unsigned op, ZxValue a, ZxValue b,
                                     uint32_t left, uint32_t right) {
  if (a.type == ZX_NUMBER && b.type == ZX_NUMBER) {
    switch (op) {
    case ZX_LUA_ADD:
      return (ZxValue){ZX_NUMBER, .number = a.number + b.number};
    case ZX_LUA_SUB:
      return (ZxValue){ZX_NUMBER, .number = a.number - b.number};
    case ZX_LUA_MUL:
      return (ZxValue){ZX_NUMBER, .number = a.number * b.number};
    case ZX_LUA_DIV:
      return (ZxValue){ZX_NUMBER, .number = a.number / b.number};
    case ZX_LUA_MOD:
      return (ZxValue){ZX_NUMBER,
                       .number = a.number - floor(a.number / b.number) * b.number};
    }
  }
  return zx_lua_arith_named(r, op, a, b, left, right);
}

static inline ZxValue zx_lua_relation(ZxRuntime *r, unsigned op, ZxValue a, ZxValue b) {
  if (a.type == ZX_NUMBER && b.type == ZX_NUMBER) {
    switch (op) {
    case ZX_LUA_EQ:
      return (ZxValue){ZX_BOOLEAN, .number = a.number == b.number};
    case ZX_LUA_NE:
      return (ZxValue){ZX_BOOLEAN, .number = a.number != b.number};
    case ZX_LUA_LT:
      return (ZxValue){ZX_BOOLEAN, .number = a.number < b.number};
    case ZX_LUA_LE:
      return (ZxValue){ZX_BOOLEAN, .number = a.number <= b.number};
    case ZX_LUA_GT:
      return (ZxValue){ZX_BOOLEAN, .number = a.number > b.number};
    case ZX_LUA_GE:
      return (ZxValue){ZX_BOOLEAN, .number = a.number >= b.number};
    }
  }
  return zx_lua_compare(r, op, a, b);
}

/* Double an initialized byte prefix, truncating its final copy at the
   allocation boundary. The two spans never overlap. */
static inline void zx_lua_repeat_prefix(void *data, size_t used, size_t total) {
  unsigned char *out = data;
  while (used && used < total) {
    size_t chunk = used < total - used ? used : total - used;
    memcpy(out + used, out, chunk);
    used += chunk;
  }
}

/* Input units are validated Lua bytes. No conversion or collection can
   intervene before the last unit is copied. */
static inline ZxValue zx_lua_span(ZxRuntime *r, const uint16_t *text, size_t count) {
  ZxHeap **slot = NULL;
  if (count <= ZX_SHORT_TEXT_LIMIT) {
    slot = zx_short_text_slot(r, NULL, text, count);
    ZxHeap *known = *slot;
    if (known && known->builtin == ZX_HEAP_BYTES && known->length == count &&
        !memcmp(known->text, text, count * sizeof *text)) {
      return (ZxValue){ZX_STRING, .heap = known};
    }
  }
  ZxValue result = zx_heap_value(r, ZX_STRING, count);
  result.heap->builtin = ZX_HEAP_BYTES;
  memcpy(result.heap->text, text, count * sizeof *text);
  if (slot) {
    *slot = result.heap;
  }
  return result;
}

static inline ZxValue zx_lua_slice(ZxRuntime *r, ZxValue bytes, size_t offset,
                                   size_t count) {
  if (count == bytes.heap->length) {
    return bytes;
  }
  /* Single-byte tokens are common in parsers. The weak cache is cleared on
     collection, and a hit must be the exact byte in Lua string form. */
  if (count == 1) {
    uint16_t byte = bytes.heap->text[offset];
    size_t slots = sizeof r->short_ascii / sizeof *r->short_ascii;
    ZxHeap **slot = &r->short_ascii[byte % slots];
    ZxHeap *known = *slot;
    if (known && known->builtin == ZX_HEAP_BYTES && known->length == 1 &&
        known->text[0] == byte) {
      return (ZxValue){ZX_STRING, .heap = known};
    }
    ZxValue result = zx_heap_value(r, ZX_STRING, 1);
    result.heap->builtin = ZX_HEAP_BYTES;
    result.heap->text[0] = byte;
    *slot = result.heap;
    return result;
  }
  return zx_lua_span(r, bytes.heap->text + offset, count);
}

/* ZX_VALUES has already taken a private snapshot. Root it through callbacks
   and coroutine yields instead of copying it onto the VM stack a second time.
   Expansion, callable objects and typed parameters still need call_list. */
static inline ZxValue zx_lua_invoke(ZxRuntime *r, unsigned flags, ZxValue fn,
                                    ZxValue *args, size_t count) {
  if (fn.type != ZX_FUNCTION ||
      ((flags & ZX_LUA_EXPAND) && count && args[count - 1].type == ZX_ARRAY &&
       zx_lua_is_pack(args[count - 1])) ||
      (fn.heap->builtin != ZX_HEAP_NATIVE &&
       (fn.heap->builtin != ZX_HEAP_CLOSURE ||
        r->program.functions[fn.heap->function].result != ZX_RESULT_LUA))) {
    return zx_lua_call(r, flags, fn, args, count);
  }
  if (fn.heap->builtin == ZX_HEAP_NATIVE && fn.heap->function < r->native_count &&
      count) {
    ZxNative native = r->natives[fn.heap->function].function;
    if (args[0].type == ZX_STRING && args[0].heap->builtin == ZX_HEAP_BYTES &&
        count >= 2 && args[1].type == ZX_NUMBER && args[1].number >= 1 &&
        args[1].number <= args[0].heap->length) {
      size_t index = (size_t)args[1].number - 1;
      if (native == r->lua_byte && count == 2) {
        return (ZxValue){ZX_NUMBER, .number = args[0].heap->text[index]};
      }
    }
    if (native == r->lua_sub && (count == 2 || count == 3) &&
        args[0].type == ZX_STRING && args[0].heap->builtin == ZX_HEAP_BYTES &&
        args[1].type == ZX_NUMBER && (count == 2 || args[2].type == ZX_NUMBER)) {
      size_t length = args[0].heap->length;
      double first = args[1].number, last = count == 2 ? -1 : args[2].number;
      /* Normalize only indices inside the string. The library owns clipping,
         empty results and conversions from other types. Cast before adjusting
         a negative index to preserve truncation toward zero. */
      if (fabs(first) >= 1 && fabs(first) <= length && fabs(last) >= 1 &&
          fabs(last) <= length) {
        size_t start = first > 0 ? (size_t)first - 1 : length - (size_t)-first;
        size_t end = last > 0 ? (size_t)last : length + 1 - (size_t)-last;
        if (start < end) {
          return zx_lua_slice(r, args[0], start, end - start);
        }
      }
    }
    if (args[0].type == ZX_NUMBER) {
      if (native == r->lua_bxor && count == 2 && args[1].type == ZX_NUMBER &&
          args[0].number >= 0 && args[0].number < 4294967296.0 && args[1].number >= 0 &&
          args[1].number < 4294967296.0 && !r->lua_debug_event) {
        uint32_t word = (uint32_t)args[0].number ^ (uint32_t)args[1].number;
        return (ZxValue){ZX_NUMBER, .number = (double)(int32_t)word};
      }
      if (native == r->lua_floor) {
        return (ZxValue){ZX_NUMBER, .number = floor(args[0].number)};
      }
      if (native == r->lua_absolute) {
        return (ZxValue){ZX_NUMBER, .number = fabs(args[0].number)};
      }
    }
  }
  /* A zero-argument closure has no argument snapshot to root. Tail-call
     requests root their own arguments in zx_call_sync_closure. */
  if (!count && fn.heap->builtin == ZX_HEAP_CLOSURE) {
    ZxValue value = zx_call_sync_closure(r, fn, args, 0);
    return (flags & ZX_LUA_KEEP) || value.type != ZX_ARRAY ? value
                                                           : zx_lua_first(value);
  }
  ZxScalarResults *results = NULL;
  unsigned key = 0;
  if (fn.heap->builtin == ZX_HEAP_CLOSURE && ((ZxClosureHeap *)fn.heap)->scalar_cache &&
      count == 1 && args[0].type == ZX_NUMBER && args[0].number >= 0 &&
      args[0].number < 256 && !signbit(args[0].number) &&
      args[0].number == (unsigned)args[0].number && !r->lua_debug_event &&
      r->depth < 512 && r->heap_count <= r->next_collection &&
      (!r->next_collection_bytes || r->allocation_bytes < r->next_collection_bytes) &&
      zx_scalar_valid(r, fn.heap, ((ZxClosureHeap *)fn.heap)->scalar_cache)) {
    ZxScalarCache *cache = ((ZxClosureHeap *)fn.heap)->scalar_cache;
    key = (unsigned)args[0].number;
    results = &cache->results;
    unsigned truth = results->truth[key];
    if (truth) {
      return (ZxValue){ZX_BOOLEAN, .number = truth - 1};
    }
    unsigned slot = key % ZX_SCALAR_SLOTS;
    if (results->tags[slot] == key + 1) {
      return (ZxValue){ZX_NUMBER, .number = results->values[slot]};
    }
  }
  ZxRoots roots = {r->roots, args, count};
  r->roots = &roots;
  ZxValue value;
  if (fn.heap->builtin == ZX_HEAP_NATIVE) {
    if (!(flags & ZX_LUA_KEEP) && !r->lua_debug_event) {
      value = zx_native_first(r, fn, args, count, !!(flags & ZX_LUA_RECEIVER));
    } else {
      value = flags & ZX_LUA_RECEIVER ? zx_native_method_call(r, fn, args, count)
                                      : zx_native_call(r, fn, args, count);
    }
  } else {
    value = zx_call_sync_closure(r, fn, args, count);
    if (results && value.type == ZX_BOOLEAN) {
      results->truth[key] = 1 + (value.number != 0);
    } else if (results && value.type == ZX_NUMBER) {
      unsigned slot = key % ZX_SCALAR_SLOTS;
      results->tags[slot] = key + 1;
      results->values[slot] = value.number;
    }
  }
  r->roots = roots.parent;
  return (flags & ZX_LUA_KEEP) || value.type != ZX_ARRAY ? value : zx_lua_first(value);
}

/* A native Lua tail call retains the caller frame and keeps all results.
   Its private argument vector has exactly the ordinary call lifetime. Only
   Lua closures and callable objects need a deferred tail-call request. */
static inline ZxValue zx_lua_invoke_tail(ZxRuntime *r, unsigned flags, ZxValue fn,
                                         ZxValue *args, size_t count) {
  if (fn.type == ZX_FUNCTION && fn.heap->builtin == ZX_HEAP_NATIVE) {
    return zx_lua_invoke(r, flags | ZX_LUA_KEEP, fn, args, count);
  }
  return zx_lua_tail(r, flags, fn, args, count);
}
#endif
