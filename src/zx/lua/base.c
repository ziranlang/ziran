#include "library.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* load.c provides the runtime loading functions; it links only into
   programs whose chunks reference them, selected by native.json. */
void lua_open_load(ZxRuntime *r, ZxValue globals) __attribute__((weak));

static ZxValue lua_print(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  for (size_t i = 0; i < n; i++) {
    size_t length;
    char *text = zx_to_utf8_bytes(r, zx_lua_tostring(r, args[i]), &length);
    if (i) {
      if (r->write) {
        r->write(r->host, "\t", 1);
      } else {
        fputc('\t', stdout);
      }
    }
    if (r->write) {
      r->write(r->host, text, length);
    } else {
      fwrite(text, 1, length, stdout);
    }
    free(text);
  }
  if (r->write) {
    r->write(r->host, "\n", 1);
  } else {
    fputc('\n', stdout);
  }
  return zx_lua_pack(r, NULL, 0);
}

static ZxValue lua_type(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  if (!n) {
    lua_argument_error(0, "type", "value expected");
  }
  return lua_text(r, lua_type_name(args[0]));
}

static ZxValue lua_tostring(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  if (!n) {
    lua_argument_error(0, "tostring", "value expected");
  }
  return zx_lua_tostring(r, args[0]);
}

static ZxValue lua_tonumber(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxValue value = lua_argument(args, n, 0);
  long long base = lua_optional_integer(args, n, 1, 10, "tonumber");
  double number;
  if (base == 10) {
    return zx_lua_tonumber(value, &number) ? zx_number(number) : zx_void();
  }
  if (base < 2 || base > 36) {
    lua_argument_error(1, "tonumber", "base out of range");
  }
  size_t length;
  char *text = lua_check_bytes(r, args, n, 0, &length, "tonumber");
  char *start = text;
  while (*start == ' ' || (*start >= '\t' && *start <= '\r')) {
    start++;
  }
  char *end;
  unsigned long long parsed = strtoull(start, &end, (int)base);
  while (*end == ' ' || (*end >= '\t' && *end <= '\r')) {
    end++;
  }
  int valid = end != start && !*end && (size_t)(end - text) == length;
  free(text);
  return valid ? zx_number((double)parsed) : zx_void();
}

static ZxValue lua_rawget(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxValue table = lua_check_table(args, n, 0, "rawget");
  ZxValue key = lua_argument(args, n, 1);
  return zx_table_get(table, key.type == ZX_STRING ? zx_lua_bytes(r, key) : key);
}

static ZxValue lua_rawset(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxValue table = lua_check_table(args, n, 0, "rawset");
  ZxValue key = lua_argument(args, n, 1);
  zx_table_set(r, table, key.type == ZX_STRING ? zx_lua_bytes(r, key) : key,
               lua_argument(args, n, 2));
  return table;
}

static ZxValue lua_rawequal(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  return zx_boolean(
      zx_lua_raw_equal(lua_argument(args, n, 0), lua_argument(args, n, 1)));
}

static ZxValue lua_getmetatable(ZxRuntime *r, ZxValue self, const ZxValue *args,
                                size_t n) {
  (void)self;
  ZxValue metatable = zx_lua_metatable(r, lua_argument(args, n, 0));
  if (metatable.type != ZX_TABLE) {
    return zx_void();
  }
  ZxValue protected_value = zx_table_get(metatable, lua_text(r, "__metatable"));
  return lua_is_nil(protected_value) ? metatable : protected_value;
}

static ZxValue lua_setmetatable(ZxRuntime *r, ZxValue self, const ZxValue *args,
                                size_t n) {
  (void)self;
  ZxValue table = lua_check_table(args, n, 0, "setmetatable");
  ZxValue metatable = lua_argument(args, n, 1);
  if (!lua_is_nil(metatable) && metatable.type != ZX_TABLE) {
    lua_type_error(1, "setmetatable", "nil or table", metatable);
  }
  ZxValue old = zx_table_metatable(table);
  if (old.type == ZX_TABLE &&
      !lua_is_nil(zx_table_get(old, lua_text(r, "__metatable")))) {
    zx_error("cannot change a protected metatable");
  }
  zx_table_set_metatable(table, lua_is_nil(metatable) ? zx_void() : metatable);
  return table;
}

static ZxValue next_value(ZxRuntime *r, ZxValue container, ZxValue key) {
  ZxValue value = zx_void();
  if (container.type == ZX_TABLE) {
    if (key.type == ZX_STRING) {
      key = zx_lua_bytes(r, key);
    }
    if (!zx_table_next(container, &key, &value)) {
      return zx_void();
    }
    ZxValue pair[] = {key, value};
    return zx_lua_pack(r, pair, 2);
  }
  if (container.type == ZX_OBJECT || container.type == ZX_ARRAY) {
    size_t index = 0;
    if (!lua_is_nil(key)) {
      if (container.type == ZX_ARRAY) {
        index = (size_t)key.number;
      } else {
        ZxValue text = zx_lua_text(r, key);
        for (index = 0; index < container.heap->length; index++) {
          if (zx_lua_raw_equal(container.heap->keys[index], text)) {
            break;
          }
        }
        index++;
      }
    }
    if (index >= container.heap->length) {
      return zx_void();
    }
    ZxValue pair[2];
    pair[0] = container.type == ZX_ARRAY ? zx_number((double)index + 1)
                                         : container.heap->keys[index];
    pair[1] = container.heap->items[index];
    return zx_lua_pack(r, pair, 2);
  }
  zx_error("bad argument #1 to 'next' (table expected, got %s)",
           lua_type_name(container));
}

static ZxValue lua_next(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  return next_value(r, lua_argument(args, n, 0), lua_argument(args, n, 1));
}

static ZxValue lua_pairs(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxValue container = lua_argument(args, n, 0);
  if (container.type != ZX_TABLE && container.type != ZX_OBJECT &&
      container.type != ZX_ARRAY) {
    lua_type_error(0, "pairs", "table", container);
  }
  ZxValue result[] = {zx_native_closure(r, lua_next, NULL, 0), container, zx_void()};
  return zx_lua_pack(r, result, 3);
}

static ZxValue ipairs_step(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxValue container = lua_argument(args, n, 0);
  double index = lua_check_number(args, n, 1, "ipairs") + 1;
  ZxValue key = zx_number(index);
  ZxValue value = container.type == ZX_TABLE ? zx_table_get(container, key)
                                             : zx_lua_index(r, container, key);
  if (lua_is_nil(value)) {
    return zx_void();
  }
  ZxValue pair[] = {key, value};
  return zx_lua_pack(r, pair, 2);
}

static ZxValue lua_ipairs(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxValue container = lua_argument(args, n, 0);
  if (lua_is_nil(container)) {
    lua_type_error(0, "ipairs", "table", container);
  }
  ZxValue result[] = {zx_native_closure(r, ipairs_step, NULL, 0), container,
                      zx_number(0)};
  return zx_lua_pack(r, result, 3);
}

static ZxValue lua_select(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxValue which = lua_argument(args, n, 0);
  size_t available = n ? n - 1 : 0;
  if (which.type == ZX_STRING) {
    ZxValue bytes = zx_lua_bytes(r, which);
    if (bytes.heap->length == 1 && bytes.heap->text[0] == '#') {
      return zx_number((double)available);
    }
  }
  long long index = lua_check_integer(args, n, 0, "select");
  if (index < 0) {
    index = (long long)available + index + 1;
    if (index < 1) {
      lua_argument_error(0, "select", "index out of range");
    }
  } else if (index == 0) {
    lua_argument_error(0, "select", "index out of range");
  }
  if ((size_t)index > available) {
    return zx_lua_pack(r, NULL, 0);
  }
  return zx_lua_pack(r, args + index, available - (size_t)index + 1);
}

static ZxValue lua_unpack(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxValue table = lua_argument(args, n, 0);
  if (table.type != ZX_TABLE && table.type != ZX_ARRAY) {
    lua_type_error(0, "unpack", "table", table);
  }
  long long first = lua_optional_integer(args, n, 1, 1, "unpack");
  long long last = lua_is_nil(lua_argument(args, n, 2))
                       ? (long long)(table.type == ZX_TABLE ? zx_table_length(table)
                                                            : table.heap->length)
                       : lua_check_integer(args, n, 2, "unpack");
  if (first > last) {
    return zx_lua_pack(r, NULL, 0);
  }
  if (last - first >= 8000000) {
    zx_error("too many results to unpack");
  }
  size_t count = (size_t)(last - first + 1);
  ZxValue *values = malloc(count * sizeof *values);
  if (!values) {
    zx_error("out of memory");
  }
  for (size_t i = 0; i < count; i++) {
    values[i] = zx_lua_index(r, table, zx_number((double)(first + (long long)i)));
  }
  ZxValue pack = zx_lua_pack(r, values, count);
  free(values);
  return pack;
}

/* The frame current when pcall or xpcall called a C function directly. An
   error raised there at level 1 belongs to that C function, so it carries no
   Lua position, as in Lua. */
static ZxFrame *native_call_frame;

static ZxValue lua_error(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxValue message = lua_argument(args, n, 0);
  long long level = lua_optional_integer(args, n, 1, 1, "error");
  if (level == 1 && native_call_frame && r->frame == native_call_frame) {
    level = 0;
  }
  if (message.type == ZX_STRING && level > 0) {
    char where[512];
    size_t length = zx_location(r, (unsigned)(level - 1), where, sizeof where);
    if (length) {
      ZxValue parts[] = {zx_lua_string(r, where, length), lua_text(r, " "), message};
      message = zx_lua_concat(r, parts, 3);
    }
  }
  zx_throw(r, message);
}

static ZxValue lua_assert(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  if (!n || !zx_lua_truth(args[0])) {
    if (n > 1) {
      zx_throw(r, args[1]);
    }
    zx_throw(r, lua_text(r, "assertion failed!"));
  }
  return zx_lua_pack(r, args, n);
}

static ZxValue protected_result(ZxRuntime *r, int ok, ZxValue result) {
  if (!ok) {
    ZxValue failure[] = {zx_boolean(0), result};
    return zx_lua_pack(r, failure, 2);
  }
  const ZxValue *items;
  size_t count = zx_lua_unpack(result, &items);
  if (!zx_lua_is_pack(result)) {
    items = &result;
    count = 1;
  }
  ZxValue *all = malloc((count + 1) * sizeof *all);
  if (!all) {
    zx_error("out of memory");
  }
  all[0] = zx_boolean(1);
  memcpy(all + 1, items, count * sizeof *items);
  ZxValue pack = zx_lua_pack(r, all, count + 1);
  free(all);
  return pack;
}

static ZxValue lua_pcall(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  if (!n) {
    lua_argument_error(0, "pcall", "value expected");
  }
  ZxValue result;
  ZxFrame *previous = native_call_frame;
  native_call_frame =
      args[0].type == ZX_FUNCTION && args[0].heap->builtin != -1 ? r->frame : NULL;
  int ok = zx_protected_call(r, args[0], args + 1, n - 1, &result);
  native_call_frame = previous;
  return protected_result(r, ok, result);
}

static ZxValue lua_xpcall(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  if (n < 2) {
    lua_argument_error(1, "xpcall", "value expected");
  }
  ZxValue result;
  ZxRoots roots = {r->roots, (ZxValue *)&args[1], 1};
  r->roots = &roots;
  int ok = zx_protected_call_handler(r, args[0], args + 2, n - 2, args[1], &result);
  r->roots = roots.parent;
  return protected_result(r, ok, result);
}

static ZxValue lua_collectgarbage(ZxRuntime *r, ZxValue self, const ZxValue *args,
                                  size_t n) {
  (void)self;
  char *option = lua_optional_bytes(r, args, n, 0, "collect", NULL, "collectgarbage");
  ZxValue result = zx_number(0);
  if (!strcmp(option, "count")) {
    result = zx_number((double)r->heap_count * 64.0 / 1024.0);
  } else if (!strcmp(option, "collect") || !strcmp(option, "step")) {
    zx_collect(r);
  } else if (strcmp(option, "stop") && strcmp(option, "restart") &&
             strcmp(option, "setpause") && strcmp(option, "setstepmul")) {
    free(option);
    lua_argument_error(0, "collectgarbage", "invalid option");
  }
  free(option);
  return result;
}

static ZxValue lua_require(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  size_t length;
  char *name = lua_check_bytes(r, args, n, 0, &length, "require");
  ZxValue package = zx_lua_index(r, zx_lua_globals(r), lua_text(r, "package"));
  ZxValue loaded = zx_lua_index(r, package, lua_text(r, "loaded"));
  ZxValue key = zx_lua_string(r, name, length);
  ZxValue module = zx_lua_index(r, loaded, key);
  if (!lua_is_nil(module)) {
    free(name);
    return module;
  }
  ZxValue loader =
      zx_lua_index(r, zx_lua_index(r, package, lua_text(r, "preload")), key);
  if (loader.type != ZX_FUNCTION) {
    zx_error("module '%s' not found: no package.preload entry and no file "
             "compiled into the program",
             name);
  }
  free(name);
  module = zx_lua_first(zx_lua_call(r, ZX_LUA_KEEP, loader, &key, 1));
  ZxValue existing = zx_lua_index(r, loaded, key);
  if (lua_is_nil(module)) {
    module = lua_is_nil(existing) ? zx_boolean(1) : existing;
  }
  zx_lua_set_index(r, loaded, key, module);
  return module;
}

typedef struct {
  int collected;
} ZxProxyData;

static const ZxClass proxy_class = {"userdata", free, NULL};

static ZxValue proxy_finalizer(ZxRuntime *r, ZxValue proxy) {
  ZxProxyData *data = zx_userdata_data(proxy, &proxy_class);
  if (!data || data->collected) {
    return zx_void();
  }
  ZxValue metatable = proxy.heap->items[0];
  if (metatable.type != ZX_TABLE) {
    return zx_void();
  }
  ZxValue method = zx_table_get_text(r, metatable, "__gc");
  if (method.type == ZX_FUNCTION) {
    data->collected = 1;
  }
  return method;
}

static ZxValue lua_newproxy(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxValue argument = lua_argument(args, n, 0);
  ZxValue metatable = zx_void();
  if (argument.type == ZX_BOOLEAN && zx_lua_truth(argument)) {
    metatable = zx_table(r, 0, 4);
  } else if (zx_userdata_data(argument, &proxy_class)) {
    metatable = argument.heap->items[0];
    if (metatable.type != ZX_TABLE) {
      lua_argument_error(0, "newproxy", "proxy with a metatable expected");
    }
  } else if (zx_lua_truth(argument)) {
    lua_argument_error(0, "newproxy", "boolean or proxy expected");
  }
  ZxProxyData *data = calloc(1, sizeof *data);
  if (!data) {
    zx_error("out of memory");
  }
  r->lua_userdata_finalizer = proxy_finalizer;
  return zx_userdata(r, &proxy_class, data, metatable);
}

/* Environments live in the closure's last capture cell; getfenv reads it
   and setfenv writes through it, so sharers see the change. Level forms
   walk the calling Lua frames; level zero and C functions mean _G. */
static ZxValue lua_getfenv(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxValue fn = lua_argument(args, n, 0);
  double level;
  if (!lua_is_nil(fn) && !zx_lua_tonumber(fn, &level)) {
    ZxValue *env = lua_env_cell(fn);
    return env ? *env : zx_lua_globals(r);
  }
  if (lua_is_nil(fn)) {
    level = 1;
  }
  if (level <= 0) {
    return zx_lua_globals(r);
  }
  ZxFrame *frame = r->frame;
  for (double i = 1; frame && i < level; i++) {
    frame = frame->parent;
  }
  if (frame && frame->closure.type == ZX_FUNCTION) {
    ZxValue *env = lua_env_cell(frame->closure);
    if (env) {
      return *env;
    }
  }
  return zx_lua_globals(r);
}

static ZxValue lua_setfenv(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxValue target = lua_argument(args, n, 0);
  ZxValue table = lua_check_table(args, n, 1, "setfenv");
  double level;
  if (zx_lua_tonumber(target, &level)) {
    if (level < 1) {
      lua_argument_error(0, "setfenv", "cannot change environment of given object");
    }
    ZxFrame *frame = r->frame;
    for (double i = 1; frame && i < level; i++) {
      frame = frame->parent;
    }
    ZxValue *env = frame && frame->closure.type == ZX_FUNCTION
                       ? lua_env_cell(frame->closure)
                       : NULL;
    if (!env) {
      lua_argument_error(0, "setfenv", "cannot change environment of given object");
    }
    *env = table;
    return target;
  }
  ZxValue *env = lua_env_cell(target);
  if (!env) {
    lua_argument_error(0, "setfenv", "cannot change environment of given object");
  }
  *env = table;
  return target;
}

/* Lua 5.1 reports dynamic memory in K bytes. */
static ZxValue lua_gcinfo(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  (void)args;
  (void)n;
  return zx_number((double)(r->heap_count * (long)sizeof(ZxHeap)) / 1024.0);
}

static const LuaFunctionEntry base_functions[] = {
    {"assert", lua_assert},
    {"collectgarbage", lua_collectgarbage},
    {"error", lua_error},
    {"gcinfo", lua_gcinfo},
    {"getfenv", lua_getfenv},
    {"getmetatable", lua_getmetatable},
    {"ipairs", lua_ipairs},
    {"newproxy", lua_newproxy},
    {"next", lua_next},
    {"pairs", lua_pairs},
    {"pcall", lua_pcall},
    {"print", lua_print},
    {"rawequal", lua_rawequal},
    {"rawget", lua_rawget},
    {"rawset", lua_rawset},
    {"require", lua_require},
    {"select", lua_select},
    {"setfenv", lua_setfenv},
    {"setmetatable", lua_setmetatable},
    {"tonumber", lua_tonumber},
    {"tostring", lua_tostring},
    {"type", lua_type},
    {"unpack", lua_unpack},
    {"xpcall", lua_xpcall},
    {NULL, NULL}};

/* A guest gets no runtime chunk loading: dofile and loadfile read files. */
void lua_open_base(ZxRuntime *r, ZxValue globals, int guest) {
  lua_set_functions(r, globals, base_functions);
  if (lua_open_load && !guest) {
    lua_open_load(r, globals);
  }
  zx_table_set(r, globals, lua_text(r, "_VERSION"), lua_text(r, "Lua 5.1"));
  ZxValue package = zx_table(r, 0, 4);
  zx_table_set(r, globals, lua_text(r, "package"), package);
  zx_table_set(r, package, lua_text(r, "loaded"), zx_table(r, 0, 16));
  zx_table_set(r, package, lua_text(r, "preload"), zx_table(r, 0, 4));
}

/* A guest runs without the host's files, environment or process: its os
   table keeps only the clock and calendar functions. */
static ZxValue open_globals(ZxRuntime *r, const ZxValue *args, size_t n, int guest) {
  ZxValue registry = zx_lua_registry(r);
  ZxValue globals = zx_lua_globals(r);
  ZxValue opened = lua_text(r, "opened");
  ZxValue provided = lua_argument(args, n, 0);
  if (provided.type == ZX_TABLE) {
    /* A chunk loaded with its own environment reuses it verbatim. */
    zx_table_set(r, registry, opened, zx_boolean(1));
    return provided;
  }
  if (zx_lua_truth(zx_table_get(registry, opened))) {
    return globals;
  }
  zx_table_set(r, registry, opened, zx_boolean(1));
  ZxRoots roots = {r->roots, &globals, 1};
  r->roots = &roots;
  lua_open_base(r, globals, guest);
  lua_open_string(r, globals);
  lua_open_table(r, globals);
  lua_open_math(r, globals);
  if (guest) {
    lua_open_os_guest(r, globals);
  } else {
    lua_open_os(r, globals);
  }
  lua_open_bit(r, globals);
  lua_open_coroutine(r, globals);
  lua_open_debug(r, globals);
  ZxValue loaded = zx_lua_index(r, zx_table_get(globals, lua_text(r, "package")),
                                lua_text(r, "loaded"));
  static const char *const libraries[] = {"string", "table",     "math", "os",
                                          "bit",    "coroutine", NULL};
  for (int i = 0; libraries[i]; i++) {
    zx_table_set(r, loaded, lua_text(r, libraries[i]),
                 zx_table_get(globals, lua_text(r, libraries[i])));
  }
  zx_table_set(r, loaded, lua_text(r, "_G"), globals);
  r->roots = roots.parent;
  return globals;
}

static ZxValue lua_open(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  return open_globals(r, args, n, 0);
}

static ZxValue lua_open_guest(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  return open_globals(r, args, n, 1);
}

static const ZxGuestBinding guest_lua[] = {{"lua.open", lua_open_guest}, {NULL, NULL}};

void zx_lua_register(ZxRuntime *r, void *platform) {
  (void)platform;
  zx_register_native(r, "lua.open", lua_open);
  zx_register_guest_grant(r, "lua", guest_lua);
}
