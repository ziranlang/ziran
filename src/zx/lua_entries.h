#ifndef ZIRAN_ZX_LUA_ENTRIES_H
#define ZIRAN_ZX_LUA_ENTRIES_H

#include "heap.h"
#include "runtime.h"

/* Lua lowers every language operation to a call into one of the image's
 * ziran/lua library module entries. These helpers only recognize an entry by
 * its export name at a (module, slot) global of the one module that exports
 * the complete library entry set — the same identity the compiler's own
 * resolve_library matches. Every traced loop re-verifies the live binding by
 * its pinned function index at batch entry, so a rebound slot leaves the
 * batch on its next guard check and replays in the interpreter. */

enum {
  ZX_LUA_ENTRY_NONE,
  ZX_LUA_ENTRY_ARITH,     /* arith(op, a, b, name_a, name_b) */
  ZX_LUA_ENTRY_COMPARE,   /* compare(op, a, b) positions: dest, callee, op, left, right */
  ZX_LUA_ENTRY_TEST,      /* test(value) positions: dest, callee, value */
  ZX_LUA_ENTRY_UNARY,     /* unary(op, value) positions: dest, callee, op, value */
  ZX_LUA_ENTRY_INDEX,     /* index(object, key, name) positions: dest, callee, object, key, name */
  ZX_LUA_ENTRY_SET_INDEX, /* set_index(object, key, value, name) positions: dest, callee, object, key, value, name */
};

/* Export names are interned text; byte strings keep one byte per unit, text
 * keeps UTF-16 units. ASCII names read identically in both. */
static inline int zx_lua_name_is(ZxValue v, const char *name) {
  if (v.type != ZX_STRING) {
    return 0;
  }
  size_t n = strlen(name);
  if (v.heap->length != n) {
    return 0;
  }
  for (size_t i = 0; i < n; i++) {
    if (v.heap->text[i] != (unsigned char)name[i]) {
      return 0;
    }
  }
  return 1;
}

/* The library identity, matching the compiler's resolve_library: one module
   exporting the complete entry-name set, in the compiler's own order
   (src/compiler/lua/lua.h LUA_LIBRARY_ENTRIES). An unrelated module that
   exports a generic name like "test" or "index" never qualifies. */
static const char *const zx_lua_library_names[] = {
    "index",       "set_index", "arith", "unary",     "compare", "test",
    "literal",     "select",    "call",  "call_keep", "tail",    "method",
    "method_keep", "method_tail", "table", "values", "concat", "for_number"};

#define ZX_LUA_LIBRARY_NAME_COUNT \
  (sizeof zx_lua_library_names / sizeof *zx_lua_library_names)

static inline int zx_lua_module_is_library(const ZxProgram *program,
                                           uint32_t module) {
  const ZxModule *m = program->modules + module;
  unsigned char found[ZX_LUA_LIBRARY_NAME_COUNT];
  memset(found, 0, sizeof found);
  for (uint32_t j = 0; j < m->export_count; j++) {
    ZxValue name = program->strings[m->exports[j].name];
    for (size_t k = 0; k < ZX_LUA_LIBRARY_NAME_COUNT; k++) {
      if (!found[k] && zx_lua_name_is(name, zx_lua_library_names[k])) {
        found[k] = 1;
        break;
      }
    }
  }
  for (size_t k = 0; k < ZX_LUA_LIBRARY_NAME_COUNT; k++) {
    if (!found[k]) {
      return 0;
    }
  }
  return 1;
}

static inline int zx_lua_entry_at(const ZxProgram *program, uint32_t module,
                                  uint32_t slot) {
  static const struct {
    const char *name;
    int kind;
  } ops[] = {
      {"arith", ZX_LUA_ENTRY_ARITH}, {"compare", ZX_LUA_ENTRY_COMPARE},
      {"test", ZX_LUA_ENTRY_TEST},   {"unary", ZX_LUA_ENTRY_UNARY},
      {"index", ZX_LUA_ENTRY_INDEX}, {"set_index", ZX_LUA_ENTRY_SET_INDEX}};
  if (module >= program->module_count ||
      slot >= program->modules[module].slots ||
      !zx_lua_module_is_library(program, module)) {
    return ZX_LUA_ENTRY_NONE;
  }
  const ZxModule *m = program->modules + module;
  for (uint32_t i = 0; i < m->export_count; i++) {
    if (m->exports[i].slot != slot) {
      continue;
    }
    ZxValue name = program->strings[m->exports[i].name];
    for (unsigned e = 0; e < sizeof ops / sizeof *ops; e++) {
      if (zx_lua_name_is(name, ops[e].name)) {
        return ops[e].kind;
      }
    }
    return ZX_LUA_ENTRY_NONE;
  }
  return ZX_LUA_ENTRY_NONE;
}

/* A direct call names its callee by function index, baked in at compile
   time. The entry stays recognizable through the library module's export
   globals: the slot currently holding this exact function identifies the
   entry. A rebound slot merely stops identifying — the interpreter's direct
   call ignores the global either way, so a missed batch can never change
   what the call computes. Only the callee's own module is searched: an
   entry function belongs to the library module, so a non-library module
   answers in constant time and the scan never scales with image size. */
static inline int zx_lua_entry_fn(const ZxProgram *program, uint32_t fn,
                                  uint32_t *module, uint32_t *slot) {
  static const struct {
    const char *name;
    int kind;
  } ops[] = {
      {"arith", ZX_LUA_ENTRY_ARITH}, {"compare", ZX_LUA_ENTRY_COMPARE},
      {"test", ZX_LUA_ENTRY_TEST},   {"unary", ZX_LUA_ENTRY_UNARY},
      {"index", ZX_LUA_ENTRY_INDEX}, {"set_index", ZX_LUA_ENTRY_SET_INDEX}};
  if (fn >= program->function_count) {
    return ZX_LUA_ENTRY_NONE;
  }
  uint32_t m = program->functions[fn].module;
  if (m >= program->module_count || !zx_lua_module_is_library(program, m)) {
    return ZX_LUA_ENTRY_NONE;
  }
  const ZxModule *mod = program->modules + m;
  for (uint32_t i = 0; i < mod->export_count; i++) {
    ZxValue name = program->strings[mod->exports[i].name];
    for (unsigned e = 0; e < sizeof ops / sizeof *ops; e++) {
      if (!zx_lua_name_is(name, ops[e].name)) {
        continue;
      }
      uint32_t s = mod->exports[i].slot;
      const ZxValue *g = &mod->globals[s];
      if (g->type == ZX_FUNCTION &&
          (g->heap->builtin == ZX_HEAP_CLOSURE ||
           g->heap->builtin == ZX_HEAP_NATIVE) &&
          g->heap->function == fn) {
        *module = m;
        *slot = s;
        return ops[e].kind;
      }
    }
  }
  return ZX_LUA_ENTRY_NONE;
}

/* The plan pinned `pin` for the (module, slot) entry: the value's heap
   function index as seen at plan time — a ZX01 closure function index when
   the image carries the library as bytecode (heap->builtin is
   ZX_HEAP_CLOSURE), or a native index when a build target-compiles the
   entries (ZX_HEAP_NATIVE). A rebound slot resolves to a different index and
   declines. */
static inline int zx_lua_entry_live(ZxRuntime *r, uint32_t module, uint32_t slot,
                                    uint32_t pin) {
  ZxValue *g = zx_global(r, module, slot);
  return g && g->type == ZX_FUNCTION &&
         (g->heap->builtin == ZX_HEAP_CLOSURE || g->heap->builtin == ZX_HEAP_NATIVE) &&
         g->heap->function == pin;
}

#endif
