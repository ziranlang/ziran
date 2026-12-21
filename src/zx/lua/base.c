#include "library.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The host Lua provider links the runtime compiler for its file searcher
   and chunk loading functions. Guest-only builds can omit it. */
void lua_register_load(ZxRuntime *r) __attribute__((weak));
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
  size_t length = 0;
  int sequence = zx_lua_sequence_length(container, &length);
  if (container.type == ZX_OBJECT || sequence) {
    if (!sequence) {
      length = container.heap->length;
    }
    size_t index = 0;
    if (!lua_is_nil(key)) {
      if (sequence) {
        if (key.type != ZX_NUMBER || !(key.number >= 1 && key.number <= length) ||
            floor(key.number) != key.number) {
          zx_error("invalid key to 'next'");
        }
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
    if (index >= length) {
      return zx_void();
    }
    ZxValue pair[2];
    pair[0] = sequence ? zx_number((double)index + 1) : container.heap->keys[index];
    pair[1] = container.type == ZX_USERDATA
                  ? zx_get(r, container, zx_number((double)index))
                  : container.heap->items[index];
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
  size_t length;
  if (container.type != ZX_TABLE && container.type != ZX_OBJECT &&
      !zx_lua_sequence_length(container, &length)) {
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
  size_t length = 0;
  if (table.type != ZX_TABLE && !zx_lua_sequence_length(table, &length)) {
    lua_type_error(0, "unpack", "table", table);
  }
  long long first = lua_optional_integer(args, n, 1, 1, "unpack");
  long long last =
      lua_is_nil(lua_argument(args, n, 2))
          ? (long long)(table.type == ZX_TABLE ? zx_table_length(table) : length)
          : lua_check_integer(args, n, 2, "unpack");
  if (first > last) {
    return zx_lua_pack(r, NULL, 0);
  }
  unsigned long long span = (unsigned long long)last - (unsigned long long)first;
  if (span >= 8000000) {
    zx_error("too many results to unpack");
  }
  size_t count = (size_t)span + 1;
  ZxValue pack = lua_result_pack(r, count);
  /* An __index callback can collect the results of earlier lookups. */
  ZxRoots roots = {r->roots, &pack, 1};
  r->roots = &roots;
  pack.heap->length = 0;
  for (size_t i = 0; i < count; i++) {
    ZxValue value = zx_lua_index(r, table, zx_number((double)(first + (long long)i)));
    pack.heap->items[pack.heap->length++] = value;
  }
  r->roots = roots.parent;
  return pack;
}

/* The frame current when pcall or xpcall called a C function directly. An
   error raised there at level 1 belongs to that C function, so it carries no
   Lua position, as in Lua. */
static ZxFrame *native_call_frame;

ZxFrame *zx_direct_call_frame(void) {
  return native_call_frame;
}

/* A native, or a library closure compiled without Lua source positions:
   either is a C function to Lua's error levels. A resident image decodes a
   body, and its debug info, on the first call, so decode it first. */
static int direct_c_function(ZxRuntime *r, ZxValue fn) {
  if (fn.type != ZX_FUNCTION) {
    return 0;
  }
  if (fn.heap->builtin != ZX_HEAP_CLOSURE) {
    return 1;
  }
  if (fn.heap->function >= r->program.function_count) {
    return 0;
  }
  zx_lazy_function(r, fn.heap->function);
  return !r->program.functions[fn.heap->function].debug_info;
}

ZxFrame *lua_caller_frame(ZxRuntime *r) {
  if (r->frame == native_call_frame) {
    return NULL;
  }
  /* Calls travel through the runtime's bridge frames; the caller of the
     running native is the nearest Lua-source frame above them. */
  return zx_lua_level_frame(r, 0);
}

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

static ZxValue lua_pcall(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  if (!n) {
    lua_argument_error(0, "pcall", "value expected");
  }
  ZxValue result;
  ZxFrame *previous = native_call_frame;
  native_call_frame = direct_c_function(r, args[0]) ? r->frame : NULL;
  int ok = zx_protected_call(r, args[0], args + 1, n - 1, &result);
  native_call_frame = previous;
  return lua_status_result(r, ok, result);
}

static ZxValue lua_xpcall(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  if (n < 2) {
    lua_argument_error(1, "xpcall", "value expected");
  }
  ZxValue result;
  ZxRoots roots = {r->roots, (ZxValue *)&args[1], 1};
  r->roots = &roots;
  ZxFrame *previous = native_call_frame;
  native_call_frame = direct_c_function(r, args[0]) ? r->frame : NULL;
  int ok = zx_protected_call_handler(r, args[0], args + 2, n - 2, args[1], &result);
  native_call_frame = previous;
  r->roots = roots.parent;
  return lua_status_result(r, ok, result);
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
    {"assert", lua_assert},     {"collectgarbage", lua_collectgarbage},
    {"error", lua_error},       {"gcinfo", lua_gcinfo},
    {"getfenv", lua_getfenv},   {"getmetatable", lua_getmetatable},
    {"ipairs", lua_ipairs},     {"newproxy", lua_newproxy},
    {"next", lua_next},         {"pairs", lua_pairs},
    {"pcall", lua_pcall},       {"print", lua_print},
    {"rawequal", lua_rawequal}, {"rawget", lua_rawget},
    {"rawset", lua_rawset},     {"select", lua_select},
    {"setfenv", lua_setfenv},   {"setmetatable", lua_setmetatable},
    {"tonumber", lua_tonumber}, {"tostring", lua_tostring},
    {"type", lua_type},         {"unpack", lua_unpack},
    {"xpcall", lua_xpcall},     {NULL, NULL}};

/* A guest gets no runtime chunk loading: dofile and loadfile read files. */
void lua_open_base(ZxRuntime *r, ZxValue globals, int guest) {
  lua_set_functions(r, globals, base_functions);
  if (lua_open_load && !guest) {
    lua_open_load(r, globals);
  }
  zx_table_set(r, globals, lua_text(r, "_VERSION"), lua_text(r, "Lua 5.1"));
  lua_open_package(r, globals, guest);
}

static ZxValue error_text(ZxRuntime *r, ZxValue error) {
  if (error.type == ZX_OBJECT && ZX_ERROR_CONSTRUCTOR(error.heap->builtin)) {
    error = zx_text(r, error);
  }
  if (error.type == ZX_STRING || error.type == ZX_NUMBER) {
    return zx_lua_tostring(r, error);
  }
  char text[128];
  snprintf(text, sizeof text, "(error object is a %s value)", zx_type_name(error));
  return lua_text(r, text);
}

static ZxValue open_globals(ZxRuntime *r, const ZxValue *args, size_t n, int guest) {
  r->frontend = &zx_frontend_lua;
  r->error_text = error_text;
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
  lua_open_coroutine(r, globals);
  lua_open_debug(r, globals, guest);
  ZxValue loaded = zx_table_get_text(r, registry, "_LOADED");
  static const char *const libraries[] = {"string", "table",   "coroutine",
                                          "debug",  "package", NULL};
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

static ZxValue lua_open_guest(ZxRuntime *r, ZxValue self, const ZxValue *args,
                              size_t n) {
  (void)self;
  return open_globals(r, args, n, 1);
}

static const ZxGuestBinding guest_lua[] = {{"lua.open", lua_open_guest}, {NULL, NULL}};

void zx_lua_register(ZxRuntime *r, void *platform) {
  (void)platform;
  zx_register_native(r, "lua.open", lua_open);
  if (lua_register_load) {
    lua_register_load(r);
  }
  zx_register_guest_grant(r, "lua", guest_lua);
}
