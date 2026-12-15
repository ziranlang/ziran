#include "library.h"
#include "../lua_fast.h"
#include <stdlib.h>
#include <string.h>

static ZxValue item(ZxValue table, long long index) {
  return zx_table_get(table, zx_number((double)index));
}

static void set_item(ZxRuntime *r, ZxValue table, long long index, ZxValue value) {
  zx_table_set(r, table, zx_number((double)index), value);
}

static ZxValue lua_insert(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxValue table = lua_check_table(args, n, 0, "insert");
  long long length = (long long)zx_table_length(table);
  if (n == 2) {
    set_item(r, table, length + 1, args[1]);
  } else if (n == 3) {
    long long position = lua_check_integer(args, n, 1, "insert");
    if (position > length + 1) {
      length = position - 1;
    }
    for (long long i = length; i >= position; i--) {
      set_item(r, table, i + 1, item(table, i));
    }
    set_item(r, table, position, args[2]);
  } else {
    zx_error("wrong number of arguments to 'insert'");
  }
  return zx_lua_pack(r, NULL, 0);
}

static ZxValue lua_remove(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxValue table = lua_check_table(args, n, 0, "remove");
  long long length = (long long)zx_table_length(table);
  long long position = lua_optional_integer(args, n, 1, length, "remove");
  if (position < 1 || position > length) {
    return zx_lua_pack(r, NULL, 0);
  }
  ZxValue removed = item(table, position);
  for (long long i = position; i < length; i++) {
    set_item(r, table, i, item(table, i + 1));
  }
  set_item(r, table, length, zx_void());
  return removed;
}

/* Identical immutable fragments can share a single copy of their bytes.
   Check a short candidate period against every item, including the tail. */
static size_t concat_prefix(const ZxValue *items, size_t count) {
  for (size_t period = 1; period <= 16 && period <= count / 2; ++period) {
    if (items[period].heap == items[0].heap) {
      for (size_t i = period + 1; i < count; ++i) {
        if (items[i].heap != items[i - period].heap) {
          return count;
        }
      }
      return period;
    }
  }
  return count;
}

static ZxValue lua_concat(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxValue table = lua_check_table(args, n, 0, "concat");
  size_t separator_length = 0;
  char *separator =
      n > 1 ? lua_optional_bytes(r, args, n, 1, "", &separator_length, "concat") : NULL;
  long long first = lua_optional_integer(args, n, 2, 1, "concat");
  long long last =
      lua_optional_integer(args, n, 3, (long long)zx_table_length(table), "concat");
  /* Dense byte strings already have the result's backing representation.
     Compute the length once, then copy directly into the final string. */
  if (first >= 1 && last >= first && (uint64_t)last <= table.heap->length) {
    const ZxValue *items = table.heap->items + (first - 1);
    size_t count = (size_t)(last - first) + 1, total = 0, i = 0;
    int direct = items[0].type == ZX_STRING &&
                 zx_lua_metamethod(r, items[0], "__tostring").type == ZX_VOID;
    for (; direct && i < count; i++) {
      if (items[i].type != ZX_STRING ||
          (items[i].heap->builtin != ZX_HEAP_BYTES &&
           zx_lua_bytes(r, items[i]).heap != items[i].heap)) {
        break;
      }
      size_t gap = i ? separator_length : 0;
      if (gap > SIZE_MAX - total || items[i].heap->length > SIZE_MAX - total - gap) {
        free(separator);
        zx_error("resulting string too large");
      }
      total += gap + items[i].heap->length;
    }
    if (i == count) {
      if (count == 1) {
        free(separator);
        return items[0];
      }
      uint16_t units[ZX_SHORT_TEXT_LIMIT];
      ZxValue result = zx_void();
      uint16_t *dest = units;
      if (total > ZX_SHORT_TEXT_LIMIT) {
        result = zx_heap_value(r, ZX_STRING, total);
        result.heap->builtin = ZX_HEAP_BYTES;
        dest = result.heap->text;
      }
      size_t prefix =
          !separator_length && count >= 32 ? concat_prefix(items, count) : count;
      uint16_t *start = dest;
      for (i = 0; i < prefix; i++) {
        if (i) {
          for (size_t j = 0; j < separator_length; j++) {
            *dest++ = (unsigned char)separator[j];
          }
        }
        const ZxHeap *part = items[i].heap;
        memcpy(dest, part->text, part->length * sizeof *dest);
        dest += part->length;
      }
      if (prefix < count) {
        zx_lua_repeat_prefix(start, (size_t)(dest - start) * sizeof *start,
                             total * sizeof *start);
      }
      free(separator);
      return total <= ZX_SHORT_TEXT_LIMIT ? zx_lua_span(r, units, total) : result;
    }
  }
  char *out = NULL;
  size_t length = 0, capacity = 0;
  for (long long i = first; i <= last; i++) {
    ZxValue value = item(table, i);
    if (value.type != ZX_STRING && value.type != ZX_NUMBER) {
      free(out);
      free(separator);
      zx_error("invalid value (at index %lld) in table for 'concat'", i);
    }
    size_t piece_length;
    char *piece =
        zx_to_utf8_bytes(r, zx_lua_bytes(r, zx_lua_tostring(r, value)), &piece_length);
    size_t needed = length + piece_length + (i < last ? separator_length : 0);
    if (needed > capacity) {
      capacity = capacity ? capacity : 64;
      while (capacity < needed) {
        capacity *= 2;
      }
      out = realloc(out, capacity);
      if (!out) {
        zx_error("out of memory");
      }
    }
    if (piece_length) {
      memcpy(out + length, piece, piece_length);
    }
    length += piece_length;
    if (i < last && separator_length) {
      memcpy(out + length, separator, separator_length);
      length += separator_length;
    }
    free(piece);
  }
  ZxValue result = zx_lua_string(r, out ? out : "", length);
  free(out);
  free(separator);
  return result;
}

static ZxValue lua_maxn(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  ZxValue table = lua_check_table(args, n, 0, "maxn");
  double maximum = 0;
  ZxValue key = zx_void(), value;
  while (zx_table_next(table, &key, &value)) {
    if (key.type == ZX_NUMBER && key.number > maximum) {
      maximum = key.number;
    }
  }
  return zx_number(maximum);
}

typedef struct {
  ZxRuntime *runtime;
  ZxValue compare;
} Sort;

static int less(Sort *sort, ZxValue a, ZxValue b) {
  if (sort->compare.type == ZX_VOID) {
    if (a.type == ZX_NUMBER && b.type == ZX_NUMBER) {
      return a.number < b.number;
    }
    return zx_lua_truth(zx_lua_compare(sort->runtime, ZX_LUA_LT, a, b));
  }
  ZxValue pair[] = {a, b};
  return zx_lua_truth(zx_lua_call(sort->runtime, 0, sort->compare, pair, 2));
}

static void merge_sort(Sort *sort, ZxValue *items, ZxValue *scratch, size_t count) {
  if (count < 2) {
    return;
  }
  if (count <= 8) {
    for (size_t i = 1; i < count; i++) {
      ZxValue value = items[i];
      size_t j = i;
      while (j > 0 && less(sort, value, items[j - 1])) {
        items[j] = items[j - 1];
        j--;
      }
      items[j] = value;
    }
    return;
  }
  size_t middle = count / 2;
  merge_sort(sort, items, scratch, middle);
  merge_sort(sort, items + middle, scratch, count - middle);
  size_t left = 0, right = middle, at = 0;
  while (left < middle && right < count) {
    if (less(sort, items[right], items[left])) {
      scratch[at++] = items[right++];
    } else {
      scratch[at++] = items[left++];
    }
  }
  while (left < middle) {
    scratch[at++] = items[left++];
  }
  while (right < count) {
    scratch[at++] = items[right++];
  }
  memcpy(items, scratch, count * sizeof *items);
}

static ZxValue lua_sort(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxValue table = lua_check_table(args, n, 0, "sort");
  ZxValue compare = lua_argument(args, n, 1);
  if (!lua_is_nil(compare) && compare.type != ZX_FUNCTION) {
    lua_type_error(1, "sort", "function", compare);
  }
  size_t count = zx_table_length(table);
  if (count < 2) {
    return zx_lua_pack(r, NULL, 0);
  }
  Sort sort = {r, lua_is_nil(compare) ? zx_void() : compare};
  if (sort.compare.type == ZX_VOID && count <= table.heap->length) {
    size_t i = 0;
    while (i < count && table.heap->items[i].type == ZX_NUMBER) {
      i++;
    }
    if (i == count) {
      /* Numeric comparisons cannot invoke Lua or modify the table. */
      ZxScratch scratch;
      ZxValue *tmp = zx_scratch_begin(r, &scratch, count);
      merge_sort(&sort, table.heap->items, tmp, count);
      zx_scratch_end(r, &scratch);
      return zx_lua_pack(r, NULL, 0);
    }
  }
  ZxScratch scratch;
  ZxValue *items = zx_scratch_begin(r, &scratch, count * 2);
  for (size_t i = 0; i < count; i++) {
    items[i] = item(table, (long long)i + 1);
  }
  merge_sort(&sort, items, items + count, count);
  for (size_t i = 0; i < count; i++) {
    set_item(r, table, (long long)i + 1, items[i]);
  }
  zx_scratch_end(r, &scratch);
  return zx_lua_pack(r, NULL, 0);
}

static ZxValue lua_foreach(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxValue table = lua_check_table(args, n, 0, "foreach");
  ZxValue fn = lua_argument(args, n, 1);
  ZxValue key = zx_void(), value;
  while (zx_table_next(table, &key, &value)) {
    ZxValue pair[] = {key, value};
    ZxValue result = zx_lua_call(r, 0, fn, pair, 2);
    if (!lua_is_nil(result)) {
      return result;
    }
  }
  return zx_void();
}

static ZxValue lua_foreachi(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxValue table = lua_check_table(args, n, 0, "foreachi");
  ZxValue fn = lua_argument(args, n, 1);
  size_t length = zx_table_length(table);
  for (size_t i = 1; i <= length; i++) {
    ZxValue pair[] = {zx_number((double)i), zx_table_get(table, zx_number((double)i))};
    ZxValue result = zx_lua_call(r, 0, fn, pair, 2);
    if (!lua_is_nil(result)) {
      return result;
    }
  }
  return zx_void();
}

static ZxValue lua_getn(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  return zx_number((double)zx_table_length(lua_check_table(args, n, 0, "getn")));
}

static ZxValue lua_setn(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  (void)args;
  (void)n;
  zx_error("'setn' is obsolete");
}

/* Keep nil slots in child lists. Converting via a Lua sequence loses the
 * elements following a closed dialog or another absent child. */
static ZxValue lua_array(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxValue array = zx_heap_value(r, ZX_ARRAY, n);
  for (size_t i = 0; i < n; i++) {
    array.heap->items[i] = zx_lua_text(r, args[i]);
  }
  return array;
}

static ZxValue lua_torecord(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  return zx_lua_table_record(r, lua_check_table(args, n, 0, "torecord"));
}

static const LuaFunctionEntry table_functions[] = {
    {"array", lua_array},     {"torecord", lua_torecord}, {"concat", lua_concat},
    {"foreach", lua_foreach}, {"foreachi", lua_foreachi}, {"getn", lua_getn},
    {"insert", lua_insert},   {"maxn", lua_maxn},         {"remove", lua_remove},
    {"setn", lua_setn},       {"sort", lua_sort},         {NULL, NULL}};

void lua_open_table(ZxRuntime *r, ZxValue globals) {
  r->lua_table_concat = lua_concat;
  lua_library(r, globals, "table", table_functions);
}
