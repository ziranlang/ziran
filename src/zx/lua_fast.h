#ifndef ZIRAN_ZX_LUA_FAST_H
#define ZIRAN_ZX_LUA_FAST_H

#include "heap.h"
#include "lua_ops.h"
#include "lua_scalar.h"
#include "closure.h"
#include <math.h>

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
      /* Image literals and library keys can be distinct strings. Probe
         the table's linear chain directly, including equal byte strings. */
      ZxTable *table = heap->data;
      uint32_t hash = key.heap->property_hash;
      if (table->capacity && hash) {
        size_t mask = table->capacity - 1;
        for (size_t i = hash & mask;; i = (i + 1) & mask) {
          ZxTableNode *node = &table->nodes[i];
          if (node->key.type == ZX_VOID) {
            if (table->metatable.type != ZX_TABLE) {
              return (ZxValue){0};
            }
            break;
          }
          ZxHeap *stored = node->key.heap;
          if (stored == key.heap ||
              (node->key.type == ZX_STRING && stored->property_hash == hash &&
               stored->length == key.heap->length &&
               !memcmp(stored->text, key.heap->text,
                       stored->length * sizeof *stored->text))) {
            if (node->value.type != ZX_VOID || table->metatable.type != ZX_TABLE) {
              return node->value;
            }
            break;
          }
        }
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
               key.number == (double)(heap->length + 1) && !table->used &&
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
  return (ZxValue){ZX_BOOLEAN, truth, NULL};
}

static inline ZxValue zx_lua_prefix(ZxRuntime *r, unsigned op, ZxValue value) {
  if (op == ZX_LUA_NOT) {
    return (ZxValue){ZX_BOOLEAN, !zx_lua_test(value).number, NULL};
  }
  if (op == ZX_LUA_LEN && value.type == ZX_STRING &&
      value.heap->builtin == ZX_HEAP_BYTES) {
    return (ZxValue){ZX_NUMBER, (double)value.heap->length, NULL};
  }
  if (op == ZX_LUA_LEN && value.type == ZX_TABLE) {
    ZxHeap *heap = value.heap;
    if (!((ZxTable *)heap->data)->used &&
        (!heap->length || heap->items[heap->length - 1].type != ZX_VOID)) {
      return (ZxValue){ZX_NUMBER, (double)heap->length, NULL};
    }
  }
  if (op == ZX_LUA_UNM && value.type == ZX_NUMBER) {
    return (ZxValue){ZX_NUMBER, -value.number, NULL};
  }
  return zx_lua_unary(r, op, value);
}

static inline ZxValue zx_lua_numeric(ZxRuntime *r, unsigned op, ZxValue a, ZxValue b,
                                     uint32_t left, uint32_t right) {
  if (a.type == ZX_NUMBER && b.type == ZX_NUMBER) {
    switch (op) {
    case ZX_LUA_ADD:
      return (ZxValue){ZX_NUMBER, a.number + b.number, NULL};
    case ZX_LUA_SUB:
      return (ZxValue){ZX_NUMBER, a.number - b.number, NULL};
    case ZX_LUA_MUL:
      return (ZxValue){ZX_NUMBER, a.number * b.number, NULL};
    case ZX_LUA_DIV:
      return (ZxValue){ZX_NUMBER, a.number / b.number, NULL};
    case ZX_LUA_MOD:
      return (ZxValue){ZX_NUMBER, a.number - floor(a.number / b.number) * b.number,
                       NULL};
    }
  }
  return zx_lua_arith_named(r, op, a, b, left, right);
}

static inline ZxValue zx_lua_relation(ZxRuntime *r, unsigned op, ZxValue a, ZxValue b) {
  if (a.type == ZX_NUMBER && b.type == ZX_NUMBER) {
    switch (op) {
    case ZX_LUA_EQ:
      return (ZxValue){ZX_BOOLEAN, a.number == b.number, NULL};
    case ZX_LUA_NE:
      return (ZxValue){ZX_BOOLEAN, a.number != b.number, NULL};
    case ZX_LUA_LT:
      return (ZxValue){ZX_BOOLEAN, a.number < b.number, NULL};
    case ZX_LUA_LE:
      return (ZxValue){ZX_BOOLEAN, a.number <= b.number, NULL};
    case ZX_LUA_GT:
      return (ZxValue){ZX_BOOLEAN, a.number > b.number, NULL};
    case ZX_LUA_GE:
      return (ZxValue){ZX_BOOLEAN, a.number >= b.number, NULL};
    }
  }
  return zx_lua_compare(r, op, a, b);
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
        return (ZxValue){ZX_NUMBER, args[0].heap->text[index], NULL};
      }
      if (native == r->lua_sub && count == 3 && args[2].type == ZX_NUMBER &&
          args[1].number == args[2].number && args[0].heap->length != 1) {
        uint16_t byte = args[0].heap->text[index];
        size_t slots = sizeof r->short_ascii / sizeof *r->short_ascii;
        ZxHeap *known = r->short_ascii[byte % slots];
        if (known && known->builtin == ZX_HEAP_BYTES && known->length == 1 &&
            known->text[0] == byte) {
          return (ZxValue){ZX_STRING, 0, known};
        }
      }
    }
    if (args[0].type == ZX_NUMBER) {
      if (native == r->lua_bxor && count == 2 && args[1].type == ZX_NUMBER &&
          args[0].number >= 0 && args[0].number < 4294967296.0 && args[1].number >= 0 &&
          args[1].number < 4294967296.0 && !r->lua_debug_event) {
        uint32_t word = (uint32_t)args[0].number ^ (uint32_t)args[1].number;
        return (ZxValue){ZX_NUMBER, (double)(int32_t)word, NULL};
      }
      if (native == r->lua_floor) {
        return (ZxValue){ZX_NUMBER, floor(args[0].number), NULL};
      }
      if (native == r->lua_absolute) {
        return (ZxValue){ZX_NUMBER, fabs(args[0].number), NULL};
      }
    }
  }
  ZxScalarEntry *entry = NULL;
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
    entry = &cache->entries[key % (sizeof cache->entries / sizeof *cache->entries)];
    if (entry->type && entry->key == key) {
      return (ZxValue){entry->type, entry->number, NULL};
    }
  }
  ZxRoots roots = {r->roots, args, count};
  r->roots = &roots;
  ZxValue value;
  if (fn.heap->builtin == ZX_HEAP_NATIVE) {
    value = flags & ZX_LUA_RECEIVER ? zx_native_method_call(r, fn, args, count)
                                    : zx_native_call(r, fn, args, count);
  } else {
    value = zx_call_sync_closure(r, fn, args, count);
    if (entry && (value.type == ZX_NUMBER || value.type == ZX_BOOLEAN)) {
      *entry = (ZxScalarEntry){value.number, key, value.type};
    }
  }
  r->roots = roots.parent;
  return (flags & ZX_LUA_KEEP) || value.type != ZX_ARRAY ? value : zx_lua_first(value);
}
#endif
