/* Only the build-time frontend discovers files, packages and native Lua
 * globals. The parser and ZX emitter are also used by the Lua chunk loader. */
#include "lua.h"
#include "../packages.h"
#include "../../platform/files.h"
#include "../../zx/json.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *existing_file(Frontend *f, const char *candidate) {
  char *resolved = host_realpath(candidate);
  HostFileInfo status;
  if (!resolved || host_stat(resolved, 1, &status) || status.kind != HOST_FILE) {
    free(resolved);
    return NULL;
  }
  char *path = source_text(&f->arena, resolved, strlen(resolved));
  free(resolved);
  return path;
}

static int has_extension(const char *text) {
  const char *slash = strrchr(text, '/');
  const char *dot = strrchr(text, '.');
  return dot && (!slash || dot > slash) && strlen(dot) <= 5 && dot[1] != '.' &&
         (!strcmp(dot, ".lua") || !strcmp(dot, ".ts") || !strcmp(dot, ".tsx") ||
          !strcmp(dot, ".zx") || !strcmp(dot, ".c") || !strcmp(dot, ".css"));
}

static char *search(Frontend *f, const char *base) {
  static const char *const suffixes[] = {
      ".lua", "/init.lua", ".ts", ".tsx", "/index.ts", ".zx", ".c", "/index.c", NULL};
  size_t length = strlen(base);
  char *candidate = source_alloc(&f->arena, length + 16);
  if (has_extension(base)) {
    return existing_file(f, base);
  }
  for (int i = 0; suffixes[i]; i++) {
    memcpy(candidate, base, length);
    strcpy(candidate + length, suffixes[i]);
    char *found = existing_file(f, candidate);
    if (found) {
      return found;
    }
  }
  return NULL;
}

static SourceModule *resolve_module(Frontend *f, SourceModule *source,
                                    const char *text) {
  char *found = NULL;
  if (!strncmp(text, "ziran/", 6) || !strncmp(text, "waozi/", 6) ||
      !strncmp(text, "waozi-apps/", 11) || !strncmp(text, "kryon/", 6)) {
    found = package_resolve(f, text, PACKAGE_SOURCE);
  } else if (text[0] == '.' && (text[1] == '/' || (text[1] == '.' && text[2] == '/'))) {
    const char *slash = strrchr(source->path, '/');
    size_t dir = slash ? (size_t)(slash - source->path) + 1 : 0;
    char *base = source_alloc(&f->arena, dir + strlen(text) + 1);
    memcpy(base, source->path, dir);
    strcpy(base + dir, text);
    found = search(f, base);
  } else {
    char *relative = source_text(&f->arena, text, strlen(text));
    if (!has_extension(relative)) {
      for (char *c = relative; *c; c++) {
        if (*c == '.') {
          *c = '/';
        }
      }
    }
    const char *roots[] = {f->entry_dir, NULL, NULL};
    char *modules = NULL;
    const char *sdk_root = getenv("ZIRAN_ROOT");
    if (sdk_root && *sdk_root && !package_find_root(&f->arena, f->entry_dir)) {
      modules = source_alloc(&f->arena, strlen(sdk_root) + strlen(relative) * 2 + 16);
      sprintf(modules, "%s/modules/%s", sdk_root, relative);
      roots[1] = modules;
    }
    for (int i = 0; !found && i < 2 && roots[i]; i++) {
      char *base = source_alloc(&f->arena, strlen(roots[i]) + strlen(relative) * 2 + 4);
      if (i == 0) {
        sprintf(base, "%s/%s", roots[i], relative);
        found = search(f, base);
      } else {
        /* modules/crypto/sha256.ts for "crypto.sha256", or the module's own
           entry such as modules/love/love.ts for "love". */
        found = search(f, roots[i]);
        if (!found) {
          const char *leaf = strrchr(relative, '/');
          sprintf(base, "%s/%s", roots[i], leaf ? leaf + 1 : relative);
          found = search(f, base);
        }
      }
    }
  }
  if (!found) {
    return NULL;
  }
  return frontend_load_path(f, found, 1);
}

static const char *native_function(Frontend *f, ZxValue entry, const char *key) {
  ZxRuntime *r = f->runtime;
  ZxValue function = zx_get(r, entry, zx_utf8(r, key));
  if (function.type != ZX_STRING) {
    return NULL;
  }
  char *name = zx_to_utf8(r, function);
  const char *result = source_text(&f->arena, name, strlen(name));
  free(name);
  return result;
}

static void resolve_global(Frontend *f, LuaGlobal *global) {
  const char *root = f->compiler_root;
  if (!root || !*root) {
    return;
  }
  size_t size = strlen(root) + strlen(global->name) + sizeof "/modules//native.json";
  char *path = source_alloc(&f->arena, size);
  snprintf(path, size, "%s/modules/%s/native.json", root, global->name);
  if (!host_readable(path)) {
    return;
  }
  size_t length;
  char *text = frontend_read_source(f, path, &length);
  ZxRuntime *r = f->runtime;
  ZxValue descriptor = zx_json_parse(r, zx_utf8_bytes(r, text, length), 0);
  if (descriptor.type != ZX_OBJECT) {
    return;
  }
  ZxValue entry = zx_get(r, descriptor, zx_utf8(r, "lua"));
  if (entry.type != ZX_OBJECT) {
    return;
  }
  ZxValue key = zx_get(r, entry, zx_utf8(r, "global"));
  if (key.type != ZX_STRING) {
    return;
  }
  char *name = zx_to_utf8(r, key);
  if (!strcmp(name, global->name)) {
    global->open = native_function(f, entry, "open");
    global->run = native_function(f, entry, "run");
  }
  free(name);
}

/* Whether any statement in the chain runs a numeric for loop, including
   inside nested functions. An anonymous function holds its body on the
   node; named and local functions wrap it in a LUA_FUNCTION node that
   travels through list. */
static int uses_numeric_for(LuaNode *list) {
  for (LuaNode *n = list; n; n = n->next) {
    if (n->kind == LUA_NUMERIC_FOR) {
      return 1;
    }
    if (n->kind == LUA_FUNCTION && n->function &&
        uses_numeric_for(n->function->body)) {
      return 1;
    }
    if (uses_numeric_for(n->a) || uses_numeric_for(n->b) ||
        uses_numeric_for(n->c) || uses_numeric_for(n->d) ||
        uses_numeric_for(n->list)) {
      return 1;
    }
  }
  return 0;
}

/* Numeric for loops coerce their bounds through the ziran/lua module
   entry. Load the module when the program uses one; there is no engine
   fallback and no guard. */
static void load_for_number(Frontend *f, LuaModule *lua, SourceModule *m) {
  if (!uses_numeric_for(lua->chunk->body)) {
    return;
  }
  const char *root = f->compiler_root && *f->compiler_root ? f->compiler_root
                                                           : getenv("ZIRAN_ROOT");
  if (!root || !*root) {
    source_error(&m->source, 0, "numeric for loops require the ziran/lua module");
  }
  char *path = source_alloc(&f->arena, strlen(root) + sizeof "/modules/lua/lua.c");
  sprintf(path, "%s/modules/lua/lua.c", root);
  lua->library = frontend_load_path(f, path, 1);
  lua->for_number = frontend_find(lua->library->scope, "for_number", 0);
  if (!lua->for_number) {
    source_error(&lua->library->source, 0,
                 "the ziran/lua module has no for_number entry");
  }
}

LuaModule *lua_parse_file(Frontend *f, SourceModule *m) {
  if (f->modules == m && !m->next) {
    const char *slash = strrchr(m->path, '/');
    size_t dir = slash ? (size_t)(slash - m->path) + 1 : 0;
    char *conf = source_alloc(&f->arena, dir + 9);
    memcpy(conf, m->path, dir);
    strcpy(conf + dir, "conf.lua");
    if (strcmp(conf, m->path) && existing_file(f, conf)) {
      frontend_load_path(f, conf, 1);
    }
  }
  LuaModule *lua = lua_parse(f, m, resolve_module);
  load_for_number(f, lua, m);
  for (size_t i = 0; i < lua->global_count; i++) {
    resolve_global(f, &lua->globals[i]);
  }
  return lua;
}
