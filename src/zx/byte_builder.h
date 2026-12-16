#ifndef ZIRAN_ZX_BYTE_BUILDER_H
#define ZIRAN_ZX_BYTE_BUILDER_H
#include "byte_ops.h"

/* Scalar replacement for a fresh Lua array of bytes returned by table.concat.
   Evaluate in private registers, so that a failed guard has no visible effects.
   Only accept raw field reads, numeric operations and known pure library calls.
   The table and one-byte slices never have to be materialized. */
static int zx_byte_builder(ZxRuntime *r, ZxFrame *frame, const ZxFunction *fn,
                           uint32_t pc, ZxValue *result) {
  const ZxInstruction *code = fn->code;
  uint32_t slots = frame->nregisters, dest = code[pc].args[0];
  if (dest >= slots || slots > 64 || fn->result != ZX_RESULT_PACK ||
      r->lua_debug_event || r->depth >= 508) {
    return 0;
  }
  uint32_t start = pc + 1;
  while (start < fn->length && start - pc <= 8 &&
         (code[start].op == ZX_OP_MOVE || code[start].op == ZX_OP_LUA_DEBUG_SCOPE ||
          code[start].op == ZX_OP_LINE || code[start].op == ZX_OP_NUMBER)) {
    ++start;
  }
  if (start >= fn->length || code[start].op != ZX_OP_LUA_FOR_NUMBER) {
    return 0;
  }

  ZxValue v[64];
  memcpy(v, frame->registers, slots * sizeof *v);
  v[dest] = (ZxValue){ZX_LOCAL_BYTES, .number = 0};
  ZxByteBuffer buffer = {0};
  /* Bound speculative work, including backwards edges in untrusted images. */
  for (unsigned fuel = 0; fuel < 1024 && ++pc < fn->length; fuel++) {
    const ZxInstruction *ins = code + pc;
    const uint32_t *a = ins->args;
    if (ins->op == ZX_OP_LUA_DEBUG_SCOPE || ins->op == ZX_OP_LINE) {
      continue;
    }
    if (ins->op == ZX_OP_JUMP) {
      pc = a[0] - 1;
      continue;
    }
    if (!ins->count || a[0] >= slots) {
      return 0;
    }
    ZxValue x, y;
#define GET(reg) ((reg) < slots ? v[(reg)] : (ZxValue){0})
    switch (ins->op) {
    case ZX_OP_MOVE:
    case ZX_OP_LUA_FOR_NUMBER:
      if (a[1] >= slots ||
          (ins->op == ZX_OP_LUA_FOR_NUMBER && v[a[1]].type != ZX_NUMBER)) {
        return 0;
      }
      v[a[0]] = v[a[1]];
      break;
    case ZX_OP_CLEAR:
      if (a[1] > slots - a[0]) {
        return 0;
      }
      memset(v + a[0], 0, a[1] * sizeof *v);
      break;
    case ZX_OP_NUMBER:
      v[a[0]] = zx_number_bits(a[1] | ((uint64_t)a[2] << 32));
      break;
    case ZX_OP_STRING:
      if (a[1] >= r->program.string_count) {
        return 0;
      }
      v[a[0]] = r->program.strings[a[1]];
      break;
    case ZX_OP_CAPTURE_GET:
      if (a[1] >= frame->closure.heap->length ||
          frame->closure.heap->items[a[1]].type != ZX_CELL) {
        return 0;
      }
      v[a[0]] = frame->closure.heap->items[a[1]].heap->items[0];
      break;
    case ZX_OP_UNDEFINED:
      v[a[0]] = (ZxValue){0};
      break;
    case ZX_OP_LUA_INDEX:
      if (!zx_builder_get(&v[a[0]], GET(a[1]), GET(a[2]))) {
        return 0;
      }
      break;
    case ZX_OP_BINARY:
    case ZX_OP_LUA_ARITH:
      x = GET(a[2]);
      y = GET(a[3]);
      if (x.type != ZX_NUMBER || y.type != ZX_NUMBER) {
        return 0;
      }
      if (ins->op == ZX_OP_BINARY) {
        if (a[1] == 0) {
          v[a[0]] = (ZxValue){ZX_NUMBER, .number = x.number + y.number};
        } else if (a[1] >= 9 && a[1] <= 11) {
          v[a[0]] =
              (ZxValue){ZX_BOOLEAN, .number = a[1] == 9    ? x.number <= y.number
                                              : a[1] == 10 ? x.number > y.number
                                                           : x.number >= y.number};
        } else {
          return 0;
        }
      } else {
        if (a[1] > ZX_LUA_MOD) {
          return 0;
        }
        v[a[0]] = zx_lua_numeric(r, a[1], x, y, 0, 0);
      }
      break;
    case ZX_OP_BRANCH:
      if (v[a[0]].type != ZX_BOOLEAN) {
        return 0;
      }
      if (!v[a[0]].number) {
        pc = a[1] - 1;
      }
      break;
    case ZX_OP_LUA_SET_INDEX:
      if (!zx_builder_store(&buffer, v[a[0]], GET(a[1]), GET(a[2]))) {
        return 0;
      }
      break;
    case ZX_OP_LUA_TAILCALL:
      if (ins->count != 4 || (a[1] & ZX_LUA_RECEIVER) || pc + 1 >= fn->length ||
          code[pc + 1].op != ZX_OP_RETURN || code[pc + 1].args[0] != a[0]) {
        return 0;
      }
      *result = zx_builder_finish(r, &buffer, GET(a[2]), GET(a[3]));
      return result->type == ZX_STRING;
    case ZX_OP_LUA_CALL:
      if (ins->count < 4 || (a[1] & ZX_LUA_RECEIVER)) {
        return 0;
      }
      x = GET(a[3]);
      if (ins->count == 4 && x.type == ZX_NUMBER &&
          zx_builder_builtin(r, GET(a[2]), r->lua_floor)) {
        v[a[0]] = (ZxValue){ZX_NUMBER, .number = floor(x.number)};
      } else if (ins->count != 6 || !zx_builder_slice(r, &buffer, &v[a[0]], GET(a[2]),
                                                      x, GET(a[4]), GET(a[5]))) {
        return 0;
      }
      break;
    default:
      return 0;
    }
#undef GET
  }
  return 0;
}
#endif
