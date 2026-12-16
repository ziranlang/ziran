#ifndef ZIRAN_ZX_TRACE_LUA_H
#define ZIRAN_ZX_TRACE_LUA_H
#include "guarded.h"
#include "lua_fast.h"
#include "lua_ops.h"
#include <math.h>

/* Invariant lookups are checked at entry. A lookup only traverses raw tables
   without metatables. Neither a proxy nor a replacement function can run here. */
enum { ZX_TRACE_CAP = 0, ZX_TRACE_TEXT = 255, ZX_TRACE_BINDINGS = 24 };

enum {
  ZX_TRACE_PREDICATE = 39,
  ZX_TRACE_BYTE,
  ZX_TRACE_XOR,
  ZX_TRACE_FLOOR,
  ZX_TRACE_LEN,
  ZX_TRACE_ITEM
};

enum {
  ZX_FIELD_MAP,
  ZX_FIELD_LUA,
  ZX_FIELD_OBJECT,
  ZX_FIELD_GET,
  ZX_FIELD_DEFAULT,
  ZX_FIELD_LUA_TABLE
};

/* Resolve once per batch. A field slot cannot move while the loop has
   no allocations, structural edits or user calls. Reject aliases across
   different paths so each scalar has exactly one backing address. */
static inline int zx_trace_field(ZxValue **extra, unsigned id, ZxValue obj, ZxValue key,
                                 unsigned kind, ZxValue *missing) {
  if (key.type != ZX_STRING) {
    return 0;
  }
  ZxValue *slot;
  if (kind == ZX_FIELD_LUA || kind == ZX_FIELD_LUA_TABLE) {
    if (obj.type != ZX_TABLE ||
        ((ZxTable *)obj.heap->data)->metatable.type == ZX_TABLE) {
      return 0;
    }
    size_t hint = SIZE_MAX;
    slot = zx_table_field_slot(obj, key, &hint);
  } else if (kind == ZX_FIELD_OBJECT) {
    slot = zx_plain_field(obj, key);
  } else {
    if ((kind == ZX_FIELD_GET || kind == ZX_FIELD_DEFAULT) &&
        (zx_collection_kind(obj) != ZX_BUILTIN_MAP ||
         obj.heap->items[2].type != ZX_VOID)) {
      return 0;
    }
    slot = zx_map_slot(obj, key);
    if (!slot && kind == ZX_FIELD_DEFAULT) {
      slot = missing;
    }
  }
  if (!slot || slot->type != (kind == ZX_FIELD_LUA_TABLE ? ZX_TABLE : ZX_NUMBER)) {
    return 0;
  }
  if (kind == ZX_FIELD_LUA_TABLE &&
      ((ZxTable *)slot->heap->data)->metatable.type == ZX_TABLE) {
    return 0;
  }
  for (unsigned i = 0; i < id; ++i) {
    if (extra[i] == slot) {
      return 0;
    }
  }
  extra[id] = slot;
  return 1;
}

static inline int zx_trace_sized(ZxValue v) {
  return v.type == ZX_STRING || v.type == ZX_ARRAY || v.type == ZX_USERDATA;
}

static inline int zx_trace_length(const ZxHeap *h, double *out) {
  if (h->type != ZX_TABLE) {
    return zx_plain_length((ZxValue){h->type, .heap = (ZxHeap *)h}, out);
  }
  if (!zx_table_dense_end(h) ||
      (h->length && h->items[h->length - 1].type == ZX_VOID)) {
    return 0;
  }
  *out = (double)h->length;
  return 1;
}

/* A positive integral start and a unit increment keep the induction
   exact through the final update. The Lua upper bound is inclusive and
   may be fractional. Check the range before either integer conversion. */
static inline unsigned zx_trace_scan_count(const ZxHeap *h, double first, double last,
                                           double step, unsigned limit) {
  if (!(step == 1 && first >= 1 && first <= last && last <= UINT32_MAX &&
        last <= h->length && (uint32_t)first == first)) {
    return 0;
  }
  uint32_t count = (uint32_t)last - (uint32_t)first + 1;
  return count < limit ? count : limit;
}

ZX_TRACE_INLINE int zx_trace_item(const ZxHeap *h, double key, double *out) {
  if (!(key >= 1 && key <= h->length) || (size_t)key != key) {
    return 0;
  }
  const ZxValue *slot = h->items + (size_t)key - 1;
  if (slot->type != ZX_NUMBER) {
    return 0;
  }
  *out = slot->number;
  return 1;
}

/* One numeric store at the end of a pure iteration is visible to all
   aliases on the next iteration. Restore just the final completed store
   when the VM resumes at that iteration's inputs. No allocation, callback
   or other observer can intervene while the undo record is live. */
typedef struct {
  ZxValue *slot;
  double previous;
  ZxHeap *appended;
} ZxTraceWrite;

static inline int zx_trace_store(ZxHeap *h, double key, double value,
                                 ZxTraceWrite *undo) {
  ZxValue *slot;
  if (h->type == ZX_TABLE) {
    const ZxTable *t = h->data;
    if (t->metatable.type == ZX_TABLE || !(key >= 1 && key <= h->capacity) ||
        (size_t)key != key) {
      return 0;
    }
    if (key == (double)(h->length + 1)) {
      if (!zx_table_dense_end(h)) {
        return 0;
      }
      h->items[h->length++] = (ZxValue){ZX_NUMBER, .number = value};
      *undo = (ZxTraceWrite){.appended = h};
      return 1;
    }
    if (key > h->length) {
      return 0;
    }
    slot = h->items + (size_t)key - 1;
  } else if (h->type == ZX_USERDATA) {
    int inserted = 0;
    slot = zx_map_number(h, key, &inserted);
    if (inserted) {
      slot->number = value;
      *undo = (ZxTraceWrite){.appended = h};
      return 1;
    }
  } else {
    slot = zx_guard_element(h, key);
  }
  if (!slot || slot->type != ZX_NUMBER) {
    return 0;
  }
  *undo = (ZxTraceWrite){slot, slot->number, NULL};
  slot->number = value;
  return 1;
}

/* A dynamic dictionary key is borrowed from a dense iterator or an indexed
   read. No allocation, callback or structural change can invalidate it before
   the final write. Missing text keys are inserted by the ordinary operation. */
static inline const ZxValue *zx_trace_subscript(const ZxHeap *h, ZxValue key) {
  if (key.type == ZX_NUMBER) {
    return h->type == ZX_USERDATA ? zx_map_number(h, key.number, NULL)
                                  : zx_guard_element(h, key.number);
  }
  if (key.type == ZX_STRING && h->type == ZX_USERDATA) {
    return zx_map_slot((ZxValue){ZX_USERDATA, .heap = (ZxHeap *)h}, key);
  }
  return NULL;
}

static inline const ZxValue *zx_trace_key_at(const ZxHeap *h, ZxValue key) {
  const ZxValue *v = zx_trace_subscript(h, key);
  return v && (v->type == ZX_STRING || v->type == ZX_NUMBER) ? v : NULL;
}

static inline int zx_trace_index(const ZxHeap *h, ZxValue key, int length,
                                 double *out) {
  const ZxValue *v = zx_trace_subscript(h, key);
  if (!v) {
    return 0;
  }
  if (length) {
    return zx_plain_length(*v, out);
  }
  if (v->type != ZX_NUMBER) {
    return 0;
  }
  *out = v->number;
  return 1;
}

/* A private whitespace split has no identity outside this iteration. Borrow
   the original text when possible. A case change needs scratch storage and
   the ordinary Unicode implementation for non-ASCII inputs. No field may
   become a heap reference, a new map key or a persistent cache entry. */
enum { ZX_TRACE_COLUMNS = 8 };

typedef struct {
  uint16_t mapped[256];
  ZxHeap spans[ZX_TRACE_COLUMNS];
  ZxValue items[ZX_TRACE_COLUMNS];
  unsigned count;
} ZxTraceWords;

static inline int zx_trace_words(ZxTraceWords *words, ZxValue input, unsigned first) {
  if (input.type != ZX_STRING || input.heap->builtin == ZX_HEAP_BYTES) {
    return 0;
  }
  size_t n = input.heap->length;
  uint16_t *s = input.heap->text;
  if (n > sizeof words->mapped / sizeof *words->mapped) {
    return 0;
  }
  if (first) {
    if (!zx_ascii_case_units(s, n, first, words->mapped)) {
      return 0;
    }
    s = words->mapped;
  }
  words->count = 0;
  for (size_t at = 0; at < n;) {
    if (python_space(s[at])) {
      ++at;
      continue;
    }
    if (words->count == sizeof words->items / sizeof *words->items) {
      return 0;
    }
    size_t start = at++;
    while (at < n && !python_space(s[at])) {
      ++at;
    }
    ZxHeap *span = words->spans + words->count;
    *span = (ZxHeap){.type = ZX_STRING, .length = at - start, .text = s + start};
    words->items[words->count++] = (ZxValue){ZX_STRING, .heap = span};
  }
  return 1;
}

static inline const ZxValue *zx_trace_word(const ZxTraceWords *words, double index) {
  if (index < 0) {
    index += words->count;
  }
  return index >= 0 && index < words->count && (unsigned)index == index
             ? words->items + (unsigned)index
             : NULL;
}

/* A row projection is pure within one batch. Only the input string identity,
   parsed number and address of an existing numeric entry survive the pull.
   The address is stable, but its value must be read again on every iteration. */
typedef struct {
  int change, key, number;
} ZxTraceProjection;

typedef struct {
  const ZxHeap *input;
  ZxValue *slot;
  double number;
} ZxTraceRow;

/* A direct-mapped cache repeatedly evicts both keys of a colliding pair.
   Keep the first few identities in each set for this batch and reuse the
   last entry for new inputs. Empty entries always follow occupied ones. */
enum { ZX_TRACE_WAYS = 4, ZX_TRACE_ROWS = 16, ZX_TRACE_MAP_SLOTS = 32 };

static inline unsigned zx_trace_set(uintptr_t id, unsigned shift, unsigned slots) {
  return ZX_TRACE_WAYS * (((id >> 4) ^ (id >> shift)) & (slots / ZX_TRACE_WAYS - 1));
}

static inline const ZxTraceRow *zx_trace_row(ZxTraceRow *rows, ZxTraceProjection p,
                                             ZxValue input, ZxHeap *target) {
  if (input.type != ZX_STRING) {
    return NULL;
  }
  ZxTraceRow *row = rows + zx_trace_set((uintptr_t)input.heap, 9, ZX_TRACE_ROWS);
  for (unsigned i = 0;; ++i, ++row) {
    if (row->input == input.heap) {
      return row;
    }
    if (!row->input || i + 1 == ZX_TRACE_WAYS) {
      break;
    }
  }
  ZxTraceWords words;
  if (!zx_trace_words(&words, input, p.change)) {
    return NULL;
  }
  const ZxValue *field = zx_trace_word(&words, p.number);
  double number;
  if (!field || !zx_plain_int(*field, &number)) {
    return NULL;
  }
  ZxValue *slot = NULL;
  if (target) {
    const ZxValue *key = zx_trace_word(&words, p.key);
    if (!key || target->type != ZX_USERDATA || target->items[2].type != ZX_VOID) {
      return NULL;
    }
    slot = zx_map_slot((ZxValue){ZX_USERDATA, .heap = target}, *key);
    if (!slot || slot->type != ZX_NUMBER) {
      return NULL;
    }
  }
  *row = (ZxTraceRow){input.heap, slot, number};
  return row;
}

/* A batch cannot call user code or relocate map entries. Cache only successful
   lookups by identity, and read the current value even after an aliased write.
   Equal strings with different identities still use the normal key comparison. */
typedef struct {
  const ZxHeap *map, *key;
  ZxValue *slot;
} ZxTraceMapSlot;

static inline ZxValue *zx_trace_map_slot(const ZxHeap *h, ZxValue key,
                                         ZxTraceMapSlot *slots) {
  ZxValue map = {ZX_USERDATA, .heap = (ZxHeap *)h};
  if (!slots || key.type != ZX_STRING) {
    return zx_map_slot(map, key);
  }
  ZxTraceMapSlot *entry =
      slots + zx_trace_set((uintptr_t)key.heap, 8, ZX_TRACE_MAP_SLOTS);
  for (unsigned i = 0;; ++i, ++entry) {
    if (entry->key == key.heap && entry->map == h) {
      return entry->slot;
    }
    if (!entry->key || i + 1 == ZX_TRACE_WAYS) {
      break;
    }
  }
  ZxValue *slot = zx_map_slot(map, key);
  if (slot) {
    *entry = (ZxTraceMapSlot){h, key.heap, slot};
  }
  return slot;
}

static inline int zx_trace_get(const ZxHeap *h, ZxValue key, int optional,
                               uint64_t bits, double *out, ZxTraceMapSlot *slots) {
  if (h->type != ZX_USERDATA || h->items[2].type != ZX_VOID) {
    return 0;
  }
  const ZxValue *slot = zx_trace_map_slot(h, key, slots);
  if (!slot) {
    *out = zx_scalar_constant(bits);
    return optional;
  }
  if (slot->type != ZX_NUMBER) {
    return 0;
  }
  *out = slot->number;
  return 1;
}

static inline int zx_trace_key_store(ZxHeap *h, ZxValue key, double value,
                                     ZxTraceWrite *undo, ZxTraceMapSlot *slots) {
  if (key.type == ZX_NUMBER) {
    return zx_trace_store(h, key.number, value, undo);
  }
  if (h->type != ZX_USERDATA) {
    return 0;
  }
  ZxValue *slot = zx_trace_map_slot(h, key, slots);
  if (!slot || slot->type != ZX_NUMBER) {
    return 0;
  }
  *undo = (ZxTraceWrite){slot, slot->number, NULL};
  slot->number = value;
  return 1;
}

static inline void zx_trace_restore(ZxTraceWrite undo) {
  if (undo.appended) {
    ZxHeap *h = undo.appended;
    if (h->type == ZX_USERDATA) {
      zx_map_undo_insert(h);
    } else {
      h->items[--h->length] = (ZxValue){0};
    }
  } else if (undo.slot) {
    undo.slot->number = undo.previous;
  }
}

typedef struct {
  unsigned source, key, intrinsic;
} ZxTraceBinding;

static inline int zx_trace_bindings(ZxRuntime *r, ZxFrame *frame,
                                    const ZxTraceBinding *path, unsigned count,
                                    const ZxScalarCache **predicate) {
  ZxValue values[ZX_TRACE_BINDINGS + 1];
  if (count > ZX_TRACE_BINDINGS) {
    return 0;
  }
  for (unsigned i = 1; i <= count; ++i) {
    const ZxTraceBinding *b = path + i - 1;
    if (b->source == ZX_TRACE_CAP) {
      ZxHeap *closure = frame->closure.heap;
      if (b->key >= closure->length || closure->items[b->key].type != ZX_CELL) {
        return 0;
      }
      values[i] = closure->items[b->key].heap->items[0];
    } else if (b->source == ZX_TRACE_TEXT) {
      values[i] = r->program.strings[b->key];
    } else {
      ZxValue obj = values[b->source], key = values[b->key];
      if (obj.type != ZX_TABLE || key.type != ZX_STRING ||
          key.heap->builtin != ZX_HEAP_BYTES ||
          zx_table_metatable(obj).type == ZX_TABLE) {
        return 0;
      }
      values[i] = zx_table_get(obj, key);
    }
    if (b->intrinsic == ZX_TRACE_PREDICATE) {
      ZxValue fn = values[i];
      if (fn.type != ZX_FUNCTION || fn.heap->builtin != ZX_HEAP_CLOSURE ||
          r->program.functions[fn.heap->function].result != ZX_RESULT_PACK ||
          !zx_numeric_closure(r, fn, 0)) {
        return 0;
      }
      ZxScalarCache *cache = ((ZxClosureHeap *)fn.heap)->scalar_cache;
      if (!cache || !zx_scalar_valid(r, fn.heap, cache)) {
        return 0;
      }
      *predicate = cache;
    } else if (b->intrinsic) {
      ZxValue fn = values[i];
      if (fn.type != ZX_FUNCTION || fn.heap->builtin != ZX_HEAP_NATIVE ||
          fn.heap->length || fn.heap->function >= r->native_count) {
        return 0;
      }
      ZxNative native = r->natives[fn.heap->function].function;
      if (!native || native != (b->intrinsic == ZX_TRACE_BYTE  ? r->lua_byte
                                : b->intrinsic == ZX_TRACE_XOR ? r->lua_bxor
                                                               : r->lua_floor)) {
        return 0;
      }
    }
  }
  return 1;
}

/* The ordinary call fills this closure's scalar cache. A read-only batch
   can reuse boolean hits until a miss returns control to that call. */
ZX_TRACE_INLINE int zx_trace_predicate(const ZxScalarCache *cache, double input,
                                       double *out) {
  if (!(input >= 0 && input < 256) || signbit(input) || input != (unsigned)input) {
    return 0;
  }
  unsigned truth = cache->results.truth[(unsigned)input];
  if (!truth) {
    return 0;
  }
  *out = truth - 1;
  return 1;
}

static inline int zx_trace_byte(const ZxHeap *bytes, double index, double *out) {
  if (bytes->builtin != ZX_HEAP_BYTES || !(index >= 1 && index <= bytes->length)) {
    return 0;
  }
  *out = bytes->text[(size_t)index - 1];
  return 1;
}

static inline int zx_trace_xor(double x, double y, double *out) {
  if (!(x >= 0 && x < 4294967296.0 && y >= 0 && y < 4294967296.0)) {
    return 0;
  }
  *out = (double)(int32_t)((uint32_t)x ^ (uint32_t)y);
  return 1;
}
#endif
