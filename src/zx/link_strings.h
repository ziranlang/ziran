#ifndef ZIRAN_ZX_LINK_STRINGS_H
#define ZIRAN_ZX_LINK_STRINGS_H
#include "runtime.h"
#include "opcodes.h"
#include "lua_ops.h"

/* The binary importer and the final pool compactor must agree on every string
 * operand, including Lua's packed optional call-site names. */
static uint32_t zx_link_string_id(uint32_t *map, uint32_t count, uint32_t id,
                                  int relocate) {
  if (id >= count) {
    zx_error("invalid linked string index");
  }
  if (!relocate) {
    map[id] = 1;
    return id;
  }
  return map[id];
}

static inline void zx_link_strings(ZxInstruction op, uint32_t *map, uint32_t count,
                                   int relocate) {
  uint32_t *a = op.args;
#define STRING(i) a[i] = zx_link_string_id(map, count, a[i], relocate)
  switch (op.op) {
  case ZX_OP_STRING:
  case ZX_OP_SERVICE:
  case ZX_OP_VALUE_SERVICE:
  case ZX_OP_NATIVE:
    STRING(1);
    break;
  case ZX_OP_OBJECT:
    for (uint32_t k = 1; k < op.count; k += 2) {
      STRING(k);
    }
    break;
  case ZX_OP_METHOD:
  case ZX_OP_METHOD_SPREAD:
    STRING(2);
    break;
  }
#undef STRING
}

/* Debug records carry string ids beside the code: the function record holds
   [first line, last line, capture names...] and the scope record pairs each
   local name with its cell. Lines are raw numbers, so the names start at
   word two; scope names sit on the even words after the two-word header. */
static void zx_link_debug_strings(ZxFunction *fn, uint32_t *map, uint32_t count,
                                  int relocate) {
  if (fn->debug_info) {
    for (uint32_t k = 2; k < fn->debug_info_count; k++) {
      fn->debug_info[k] = zx_link_string_id(map, count, fn->debug_info[k], relocate);
    }
  }
  if (fn->debug_scope) {
    for (uint32_t k = 2; k + 1 < fn->debug_scope_len; k += 2) {
      fn->debug_scope[k] = zx_link_string_id(map, count, fn->debug_scope[k], relocate);
    }
  }
}

#endif
