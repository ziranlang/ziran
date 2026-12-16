#include "library.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LUA_DEFAULT_PATH                                                               \
  "./?.lua;/usr/local/share/lua/5.1/?.lua;/usr/local/share/lua/5.1/?/init.lua;"        \
  "/usr/local/lib/lua/5.1/?.lua;/usr/local/lib/lua/5.1/?/init.lua"
#define LUA_DEFAULT_CPATH                                                              \
  "./?.so;/usr/local/lib/lua/5.1/?.so;/usr/local/lib/lua/5.1/loadall.so"

static ZxValue name_argument(ZxRuntime *r, const ZxValue *args, size_t n,
                             const char *function) {
  char *bytes = lua_check_bytes(r, args, n, 0, NULL, function);
  ZxValue name = lua_text(r, bytes);
  free(bytes);
  return name;
}

static _Noreturn void package_error(ZxRuntime *r, const ZxValue *parts, size_t n) {
  ZxValue message = zx_lua_concat(r, parts, n);
  char where[512];
  if (lua_caller_frame(r) && zx_location(r, 0, where, sizeof where)) {
    ZxValue located[] = {lua_text(r, where), lua_text(r, " "), message};
    message = zx_lua_concat(r, located, 3);
  }
  zx_throw(r, message);
}

/* Replace each nonoverlapping mark within a NUL-terminated path or one of
   its templates. A replacement may itself contain the mark. */
static char *substitute(const char *text, size_t length, const char *mark,
                        const char *replacement) {
  const char *end = text + length;
  size_t mark_length = strlen(mark);
  size_t replacement_length = strlen(replacement);
  size_t matches = 0;
  const char *match;
  for (const char *at = text; (match = strstr(at, mark)) && match < end &&
                              (size_t)(end - match) >= mark_length;
       at = match + mark_length) {
    matches++;
  }
  size_t remaining = length - matches * mark_length;
  if (replacement_length && matches > (SIZE_MAX - remaining - 1) / replacement_length) {
    zx_error("package path too long");
  }
  char *result = malloc(remaining + matches * replacement_length + 1);
  if (!result) {
    zx_error("out of memory");
  }
  char *out = result;
  const char *at = text;
  while (matches--) {
    match = strstr(at, mark);
    size_t literal = (size_t)(match - at);
    memcpy(out, at, literal);
    out += literal;
    memcpy(out, replacement, replacement_length);
    out += replacement_length;
    at = match + mark_length;
  }
  memcpy(out, at, (size_t)(end - at));
  out[end - at] = '\0';
  return result;
}

static ZxValue default_path(ZxRuntime *r, const char *variable, const char *defaults,
                            const char *expansion) {
  const char *path = getenv(variable);
  if (!path) {
    return lua_text(r, defaults);
  }
  char *expanded = substitute(path, strlen(path), ";;", expansion);
  ZxValue result = lua_text(r, expanded);
  free(expanded);
  return result;
}

static ZxValue search_path(ZxRuntime *r, ZxValue package, const char *field,
                           ZxValue name, int root, ZxValue *errors) {
  ZxValue path = zx_lua_index(r, package, lua_text(r, field));
  if (path.type != ZX_STRING && path.type != ZX_NUMBER) {
    zx_error("'package.%s' must be a string", field);
  }
  if (path.type == ZX_NUMBER) {
    path = zx_lua_tostring(r, path);
  }
  char *templates = zx_to_utf8_bytes(r, path, NULL);
  char *module = zx_to_utf8_bytes(r, name, NULL);
  if (root) {
    *strchr(module, '.') = '\0';
  }
  for (char *p = module; *p; p++) {
    if (*p == '.') {
      *p = '/';
    }
  }

  ZxValue found = zx_void();
  for (const char *at = templates + strspn(templates, ";"); *at;) {
    size_t length = strcspn(at, ";");
    char *filename = substitute(at, length, "?", module);
    FILE *file = fopen(filename, "rb");
    ZxValue candidate = lua_text(r, filename);
    free(filename);
    if (file) {
      fclose(file);
      found = candidate;
      break;
    }
    ZxValue parts[] = {*errors, lua_text(r, "\n\tno file '"), candidate,
                       lua_text(r, "'")};
    *errors = zx_lua_concat(r, parts, 4);
    at += length;
    at += strspn(at, ";");
  }
  free(module);
  free(templates);
  return found;
}

static ZxValue preload_searcher(ZxRuntime *r, ZxValue self, const ZxValue *args,
                                size_t n) {
  ZxValue name = name_argument(r, args, n, "loader");
  ZxRoots roots = {r->roots, &name, 1};
  r->roots = &roots;
  ZxValue preload = zx_lua_index(r, self.heap->items[0], lua_text(r, "preload"));
  if (preload.type != ZX_TABLE) {
    zx_error("'package.preload' must be a table");
  }
  ZxValue result = zx_lua_index(r, preload, name);
  if (lua_is_nil(result)) {
    ZxValue parts[] = {lua_text(r, "\n\tno field package.preload['"), name,
                       lua_text(r, "']")};
    result = zx_lua_concat(r, parts, 3);
  }
  r->roots = roots.parent;
  return result;
}

static _Noreturn void file_error(ZxRuntime *r, ZxValue name, ZxValue path,
                                 ZxValue error) {
  ZxValue parts[] = {lua_text(r, "error loading module '"),
                     name,
                     lua_text(r, "' from file '"),
                     path,
                     lua_text(r, "':\n\t"),
                     error};
  package_error(r, parts, 6);
}

static ZxValue file_searcher(ZxRuntime *r, ZxValue self, const ZxValue *args,
                             size_t n) {
  ZxValue values[] = {name_argument(r, args, n, "loader"), zx_void(), lua_text(r, "")};
  ZxRoots roots = {r->roots, values, 3};
  r->roots = &roots;
  values[1] = search_path(r, self.heap->items[0], "path", values[0], 0, &values[2]);
  ZxValue result = values[2];
  if (!lua_is_nil(values[1])) {
    ZxValue loadfile = self.heap->items[1];
    if (loadfile.type != ZX_FUNCTION) {
      file_error(r, values[0], values[1],
                 lua_text(r, "Lua file compilation is unavailable"));
    }
    ZxValue loaded = zx_lua_call(r, ZX_LUA_KEEP, loadfile, &values[1], 1);
    result = zx_lua_first(loaded);
    if (lua_is_nil(result)) {
      file_error(r, values[0], values[1], zx_lua_select(loaded, 1));
    }
  }
  r->roots = roots.parent;
  return result;
}

/* ZX's provider registration entry takes (ZxRuntime *, void *). Stock Lua
   shared libraries need a lua_State, and no package loader implements it. */
#ifdef __EMSCRIPTEN__
static const char c_loader_error[] =
    "Lua C library loading is unavailable on this platform";
#else
static const char c_loader_error[] =
    "ZX does not implement the Lua 5.1 C module ABI (lua_State)";
#endif

static ZxValue lua_loadlib(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  free(lua_check_bytes(r, args, n, 0, NULL, "loadlib"));
  free(lua_check_bytes(r, args, n, 1, NULL, "loadlib"));
  ZxValue results[] = {zx_void(), lua_text(r, c_loader_error), lua_text(r, "absent")};
  return zx_lua_pack(r, results, 3);
}

static ZxValue search_c(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n,
                        int root) {
  ZxValue values[] = {name_argument(r, args, n, "loader"), lua_text(r, "")};
  ZxRoots roots = {r->roots, values, 2};
  r->roots = &roots;
  const uint16_t *text = values[0].heap->text;
  size_t length = values[0].heap->length;
  size_t dot = 0;
  while (dot < length && text[dot] != '.') {
    dot++;
  }
  if (!root || dot < length) {
    ZxValue path =
        search_path(r, self.heap->items[0], "cpath", values[0], root, &values[1]);
    if (!lua_is_nil(path)) {
      file_error(r, values[0], path, lua_text(r, c_loader_error));
    }
  }
  r->roots = roots.parent;
  return root && dot == length ? zx_lua_pack(r, NULL, 0) : values[1];
}

static ZxValue c_searcher(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  return search_c(r, self, args, n, 0);
}

static ZxValue c_root_searcher(ZxRuntime *r, ZxValue self, const ZxValue *args,
                               size_t n) {
  return search_c(r, self, args, n, 1);
}

static const ZxClass loading_class = {"loading module", NULL, NULL};

static ZxValue lua_require(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  enum { NAME, LOADED, SEARCHERS, DIAGNOSTICS, LOADER, ROOT_COUNT };

  ZxValue package = self.heap->items[0];
  ZxValue loading = self.heap->items[1];
  ZxValue name = name_argument(r, args, n, "require");
  ZxValue loaded = zx_table_get_text(r, zx_lua_registry(r), "_LOADED");
  ZxValue values[ROOT_COUNT] = {
      [NAME] = name, [LOADED] = loaded, [DIAGNOSTICS] = lua_text(r, "")};
  ZxRoots roots = {r->roots, values, ROOT_COUNT};
  r->roots = &roots;
  ZxValue module = zx_lua_index(r, loaded, name);
  if (zx_lua_truth(module)) {
    if (zx_lua_raw_equal(module, loading)) {
      ZxValue parts[] = {lua_text(r, "loop or previous error loading module '"), name,
                         lua_text(r, "'")};
      package_error(r, parts, 3);
    }
  } else {
    ZxValue loaders = values[SEARCHERS] =
        zx_lua_index(r, package, lua_text(r, "loaders"));
    if (loaders.type != ZX_TABLE) {
      zx_error("'package.loaders' must be a table");
    }
    for (size_t i = 1;; i++) {
      ZxValue searcher = zx_table_get(loaders, zx_number((double)i));
      if (lua_is_nil(searcher)) {
        ZxValue parts[] = {lua_text(r, "module '"), name, lua_text(r, "' not found:"),
                           values[DIAGNOSTICS]};
        package_error(r, parts, 4);
      }
      ZxValue candidate = zx_lua_call(r, 0, searcher, &name, 1);
      if (candidate.type == ZX_FUNCTION) {
        values[LOADER] = candidate;
        break;
      }
      if (candidate.type == ZX_STRING || candidate.type == ZX_NUMBER) {
        ZxValue parts[] = {values[DIAGNOSTICS], candidate};
        values[DIAGNOSTICS] = zx_lua_concat(r, parts, 2);
      }
    }
    /* Retain the marker after a failed loader, as with a recursive load. */
    zx_lua_set_index(r, loaded, name, loading);
    values[LOADER] = zx_lua_call(r, 0, values[LOADER], &name, 1);
    if (!lua_is_nil(values[LOADER])) {
      zx_lua_set_index(r, loaded, name, values[LOADER]);
    }
    module = zx_lua_index(r, loaded, name);
    if (zx_lua_raw_equal(module, loading)) {
      module = zx_boolean(1);
      zx_lua_set_index(r, loaded, name, module);
    }
  }
  r->roots = roots.parent;
  return module;
}

static ZxValue name_slice(ZxRuntime *r, ZxValue name, size_t start, size_t length) {
  ZxValue slice = zx_string(r, name.heap->text + start, length);
  slice.heap->builtin = ZX_HEAP_BYTES;
  return slice;
}

static ZxValue lua_module(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxValue name = name_argument(r, args, n, "module");
  ZxValue loaded = zx_table_get_text(r, zx_lua_registry(r), "_LOADED");
  ZxValue values[] = {name, loaded, zx_void(), zx_void()};
  ZxRoots roots = {r->roots, values, 4};
  r->roots = &roots;
  ZxValue *module = &values[2];
  *module = zx_lua_index(r, loaded, name);
  const uint16_t *text = name.heap->text;
  size_t length = name.heap->length;
  if (module->type != ZX_TABLE) {
    *module = zx_lua_globals(r);
    for (size_t start = 0;;) {
      size_t end = start;
      while (end < length && text[end] != '.') {
        end++;
      }
      ZxValue key = name_slice(r, name, start, end - start);
      ZxValue child = zx_table_get(*module, key);
      if (lua_is_nil(child)) {
        child = values[3] = zx_table(r, 0, 4);
        zx_lua_set_index(r, *module, key, child);
      } else if (child.type != ZX_TABLE) {
        ZxValue parts[] = {lua_text(r, "name conflict for module '"), name,
                           lua_text(r, "'")};
        package_error(r, parts, 3);
      }
      *module = child;
      if (end == length) {
        break;
      }
      start = end + 1;
    }
    zx_lua_set_index(r, loaded, name, *module);
  }
  if (lua_is_nil(zx_lua_index(r, *module, lua_text(r, "_NAME")))) {
    size_t prefix = length;
    while (prefix && text[prefix - 1] != '.') {
      prefix--;
    }
    zx_lua_set_index(r, *module, lua_text(r, "_M"), *module);
    zx_lua_set_index(r, *module, lua_text(r, "_NAME"), name);
    zx_lua_set_index(r, *module, lua_text(r, "_PACKAGE"),
                     name_slice(r, name, 0, prefix));
  }
  ZxFrame *frame = lua_caller_frame(r);
  ZxValue caller = frame ? frame->closure : zx_void();
  ZxValue *environment = lua_env_cell(caller);
  if (!environment || caller.heap->builtin != ZX_HEAP_CLOSURE ||
      r->program.functions[caller.heap->function].result != ZX_RESULT_PACK) {
    zx_error("'module' not called from a Lua function");
  }
  *environment = *module;
  for (size_t i = 1; i < n; i++) {
    zx_lua_call(r, 0, args[i], module, 1);
  }
  r->roots = roots.parent;
  return zx_lua_pack(r, NULL, 0);
}

static ZxValue lua_seeall(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxValue module = lua_check_table(args, n, 0, "seeall");
  ZxValue metatable = zx_table_metatable(module);
  if (lua_is_nil(metatable)) {
    metatable = zx_table(r, 0, 1);
    zx_table_set_metatable(module, metatable);
  }
  zx_lua_set_index(r, metatable, lua_text(r, "__index"), zx_lua_globals(r));
  return zx_lua_pack(r, NULL, 0);
}

void lua_open_package(ZxRuntime *r, ZxValue globals, int guest) {
  static const LuaFunctionEntry functions[] = {{"seeall", lua_seeall}, {NULL, NULL}};
  ZxValue package = lua_library(r, globals, "package", functions);
  ZxValue loaded = zx_table(r, 0, 16);
  zx_table_set(r, zx_lua_registry(r), lua_text(r, "_LOADED"), loaded);
  zx_table_set(r, package, lua_text(r, "loaded"), loaded);
  zx_table_set(r, package, lua_text(r, "preload"), zx_table(r, 0, 4));
  zx_table_set(r, package, lua_text(r, "config"), lua_text(r, "/\n;\n?\n!\n-"));

  ZxValue loaders = zx_table(r, guest ? 1 : 4, 0);
  zx_table_set(r, package, lua_text(r, "loaders"), loaders);
  zx_table_set(r, loaders, zx_number(1),
               zx_native_closure(r, preload_searcher, &package, 1));
  ZxValue path = lua_text(r, ""), cpath = path;
  if (!guest) {
    path = default_path(r, "LUA_PATH", LUA_DEFAULT_PATH, ";" LUA_DEFAULT_PATH ";");
    cpath = default_path(r, "LUA_CPATH", LUA_DEFAULT_CPATH, ";" LUA_DEFAULT_CPATH ";");
    ZxValue file_captures[] = {package, zx_table_get_text(r, globals, "loadfile")};
    zx_table_set(r, loaders, zx_number(2),
                 zx_native_closure(r, file_searcher, file_captures, 2));
    zx_table_set(r, loaders, zx_number(3),
                 zx_native_closure(r, c_searcher, &package, 1));
    zx_table_set(r, loaders, zx_number(4),
                 zx_native_closure(r, c_root_searcher, &package, 1));
    zx_table_set(r, package, lua_text(r, "loadlib"),
                 zx_native_closure(r, lua_loadlib, NULL, 0));
  }
  zx_table_set(r, package, lua_text(r, "path"), path);
  zx_table_set(r, package, lua_text(r, "cpath"), cpath);
  ZxValue require_captures[] = {package,
                                zx_userdata(r, &loading_class, NULL, zx_void())};
  zx_table_set(r, globals, lua_text(r, "require"),
               zx_native_closure(r, lua_require, require_captures, 2));
  zx_table_set(r, globals, lua_text(r, "module"),
               zx_native_closure(r, lua_module, NULL, 0));
}
