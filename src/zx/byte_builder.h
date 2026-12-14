#ifndef ZIRAN_ZX_BYTE_BUILDER_H
#define ZIRAN_ZX_BYTE_BUILDER_H

/* Scalar replacement for a fresh Lua array of bytes returned by table.concat.
   Evaluate in private registers, so that a failed guard has no visible effects.
   Only accept raw field reads, numeric operations and known pure library calls.
   The table and one-byte slices never have to be materialized. */
static int zx_byte_builder(ZxRuntime *r, ZxFrame *frame, const ZxFunction *fn,
                           uint32_t pc, ZxValue *result) {
  const ZxInstruction *code = fn->code;
  uint32_t slots = frame->nregisters, dest = code[pc].args[0];
  if (dest >= slots || slots > 64 || fn->result != ZX_RESULT_LUA ||
      r->lua_debug_event || pc + 2 >= fn->length ||
      (code[pc + 1].op != ZX_OP_LUA_FOR_NUMBER &&
       code[pc + 2].op != ZX_OP_LUA_FOR_NUMBER)) {
    return 0;
  }

  enum { ZX_LOCAL_BYTES = -10, ZX_LOCAL_BYTE = -11 };

  ZxValue v[64];
  memcpy(v, frame->registers, slots * sizeof *v);
  v[dest] = (ZxValue){ZX_LOCAL_BYTES, 0, NULL};
  uint64_t used = 0;
  char bytes[64];
  ZxValue sample = {0};
  /* Bound speculative work, including backwards edges in untrusted images. */
  for (unsigned fuel = 0; fuel < 1024 && ++pc < fn->length; fuel++) {
    const ZxInstruction *ins = code + pc;
    const uint32_t *a = ins->args;
    if (ins->op == ZX_OP_LUA_DEBUG_SCOPE) {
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
    case ZX_OP_LUA_INDEX:
      x = GET(a[1]);
      y = GET(a[2]);
      if (x.type != ZX_TABLE || y.type != ZX_STRING ||
          y.heap->builtin != ZX_HEAP_BYTES) {
        return 0;
      }
      x = zx_table_get(x, y);
      if (x.type == ZX_VOID) {
        return 0;
      }
      v[a[0]] = x;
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
          v[a[0]] = (ZxValue){ZX_NUMBER, x.number + y.number, NULL};
        } else if (a[1] >= 9 && a[1] <= 11) {
          v[a[0]] = (ZxValue){ZX_BOOLEAN,
                              a[1] == 9    ? x.number <= y.number
                              : a[1] == 10 ? x.number > y.number
                                           : x.number >= y.number,
                              NULL};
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
      x = GET(a[1]);
      y = GET(a[2]);
      if (v[a[0]].type != ZX_LOCAL_BYTES || x.type != ZX_NUMBER ||
          y.type != ZX_LOCAL_BYTE ||
          !(x.number >= 1 && x.number <= sizeof bytes &&
            x.number == (unsigned)x.number)) {
        return 0;
      }
      bytes[(unsigned)x.number - 1] = (char)(unsigned char)y.number;
      used |= UINT64_C(1) << ((unsigned)x.number - 1);
      break;
    case ZX_OP_LUA_CALL:
    case ZX_OP_LUA_TAILCALL: {
      if (ins->count < 4 || (a[1] & ZX_LUA_RECEIVER)) {
        return 0;
      }
      const ZxNativeEntry *entry = series_native(r, GET(a[2]));
      if (!entry) {
        return 0;
      }
      x = GET(a[3]);
      if (ins->op == ZX_OP_LUA_TAILCALL) {
        /* The bit mask must be exactly 1..n, with no holes. A custom
           string conversion or a different consumer needs the real array. */
        if (entry->function != r->lua_table_concat || ins->count != 4 ||
            x.type != ZX_LOCAL_BYTES || pc + 1 >= fn->length ||
            code[pc + 1].op != ZX_OP_RETURN || code[pc + 1].args[0] != a[0] || !used ||
            (used & (used + 1)) ||
            zx_lua_metamethod(r, sample, "__tostring").type != ZX_VOID) {
          return 0;
        }
        size_t n = 0;
        while (used) {
          used >>= 1;
          n++;
        }
        *result = zx_lua_string(r, bytes, n);
        return 1;
      }
      if (entry->function == r->lua_floor && ins->count == 4 && x.type == ZX_NUMBER) {
        v[a[0]] = (ZxValue){ZX_NUMBER, floor(x.number), NULL};
      } else if (entry->function == r->lua_sub && ins->count == 6 &&
                 x.type == ZX_STRING && x.heap->builtin == ZX_HEAP_BYTES &&
                 a[4] == a[5]) {
        y = GET(a[4]);
        if (y.type != ZX_NUMBER || !(y.number >= 1 && y.number <= x.heap->length) ||
            x.heap->text[(size_t)y.number - 1] > 255) {
          return 0;
        }
        sample = x;
        v[a[0]] = (ZxValue){ZX_LOCAL_BYTE, x.heap->text[(size_t)y.number - 1], NULL};
      } else {
        return 0;
      }
      break;
    }
    default:
      return 0;
    }
#undef GET
  }
  return 0;
}
#endif
