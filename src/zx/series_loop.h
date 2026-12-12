#ifndef ZIRAN_ZX_SERIES_LOOP_H
#define ZIRAN_ZX_SERIES_LOOP_H

#include "series.h"

/* Recognize a straight-line producer of numeric arguments. A series can also
 * have a final floating point operation, which is never reassociated. */
static ZxSeries series_constant(double x) {
  return (ZxSeries){0, 0, 0, isfinite(x) ? ZX_SERIES_CONSTANT : ZX_SERIES_INVALID, x};
}

static ZxSeries series_arithmetic(unsigned op, ZxSeries x, ZxSeries y, uint32_t count) {
  ZxSeries invalid = {0};
  int reverse = x.operation == ZX_SERIES_CONSTANT;
  ZxSeries s = reverse ? y : x, other = reverse ? x : y;
  if (other.operation == ZX_SERIES_CONSTANT && s.operation == ZX_SERIES_QUOTIENT &&
      op == ZX_LUA_MUL) {
    s.operation = ZX_SERIES_SCALED_QUOTIENT;
    s.operand = other.operand;
    return s;
  }
  if (other.operation != ZX_SERIES_CONSTANT || s.operation != ZX_SERIES_LINEAR) {
    return invalid;
  }
  double k = other.operand;
  if (!s.modulus && loop_integer(k)) {
    double end = s.start + (count - 1) * s.step;
    if (op == ZX_LUA_ADD && loop_integer(end + k)) {
      s.start += (uint32_t)k;
      return s;
    }
    if (op == ZX_LUA_MOD && !reverse && k > 0) {
      s.modulus = (uint32_t)k;
      return s;
    }
  }
  s.operand = k;
  switch (op) {
  case ZX_LUA_ADD:
    s.operation = ZX_SERIES_ADD;
    break;
  case ZX_LUA_SUB:
    s.operation = reverse ? ZX_SERIES_REVERSE : ZX_SERIES_SUBTRACT;
    break;
  case ZX_LUA_MUL:
    s.operation = ZX_SERIES_MULTIPLY;
    break;
  case ZX_LUA_DIV:
    if (reverse || !k) {
      return invalid;
    }
    s.operation = ZX_SERIES_DIVIDE;
    break;
  default:
    return invalid;
  }
  return s;
}

static const ZxNativeEntry *series_native(ZxRuntime *r, ZxValue fn) {
  if (fn.type != ZX_FUNCTION || fn.heap->builtin != ZX_HEAP_NATIVE || fn.heap->length ||
      fn.heap->function >= r->native_count) {
    return NULL;
  }
  return &r->natives[fn.heap->function];
}

typedef struct {
  ZxSeries series;
  ZxValue invariant;

  enum {
    SERIES_NONE,
    SERIES_PACK,
    SERIES_X,
    SERIES_Y,
    SERIES_SUM,
    SERIES_DIFFERENCE,
    SERIES_ABSOLUTE,
    SERIES_TEST
  } kind;
} ZxSeriesSlot;

typedef struct {
  ZxNumberBatch batch;
  const ZxNativeEntry *method;
  ZxSeries reference;
  double tolerance;
  unsigned order[8], additions;
  int guarded;
} ZxSeriesPlan;

static ZxValue series_invariant(const ZxLoop *loop, ZxFrame *frame, ZxSeriesSlot *slots,
                                uint32_t reg) {
  if (reg >= loop->first_temp && reg < loop->end_temp) {
    return slots[reg - loop->first_temp].invariant;
  }
  if (reg < loop->step && reg < loop->limit && reg < loop->counter) {
    return frame->registers[reg];
  }
  return zx_void();
}

/* Resolve actual functions on the live object. No method name, module name,
 * or source-level binding is assumed to have its original implementation. */
static int series_method(ZxRuntime *r, ZxFrame *frame, const ZxLoop *loop,
                         ZxSeriesPlan *plan, ZxSeriesSlot *slots,
                         const ZxInstruction *op, ZxSeriesSlot *out) {
  const uint32_t *a = op->args;
  if (op->count < 4 || op->count > 12) {
    return 0;
  }
  ZxValue object, fn;
  int plain = op->op == ZX_OP_LUA_CALL;
  if (plain) {
    /* A module function can take an invariant resource or key followed by
       numeric arguments. Its return must be discarded by the loop. */
    if (op != loop->end - 1 ||
        (a[1] & (ZX_LUA_KEEP | ZX_LUA_EXPAND | ZX_LUA_RECEIVER)) || plan->method) {
      return 0;
    }
    fn = series_invariant(loop, frame, slots, a[2]);
    object = series_invariant(loop, frame, slots, a[3]);
    if (object.type != ZX_USERDATA && object.type != ZX_STRING) {
      return 0;
    }
  } else {
    if (a[1] > ZX_LUA_KEEP || a[3] >= r->program.string_count) {
      return 0;
    }
    object = series_invariant(loop, frame, slots, a[2]);
    if (object.type != ZX_USERDATA || object.heap->items[0].type != ZX_OBJECT) {
      return 0;
    }
    fn = zx_lua_index(r, object, r->program.strings[a[3]]);
  }
  const ZxNativeEntry *entry = series_native(r, fn);
  if (!entry || (plain && !entry->writes)) {
    return 0;
  }
  ZxNumberBatch *batch = &plan->batch;
  int reader = plan->method != NULL;
  unsigned n = op->count - 4;
  if (reader) {
    if (!plan->method->writes || batch->reader || object.heap != batch->receiver.heap ||
        n > batch->argc) {
      return 0;
    }
    batch->reader = entry->function;
    batch->reader_argc = n;
  } else {
    if (!entry->batch) {
      return 0;
    }
    plan->method = entry;
    batch->runtime = r;
    batch->receiver = object;
    batch->argc = n;
  }
  for (unsigned j = 0; j < n; j++) {
    uint32_t reg = a[j + 4];
    ZxSeries s;
    if (reg >= loop->first_temp && reg < loop->end_temp) {
      s = slots[reg - loop->first_temp].series;
    } else if (reg < loop->step && reg < loop->counter && reg < loop->limit &&
               frame->registers[reg].type == ZX_NUMBER &&
               (loop->end[-1].op != ZX_OP_MOVE || reg != loop->end[-1].args[0])) {
      s = series_constant(frame->registers[reg].number);
    } else {
      return 0;
    }
    if (!s.operation) {
      return 0;
    }
    if (reader) {
      ZxSeries prev = batch->args[j];
      if (prev.operation != s.operation || prev.start != s.start ||
          prev.step != s.step || prev.modulus != s.modulus ||
          memcmp(&prev.operand, &s.operand, sizeof(double))) {
        return 0;
      }
    } else {
      batch->args[j] = s;
    }
  }
  if (reader || !entry->writes) {
    out->kind = a[1] ? SERIES_PACK : SERIES_X;
  }
  return 1;
}

static ZxSeriesSlot series_slot(const ZxLoop *loop, ZxFrame *frame, ZxSeriesSlot *slots,
                                uint32_t reg, uint32_t dest) {
  if (reg >= loop->first_temp && reg < loop->end_temp) {
    return slots[reg - loop->first_temp];
  }
  ZxSeriesSlot slot = {0};
  if (reg < loop->counter && reg < loop->limit && reg < loop->step) {
    if (reg == dest) {
      slot.kind = SERIES_SUM;
    } else if (frame->registers[reg].type == ZX_NUMBER) {
      slot.series = series_constant(frame->registers[reg].number);
    }
  }
  return slot;
}

/* A successful guard proves the branch skips its entire slow path. If any
 * lane fails, replay that read-only chunk in the VM, including its branch. */
static int series_plan(ZxRuntime *r, ZxFrame *frame, const ZxLoop *loop,
                       ZxSeriesPlan *plan, uint32_t dest) {
  ZxSeriesSlot slots[32] = {0};
  uint32_t first = loop->first_temp, end = loop->end_temp;
  slots[0].series = (ZxSeries){loop->first, loop->stride, 0, ZX_SERIES_LINEAR, 0};
  for (const ZxInstruction *op = loop->body; op < loop->end; op++) {
    if (op->op == ZX_OP_LUA_DEBUG_SCOPE) {
      continue;
    }
    const uint32_t *a = op->args;
    if (!op->count) {
      return 0;
    }
    if (op->op == ZX_OP_MOVE && op == loop->end - 1 && a[0] == dest) {
      return plan->method && plan->additions && a[1] >= first && a[1] < end &&
             slots[a[1] - first].kind == SERIES_SUM;
    }
    if (a[0] < first || a[0] >= end) {
      return 0;
    }
    ZxSeriesSlot out = {0};
    if (op->op == ZX_OP_NUMBER) {
      out.series = series_constant(zx_number_bits(a[1] | (uint64_t)a[2] << 32).number);
      if (!out.series.operation) {
        return 0;
      }
    } else if (op->op == ZX_OP_MOVE) {
      if (a[1] < first || a[1] >= end) {
        return 0;
      }
      out = slots[a[1] - first];
      if (out.kind == SERIES_SUM || (!out.kind && !out.series.operation)) {
        return 0;
      }
    } else if (op->op == ZX_OP_LUA_UNARY && a[1] == ZX_LUA_UNM) {
      out.series = series_slot(loop, frame, slots, a[2], dest).series;
      if (out.series.operation != ZX_SERIES_LINEAR) {
        return 0;
      }
      out.series.operation = ZX_SERIES_NEGATE;
    } else if (op->op == ZX_OP_LUA_ARITH) {
      ZxSeriesSlot x = series_slot(loop, frame, slots, a[2], dest);
      ZxSeriesSlot y = series_slot(loop, frame, slots, a[3], dest);
      if (x.kind == SERIES_SUM && a[1] == ZX_LUA_ADD &&
          (y.kind == SERIES_X || y.kind == SERIES_Y)) {
        if (plan->additions == 8 || (plan->additions && a[2] == dest)) {
          return 0;
        }
        unsigned index = y.kind == SERIES_Y;
        plan->order[plan->additions++] = index;
        if (plan->batch.width <= index) {
          plan->batch.width = index + 1;
        }
        if (a[2] != dest) {
          slots[a[2] - first].kind = SERIES_NONE;
        }
        out.kind = SERIES_SUM;
      } else if (x.kind == SERIES_X && a[1] == ZX_LUA_SUB && y.series.operation &&
                 !plan->reference.operation) {
        plan->reference = y.series;
        out.kind = SERIES_DIFFERENCE;
      } else {
        out.series = series_arithmetic(a[1], x.series, y.series, loop->count);
        if (!out.series.operation) {
          return 0;
        }
      }
    } else if (op->op == ZX_OP_LUA_METHOD ||
               (op->op == ZX_OP_LUA_CALL && op == loop->end - 1)) {
      if (!series_method(r, frame, loop, plan, slots, op, &out)) {
        return 0;
      }
    } else if (op->op == ZX_OP_LUA_SELECT && a[1] >= first && a[1] < end &&
               slots[a[1] - first].kind == SERIES_PACK && a[2] <= 1) {
      out.kind = a[2] ? SERIES_Y : SERIES_X;
    } else if (op->op == ZX_OP_STRING && a[1] < r->program.string_count) {
      out.invariant = r->program.strings[a[1]];
    } else if (op->op == ZX_OP_LOCAL_GET && a[1] < frame->nlocals) {
      out.invariant = *zx_local(frame, a[1]);
    } else if (op->op == ZX_OP_CAPTURE_GET && a[1] < frame->closure.heap->length &&
               frame->closure.heap->items[a[1]].type == ZX_CELL) {
      out.invariant = *zx_capture(frame, a[1]);
    } else if (op->op == ZX_OP_LUA_INDEX && a[1] >= first && a[1] < end &&
               a[2] >= first && a[2] < end) {
      ZxValue obj = slots[a[1] - first].invariant, key = slots[a[2] - first].invariant;
      if (obj.type != ZX_TABLE || key.type != ZX_STRING ||
          zx_table_metatable(obj).type == ZX_TABLE) {
        return 0;
      }
      out.invariant = zx_table_get(obj, zx_lua_bytes(r, key));
    } else if (op->op == ZX_OP_LUA_CALL && op->count == 4 &&
               !(a[1] & (ZX_LUA_RECEIVER | 3)) && a[2] >= first && a[2] < end &&
               a[3] >= first && a[3] < end &&
               slots[a[3] - first].series.operation == ZX_SERIES_DIVIDE) {
      const ZxNativeEntry *entry = series_native(r, slots[a[2] - first].invariant);
      ZxSeries s = slots[a[3] - first].series;
      if (!entry || entry->function != r->lua_floor || s.modulus ||
          !loop_integer(s.operand) || !s.operand) {
        return 0;
      }
      s.modulus = (uint32_t)s.operand;
      s.operation = ZX_SERIES_QUOTIENT;
      s.operand = 1;
      out.series = s;
    } else if (op->op == ZX_OP_LUA_CALL && op->count == 4 && !(a[1] & 3) &&
               a[2] >= first && a[2] < end && a[3] >= first && a[3] < end &&
               slots[a[3] - first].kind == SERIES_DIFFERENCE) {
      const ZxNativeEntry *entry = series_native(r, slots[a[2] - first].invariant);
      if (!entry || entry->function != r->lua_absolute) {
        return 0;
      }
      out.kind = SERIES_ABSOLUTE;
    } else if (op->op == ZX_OP_LUA_COMPARE && a[1] == ZX_LUA_GT && a[2] >= first &&
               a[2] < end && slots[a[2] - first].kind == SERIES_ABSOLUTE) {
      ZxSeries right = series_slot(loop, frame, slots, a[3], dest).series;
      if (right.operation != ZX_SERIES_CONSTANT) {
        return 0;
      }
      out.invariant = zx_number(right.operand);
      out.kind = SERIES_TEST;
    } else if (op->op == ZX_OP_BRANCH && slots[a[0] - first].kind == SERIES_TEST &&
               a[1] == loop->top + 8 + (size_t)(loop->end - loop->body) &&
               plan->method && !plan->method->writes && !plan->additions) {
      plan->batch.width = 1;
      plan->tolerance = slots[a[0] - first].invariant.number;
      plan->guarded = 1;
      return 1;
    } else {
      return 0;
    }
    slots[a[0] - first] = out;
  }
  return plan->method && plan->method->writes && !plan->batch.reader &&
         !plan->additions;
}

static int loop_series(ZxRuntime *r, ZxFrame *frame, ZxLoop *loop) {
  if (loop->end <= loop->body || loop->end_temp - loop->first_temp > 32) {
    return 0;
  }
  ZxSeriesPlan plan = {0};
  uint32_t dest = loop->end[-1].op == ZX_OP_MOVE ? loop->end[-1].args[0] : UINT32_MAX;
  if (dest != UINT32_MAX &&
      (dest >= loop->step || dest >= loop->limit || dest >= loop->counter ||
       frame->registers[dest].type != ZX_NUMBER)) {
    return 0;
  }
  if (!series_plan(r, frame, loop, &plan, dest)) {
    return 0;
  }

  enum { TILE = 256 };

  double results[TILE][2], reference[TILE];
  uint32_t period = zx_series_period(plan.reference);
  uint32_t tile = TILE;
  if (plan.guarded && period && period <= TILE) {
    tile -= tile % period;
    for (unsigned i = 0; i < period; i++) {
      reference[i] = zx_series_at(plan.reference, i);
    }
    for (unsigned i = period; i < tile; i++) {
      reference[i] = reference[i - period];
    }
  } else {
    period = 0;
  }
  ZxNumberBatch *batch = &plan.batch;
  batch->results = results;
  double sum = plan.additions ? frame->registers[dest].number : 0;
  uint32_t done = 0;
  while (done < loop->count) {
    batch->offset = done;
    batch->count = loop->count - done;
    if (batch->width && batch->count > tile) {
      batch->count = tile;
    }
    if (!plan.method->batch(batch)) {
      break;
    }
    if (plan.guarded) {
      if (!period) {
        for (unsigned i = 0; i < batch->count; i++) {
          reference[i] = zx_series_at(plan.reference, done + i);
        }
      }
      int failed = 0;
      for (unsigned i = 0; i < batch->count; i++) {
        failed |= fabs(results[i][0] - reference[i]) > plan.tolerance;
      }
      if (failed) {
        break;
      }
    } else if (plan.additions) {
      for (unsigned i = 0; i < batch->count; i++) {
        for (unsigned j = 0; j < plan.additions; j++) {
          sum += results[i][plan.order[j]];
        }
      }
    }
    done += batch->count;
  }
  if (!done) {
    return 0;
  }
  if (plan.additions) {
    frame->registers[dest].number = sum;
  }
  loop->count = done;
  return 1;
}
#endif
