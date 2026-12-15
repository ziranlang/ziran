#ifndef ZIRAN_ZX_ROW_LOOP_H
#define ZIRAN_ZX_ROW_LOOP_H

/* Trace only the path where the selected fields compare equal. All effects on
 * that path must be accounted for. Any other result returns control to the
 * interpreter before the offending row, including its original branches. */
typedef struct {
  enum {
    ROW_EMPTY,
    ROW_INPUT,
    ROW_BYTES_PACK,
    ROW_RESULT_PACK,
    ROW_FIELD,
    ROW_FALSE,
    ROW_TRUE
  } kind;

  ZxRowInput input;
  unsigned field;
} ZxRowSlot;

typedef struct {
  ZxRowFunction apply;
  unsigned argc;
  ZxRowInput args[10];
} ZxRowCall;

typedef struct {
  ZxRowSlot slots[64];
  uint64_t readonly;
  uint32_t first, end, invariant_limit, counter, start, count;
  ZxRowSlot checks[ZX_ROW_FIELDS];
  unsigned tests, calls;
  ZxRowCall call[2];
} ZxRowPlan;

static ZxRowSlot row_constant(ZxValue value) {
  ZxRowSlot slot = {.kind = ROW_INPUT};
  if (value.type == ZX_NUMBER) {
    slot.input.series = series_constant(value.number);
    if (!slot.input.series.operation) {
      slot.kind = ROW_EMPTY;
    }
  } else {
    slot.input.constant = value;
  }
  return slot;
}

static ZxRowSlot row_get(const ZxRowPlan *plan, ZxFrame *frame, uint32_t reg) {
  if (reg == plan->counter && plan->counter != UINT32_MAX) {
    return (ZxRowSlot){.kind = ROW_INPUT,
                       .input.series = {plan->start, 1, 0, ZX_SERIES_LINEAR, 0}};
  }
  if (reg >= plan->first && reg < plan->end) {
    return plan->slots[reg - plan->first];
  }
  if (reg < plan->invariant_limit) {
    return row_constant(frame->registers[reg]);
  }
  return (ZxRowSlot){0};
}

static int row_trace(ZxRuntime *r, ZxFrame *frame, const ZxInstruction *code,
                     const ZxInstruction *op, const ZxInstruction *end,
                     ZxRowPlan *plan) {
#define ROW(reg) row_get(plan, frame, (reg))
  while (op < end) {
    const uint32_t *a = op->args;
    if (op->op == ZX_OP_LUA_DEBUG_SCOPE) {
      op++;
      continue;
    }
    if (!op->count || a[0] < plan->first || a[0] >= plan->end ||
        (op->op != ZX_OP_BRANCH &&
         (plan->readonly & (UINT64_C(1) << (a[0] - plan->first))))) {
      return 0;
    }
    ZxRowSlot out = {0};
    switch (op->op) {
    case ZX_OP_NUMBER:
      out = row_constant(zx_number_bits(a[1] | (uint64_t)a[2] << 32));
      break;
    case ZX_OP_STRING:
      if (a[1] >= r->program.string_count) {
        return 0;
      }
      out = row_constant(zx_lua_bytes(r, r->program.strings[a[1]]));
      break;
    case ZX_OP_MOVE:
      out = ROW(a[1]);
      break;
    case ZX_OP_CAPTURE_GET:
      if (a[1] >= frame->closure.heap->length ||
          frame->closure.heap->items[a[1]].type != ZX_CELL) {
        return 0;
      }
      out = row_constant(*zx_capture(frame, a[1]));
      break;
    case ZX_OP_LUA_INDEX: {
      ZxValue obj = ROW(a[1]).input.constant, key = ROW(a[2]).input.constant;
      if (obj.type != ZX_TABLE || key.type != ZX_STRING ||
          zx_table_metatable(obj).type == ZX_TABLE) {
        return 0;
      }
      out = row_constant(zx_table_get(obj, zx_lua_bytes(r, key)));
      break;
    }
    case ZX_OP_LUA_ARITH:
      out.kind = ROW_INPUT;
      out.input.series = series_arithmetic(a[1], ROW(a[2]).input.series,
                                           ROW(a[3]).input.series, plan->count);
      if (!out.input.series.operation) {
        return 0;
      }
      break;
    case ZX_OP_LUA_UNARY: {
      ZxRowSlot x = ROW(a[2]);
      if (a[1] == ZX_LUA_UNM && x.input.series.operation == ZX_SERIES_LINEAR) {
        out = x;
        out.input.series.operation = ZX_SERIES_NEGATE;
      } else if (a[1] == ZX_LUA_NOT && (x.kind == ROW_FALSE || x.kind == ROW_TRUE)) {
        out.kind = x.kind == ROW_FALSE ? ROW_TRUE : ROW_FALSE;
      }
      break;
    }
    case ZX_OP_LUA_CALL: {
      if (plan->counter != UINT32_MAX || plan->calls == 2 || op->count < 3 ||
          op->count > 13 || (a[1] & (ZX_LUA_RECEIVER | ZX_LUA_EXPAND))) {
        return 0;
      }
      const ZxNativeEntry *entry = series_native(r, ROW(a[2]).input.constant);
      if (!entry || !entry->rows) {
        return 0;
      }
      ZxRowCall *call = &plan->call[plan->calls];
      call->apply = entry->rows;
      call->argc = op->count - 3;
      for (unsigned i = 0; i < call->argc; i++) {
        ZxRowSlot arg = ROW(a[i + 3]);
        if (arg.kind != ROW_INPUT ||
            (!arg.input.series.operation && !arg.input.previous &&
             arg.input.constant.type != ZX_STRING)) {
          return 0;
        }
        if (arg.input.constant.type == ZX_STRING) {
          arg.input.constant = zx_lua_bytes(r, arg.input.constant);
          if (!zx_byte_view(r, arg.input.constant)) {
            return 0;
          }
        }
        call->args[i] = arg.input;
      }
      /* The compiler can select the first return directly at the call.
         Preserve the same provenance as an explicit LUA_SELECT of slot 0. */
      if (a[1] & ZX_LUA_KEEP) {
        out.kind = plan->calls ? ROW_RESULT_PACK : ROW_BYTES_PACK;
      } else if (plan->calls) {
        out.kind = ROW_FIELD;
        out.field = 0;
      } else {
        out.kind = ROW_INPUT;
        out.input.previous = 1;
      }
      plan->calls++;
      break;
    }
    case ZX_OP_LUA_SELECT: {
      ZxRowSlot pack = ROW(a[1]);
      if (pack.kind == ROW_RESULT_PACK && a[2] < ZX_ROW_FIELDS) {
        out.kind = ROW_FIELD;
        out.field = a[2];
      } else if (pack.kind == ROW_BYTES_PACK && !a[2]) {
        out.kind = ROW_INPUT;
        out.input.previous = 1;
      }
      break;
    }
    case ZX_OP_LUA_COMPARE: {
      ZxRowSlot x = ROW(a[2]), y = ROW(a[3]);
      if (y.kind == ROW_FIELD) {
        ZxRowSlot tmp = y;
        y = x;
        x = tmp;
      }
      if (x.kind != ROW_FIELD || y.kind != ROW_INPUT ||
          (!y.input.series.operation && y.input.constant.type != ZX_STRING) ||
          plan->tests >= ZX_ROW_FIELDS || (a[1] != ZX_LUA_NE && a[1] != ZX_LUA_EQ)) {
        return 0;
      }
      y.field = x.field;
      plan->checks[plan->tests++] = y;
      out.kind = a[1] == ZX_LUA_NE ? ROW_FALSE : ROW_TRUE;
      break;
    }
    case ZX_OP_LUA_TEST:
      out = ROW(a[1]);
      if (out.kind != ROW_FALSE && out.kind != ROW_TRUE) {
        return 0;
      }
      break;
    case ZX_OP_BRANCH:
      if (a[1] <= (size_t)(op - code) || a[1] > (size_t)(end - code)) {
        return 0;
      }
      if (ROW(a[0]).kind == ROW_FALSE) {
        op = code + a[1];
      } else if (ROW(a[0]).kind == ROW_TRUE) {
        op++;
      } else {
        return 0;
      }
      continue;
    default:
      return 0;
    }
    if (out.kind == ROW_EMPTY) {
      return 0;
    }
    plan->slots[a[0] - plan->first] = out;
    op++;
  }
#undef ROW
  return plan->tests != 0;
}

static int row_apply(const ZxRowPlan *plan, uint32_t offset, unsigned count) {
  ZxRows rows;
  rows.offset = offset;
  rows.count = count;
  rows.width = rows.size = 0;
  for (unsigned i = 0; i < plan->calls; i++) {
    const ZxRowCall *call = &plan->call[i];
    rows.argc = call->argc;
    memcpy(rows.args, call->args, rows.argc * sizeof *rows.args);
    if (!call->apply(&rows) || (!i && !rows.size) || (i && !rows.width)) {
      return 0;
    }
  }
  for (unsigned j = 0; j < plan->tests; j++) {
    const ZxRowSlot *check = &plan->checks[j];
    if (!check->input.series.operation || check->field >= rows.width) {
      return 0;
    }
    for (unsigned i = 0; i < count; i++) {
      if (rows.numbers[i][check->field] !=
          zx_series_at(check->input.series, offset + i)) {
        return 0;
      }
    }
  }
  return 1;
}

static int loop_rows(ZxRuntime *r, ZxFrame *frame, const ZxInstruction *code,
                     ZxLoop *loop) {
  if (loop->end_temp - loop->first_temp > 64) {
    return 0;
  }
  ZxRowPlan plan = {.first = loop->first_temp,
                    .end = loop->end_temp,
                    .counter = UINT32_MAX,
                    .invariant_limit = loop->counter,
                    .count = loop->count};
  plan.slots[0] =
      (ZxRowSlot){.kind = ROW_INPUT,
                  .input.series = {loop->first, loop->stride, 0, ZX_SERIES_LINEAR, 0}};
  if (!row_trace(r, frame, code, loop->body, loop->end, &plan) || plan.calls != 2) {
    return 0;
  }
  uint32_t done = 0;
  while (done < loop->count) {
    unsigned count = loop->count - done;
    if (count > ZX_ROW_COUNT) {
      count = ZX_ROW_COUNT;
    }
    if (!row_apply(&plan, done, count)) {
      break;
    }
    done += count;
  }
  if (!done) {
    return 0;
  }
  loop->count = done;
  return 1;
}

static int row_matches(const ZxRowPlan *plan, ZxValue pack, uint32_t i) {
  for (unsigned j = 0; j < plan->tests; j++) {
    const ZxRowSlot *check = &plan->checks[j];
    ZxValue value = zx_lua_select(pack, check->field);
    if (check->input.series.operation) {
      if (value.type != ZX_NUMBER ||
          value.number != zx_series_at(check->input.series, i)) {
        return 0;
      }
    } else if (value.type != ZX_STRING || value.heap->builtin != ZX_HEAP_BYTES ||
               check->input.constant.heap->builtin != ZX_HEAP_BYTES ||
               !zx_lua_raw_equal(value, check->input.constant)) {
      return 0;
    }
  }
  return 1;
}

/* A generic-for loop assigns the first non-nil result to the control, then
 * binds the other columns. Keep the last iteration and exhaustion in the VM. */
static int iterator_rows(ZxRuntime *r, ZxFrame *frame, const ZxInstruction *code,
                         const ZxInstruction *body, const ZxInstruction *store,
                         uint32_t fn, uint32_t control, ZxRowPlan *rows) {
  uint32_t dest = rows->counter;
  const ZxNativeEntry *entry = series_native(r, frame->registers[fn]);
  ZxValue count = frame->registers[dest];
  if (!entry || !entry->iterator || count.type != ZX_NUMBER ||
      !loop_integer(count.number)) {
    return 0;
  }
  const ZxValue *packs = NULL;
  size_t available = entry->iterator(r, &packs, 0);
  if (available < 3 || !packs) {
    return 0;
  }
  uint32_t span = available > 4097 ? 4096 : (uint32_t)available - 1;
  if (count.number + span > INT32_MAX) {
    return 0;
  }
  rows->start = (uint32_t)count.number;
  rows->count = span;
  if (!row_trace(r, frame, code, body, store, rows) ||
      (rows->readonly &&
       (rows->slots[control].kind != ROW_FIELD || rows->slots[control].field))) {
    return 0;
  }
  ZxSeries next = row_get(rows, frame, store->args[1]).input.series;
  if (next.operation != ZX_SERIES_LINEAR || next.modulus ||
      next.start != rows->start + 1 || next.step != 1) {
    return 0;
  }
  uint32_t done = 0;
  while (done < span) {
    ZxValue first = zx_lua_select(packs[done], 0);
    if (first.type == ZX_VOID || first.type == ZX_NULL ||
        !row_matches(rows, packs[done], done)) {
      break;
    }
    done++;
  }
  if (!done) {
    return 0;
  }
  frame->registers[control] = zx_lua_select(packs[done - 1], 0);
  frame->registers[dest].number += done;
  entry->iterator(r, NULL, done);
  return 1;
}

static int loop_iterator(ZxRuntime *r, ZxFrame *frame, const ZxInstruction *code,
                         uint32_t top, uint32_t tail) {
  if (tail - top < 11) {
    return 0;
  }
  const ZxInstruction *h = code + top, *end = code + tail;
  if (h[1].op != ZX_OP_LUA_CALL || h[1].count != 5 || h[1].args[1] != ZX_LUA_KEEP ||
      h[2].op != ZX_OP_LUA_SELECT || h[3].op != ZX_OP_UNDEFINED ||
      h[4].op != ZX_OP_LUA_COMPARE || h[5].op != ZX_OP_BRANCH ||
      h[6].op != ZX_OP_MOVE || end[-1].op != ZX_OP_CLEAR || end[-2].op != ZX_OP_MOVE) {
    return 0;
  }
  const uint32_t *call = h[1].args, *cmp = h[4].args, *clear = end[-1].args;
  uint32_t dest = end[-2].args[0], base = call[0], fn = call[2], control = call[4];
  if (base >= frame->nregisters || base < 4 || fn != base - 4 || call[3] != base - 3 ||
      control != base - 1 || clear[0] != base + 4 || clear[0] > frame->nregisters ||
      clear[1] > frame->nregisters - clear[0] || clear[1] > 60 || dest >= fn ||
      h[2].args[0] != base + 1 || h[2].args[1] != base || h[2].args[2] ||
      h[3].args[0] != base + 2 || cmp[0] != base + 3 || cmp[1] != ZX_LUA_NE ||
      cmp[2] != base + 1 || cmp[3] != base + 2 || h[5].args[0] != base + 3 ||
      h[5].args[1] != tail + 1 || h[6].args[0] != control || h[6].args[1] != base + 1) {
    return 0;
  }
  ZxRowPlan plan = {.first = base,
                    .end = clear[0] + clear[1],
                    .counter = dest,
                    .invariant_limit = fn};
  plan.slots[0].kind = ROW_RESULT_PACK;
  plan.slots[1].kind = ROW_FIELD;
  return iterator_rows(r, frame, code, h + 7, end - 2, fn, control, &plan);
}

/* A block image may copy some iterator inputs to scratch registers, then
 * passes the pack and its first field across the non-nil branch. Only
 * registers killed on the backedge may be reused by the traced body. */
static int block_iterator(ZxRuntime *r, ZxFrame *frame, const ZxInstruction *code,
                          uint32_t top, uint32_t tail) {
  const ZxInstruction *h = code + top, *clear = code + tail - 1;
  if (tail - top < 14 || frame->nregisters > 64 || clear->op != ZX_OP_CLEAR) {
    return 0;
  }
  uint32_t n = frame->nregisters, base = clear->args[0], width = clear->args[1];
  if (!base || base >= n || width > n - base || frame->registers[0].type != ZX_VOID) {
    return 0;
  }
  unsigned copies = 0;
  while (copies < 3 && h[1 + copies].op == ZX_OP_MOVE) {
    if (h[1 + copies].args[0] != base + copies) {
      return 0;
    }
    copies++;
  }
  const ZxInstruction *op = h + 1 + copies;
  if (width < copies + 4 || op->op != ZX_OP_LUA_CALL || op->count != 5 ||
      op[1].op != ZX_OP_LUA_SELECT || op[2].op != ZX_OP_LUA_COMPARE ||
      op[3].op != ZX_OP_UNARY || op[4].op != ZX_OP_BRANCH || op[5].op != ZX_OP_JUMP) {
    return 0;
  }
  const uint32_t *call = op->args, *select = op[1].args, *cmp = op[2].args;
  if (call[1] != ZX_LUA_KEEP || call[0] != base + copies || select[0] != call[0] + 1 ||
      select[1] != call[0] || select[2] || cmp[0] != call[0] + 2 ||
      cmp[1] != ZX_LUA_NE || cmp[2] != select[0] || cmp[3] ||
      op[3].args[0] != call[0] + 3 || op[3].args[1] || op[3].args[2] != cmp[0] ||
      op[4].args[0] != op[3].args[0] || op[4].args[1] != top + copies + 7 ||
      op[5].args[0] != tail + 1) {
    return 0;
  }
  const ZxInstruction *body = op + 6;
  uint64_t scratch = ((UINT64_C(1) << width) - 1) << base;
  const ZxInstruction *end = clear;
  while (end > body && end[-1].op == ZX_OP_MOVE && !end[-1].args[1]) {
    uint32_t reg = (--end)->args[0];
    if (!reg || reg >= n) {
      return 0;
    }
    scratch |= UINT64_C(1) << reg;
  }
  if (end <= body || end[-1].op != ZX_OP_MOVE) {
    return 0;
  }
  uint32_t dest = end[-1].args[0];
  uint32_t live[] = {call[2], call[3], call[4], dest};
  uint64_t used = scratch | 1;
  for (unsigned i = 0; i < 4; i++) {
    if (i < 3 && live[i] >= base && live[i] - base < copies) {
      live[i] = h[1 + live[i] - base].args[1];
    }
    if (live[i] >= n || (used & (UINT64_C(1) << live[i]))) {
      return 0;
    }
    used |= UINT64_C(1) << live[i];
  }
  /* The control assignment can move past the first comparison. Trace it
   * like a local and verify it holds field zero at the backedge. */
  uint32_t fn = live[0], control = live[2];
  ZxRowPlan plan = {
      .end = n, .counter = dest, .readonly = ~(scratch | (UINT64_C(1) << control))};
  for (uint32_t i = 0; i < n; i++) {
    if (!(used & (UINT64_C(1) << i))) {
      plan.slots[i] = row_constant(frame->registers[i]);
    }
  }
  plan.slots[call[0]].kind = ROW_RESULT_PACK;
  plan.slots[select[0]].kind = ROW_FIELD;
  return iterator_rows(r, frame, code, body, end - 1, fn, control, &plan);
}
#endif
