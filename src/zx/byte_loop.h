#ifndef ZIRAN_ZX_BYTE_LOOP_H
#define ZIRAN_ZX_BYTE_LOOP_H

/* Fold a string into an unsigned 32-bit accumulator. Lua code often splits
   a product into two 16-bit limbs to keep intermediate doubles exact.
   Match the arithmetic and live native identities, not any particular
   string, seed, multiplier, or source-level function name. */
typedef struct {
  enum {
    BYTE_CONST,
    BYTE_INPUT,
    BYTE_SIGNED,
    BYTE_WORD,
    BYTE_QUOTIENT,
    BYTE_HIGH,
    BYTE_LOW,
    BYTE_LOW_PRODUCT,
    BYTE_HIGH_PRODUCT,
    BYTE_SHIFTED,
    BYTE_SUM,
    BYTE_RESULT
  } kind;

  ZxValue value;
  uint32_t factor;
} ZxByteTerm;

static int byte_arithmetic(unsigned op, ZxByteTerm x, ZxByteTerm y, ZxByteTerm *out) {
  if (op == ZX_LUA_ADD && x.kind == BYTE_LOW_PRODUCT && y.kind == BYTE_SHIFTED &&
      (x.factor & 65535) == y.factor) {
    out->kind = BYTE_SUM;
    out->factor = x.factor;
    return 1;
  }
  if (y.kind != BYTE_CONST || y.value.type != ZX_NUMBER) {
    return 0;
  }
  double k = y.value.number;
  if (op == ZX_LUA_MOD && k == 4294967296.0 && x.kind == BYTE_SIGNED) {
    out->kind = BYTE_WORD;
  } else if (op == ZX_LUA_DIV && k == 65536 && x.kind == BYTE_WORD) {
    out->kind = BYTE_QUOTIENT;
  } else if (op == ZX_LUA_MOD && k == 65536 && x.kind == BYTE_WORD) {
    out->kind = BYTE_LOW;
  } else if (op == ZX_LUA_MUL && x.kind == BYTE_HIGH_PRODUCT && k == 65536) {
    out->kind = BYTE_SHIFTED;
    out->factor = x.factor;
  } else if (op == ZX_LUA_MUL && k >= 0 && k <= UINT32_MAX && k == (uint32_t)k &&
             (x.kind == BYTE_LOW || (x.kind == BYTE_HIGH && k <= 65535) ||
              (x.kind == BYTE_WORD && k <= 2097152))) {
    out->kind = x.kind == BYTE_LOW    ? BYTE_LOW_PRODUCT
                : x.kind == BYTE_HIGH ? BYTE_HIGH_PRODUCT
                                      : BYTE_SUM;
    out->factor = (uint32_t)k;
  } else if (op == ZX_LUA_MOD && k == 4294967296.0 && x.kind == BYTE_SUM) {
    out->kind = BYTE_RESULT;
    out->factor = x.factor;
  } else {
    return 0;
  }
  return 1;
}

static inline uint32_t byte_fold(uint32_t word, const uint16_t *input, uint32_t n,
                                 uint32_t factor) {
  for (uint32_t i = 0; i < n; i++) {
#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__)) &&                \
    !defined(__TINYC__)
    /* Only the low 16 bits can change. Fold the load into the XOR and
       retain the low 32 bits of the product with a single IMUL. */
    __asm__("xorw %1, %w0\n\timull %2, %0"
            : "+&r"(word)
            : "m"(input[i]), "r"(factor)
            : "cc");
#else
    word = (word ^ input[i]) * factor;
#endif
  }
  return word;
}

static int loop_byte_fold(ZxRuntime *r, ZxFrame *frame, const ZxLoop *loop) {
  uint32_t first = loop->first_temp, end = loop->end_temp;
  if (!loop->first || loop->stride != 1 || end - first > 64 ||
      loop->end <= loop->body || loop->end[-1].op != ZX_OP_MOVE) {
    return 0;
  }
  uint32_t dest = loop->end[-1].args[0], source = loop->end[-1].args[1];
  if (dest >= loop->counter || dest >= loop->limit || dest >= loop->step ||
      source <= first || source >= end) {
    return 0;
  }
  ZxValue seed = frame->registers[dest];
  if (seed.type != ZX_NUMBER || !(seed.number >= 0 && seed.number <= UINT32_MAX) ||
      seed.number != (uint32_t)seed.number) {
    return 0;
  }
  ZxByteTerm slots[64] = {0};
  const uint16_t *input = NULL;
  for (const ZxInstruction *op = loop->body; op < loop->end - 1; op++) {
    if (op->op == ZX_OP_LUA_DEBUG_SCOPE) {
      continue;
    }
    const uint32_t *a = op->args;
    if (!op->count || a[0] <= first || a[0] >= end) {
      return 0;
    }
    ZxByteTerm out = {0};
    if (op->op == ZX_OP_NUMBER) {
      uint64_t bits = (uint64_t)a[1] | ((uint64_t)a[2] << 32);
      out.value.type = ZX_NUMBER;
      memcpy(&out.value.number, &bits, sizeof bits);
    } else if (op->op == ZX_OP_STRING && a[1] < r->program.string_count) {
      out.value = r->program.strings[a[1]];
    } else if (op->op == ZX_OP_CAPTURE_GET && a[1] < frame->closure.heap->length &&
               frame->closure.heap->items[a[1]].type == ZX_CELL) {
      out.value = *zx_capture(frame, a[1]);
    } else if (op->op == ZX_OP_LUA_INDEX && a[1] > first && a[1] < end &&
               a[2] > first && a[2] < end) {
      ZxValue obj = slots[a[1] - first].value, key = slots[a[2] - first].value;
      if (obj.type != ZX_TABLE || key.type != ZX_STRING ||
          key.heap->builtin != ZX_HEAP_BYTES ||
          zx_table_metatable(obj).type == ZX_TABLE) {
        return 0;
      }
      out.value = zx_table_get(obj, key);
    } else if (op->op == ZX_OP_LUA_CALL && op->count >= 4 && a[2] > first &&
               a[2] < end) {
      const ZxNativeEntry *entry = series_native(r, slots[a[2] - first].value);
      if (!entry) {
        return 0;
      }
      if (entry->function == r->lua_byte && op->count == 5 && !input &&
          a[3] < loop->counter && a[3] < loop->step && a[3] < loop->limit &&
          a[4] == first) {
        ZxValue text = frame->registers[a[3]];
        if (text.type != ZX_STRING || text.heap->builtin != ZX_HEAP_BYTES ||
            (size_t)loop->first + loop->count - 1 > text.heap->length) {
          return 0;
        }
        input = text.heap->text + (loop->first - 1);
        out.kind = BYTE_INPUT;
      } else if (entry->function == r->lua_bxor && op->count == 5 && a[3] == dest &&
                 a[4] > first && a[4] < end && slots[a[4] - first].kind == BYTE_INPUT) {
        out.kind = BYTE_SIGNED;
      } else if (entry->function == r->lua_floor && op->count == 4 && a[3] > first &&
                 a[3] < end && slots[a[3] - first].kind == BYTE_QUOTIENT) {
        out.kind = BYTE_HIGH;
      } else {
        return 0;
      }
    } else if (op->op == ZX_OP_LUA_ARITH && a[2] > first && a[2] < end &&
               a[3] > first && a[3] < end) {
      if (!byte_arithmetic(a[1], slots[a[2] - first], slots[a[3] - first], &out)) {
        return 0;
      }
    } else {
      return 0;
    }
    slots[a[0] - first] = out;
  }
  ZxByteTerm result = slots[source - first];
  if (!input || result.kind != BYTE_RESULT) {
    return 0;
  }
  frame->registers[dest].number =
      byte_fold((uint32_t)seed.number, input, loop->count, result.factor);
  return 1;
}
#endif
