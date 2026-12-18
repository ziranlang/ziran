/* Live Lua entry updates in the browser host. The original host, globals,
   open libraries and event loop stay in place between edits. */
#ifdef ZIRAN_WEB_PREVIEW
#include "library.h"
#include "../opcodes.h"
#include <emscripten.h>
#include <stdlib.h>
#include <string.h>

ZxValue zx_lua_compile(ZxRuntime *, const char *, size_t, const char *, const char **);

EM_JS(void, report_callback_error, (const char *text), {
  globalThis.dispatchEvent(new ErrorEvent('error', {message : UTF8ToString(text)}));
});

/* The browser loop normally exits on a failed frame. Keep an edited handler
   recoverable and report its first exception without flooding the editor. */
static ZxValue guarded_callback(ZxRuntime *r, ZxValue self, const ZxValue *args,
                                size_t count) {
  ZxValue result;
  if (self.heap->items[1].type == ZX_BOOLEAN) {
    return zx_void();
  }
  if (zx_protected_call(r, self.heap->items[0], args, count, &result)) {
    return result;
  }
  self.heap->items[1] = zx_boolean(1);
  char *text = zx_to_utf8_bytes(r, zx_lua_tostring(r, result), NULL);
  report_callback_error(text);
  free(text);
  return zx_void();
}

static ZxValue original(ZxRuntime *r, ZxValue value) {
  if (value.type == ZX_FUNCTION && value.heap->builtin == ZX_HEAP_NATIVE &&
      r->natives[value.heap->function].function == guarded_callback) {
    return value.heap->items[0];
  }
  return value;
}

static ZxFunction *lua_body(ZxRuntime *r, ZxValue value) {
  if (value.type != ZX_FUNCTION || value.heap->builtin != ZX_HEAP_CLOSURE) {
    return NULL;
  }
  /* A resident image decodes bodies on first call; the reload comparison
     reads the old body's debug info, so decode it on demand. */
  zx_lazy_function(r, value.heap->function);
  ZxFunction *fn = &r->program.functions[value.heap->function];
  return fn->result == ZX_RESULT_PACK ? fn : NULL;
}

static void copy_fields(ZxRuntime *r, ZxValue target, ZxValue source) {
  ZxValue key = zx_void(), value;
  while (zx_table_next(source, &key, &value)) {
    zx_table_set(r, target, key, value);
  }
}

static void restore_fields(ZxRuntime *r, ZxValue target, ZxValue saved) {
  ZxValue key = zx_void(), value;
  while (zx_table_next(target, &key, &value)) {
    zx_table_set(r, target, key, zx_void());
  }
  copy_fields(r, target, saved);
}

/* Only migrate named cells written by an existing callback. All the new
   closures share the new cell, so e.g. update and draw see the same counter.
   Read-only captures such as greeting text use their edited initializers. */
static void transfer_state(ZxRuntime *r, ZxValue before, ZxValue after) {
  ZxFunction *old = lua_body(r, before), *next = lua_body(r, after);
  if (!old || !next || !old->length || !next->length ||
      old->code[0].op != ZX_OP_LUA_DEBUG_INFO ||
      next->code[0].op != ZX_OP_LUA_DEBUG_INFO) {
    return;
  }
  for (uint32_t i = 0; i < old->length; i++) {
    ZxInstruction *op = &old->code[i];
    if (op->op != ZX_OP_CAPTURE_SET || op->args[0] >= old->code[0].count - 2) {
      continue;
    }
    uint32_t slot = op->args[0];
    ZxValue previous = before.heap->items[slot].heap->items[0];
    for (uint32_t j = 2; j < next->code[0].count; j++) {
      if (old->code[0].args[slot + 2] == next->code[0].args[j]) {
        ZxValue *current = after.heap->items[j - 2].heap->items;
        if (previous.type != ZX_FUNCTION &&
            (lua_is_nil(*current) || current->type == previous.type)) {
          *current = previous;
        }
        break;
      }
    }
  }
}

/* Source line movement alone must not rerun love.load and reset the app. */
static int same_loader(ZxRuntime *r, ZxValue before, ZxValue after) {
  ZxFunction *old = lua_body(r, before), *next = lua_body(r, after);
  if (!old || !next || old->length != next->length) {
    return 0;
  }
  for (uint32_t i = 0; i < old->length; i++) {
    ZxInstruction *a = &old->code[i], *b = &next->code[i];
    if (a->op != b->op || a->count != b->count) {
      return 0;
    }
    if (a->op != ZX_OP_LINE && a->op != ZX_OP_LUA_DEBUG_INFO &&
        a->op != ZX_OP_LUA_DEBUG_SCOPE && a->count &&
        memcmp(a->args, b->args, a->count * sizeof *a->args)) {
      return 0;
    }
    /* A loader may read edited settings through a captured local even if
       the bytecode stayed the same. Mutable cells were transferred above. */
    if (a->op == ZX_OP_CAPTURE_GET) {
      uint32_t slot = a->args[1];
      if (!zx_lua_raw_equal(before.heap->items[slot].heap->items[0],
                            after.heap->items[slot].heap->items[0])) {
        return 0;
      }
    }
  }
  return 1;
}

/* load() appends prototypes because a suspended coroutine or retained closure
   can still use any earlier chunk. Only recycle preview chunks whose entire
   closure tree is unreachable. No live function or module number changes. */
static void reuse_chunk(ZxRuntime *r, ZxValue chunks, ZxValue chunk) {
  /* Recycled IDs can describe new instructions and inlined callees. */
  zx_clear_trace_sites(r);
  ZxProgram *p = &r->program;
  uint32_t module = lua_body(r, chunk)->module;
  uint32_t start = p->modules[module].init, count = p->function_count - start;
  unsigned char *live = calloc(p->module_count, 1);
  if (!live) {
    zx_error("out of memory");
  }
  for (ZxHeap *h = r->heap; h; h = h->next) {
    if (h->type == ZX_FUNCTION && h->builtin == ZX_HEAP_CLOSURE) {
      live[p->functions[h->function].module] = 1;
    }
  }
  ZxValue key = zx_void(), slots;
  uint32_t target = module;
  while (zx_table_next(chunks, &key, &slots)) {
    uint32_t index = (uint32_t)key.number;
    if (live[index]) {
      continue;
    }
    uint32_t first = p->modules[index].init;
    for (uint32_t i = 0; i < (uint32_t)slots.number; i++) {
      ZxFunction *fn = &p->functions[first + i];
      zx_dispose_function(fn);
      *fn = (ZxFunction){0};
    }
    if (slots.number >= count && target == module) {
      target = index;
    }
  }
  free(live);
  if (target == module) {
    zx_table_set(r, chunks, zx_number(module), zx_number(count));
    return;
  }
  uint32_t first = p->modules[target].init;
  free(p->modules[target].globals);
  free(p->modules[target].exports);
  p->modules[target] = p->modules[module];
  p->modules[target].init = first;
  for (uint32_t i = 0; i < count; i++) {
    ZxFunction *fn = &p->functions[first + i];
    *fn = p->functions[start + i];
    fn->module = target;
    for (uint32_t j = 0; j < fn->length; j++) {
      ZxInstruction op = fn->code[j];
      if (op.op == ZX_OP_CLOSURE) {
        op.args[1] = first + (op.args[1] - start);
      } else if (op.op == ZX_OP_GLOBAL_SET && op.args[0] == module) {
        op.args[0] = target;
      } else if (op.op == ZX_OP_GLOBAL_GET && op.args[1] == module) {
        op.args[1] = target;
      }
    }
  }
  chunk.heap->function = first;
  p->module_count--;
  p->function_count = start;
}

ZxValue zx_lua_reload(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t count) {
  zx_collect(r);
  size_t length;
  char *source = lua_check_bytes(r, args, count, 0, &length, "reload");
  char *name = lua_check_bytes(r, args, count, 1, NULL, "reload");
  const char *problem;
  ZxValue chunk = zx_lua_compile(r, source, length, name, &problem);
  free(source);
  free(name);
  if (problem) {
    zx_throw(r, lua_text(r, problem));
  }
  reuse_chunk(r, self.heap->items[0], chunk);
  uint32_t module = lua_body(r, chunk)->module;
  ZxValue globals = zx_lua_globals(r);
  ZxValue love = zx_table_get_text(r, globals, "love");
  ZxValue saved[] = {chunk, zx_table(r, 0, 64), zx_table(r, 0, 32)};
  ZxRoots roots = {r->roots, saved, 3};
  r->roots = &roots;
  copy_fields(r, saved[1], globals);
  if (love.type == ZX_TABLE) {
    copy_fields(r, saved[2], love);
    /* Remove deleted handlers too. Leave conf.lua and the host API alone. */
    ZxValue key = zx_void(), value;
    while (zx_table_next(saved[2], &key, &value)) {
      ZxFunction *fn = lua_body(r, original(r, value));
      if (fn && (fn->module == r->program.root ||
                 r->program.modules[fn->module].id == r->program.modules[module].id)) {
        zx_table_set(r, love, key, zx_void());
      }
    }
  }
  ZxValue result;
  int ok = zx_protected_call(r, chunk, NULL, 0, &result);
  if (ok && love.type == ZX_TABLE) {
    ZxValue key = zx_void(), value;
    while (zx_table_next(love, &key, &value)) {
      ZxFunction *fn = lua_body(r, value);
      if (fn && fn->module == module) {
        transfer_state(r, original(r, zx_table_get(saved[2], key)), value);
        ZxValue captures[] = {value, zx_void()};
        zx_table_set(r, love, key, zx_native_closure(r, guarded_callback, captures, 2));
      }
    }
    ZxValue before = original(r, zx_table_get_text(r, saved[2], "load"));
    ZxValue after = original(r, zx_table_get_text(r, love, "load"));
    if (lua_body(r, after) && !same_loader(r, before, after)) {
      ZxValue raw = zx_table_get_text(r, globals, "arg");
      ZxValue arguments[] = {zx_table(r, 0, 0), raw};
      if (raw.type == ZX_TABLE) {
        size_t length = zx_table_length(raw);
        for (size_t i = 1; i <= length; i++) {
          ZxValue key = zx_number((double)i);
          zx_table_set(r, arguments[0], key, zx_table_get(raw, key));
        }
      }
      ok = zx_protected_call(r, after, arguments, 2, &result);
    }
  }
  if (!ok) {
    restore_fields(r, globals, saved[1]);
    if (love.type == ZX_TABLE) {
      restore_fields(r, love, saved[2]);
    }
    r->roots = roots.parent;
    zx_throw(r, result);
  }
  r->roots = roots.parent;
  return zx_void();
}

#endif
