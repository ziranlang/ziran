#include "heap.h"
#include "json.h"
#include "lua_ops.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __ANDROID__
#include <android/log.h>
#endif

/* Lua semantics on ZX values. Lua strings hold one byte per unit and carry the
   ZX_HEAP_BYTES mark; ZX text strings hold UTF-16 units. ASCII text is the
   same in both forms, and each side converts the other lazily. */

/* Strings */

static int is_bytes(ZxValue value) {
  return value.type == ZX_STRING && value.heap->builtin == ZX_HEAP_BYTES;
}

static int is_ascii(ZxValue value) {
  for (size_t i = 0; i < value.heap->length; i++) {
    if (value.heap->text[i] >= 0x80) {
      return 0;
    }
  }
  return 1;
}

ZxValue zx_lua_bytes(ZxRuntime *r, ZxValue value) {
  if (value.type != ZX_STRING || is_bytes(value)) {
    return value;
  }
  if (is_ascii(value)) {
    value.heap->builtin = ZX_HEAP_BYTES;
    return value;
  }
  size_t length;
  char *bytes = zx_to_utf8_bytes(r, value, &length);
  ZxValue result = zx_lua_string(r, bytes, length);
  free(bytes);
  return result;
}

ZxValue zx_lua_literal_bytes(ZxRuntime *r, ZxValue value) {
  if (value.type != ZX_STRING || is_bytes(value)) {
    return value;
  }
  for (size_t i = 0; i < value.heap->length; i++) {
    if (value.heap->text[i] > 0xff) {
      return zx_lua_bytes(r, value);
    }
  }
  value.heap->builtin = ZX_HEAP_BYTES;
  return value;
}

ZxValue zx_lua_text(ZxRuntime *r, ZxValue value) {
  if (!is_bytes(value) || is_ascii(value)) {
    return value;
  }
  size_t length;
  char *bytes = zx_to_utf8_bytes(r, value, &length);
  ZxValue result = zx_utf8_bytes(r, bytes, length);
  free(bytes);
  return result;
}

static ZxValue key_of(ZxRuntime *r, ZxValue key) {
  return key.type == ZX_STRING ? zx_lua_bytes(r, key) : key;
}

static ZxValue text_value(ZxRuntime *r, const char *text) {
  return zx_lua_string(r, text, strlen(text));
}

void zx_lua_format_number(double number, char *out, size_t size) {
  if (isnan(number)) {
    snprintf(out, size, "%s", signbit(number) ? "-nan" : "nan");
  } else if (isinf(number)) {
    snprintf(out, size, "%s", number < 0 ? "-inf" : "inf");
  } else {
    snprintf(out, size, "%.14g", number);
  }
}

int zx_lua_tonumber(ZxValue value, double *out) {
  if (value.type == ZX_NUMBER) {
    *out = value.number;
    return 1;
  }
  if (value.type != ZX_STRING || value.heap->length > 200) {
    return 0;
  }
  size_t length = value.heap->length;
  /* All unsigned decimal integers of at most 15 digits are exactly
     representable. Leave signs, fractions, exponents and whitespace to
     the full parser, including its handling of negative zero. */
  if (length && length <= 15) {
    uint64_t integer = 0;
    size_t i = 0;
    for (; i < length; i++) {
      unsigned digit = (unsigned)value.heap->text[i] - '0';
      if (digit > 9) {
        break;
      }
      integer = integer * 10 + digit;
    }
    if (i == length) {
      *out = (double)integer;
      return 1;
    }
  }
  char text[201];
  for (size_t i = 0; i < length; i++) {
    unsigned c = value.heap->text[i];
    if (!c || c >= 0x80) {
      return 0;
    }
    text[i] = (char)c;
  }
  text[length] = 0;
  const char *start = text;
  while (*start == ' ' || (*start >= '\t' && *start <= '\r')) {
    start++;
  }
  char *end;
  double number;
  const char *digits = start + (*start == '-' || *start == '+');
  if (digits[0] == '0' && (digits[1] == 'x' || digits[1] == 'X')) {
    number = (double)strtoull(digits + 2, &end, 16);
    if (end == digits + 2) {
      return 0;
    }
    if (*start == '-') {
      number = -number;
    }
  } else {
    if (!((*digits >= '0' && *digits <= '9') || *digits == '.')) {
      return 0;
    }
    number = strtod(start, &end);
    if (end == start) {
      return 0;
    }
  }
  while (*end == ' ' || (*end >= '\t' && *end <= '\r')) {
    end++;
  }
  if (*end) {
    return 0;
  }
  *out = number;
  return 1;
}

/* Registry, globals and metatables */

ZxValue zx_lua_registry(ZxRuntime *r) {
  if (r->lua.type != ZX_TABLE) {
    r->lua = zx_table(r, 0, 8);
  }
  return r->lua;
}

ZxValue zx_lua_globals(ZxRuntime *r) {
  ZxValue registry = zx_lua_registry(r);
  ZxValue globals = zx_table_get_text(r, registry, "_G");
  if (globals.type != ZX_TABLE) {
    ZxValue key = text_value(r, "_G");
    globals = zx_table(r, 0, 64);
    zx_table_set(r, registry, key, globals);
    zx_table_set(r, globals, key, globals);
  }
  return globals;
}

static int lua_full_userdata(ZxValue value) {
  return value.type == ZX_USERDATA &&
         strcmp(value.heap->userdata_class->name, "thread");
}

static const char *lua_type_metatable(ZxValue value) {
  switch (value.type) {
  case ZX_VOID:
  case ZX_NULL:
    return "nil_metatable";
  case ZX_BOOLEAN:
    return "boolean_metatable";
  case ZX_NUMBER:
    return "number_metatable";
  case ZX_STRING:
    return "string_metatable";
  case ZX_FUNCTION:
    return "function_metatable";
  case ZX_USERDATA:
    return "thread_metatable";
  default:
    return NULL;
  }
}

ZxValue zx_lua_metatable(ZxRuntime *r, ZxValue value) {
  if (value.type == ZX_TABLE) {
    return zx_table_metatable(value);
  }
  if (lua_full_userdata(value)) {
    return value.heap->items[0].type == ZX_TABLE ? value.heap->items[0] : zx_void();
  }
  const char *key = lua_type_metatable(value);
  return key && r->lua.type == ZX_TABLE ? zx_table_get_text(r, r->lua, key) : zx_void();
}

void zx_lua_set_metatable(ZxRuntime *r, ZxValue value, ZxValue metatable) {
  if (value.type == ZX_TABLE) {
    zx_table_set_metatable(value, metatable);
  } else if (lua_full_userdata(value)) {
    value.heap->items[0] = metatable;
  } else {
    const char *key = lua_type_metatable(value);
    if (key) {
      zx_table_set(r, zx_lua_registry(r), text_value(r, key), metatable);
    }
  }
}

ZxValue zx_lua_metamethod(ZxRuntime *r, ZxValue value, const char *event) {
  ZxValue metatable = zx_lua_metatable(r, value);
  if (metatable.type != ZX_TABLE) {
    return zx_void();
  }
  return zx_table_get_text(r, metatable, event);
}

int zx_lua_truth(ZxValue value) {
  return !(value.type == ZX_VOID || value.type == ZX_NULL ||
           (value.type == ZX_BOOLEAN && !value.number));
}

/* Value packs: multiple results and varargs. */

int zx_lua_is_pack(ZxValue value) {
  return value.type == ZX_ARRAY && value.heap->builtin == ZX_HEAP_PACK;
}

ZxValue zx_lua_pack(ZxRuntime *r, const ZxValue *values, size_t count) {
  if (!count && r->empty_pack.type == ZX_ARRAY) {
    return r->empty_pack;
  }
  ZxValue pack = zx_array(r, values, count);
  pack.heap->builtin = ZX_HEAP_PACK;
  if (!count) {
    r->empty_pack = pack;
  }
  return pack;
}

size_t zx_lua_unpack(ZxValue values, const ZxValue **items) {
  if (zx_lua_is_pack(values)) {
    *items = values.heap->items;
    return values.heap->length;
  }
  return 0;
}

ZxValue zx_lua_first(ZxValue value) {
  if (zx_lua_is_pack(value)) {
    return value.heap->length ? value.heap->items[0] : zx_void();
  }
  return value;
}

ZxValue zx_lua_select(ZxValue values, uint32_t index) {
  if (zx_lua_is_pack(values)) {
    return index < values.heap->length ? values.heap->items[index] : zx_void();
  }
  return index ? zx_void() : values;
}

/* A Lua expression list expands only its last result. Keep both spans borrowed
   until we know the final destination (pack, table, call or tail request). */
typedef struct {
  const ZxValue *values, *extra;
  size_t fixed, total;
} LuaList;

static LuaList expression_list(unsigned flags, const ZxValue *values, size_t count) {
  LuaList list = {values, NULL, count, count};
  if ((flags & ZX_LUA_EXPAND) && count && zx_lua_is_pack(values[count - 1])) {
    list.fixed--;
    list.total = list.fixed + zx_lua_unpack(values[count - 1], &list.extra);
  }
  return list;
}

static void copy_list(ZxValue *out, LuaList list) {
  if (list.fixed) {
    memcpy(out, list.values, list.fixed * sizeof *out);
  }
  if (list.total > list.fixed) {
    memcpy(out + list.fixed, list.extra, (list.total - list.fixed) * sizeof *out);
  }
}

static ZxValue table_item(LuaList list, size_t i) {
  ZxValue item = i < list.fixed ? list.values[i] : list.extra[i - list.fixed];
  return item.type == ZX_NULL ? zx_void() : item;
}

ZxValue zx_lua_values(ZxRuntime *r, unsigned flags, const ZxValue *values,
                      size_t count) {
  LuaList list = expression_list(flags, values, count);
  if (!list.total) {
    return zx_lua_pack(r, NULL, 0);
  }
  ZxValue pack = zx_heap_value(r, ZX_ARRAY, list.total);
  copy_list(pack.heap->items, list);
  pack.heap->builtin = ZX_HEAP_PACK;
  return pack;
}

ZxValue zx_lua_varargs(ZxRuntime *r, const ZxValue *args, size_t argc, uint32_t from) {
  if (from >= argc) {
    return zx_lua_pack(r, NULL, 0);
  }
  return zx_lua_pack(r, args + from, argc - from);
}

ZxValue zx_lua_table(ZxRuntime *r, unsigned flags, uint32_t array,
                     const ZxValue *values, size_t count) {
  if (array > count || (count - array) % 2) {
    zx_error("invalid table constructor");
  }
  LuaList list = expression_list(flags, values, array);
  size_t items = list.total;
  ZxValue table = zx_table(r, items, (count - array) / 2);
  if (array == count) {
    /* The array part is already reserved. In the absence of keyed fields
       there are no duplicates to resolve or sparse keys to migrate. Keep
       the full expression count, including holes and trailing nils. */
    for (size_t i = 0; i < items; ++i) {
      table.heap->items[i] = table_item(list, i);
    }
    table.heap->length = items;
    return table;
  }
  ZxRoots roots = {r->roots, &table, 1};
  r->roots = &roots;
  /* Like Lua 5.1, keyed fields are stored first and positional fields
     afterwards, so a positional field wins over an explicit [n] key. */
  for (size_t i = array; i < count; i += 2) {
    if (values[i + 1].type != ZX_VOID) {
      zx_table_set(r, table, key_of(r, values[i]), values[i + 1]);
    }
  }
  for (size_t i = 0; i < items; i++) {
    ZxValue item = table_item(list, i);
    zx_table_set(r, table, zx_number((double)i + 1), item);
  }
  if (items > table.heap->length) {
    for (size_t i = table.heap->length; i < items; i++) {
      zx_table_set(r, table, zx_number((double)i + 1), zx_void());
    }
    table.heap->length = items;
    for (size_t i = 0; i < items; i++) {
      table.heap->items[i] = table_item(list, i);
    }
  }
  r->roots = roots.parent;
  return table;
}

/* Calls */

/* Describes the expression an error is about, such as "local 't'", from a
   name string stored in the instruction; -1 means no name. */
static void describe(ZxRuntime *r, char *out, size_t size, uint32_t name,
                     ZxValue value) {
  if (name == UINT32_MAX || name >= r->program.string_count) {
    snprintf(out, size, "a %s value", zx_type_name(value));
    return;
  }
  char *text = zx_to_utf8(r, r->program.strings[name]);
  snprintf(out, size, "%s (a %s value)", text, zx_type_name(value));
  free(text);
}

/* ZX parameters typed as arrays or records receive a copy of a Lua
   table: its sequence 1..#t as a zero-based array, or its string keys. */
static ZxValue table_array(ZxRuntime *r, ZxValue table) {
  size_t length = zx_table_length(table);
  ZxValue array = zx_heap_value(r, ZX_ARRAY, length);
  for (size_t i = 0; i < length; i++) {
    ZxValue item = zx_lua_text(r, zx_table_get(table, zx_number((double)i + 1)));
    array.heap->items[i] = item;
  }
  return array;
}

ZxValue zx_lua_table_record(ZxRuntime *r, ZxValue table) {
  ZxValue record = zx_object(r, NULL, NULL, 0);
  ZxValue key = zx_void(), value;
  while (zx_table_next(table, &key, &value)) {
    if (key.type == ZX_STRING) {
      zx_set(r, record, zx_lua_text(r, key), zx_lua_text(r, value));
    }
  }
  return record;
}

static ZxValue call(ZxRuntime *r, ZxValue fn, ZxValue *args, size_t count,
                    int receiver) {
  for (int depth = 0; fn.type != ZX_FUNCTION; depth++) {
    ZxValue handler = zx_lua_metamethod(r, fn, "__call");
    if (handler.type == ZX_VOID || depth > 100) {
      char what[256];
      describe(r, what, sizeof what, UINT32_MAX, fn);
      zx_error("attempt to call %s", what);
    }
    ZxScratch scratch;
    ZxValue *with_self = zx_scratch_begin(r, &scratch, count + 1);
    with_self[0] = fn;
    memcpy(with_self + 1, args, count * sizeof *args);
    ZxValue result = call(r, handler, with_self, count + 1, 0);
    zx_scratch_end(r, &scratch);
    return result;
  }
  if (fn.heap->builtin == ZX_HEAP_CLOSURE) {
    /* Only declared parameters request conversions. Argument packs, dynamic
     * values and any extra arguments retain their original representation. */
    const ZxFunction *f = &r->program.functions[fn.heap->function];
    for (size_t i = 0; i < count && i < f->arity; i++) {
      if (f->parameters[i] == ZX_STRING) {
        args[i] = zx_lua_text(r, args[i]);
      } else if (args[i].type == ZX_TABLE) {
        if (f->parameters[i] == ZX_ARRAY) {
          args[i] = table_array(r, args[i]);
        } else if (f->parameters[i] == ZX_OBJECT) {
          args[i] = zx_lua_table_record(r, args[i]);
        }
      }
    }
  }
  if (receiver && fn.heap->builtin == ZX_HEAP_NATIVE) {
    return zx_native_method_call(r, fn, args, count);
  }
  return zx_call_values(r, fn, args, count);
}

static ZxValue call_list(ZxRuntime *r, unsigned flags, ZxValue fn, const ZxValue *self,
                         LuaList list) {
  size_t count = list.total + (self != NULL);
  ZxScratch scratch;
  ZxValue *args = zx_scratch_begin(r, &scratch, count);
  if (self) {
    args[0] = *self;
  }
  copy_list(args + (self != NULL), list);
  ZxValue result = call(r, fn, args, count, self || (flags & ZX_LUA_RECEIVER));
  zx_scratch_end(r, &scratch);
  return flags & ZX_LUA_KEEP ? result : zx_lua_first(result);
}

ZxValue zx_lua_call(ZxRuntime *r, unsigned flags, ZxValue fn, const ZxValue *args,
                    size_t count) {
  unsigned name = (flags & ~ZX_LUA_RECEIVER) >> 2;
  if (name) {
    if (fn.type != ZX_FUNCTION && zx_lua_metamethod(r, fn, "__call").type == ZX_VOID) {
      char what[256];
      describe(r, what, sizeof what, name - 1, fn);
      zx_error("attempt to call %s", what);
    }
  }
  return call_list(r, flags, fn, NULL, expression_list(flags, args, count));
}

ZxValue zx_lua_tail(ZxRuntime *r, unsigned flags, ZxValue fn, const ZxValue *args,
                    size_t count) {
  /* Lua 5.1 keeps the caller's frame when the callee is a C function. */
  if (fn.type == ZX_FUNCTION && fn.heap->builtin != ZX_HEAP_CLOSURE) {
    return zx_lua_call(r, flags | ZX_LUA_KEEP, fn, args, count);
  }
  /* Report an invalid named call while its caller still owns the source line. */
  if (fn.type != ZX_FUNCTION && ((flags & ~ZX_LUA_RECEIVER) >> 2) &&
      zx_lua_metamethod(r, fn, "__call").type == ZX_VOID) {
    return zx_lua_call(r, flags | ZX_LUA_KEEP, fn, args, count);
  }
  LuaList list = expression_list(flags, args, count);
  ZxValue request = zx_heap_value(r, ZX_ARRAY, list.total + 1);
  request.heap->items[0] = fn;
  copy_list(request.heap->items + 1, list);
  request.heap->builtin = ZX_HEAP_TAIL;
  return request;
}

ZxValue zx_lua_method(ZxRuntime *r, unsigned flags, ZxValue object, ZxValue name,
                      const ZxValue *args, size_t count) {
  ZxValue fn = zx_lua_index(r, object, name);
  if (fn.type == ZX_VOID) {
    char *text = zx_to_utf8(r, name);
    zx_error("attempt to call method '%s' (a nil value)", text);
  }
  return call_list(r, flags, fn, &object, expression_list(flags, args, count));
}

static ZxValue call_first(ZxRuntime *r, ZxValue fn, ZxValue a, ZxValue b) {
  ZxValue args[] = {a, b};
  return zx_lua_first(call(r, fn, args, 2, 0));
}

/* Indexing */

/* Arrays and numeric views from any module use one-based indices here.
   Ask the storage owner for the current element count on every access, so
   slices, zero-length views and resized buffers retain their ZX semantics. */
int zx_lua_sequence_length(ZxValue value, size_t *length) {
  if (value.type == ZX_ARRAY && !zx_lua_is_pack(value)) {
    *length = value.heap->length;
    return 1;
  }
  if (value.type == ZX_USERDATA) {
    int kind = -1;
    zx_numeric_elements(value, &kind, length);
    return kind >= 0;
  }
  return 0;
}

static ZxValue sequence_item(ZxRuntime *r, ZxValue array, ZxValue key, size_t length) {
  if (key.type != ZX_NUMBER || floor(key.number) != key.number || key.number < 1 ||
      key.number > (double)length) {
    return zx_void();
  }
  return array.type == ZX_ARRAY ? array.heap->items[(size_t)key.number - 1]
                                : zx_get(r, array, zx_number(key.number - 1));
}

ZxValue zx_lua_index(ZxRuntime *r, ZxValue object, ZxValue key) {
  return zx_lua_index_named(r, object, key, UINT32_MAX);
}

/* Lua methods receive self as their first argument. ZX prototype methods
   use a separate receiver, including when called through an indexed name. */
static ZxValue prototype_method(ZxRuntime *r, ZxValue self, const ZxValue *args,
                                size_t count) {
  return zx_call_receiver(r, self.heap->items[0], count ? args[0] : zx_void(),
                          count ? args + 1 : args, count ? count - 1 : 0);
}

ZxValue zx_lua_index_named(ZxRuntime *r, ZxValue object, ZxValue key, uint32_t name) {
  /* Portable constructors may carry explicit static fields. Do not expose
   * Function.prototype or synthesized JS members to ordinary Lua functions. */
  if (object.type == ZX_FUNCTION && key.type == ZX_STRING &&
      (object.heap->builtin == ZX_HEAP_NATIVE ||
       object.heap->builtin == ZX_HEAP_CLOSURE)) {
    ZxValue fields =
        object.heap->builtin == ZX_HEAP_NATIVE && object.heap->function_properties
            ? *object.heap->function_properties
        : object.heap->data ? (ZxValue){ZX_OBJECT, .heap = object.heap->data}
                            : zx_void();
    ZxValue text = zx_lua_text(r, key);
    if (fields.type == ZX_OBJECT) {
      for (size_t i = 0; i < fields.heap->length; i++) {
        if (zx_lua_raw_equal(fields.heap->keys[i], text) &&
            zx_enumerable(r, fields, text)) {
          return zx_get(r, object, text);
        }
      }
    }
  }
  for (int loop = 0; loop < 100; loop++) {
    ZxValue handler;
    size_t length;
    if (object.type == ZX_TABLE) {
      ZxValue value = zx_table_get(object, key_of(r, key));
      if (value.type != ZX_VOID) {
        return value;
      }
      ZxValue metatable = zx_table_metatable(object);
      if (metatable.type != ZX_TABLE) {
        return value;
      }
      handler = zx_table_get_text(r, metatable, "__index");
      if (handler.type == ZX_VOID) {
        return value;
      }
    } else if (zx_is_promise(object)) {
      ZxValue method = zx_get(r, object, zx_lua_text(r, key));
      return method.type == ZX_FUNCTION
                 ? zx_native_closure(r, prototype_method, &method, 1)
                 : method;
    } else if (zx_lua_sequence_length(object, &length)) {
      /* Named members (including a Buffer's own prototype) use normal ZX
       * lookup. Only numeric element access translates the index base. */
      if (key.type == ZX_STRING) {
        return zx_get(r, object, zx_lua_text(r, key));
      }
      return sequence_item(r, object, key, length);
    } else if (object.type == ZX_OBJECT ||
               (object.type == ZX_USERDATA &&
                object.heap->builtin == ZX_USERDATA_ACCESSOR)) {
      if (key.type != ZX_STRING) {
        return zx_void();
      }
      return zx_get(r, object, zx_lua_text(r, key));
    } else if (object.type == ZX_USERDATA && object.heap->items[0].type == ZX_OBJECT) {
      if (key.type != ZX_STRING) {
        return zx_void();
      }
      return zx_get(r, object.heap->items[0], zx_lua_text(r, key));
    } else {
      handler = zx_lua_metamethod(r, object, "__index");
      if (handler.type == ZX_VOID) {
        char what[256];
        describe(r, what, sizeof what, name, object);
        zx_error("attempt to index %s", what);
      }
    }
    if (handler.type == ZX_FUNCTION) {
      return call_first(r, handler, object, key);
    }
    object = handler;
  }
  zx_error("loop in gettable");
}

void zx_lua_set_index(ZxRuntime *r, ZxValue object, ZxValue key, ZxValue value) {
  uint32_t name = UINT32_MAX;
  for (int loop = 0; loop < 100; loop++) {
    ZxValue handler;
    size_t length;
    if (object.type == ZX_TABLE) {
      key = key_of(r, key);
      ZxValue metatable = zx_table_metatable(object);
      if (metatable.type != ZX_TABLE || zx_table_get(object, key).type != ZX_VOID) {
        zx_table_set(r, object, key, value);
        return;
      }
      handler = zx_table_get_text(r, metatable, "__newindex");
      if (handler.type == ZX_VOID) {
        zx_table_set(r, object, key, value);
        return;
      }
    } else if (object.type == ZX_OBJECT ||
               (object.type == ZX_USERDATA &&
                object.heap->builtin == ZX_USERDATA_ACCESSOR &&
                !zx_lua_sequence_length(object, &length))) {
      if (key.type != ZX_STRING) {
        zx_error("attempt to use a %s key on a ZX record", zx_type_name(key));
      }
      zx_set(r, object, zx_lua_text(r, key), value);
      return;
    } else if (zx_lua_sequence_length(object, &length)) {
      if (object.type == ZX_USERDATA && key.type == ZX_STRING) {
        zx_set(r, object, zx_lua_text(r, key), value);
        return;
      }
      if (key.type != ZX_NUMBER || !isfinite(key.number) ||
          floor(key.number) != key.number || key.number < 1) {
        zx_error("ZX arrays take positive integer keys");
      }
      zx_set(r, object, zx_number(key.number - 1), value);
      return;
    } else {
      handler = zx_lua_metamethod(r, object, "__newindex");
      if (handler.type == ZX_VOID) {
        char what[256];
        describe(r, what, sizeof what, name, object);
        zx_error("attempt to index %s", what);
      }
    }
    if (handler.type == ZX_FUNCTION) {
      ZxValue args[] = {object, key, value};
      call(r, handler, args, 3, 0);
      return;
    }
    object = handler;
  }
  zx_error("loop in settable");
}

/* Arithmetic, comparison and concatenation */

static const char *const arith_events[] = {"__add", "__sub", "__mul",
                                           "__div", "__mod", "__pow"};

static _Thread_local uint32_t arith_names[2] = {UINT32_MAX, UINT32_MAX};

static ZxValue arith_metamethod(ZxRuntime *r, const char *event, ZxValue a, ZxValue b,
                                ZxValue operand) {
  uint32_t name = zx_lua_raw_equal(operand, a) && operand.type == a.type
                      ? arith_names[0]
                      : arith_names[1];
  arith_names[0] = arith_names[1] = UINT32_MAX;
  ZxValue handler = zx_lua_metamethod(r, a, event);
  if (handler.type == ZX_VOID) {
    handler = zx_lua_metamethod(r, b, event);
  }
  if (handler.type == ZX_VOID) {
    char what[256];
    describe(r, what, sizeof what, name, operand);
    zx_error("attempt to perform arithmetic on %s", what);
  }
  return call_first(r, handler, a, b);
}

ZxValue zx_lua_arith_named(ZxRuntime *r, unsigned op, ZxValue a, ZxValue b,
                           uint32_t name_a, uint32_t name_b) {
  if (a.type == ZX_NUMBER && b.type == ZX_NUMBER) {
    return zx_lua_arith(r, op, a, b);
  }
  arith_names[0] = name_a;
  arith_names[1] = name_b;
  ZxValue result = zx_lua_arith(r, op, a, b);
  arith_names[0] = arith_names[1] = UINT32_MAX;
  return result;
}

ZxValue zx_lua_arith(ZxRuntime *r, unsigned op, ZxValue a, ZxValue b) {
  double x, y;
  if (zx_lua_tonumber(a, &x) && zx_lua_tonumber(b, &y)) {
    switch (op) {
    case ZX_LUA_ADD:
      return zx_number(x + y);
    case ZX_LUA_SUB:
      return zx_number(x - y);
    case ZX_LUA_MUL:
      return zx_number(x * y);
    case ZX_LUA_DIV:
      return zx_number(x / y);
    case ZX_LUA_MOD:
      return zx_number(x - floor(x / y) * y);
    case ZX_LUA_POW:
      return zx_number(pow(x, y));
    default:
      zx_error("invalid arithmetic operation");
    }
  }
  if (op > ZX_LUA_POW) {
    zx_error("invalid arithmetic operation");
  }
  double unused;
  return arith_metamethod(r, arith_events[op], a, b,
                          zx_lua_tonumber(a, &unused) ? b : a);
}

ZxValue zx_lua_unary(ZxRuntime *r, unsigned op, ZxValue a) {
  if (op == ZX_LUA_NOT) {
    return zx_boolean(!zx_lua_truth(a));
  }
  if (op == ZX_LUA_UNM) {
    double x;
    if (zx_lua_tonumber(a, &x)) {
      return zx_number(-x);
    }
    return arith_metamethod(r, "__unm", a, a, a);
  }
  if (op == ZX_LUA_LEN) {
    if (a.type == ZX_STRING) {
      return zx_number((double)zx_lua_bytes(r, a).heap->length);
    }
    if (a.type == ZX_TABLE) {
      return zx_number((double)zx_table_length(a));
    }
    size_t length;
    if (zx_lua_sequence_length(a, &length)) {
      return zx_number((double)length);
    }
    ZxValue handler = zx_lua_metamethod(r, a, "__len");
    if (handler.type != ZX_VOID) {
      return call_first(r, handler, a, zx_void());
    }
    zx_error("attempt to get length of a %s value", zx_type_name(a));
  }
  zx_error("invalid unary operation");
}

static int string_order(ZxRuntime *r, ZxValue a, ZxValue b) {
  a = zx_lua_bytes(r, a);
  b = zx_lua_bytes(r, b);
  size_t n = a.heap->length < b.heap->length ? a.heap->length : b.heap->length;
  for (size_t i = 0; i < n; i++) {
    if (a.heap->text[i] != b.heap->text[i]) {
      return a.heap->text[i] < b.heap->text[i] ? -1 : 1;
    }
  }
  return a.heap->length < b.heap->length ? -1 : a.heap->length > b.heap->length;
}

static int equal(ZxRuntime *r, ZxValue a, ZxValue b) {
  if (a.type == ZX_STRING && b.type == ZX_STRING) {
    if (is_bytes(a) != is_bytes(b)) {
      return !string_order(r, a, b);
    }
    return zx_lua_raw_equal(a, b);
  }
  if (zx_lua_raw_equal(a, b)) {
    return 1;
  }
  if (a.type != b.type || (a.type != ZX_TABLE && a.type != ZX_USERDATA)) {
    return 0;
  }
  ZxValue first = zx_lua_metamethod(r, a, "__eq");
  ZxValue second = zx_lua_metamethod(r, b, "__eq");
  if (first.type == ZX_VOID || !zx_lua_raw_equal(first, second)) {
    return 0;
  }
  return zx_lua_truth(call_first(r, first, a, b));
}

static int less(ZxRuntime *r, ZxValue a, ZxValue b, int or_equal) {
  if (a.type == ZX_NUMBER && b.type == ZX_NUMBER) {
    return or_equal ? a.number <= b.number : a.number < b.number;
  }
  if (a.type == ZX_STRING && b.type == ZX_STRING) {
    int order = string_order(r, a, b);
    return or_equal ? order <= 0 : order < 0;
  }
  const char *event = or_equal ? "__le" : "__lt";
  ZxValue handler = zx_lua_metamethod(r, a, event);
  if (handler.type == ZX_VOID) {
    handler = zx_lua_metamethod(r, b, event);
  }
  if (handler.type != ZX_VOID) {
    return zx_lua_truth(call_first(r, handler, a, b));
  }
  if (or_equal) {
    handler = zx_lua_metamethod(r, a, "__lt");
    if (handler.type == ZX_VOID) {
      handler = zx_lua_metamethod(r, b, "__lt");
    }
    if (handler.type != ZX_VOID) {
      return !zx_lua_truth(call_first(r, handler, b, a));
    }
  }
  if (a.type == b.type) {
    zx_error("attempt to compare two %s values", zx_type_name(a));
  }
  zx_error("attempt to compare %s with %s", zx_type_name(a), zx_type_name(b));
}

ZxValue zx_lua_compare(ZxRuntime *r, unsigned op, ZxValue a, ZxValue b) {
  switch (op) {
  case ZX_LUA_EQ:
    return zx_boolean(equal(r, a, b));
  case ZX_LUA_NE:
    return zx_boolean(!equal(r, a, b));
  case ZX_LUA_LT:
    return zx_boolean(less(r, a, b, 0));
  case ZX_LUA_LE:
    return zx_boolean(less(r, a, b, 1));
  case ZX_LUA_GT:
    return zx_boolean(less(r, b, a, 0));
  case ZX_LUA_GE:
    return zx_boolean(less(r, b, a, 1));
  default:
    zx_error("invalid comparison");
  }
}

static int concatenable(ZxValue value) {
  return value.type == ZX_STRING || value.type == ZX_NUMBER;
}

static size_t piece(ZxRuntime *r, ZxValue value, char *number, ZxValue *bytes) {
  if (value.type == ZX_NUMBER) {
    zx_lua_format_number(value.number, number, 32);
    return strlen(number);
  }
  *bytes = zx_lua_bytes(r, value);
  return bytes->heap->length;
}

/* The last value may be the result of a __concat callback. Borrow the
   original span for the prefix without assembling a temporary array. */
static ZxValue join(ZxRuntime *r, const ZxValue *values, size_t count, ZxValue last) {
  size_t total = 0;
  char number[32];
  for (size_t i = 0; i < count; i++) {
    ZxValue bytes;
    size_t length = piece(r, i + 1 == count ? last : values[i], number, &bytes);
    if (length > SIZE_MAX - total) {
      zx_error("resulting string too large");
    }
    total += length;
  }
  ZxValue result = zx_heap_value(r, ZX_STRING, total);
  result.heap->builtin = ZX_HEAP_BYTES;
  size_t at = 0;
  for (size_t i = 0; i < count; i++) {
    ZxValue bytes = zx_void();
    ZxValue value = i + 1 == count ? last : values[i];
    size_t length = piece(r, value, number, &bytes);
    if (value.type == ZX_NUMBER) {
      for (size_t j = 0; j < length; j++) {
        result.heap->text[at + j] = (unsigned char)number[j];
      }
    } else {
      memcpy(result.heap->text + at, bytes.heap->text, length * sizeof(uint16_t));
    }
    at += length;
  }
  return result;
}

ZxValue zx_lua_concat(ZxRuntime *r, const ZxValue *values, size_t count) {
  if (!count) {
    return zx_lua_string(r, "", 0);
  }
  ZxValue right = values[count - 1];
  size_t at = count - 1;
  ZxRoots roots = {r->roots, &right, 1};
  r->roots = &roots;
  while (at > 0) {
    ZxValue left = values[at - 1];
    if (concatenable(left) && concatenable(right)) {
      size_t start = at - 1;
      while (start > 0 && concatenable(values[start - 1])) {
        start--;
      }
      right = join(r, values + start, at - start + 1, right);
      at = start;
      continue;
    }
    ZxValue handler = zx_lua_metamethod(r, left, "__concat");
    if (handler.type == ZX_VOID) {
      handler = zx_lua_metamethod(r, right, "__concat");
    }
    if (handler.type == ZX_VOID) {
      zx_error("attempt to concatenate a %s value",
               zx_type_name(concatenable(left) ? right : left));
    }
    right = call_first(r, handler, left, right);
    at--;
  }
  r->roots = roots.parent;
  return right.type == ZX_NUMBER ? join(r, &right, 1, right) : right;
}

ZxValue zx_lua_literal(ZxRuntime *r, uint32_t index, ZxValue text) {
  ZxValue registry = zx_lua_registry(r);
  ZxValue cache = zx_table_get_text(r, registry, "literals");
  if (cache.type != ZX_TABLE) {
    cache = zx_table(r, 0, 16);
    zx_table_set(r, registry, text_value(r, "literals"), cache);
  }
  ZxValue slot = zx_number((double)index);
  ZxValue value = zx_table_get(cache, slot);
  if (value.type != ZX_STRING) {
    value = zx_heap_value(r, ZX_STRING, text.heap->length);
    memcpy(value.heap->text, text.heap->text, text.heap->length * sizeof(uint16_t));
    value.heap->builtin = ZX_HEAP_BYTES;
    zx_table_set(r, cache, slot, value);
  }
  return value;
}

ZxValue zx_lua_tostring(ZxRuntime *r, ZxValue value) {
  ZxValue handler = zx_lua_metamethod(r, value, "__tostring");
  if (handler.type != ZX_VOID) {
    ZxValue result = call_first(r, handler, value, zx_void());
    if (result.type != ZX_STRING) {
      zx_error("'__tostring' must return a string");
    }
    return result;
  }
  char text[64];
  switch (value.type) {
  case ZX_VOID:
  case ZX_NULL:
    return text_value(r, "nil");
  case ZX_BOOLEAN:
    return text_value(r, value.number ? "true" : "false");
  case ZX_NUMBER:
    zx_lua_format_number(value.number, text, sizeof text);
    return text_value(r, text);
  case ZX_STRING:
    return value;
  default:
    snprintf(text, sizeof text, "%s: %p", zx_type_name(value), (void *)value.heap);
    return text_value(r, text);
  }
}

/* Error position and traceback policy for Lua-source frames: which frames
   carry debug positions, how positions prefix bridge-thrown messages and
   which frames a traceback lists. The neutral unwinder (protect.c) names
   only the bridge entry points at the end. */

/* The function whose code a frame runs, or NULL for host frames. */
static ZxFunction *frame_function(ZxRuntime *r, ZxFrame *frame) {
  if (frame->closure.type == ZX_FUNCTION &&
      frame->closure.heap->builtin == ZX_HEAP_CLOSURE) {
    return &r->program.functions[frame->closure.heap->function];
  }
  return NULL;
}

/* A Lua-source frame: compiled from Lua, so it owns debug positions. The
   bridge's own frames carry one call instruction each and have no source
   of their own. */
static int bridge_frame_is_source(ZxRuntime *r, ZxFrame *frame) {
  ZxFunction *front = frame_function(r, frame);
  return front && front->debug_info ? 1 : 0;
}

int zx_lua_frame_chain(ZxRuntime *r) {
  for (ZxFrame *scan = r ? r->frame : NULL; scan; scan = scan->parent) {
    if (bridge_frame_is_source(r, scan)) {
      return 1;
    }
  }
  return 0;
}

/* The frame LEVEL source levels above TOP. Bridge frames fold into the call
   they carry, and a running native shares its invoking frame, so both are
   invisible here. Returns NULL past the top of the source levels. */
ZxFrame *zx_lua_frame_above(ZxRuntime *r, ZxFrame *top, unsigned level) {
  for (ZxFrame *scan = top; scan; scan = scan->parent) {
    if (bridge_frame_is_source(r, scan)) {
      if (!level) {
        return scan;
      }
      level--;
    }
  }
  return NULL;
}

ZxFrame *zx_lua_level_frame(ZxRuntime *r, unsigned level) {
  return zx_lua_frame_above(r, r ? r->frame : NULL, level);
}

/* Writes "module:line:" for the source level steps up the call chain. */
size_t zx_location(ZxRuntime *r, unsigned level, char *out, size_t size) {
  ZxFrame *frame;
  if (zx_lua_frame_chain(r)) {
    frame = zx_lua_level_frame(r, level);
    if (!frame || !frame->line) {
      if (size) {
        *out = 0;
      }
      return 0;
    }
  } else {
    /* No source frame runs here: plain ziran code reports its own frames
       directly, so walk the raw chain for the position. */
    frame = r ? r->frame : NULL;
    for (unsigned i = 0; frame && i < level; i++) {
      frame = frame->parent;
    }
    if (!frame || !frame->line || !frame_function(r, frame)) {
      if (size) {
        *out = 0;
      }
      return 0;
    }
  }
  ZxFunction *f = frame_function(r, frame);
  char *module = zx_to_utf8(r, r->program.strings[r->program.modules[f->module].id]);
  int written = snprintf(out, size, "%s:%u:", module, frame->line);
  free(module);
  return written > 0 ? (size_t)written : 0;
}

/* The bridge raises runtime errors as values through the THROW instruction.
   Source frames prefix those messages with the position of the statement
   that ran the failing operation; error() and the library checks raise
   through natives and position themselves. Plain ziran images have no
   source frame and keep their messages unchanged. */
void zx_throw_bridge(ZxRuntime *r, ZxValue value) {
  if (value.type == ZX_STRING && r && r->frame && zx_lua_frame_chain(r) &&
      !bridge_frame_is_source(r, r->frame)) {
    char where[512];
    if (zx_location(r, 0, where, sizeof where)) {
      char *text = zx_to_utf8(r, value);
      size_t size = strlen(where) + strlen(text) + 2;
      char *joined = malloc(size);
      if (!joined) {
        free(text);
        zx_error("out of memory");
      }
      snprintf(joined, size, "%s %s", where, text);
      free(text);
      value = zx_lua_string(r, joined, size - 1);
      free(joined);
    }
  }
  zx_throw(r, value);
}

/* The stderr traceback after a report's message line: source frames only
   when any run, every frame otherwise. */
void zx_report_traceback(ZxRuntime *r) {
  if (!r || !r->frame) {
    return;
  }
  int header = 0;
  int source = zx_lua_frame_chain(r);
  char located[2048];
  for (ZxFrame *frame = r->frame; frame; frame = frame->parent) {
    if (source && !bridge_frame_is_source(r, frame)) {
      continue;
    }
    ZxFunction *f = frame_function(r, frame);
    if (!f) {
      continue;
    }
    char *module = zx_to_utf8(r, r->program.strings[r->program.modules[f->module].id]);
    char *name = zx_to_utf8(r, r->program.strings[f->name]);
    if (!header) {
      fputs("stack traceback:\n", stderr);
      header = 1;
    }
    if (frame->line) {
      snprintf(located, sizeof located, "%s:%u: in %s", module, frame->line, name);
    } else {
      snprintf(located, sizeof located, "%s: in %s (ZX function %u)", module, name,
               frame->closure.heap->function);
    }
#ifdef __ANDROID__
    __android_log_write(ANDROID_LOG_ERROR, "Ziran", located);
#endif
    fprintf(stderr, "\t%s\n", located);
    free(module);
    free(name);
  }
}

/* Protected calls and error reporting select the bridge's conventions:
   calls keep every result, strings carry Lua identity and a message
   handler runs where the error happened. The neutral unwinder names only
   these entry points. */
ZxValue zx_bridge_call(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  return zx_lua_call(r, ZX_LUA_KEEP, fn, args, count);
}

ZxValue zx_bridge_string(ZxRuntime *r, const char *bytes, size_t length) {
  return zx_lua_string(r, bytes, length);
}

ZxValue zx_protect_dispatch(ZxRuntime *r, ZxValue handler, ZxValue *error) {
  return zx_lua_first(zx_lua_call(r, ZX_LUA_KEEP, handler, error, 1));
}
