#include "zx/lua/dump.h"
#include "zx/lua/library.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Runtime chunk loading (load, loadstring, loadfile and dofile). Programs
   that call these link compile.c plus the Lua lexer, parser and lowering;
   native.json selects those sources with the "load" condition. Syntax
   errors come back as nil plus Lua's "name:line: message near 'token'"
   text instead of stopping the program. */
void zx_lua_register_compiler(ZxRuntime *, ZxNative);
ZxValue zx_lua_compile(ZxRuntime *r, const char *text, size_t length, const char *name,
                       const char **problem);

static ZxValue lua_compile_failure(ZxRuntime *r, const char *problem) {
  ZxValue values[2] = {zx_null(), lua_text(r, problem)};
  return zx_lua_pack(r, values, 2);
}

static ZxValue lua_compile_chunk(ZxRuntime *r, const char *text, size_t length,
                                 const char *name, ZxValue env) {
  const char *problem = NULL;
  ZxValue closure = lua_binary_chunk(text, length)
                        ? lua_load_binary(r, text, length, &problem)
                        : zx_lua_compile(r, text, length, name, &problem);
  if (problem) {
    return lua_compile_failure(r, problem);
  }
  ZxValue *cell = lua_env_cell(closure);
  if (cell && !lua_is_nil(env)) {
    *cell = env;
  }
  return closure;
}

static char *lua_chunk_name(ZxRuntime *r, const ZxValue *args, size_t n,
                            const char *function) {
  if (lua_is_nil(lua_argument(args, n, 1))) {
    return NULL;
  }
  return lua_check_bytes(r, args, n, 1, NULL, function);
}

static ZxValue lua_load(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxValue ld = lua_argument(args, n, 0);
  ZxValue env = lua_argument(args, n, 3);
  if (ld.type == ZX_FUNCTION) {
    char *name = lua_chunk_name(r, args, n, "load");
    size_t used = 0, capacity = 4096;
    char *text = malloc(capacity);
    if (!text) {
      zx_error("out of memory");
    }
    for (;;) {
      ZxValue piece = zx_lua_call(r, 0, ld, NULL, 0);
      if (lua_is_nil(piece)) {
        break;
      }
      if (piece.type != ZX_STRING && piece.type != ZX_NUMBER) {
        zx_error("reader function must return a string");
      }
      size_t length;
      char *bytes = zx_to_utf8_bytes(r, zx_lua_tostring(r, piece), &length);
      if (used + length > capacity) {
        size_t next = capacity;
        while (used + length > next) {
          next *= 2;
        }
        char *grown = realloc(text, next);
        if (!grown) {
          zx_error("out of memory");
        }
        text = grown;
        capacity = next;
      }
      memcpy(text + used, bytes, length);
      used += length;
      free(bytes);
    }
    ZxValue result = lua_compile_chunk(r, text, used, name, env);
    free(text);
    free(name);
    return result;
  }
  if (ld.type == ZX_STRING || ld.type == ZX_NUMBER) {
    size_t length;
    char *text = lua_check_bytes(r, args, n, 0, &length, "load");
    char *name = lua_chunk_name(r, args, n, "load");
    ZxValue result = lua_compile_chunk(r, text, length, name, env);
    free(text);
    free(name);
    return result;
  }
  lua_type_error(0, "load", "function", ld);
}

static char *lua_read_stream(FILE *file, size_t *length) {
  size_t used = 0, capacity = 8192;
  char *text = malloc(capacity);
  if (!text) {
    return NULL;
  }
  for (;;) {
    if (used == capacity) {
      char *grown = realloc(text, capacity *= 2);
      if (!grown) {
        free(text);
        return NULL;
      }
      text = grown;
    }
    size_t got = fread(text + used, 1, capacity - used, file);
    used += got;
    if (!got) {
      if (ferror(file)) {
        free(text);
        return NULL;
      }
      break;
    }
  }
  *length = used;
  return text;
}

static char *lua_read_path(const char *path, size_t *length) {
  if (!path) {
    return lua_read_stream(stdin, length);
  }
  FILE *file = fopen(path, "rb");
  if (!file) {
    return NULL;
  }
  char *text = lua_read_stream(file, length);
  fclose(file);
  return text;
}

/* Loads a file chunk, or the standard input when PATH is NULL. Returns the
   closure, or the (nil, message) pack when the file cannot be read or does
   not parse. FUNCTION names the caller for argument errors. */
static ZxValue lua_load_file(ZxRuntime *r, const ZxValue *args, size_t n,
                             const char *function) {
  char *path = NULL;
  if (!lua_is_nil(lua_argument(args, n, 0))) {
    path = lua_check_bytes(r, args, n, 0, NULL, function);
  }
  size_t length;
  char *text = lua_read_path(path, &length);
  if (!text) {
    char message[512];
    if (path) {
      snprintf(message, sizeof message, "cannot open %s: %s", path, strerror(errno));
    } else {
      snprintf(message, sizeof message, "cannot read standard input");
    }
    free(path);
    return lua_compile_failure(r, message);
  }
  char chunk[1024];
  char *display = NULL;
  if (path) {
    snprintf(chunk, sizeof chunk, "@%s", path);
    display = chunk;
  }
  ZxValue result =
      lua_compile_chunk(r, text, length, display ? display : "=stdin", zx_void());
  free(text);
  free(path);
  return result;
}

static ZxValue lua_loadfile(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  return lua_load_file(r, args, n, "loadfile");
}

static ZxValue lua_loadstring(ZxRuntime *r, ZxValue self, const ZxValue *args,
                              size_t n) {
  (void)self;
  size_t length;
  char *text = lua_check_bytes(r, args, n, 0, &length, "loadstring");
  char *name = lua_chunk_name(r, args, n, "loadstring");
  ZxValue result = lua_compile_chunk(r, text, length, name, zx_void());
  free(text);
  free(name);
  return result;
}

static ZxValue lua_dofile(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxValue pack = lua_load_file(r, args, n, "dofile");
  ZxValue closure = zx_lua_first(pack);
  if (lua_is_nil(closure)) {
    size_t length;
    char *message = zx_to_utf8_bytes(r, pack.heap->items[1], &length);
    zx_error("%s", message);
  }
  return zx_lua_call(r, ZX_LUA_KEEP, closure, NULL, 0);
}

/* Install globals only for the host environment. base.c calls
   this when load.c is linked; native.json selects load.c and the Lua
   frontend only for programs whose chunks reference these functions. */
void lua_open_load(ZxRuntime *r, ZxValue globals) {
  static const LuaFunctionEntry functions[] = {{"dofile", lua_dofile},
                                               {"load", lua_load},
                                               {"loadfile", lua_loadfile},
                                               {"loadstring", lua_loadstring},
                                               {NULL, NULL}};
  lua_set_functions(r, globals, functions);
#ifdef ZIRAN_WEB_PREVIEW
  extern ZxValue zx_lua_reload(ZxRuntime *, ZxValue, const ZxValue *, size_t);
  ZxValue chunks = zx_table(r, 0, 4);
  zx_register_native_with_captures(r, "lua.reload", zx_lua_reload, &chunks, 1);
#endif
}

/* The image loader resolves native imports before any Lua chunk runs. */
void lua_register_load(ZxRuntime *r) {
  zx_lua_register_compiler(r, lua_load);
  zx_register_native(r, "lua.loadstring", lua_loadstring);
  zx_register_native(r, "lua.dofile", lua_dofile);
  zx_register_native(r, "lua.loadfile", lua_loadfile);
}
