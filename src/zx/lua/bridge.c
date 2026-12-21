#include "library.h"
#include <stdio.h>
#include <stdlib.h>

/* Error position and traceback policy for Lua-source frames: which frames
   carry debug positions, how positions prefix bridge-thrown messages and
   which frames a traceback lists. The neutral unwinder (protect.c) names
   only the frontend entry points. Each runtime selects this table when
   it opens Lua. */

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

/* The nearest Lua-source frame at or above FRAME. */
static ZxFrame *bridge_source_at(ZxRuntime *r, ZxFrame *frame) {
  while (frame && !bridge_frame_is_source(r, frame)) {
    frame = frame->parent;
  }
  return frame;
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
static size_t bridge_locate(ZxRuntime *r, unsigned level, char *out, size_t size) {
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
static void bridge_throw_value(ZxRuntime *r, ZxValue value) {
  /* A library function that pcall or xpcall called directly is level 1 of
     its own error, like a C function in Lua, so its message has no position:
     no Lua source frame runs between pcall's caller and the throw. */
  ZxFrame *direct = zx_direct_call_frame();
  if (value.type == ZX_STRING && r && r->frame && zx_lua_frame_chain(r) &&
      !bridge_frame_is_source(r, r->frame) &&
      !(direct && bridge_source_at(r, r->frame) == bridge_source_at(r, direct))) {
    char where[512];
    if (bridge_locate(r, 0, where, sizeof where)) {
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
static void bridge_traceback(ZxRuntime *r) {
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
   handler runs where the error happened. */
static ZxValue bridge_call(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                           size_t count) {
  return zx_lua_call(r, ZX_LUA_KEEP, fn, args, count);
}

static ZxValue bridge_error_string(ZxRuntime *r, const char *bytes, size_t length) {
  return zx_lua_string(r, bytes, length);
}

static ZxValue bridge_dispatch(ZxRuntime *r, ZxValue handler, ZxValue *error) {
  return zx_lua_first(zx_lua_call(r, ZX_LUA_KEEP, handler, error, 1));
}

const ZxFrontend zx_frontend_lua = {.call = bridge_call,
                                    .error_string = bridge_error_string,
                                    .dispatch_handler = bridge_dispatch,
                                    .throw_value = bridge_throw_value,
                                    .locate = bridge_locate,
                                    .traceback = bridge_traceback};
