#ifndef ZIRAN_ZX_LUA_SCALAR_H
#define ZIRAN_ZX_LUA_SCALAR_H

#include "lua_ops.h"
#include "opcodes.h"
#include "runtime.h"

/* Small classifiers and decoders frequently see the same byte. Only cache
   leaf functions proved independent of the environment and of mutable data.
   Each entry contains a number or a boolean, never a GC reference. */
typedef struct {
  double number;
  unsigned char key, type;
} ZxScalarEntry;

typedef struct {
  ZxScalarEntry entries[16];
} ZxScalarCache;

/* Forward-only control flow lets us intersect the definitely numeric registers
   at every join in one pass. The other possible values are nil and booleans.
   In particular no arithmetic operation can invoke a Lua metamethod. */
static inline int zx_scalar_function(const ZxFunction *f) {
  if (f->native || !f->code || f->result != ZX_RESULT_LUA || f->arity || f->locals ||
      f->captures > 1 || f->length < 2 || f->length > 96 || f->registers > 64 ||
      f->code[1].op != ZX_OP_ARGUMENT || f->code[1].args[1] != 0) {
    return 0;
  }
  uint64_t incoming[96];
  unsigned char reachable[96] = {1};
  incoming[0] = 0;
  for (uint32_t i = 0; i < f->length; i++) {
    if (!reachable[i]) {
      continue;
    }
    const ZxInstruction *ins = f->code + i;
    const uint32_t *a = ins->args;
    uint64_t numbers = incoming[i];
    uint32_t next = i + 1, branch = next;
    int numeric = 0, write = 0;
    switch (ins->op) {
    case ZX_OP_LUA_DEBUG_INFO:
    case ZX_OP_LUA_DEBUG_SCOPE:
    case ZX_OP_LINE:
      break;
    case ZX_OP_ARGUMENT:
      if (a[1] != 0) {
        return 0;
      }
      /* fall through */
    case ZX_OP_NUMBER:
      write = numeric = 1;
      break;
    case ZX_OP_BOOLEAN:
      write = 1;
      break;
    case ZX_OP_MOVE:
      if (a[1] >= f->registers) {
        return 0;
      }
      numeric = (numbers >> a[1]) & 1;
      write = 1;
      break;
    case ZX_OP_LUA_ARITH:
    case ZX_OP_LUA_COMPARE:
      if (a[2] >= f->registers || a[3] >= f->registers ||
          !(numbers & (UINT64_C(1) << a[2])) || !(numbers & (UINT64_C(1) << a[3]))) {
        return 0;
      }
      numeric = ins->op == ZX_OP_LUA_ARITH;
      if (a[1] > (numeric ? ZX_LUA_MUL : ZX_LUA_GE)) {
        return 0;
      }
      write = 1;
      break;
    case ZX_OP_BRANCH:
      branch = a[1];
      break;
    case ZX_OP_JUMP:
      next = branch = a[0];
      break;
    case ZX_OP_RETURN:
      continue;
    default:
      return 0;
    }
    if (write) {
      if (a[0] >= f->registers) {
        return 0;
      }
      uint64_t bit = UINT64_C(1) << a[0];
      numbers = numeric ? numbers | bit : numbers & ~bit;
    }
    if (next >= f->length || branch <= i || branch >= f->length) {
      return 0;
    }
    incoming[next] = reachable[next] ? incoming[next] & numbers : numbers;
    reachable[next] = 1;
    if (branch != next) {
      incoming[branch] = reachable[branch] ? incoming[branch] & numbers : numbers;
      reachable[branch] = 1;
    }
  }
  return 1;
}
#endif
