#include "library.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The parts of Lua's debug library that read call frames: traceback and
   getinfo. Frames of C functions are not ZX frames and are not listed. */

static ZxFrame *lua_frame(ZxRuntime *r, long long level) {
  ZxFrame *frame = r->frame;
  for (long long i = 1; frame && i < level; i++) {
    frame = frame->parent;
  }
  return frame;
}

static char *frame_text(ZxRuntime *r, ZxFrame *frame, int module) {
  ZxFunction *f = &r->program.functions[frame->closure.heap->function];
  return zx_to_utf8(
      r, r->program.strings[module ? r->program.modules[f->module].id : f->name]);
}

static int is_lua_frame(ZxFrame *frame) {
  return frame->closure.type == ZX_FUNCTION && frame->closure.heap->builtin == -1;
}

static ZxValue lua_traceback(ZxRuntime *r, ZxValue self, const ZxValue *args,
                             size_t n) {
  (void)self;
  ZxValue message = lua_argument(args, n, 0);
  if (!lua_is_nil(message) && message.type != ZX_STRING && message.type != ZX_NUMBER) {
    return message;
  }
  long long level = lua_optional_integer(args, n, 1, 1, "traceback");
  size_t capacity = 1024, length = 0;
  char *out = malloc(capacity);
  if (!out) {
    zx_error("out of memory");
  }
  if (!lua_is_nil(message)) {
    char *text = zx_to_utf8(r, zx_lua_tostring(r, message));
    length = (size_t)snprintf(out, capacity, "%s\n", text);
    free(text);
  }
  length += (size_t)snprintf(out + length, capacity - length, "stack traceback:");
  for (ZxFrame *frame = lua_frame(r, level); frame; frame = frame->parent) {
    if (!is_lua_frame(frame) || !frame->line) {
      continue;
    }
    char *module = frame_text(r, frame, 1), *name = frame_text(r, frame, 0);
    size_t needed = strlen(module) + strlen(name) + 48;
    if (length + needed >= capacity) {
      capacity = (length + needed) * 2;
      out = realloc(out, capacity);
      if (!out) {
        zx_error("out of memory");
      }
    }
    length += (size_t)snprintf(out + length, capacity - length, "\n\t%s:%u: in %s",
                               module, frame->line, name);
    free(module);
    free(name);
  }
  ZxValue result = zx_lua_string(r, out, length);
  free(out);
  return result;
}

static ZxValue lua_getinfo(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  ZxValue target = lua_argument(args, n, 0);
  ZxValue info = zx_table(r, 0, 8);
  ZxRoots roots = {r->roots, &info, 1};
  r->roots = &roots;
  ZxValue fn = target;
  ZxFrame *frame = NULL;
  if (target.type != ZX_FUNCTION) {
    frame = lua_frame(r, lua_check_integer(args, n, 0, "getinfo"));
    if (!frame) {
      r->roots = roots.parent;
      return zx_void();
    }
    fn = frame->closure;
  }
  zx_table_set(r, info, lua_text(r, "func"), fn);
  if (fn.type == ZX_FUNCTION && fn.heap->builtin == -1) {
    ZxFunction *f = &r->program.functions[fn.heap->function];
    char *module = zx_to_utf8(r, r->program.strings[r->program.modules[f->module].id]);
    char *name = zx_to_utf8(r, r->program.strings[f->name]);
    char source[512];
    snprintf(source, sizeof source, "@%s", module);
    zx_table_set(r, info, lua_text(r, "source"), lua_text(r, source));
    zx_table_set(r, info, lua_text(r, "short_src"), lua_text(r, module));
    zx_table_set(r, info, lua_text(r, "what"),
                 lua_text(r, strcmp(name, "main chunk") ? "Lua" : "main"));
    zx_table_set(r, info, lua_text(r, "name"), lua_text(r, name));
    free(module);
    free(name);
  } else {
    zx_table_set(r, info, lua_text(r, "source"), lua_text(r, "=[C]"));
    zx_table_set(r, info, lua_text(r, "short_src"), lua_text(r, "[C]"));
    zx_table_set(r, info, lua_text(r, "what"), lua_text(r, "C"));
  }
  zx_table_set(r, info, lua_text(r, "currentline"),
               zx_number(frame && frame->line ? (double)frame->line : -1.0));
  r->roots = roots.parent;
  return info;
}

static const LuaFunctionEntry debug_functions[] = {
    {"traceback", lua_traceback}, {"getinfo", lua_getinfo}, {NULL, NULL}};

void lua_open_debug(ZxRuntime *r, ZxValue globals) {
  lua_library(r, globals, "debug", debug_functions);
}
