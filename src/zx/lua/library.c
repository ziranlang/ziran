#include "library.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

ZxValue lua_text(ZxRuntime *r, const char *text) {
  return zx_lua_string(r, text, strlen(text));
}

void lua_set_functions(ZxRuntime *r, ZxValue table, const LuaFunctionEntry *functions) {
  for (const LuaFunctionEntry *f = functions; f->name; f++) {
    zx_table_set(r, table, lua_text(r, f->name),
                 zx_native_closure(r, f->function, NULL, 0));
  }
}

ZxValue lua_library(ZxRuntime *r, ZxValue globals, const char *name,
                    const LuaFunctionEntry *functions) {
  ZxValue table = zx_table(r, 0, 32);
  zx_table_set(r, globals, lua_text(r, name), table);
  lua_set_functions(r, table, functions);
  return table;
}

ZxValue lua_argument(const ZxValue *args, size_t count, size_t index) {
  return index < count ? args[index] : zx_void();
}

int lua_is_nil(ZxValue value) {
  return value.type == ZX_VOID || value.type == ZX_NULL;
}

const char *lua_type_name(ZxValue value) {
  switch (value.type) {
  case ZX_USERDATA:
    return strcmp(value.heap->userdata_class->name, "thread") ? "userdata" : "thread";
  case ZX_FUNCTION:
    return "function";
  default:
    return zx_type_name(value);
  }
}

_Noreturn void lua_argument_error(size_t index, const char *function,
                                  const char *message) {
  if (zx_native_has_receiver()) {
    if (!index) {
      zx_error("calling '%s' on bad self (%s)", function, message);
    }
    index--;
  }
  zx_error("bad argument #%zu to '%s' (%s)", index + 1, function, message);
}

_Noreturn void lua_type_error(size_t index, const char *function, const char *expected,
                              ZxValue got) {
  char message[128];
  snprintf(message, sizeof message, "%s expected, got %s", expected,
           lua_is_nil(got) ? "no value" : lua_type_name(got));
  lua_argument_error(index, function, message);
}

ZxValue *lua_env_cell(ZxValue fn) {
  if (fn.type != ZX_FUNCTION || !fn.heap->length) {
    return NULL;
  }
  ZxValue last = fn.heap->items[fn.heap->length - 1];
  if (last.type != ZX_CELL) {
    return NULL;
  }
  return &last.heap->items[0];
}

ZxValue lua_check_byte_string(ZxRuntime *r, const ZxValue *args, size_t count,
                              size_t index, const char *function) {
  ZxValue value = lua_argument(args, count, index);
  if (value.type == ZX_NUMBER) {
    value = zx_lua_tostring(r, value);
  }
  if (value.type != ZX_STRING) {
    lua_type_error(index, function, "string", value);
  }
  return zx_lua_bytes(r, value);
}

char *lua_check_bytes(ZxRuntime *r, const ZxValue *args, size_t count, size_t index,
                      size_t *length, const char *function) {
  return zx_to_utf8_bytes(r, lua_check_byte_string(r, args, count, index, function),
                          length);
}

char *lua_optional_bytes(ZxRuntime *r, const ZxValue *args, size_t count, size_t index,
                         const char *fallback, size_t *length, const char *function) {
  if (lua_is_nil(lua_argument(args, count, index))) {
    size_t n = strlen(fallback);
    char *copy = malloc(n + 1);
    if (!copy) {
      zx_error("out of memory");
    }
    memcpy(copy, fallback, n + 1);
    if (length) {
      *length = n;
    }
    return copy;
  }
  return lua_check_bytes(r, args, count, index, length, function);
}

double lua_check_number(const ZxValue *args, size_t count, size_t index,
                        const char *function) {
  ZxValue value = lua_argument(args, count, index);
  double number;
  if (!zx_lua_tonumber(value, &number)) {
    lua_type_error(index, function, "number", value);
  }
  return number;
}

double lua_optional_number(const ZxValue *args, size_t count, size_t index,
                           double fallback, const char *function) {
  if (lua_is_nil(lua_argument(args, count, index))) {
    return fallback;
  }
  return lua_check_number(args, count, index, function);
}

long long lua_check_integer(const ZxValue *args, size_t count, size_t index,
                            const char *function) {
  double number = lua_check_number(args, count, index, function);
  if (isnan(number)) {
    return 0;
  }
  if (number >= 9.2e18) {
    return 9200000000000000000LL;
  }
  if (number <= -9.2e18) {
    return -9200000000000000000LL;
  }
  return (long long)number;
}

long long lua_optional_integer(const ZxValue *args, size_t count, size_t index,
                               long long fallback, const char *function) {
  if (lua_is_nil(lua_argument(args, count, index))) {
    return fallback;
  }
  return lua_check_integer(args, count, index, function);
}

ZxValue lua_check_table(const ZxValue *args, size_t count, size_t index,
                        const char *function) {
  ZxValue value = lua_argument(args, count, index);
  if (value.type != ZX_TABLE) {
    lua_type_error(index, function, "table", value);
  }
  return value;
}

ZxValue lua_values(ZxRuntime *r, const ZxValue *values, size_t count) {
  if (count == 1) {
    return values[0];
  }
  return zx_lua_pack(r, values, count);
}
