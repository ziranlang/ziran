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
  case ZX_OP_LUA_STRING:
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
  case ZX_OP_LUA_METHOD:
  case ZX_OP_LUA_INDEX:
    if (a[3] != UINT32_MAX) {
      STRING(3);
    }
    break;
  case ZX_OP_LUA_ARITH:
    for (uint32_t k = 4; k < 6; k++) {
      if (a[k] != UINT32_MAX) {
        STRING(k);
      }
    }
    break;
  case ZX_OP_LUA_CALL:
  case ZX_OP_LUA_TAILCALL: {
    uint32_t name = (a[1] & ~ZX_LUA_RECEIVER) >> 2;
    if (name) {
      uint32_t index = zx_link_string_id(map, count, name - 1, relocate);
      a[1] = ((index + 1) << 2) | (a[1] & (ZX_LUA_RECEIVER | 3));
    }
    break;
  }
  case ZX_OP_LUA_DEBUG_INFO:
  case ZX_OP_LUA_DEBUG_SCOPE:
    for (uint32_t k = 2; k < op.count; k += op.op == ZX_OP_LUA_DEBUG_INFO ? 1 : 2) {
      STRING(k);
    }
    break;
  }
#undef STRING
}

#endif
