#ifndef ZIRAN_ZX_RECORD_LOOP_H
#define ZIRAN_ZX_RECORD_LOOP_H

#include <stdlib.h>

ZxValue *zx_table_field_slot(ZxValue row, ZxValue key, size_t *hint);
ZxValue zx_table_duplicate_record(ZxRuntime *r, ZxValue row);

enum { RECORD_FIELDS = 8, RECORD_REGS = 64 };

typedef struct {
  ZxValue key, delta;
} ZxRecordField;

typedef struct {
  ZxValue rows;
  ZxRecordField fields[RECORD_FIELDS];
  unsigned n;
  ZxValue *sum;
} ZxRecordPlan;

/* An outer loop can repeat a complete traversal only if all of the inner
 * bounds are computed from constants and lengths of invariant tables. */
static int record_traversal(ZxFrame *frame, const ZxInstruction *code,
                            const ZxLoop *outer, ZxLoop *inner) {
  const ZxInstruction *tail = outer->end - 1;
  if (tail->op != ZX_OP_JUMP || tail->args[0] < outer->top + 8 ||
      !loop_shape(inner, frame, code, tail->args[0], (uint32_t)(tail - code))) {
    return 0;
  }
  uint32_t first = outer->first_temp, end = outer->end_temp;
  const ZxInstruction *head = code + inner->top;
  if (inner->first_temp <= first || inner->end_temp >= end || inner->counter <= first ||
      inner->step <= first || inner->limit <= first ||
      head[6].args[1] != (uint32_t)(tail - code) + 1) {
    return 0;
  }
  ZxValue v[RECORD_REGS] = {0};
  for (const ZxInstruction *op = outer->body; op < head; op++) {
    if (op->op == ZX_OP_LUA_DEBUG_SCOPE) {
      continue;
    }
    const uint32_t *a = op->args;
    if (!op->count || a[0] <= first || a[0] >= inner->first_temp) {
      return 0;
    }
    ZxValue out;
    if (op->op == ZX_OP_NUMBER) {
      out = zx_number_bits(a[1] | (uint64_t)a[2] << 32);
    } else if ((op->op == ZX_OP_LUA_FOR_NUMBER || op->op == ZX_OP_MOVE) &&
               a[1] > first && a[1] < end && v[a[1] - first].type == ZX_NUMBER) {
      out = v[a[1] - first];
    } else if (op->op == ZX_OP_LUA_UNARY && a[1] == ZX_LUA_LEN && a[2] < outer->step &&
               a[2] < outer->limit && a[2] < outer->counter &&
               frame->registers[a[2]].type == ZX_TABLE) {
      out = zx_number((double)zx_table_length(frame->registers[a[2]]));
    } else if (op->op == ZX_OP_BINARY && a[1] == 10 && a[2] > first && a[2] < end &&
               a[3] > first && a[3] < end && v[a[2] - first].type == ZX_NUMBER &&
               v[a[3] - first].type == ZX_NUMBER) {
      out = zx_boolean(v[a[2] - first].number > v[a[3] - first].number);
    } else {
      return 0;
    }
    v[a[0] - first] = out;
  }
  ZxValue start = v[inner->counter - first], step = v[inner->step - first],
          limit = v[inner->limit - first];
  ZxValue ascending = v[head[0].args[0] - first];
  if (ascending.type != ZX_BOOLEAN || !ascending.number || start.type != ZX_NUMBER ||
      step.type != ZX_NUMBER || limit.type != ZX_NUMBER || step.number != 1 ||
      !loop_integer(start.number) || start.number < 1 || !loop_integer(limit.number) ||
      limit.number < start.number) {
    return 0;
  }
  inner->first = start.number;
  inner->stride = 1;
  inner->count = (uint32_t)limit.number - inner->first + 1;
  return 1;
}

/* Preserve every floating point addition in program order. Independent rows
 * can be traversed in any order, including repeated references to one row.
 * Reject overlapping updates within a row before touching its fields. */
static int apply_record_plan(const ZxRecordPlan *plan, const ZxLoop *loop,
                             uint32_t repeat) {
  if (!plan->n || !loop->first || loop->stride != 1 || plan->rows.type != ZX_TABLE ||
      zx_table_metatable(plan->rows).type != ZX_VOID ||
      loop->count > plan->rows.heap->length ||
      loop->first - 1 > plan->rows.heap->length - loop->count) {
    return 0;
  }

  typedef struct {
    double *target;
    double delta;
  } Change;

  if (loop->count > SIZE_MAX / sizeof(Change) / plan->n) {
    return 0;
  }
  Change *changes =
      plan->sum ? NULL : malloc((size_t)loop->count * plan->n * sizeof *changes);
  if (!plan->sum && !changes) {
    return 0;
  }
  double sum = plan->sum ? plan->sum->number : 0;
  size_t key[RECORD_FIELDS] = {0}, delta[RECORD_FIELDS] = {0}, n = 0;
  const ZxValue *rows = plan->rows.heap->items + loop->first - 1;
  for (uint32_t i = 0; i < loop->count; i++) {
    ZxValue row = rows[i];
    if (row.type != ZX_TABLE || zx_table_metatable(row).type != ZX_VOID) {
      goto decline;
    }
    for (unsigned j = 0; j < plan->n; j++) {
      ZxValue *x = zx_table_field_slot(row, plan->fields[j].key, &key[j]);
      if (!x || x->type != ZX_NUMBER) {
        goto decline;
      }
      if (plan->sum) {
        sum += x->number;
      } else {
        ZxValue *d = zx_table_field_slot(row, plan->fields[j].delta, &delta[j]);
        if (!d || d->type != ZX_NUMBER) {
          goto decline;
        }
        changes[n++] = (Change){&x->number, d->number};
      }
    }
  }
  if (plan->sum) {
    plan->sum->number = sum;
  }
  size_t at = 0;
  if (!(plan->n & 1) && repeat > 1) {
    /* A pair within a row always has distinct destinations. Keep both in
       registers without assuming the next row is a different object. */
    for (; at < n; at += 2) {
      double x = *changes[at].target, y = *changes[at + 1].target;
      for (uint32_t j = 0; j < repeat; j++) {
        x += changes[at].delta;
        y += changes[at + 1].delta;
      }
      *changes[at].target = x;
      *changes[at + 1].target = y;
    }
  }
  for (size_t i = at; i < n; i++) {
    double x = *changes[i].target, step = changes[i].delta;
    for (uint32_t j = 0; j < repeat; j++) {
      x += step;
    }
    *changes[i].target = x;
  }
  free(changes);
  return 1;
decline:
  free(changes);
  return 0;
}

typedef struct {
  enum {
    RECORD_EMPTY,
    RECORD_ROW,
    RECORD_KEY,
    RECORD_VALUE,
    RECORD_ADD,
    RECORD_SUM
  } kind;

  ZxValue key, delta;
  ZxSeries series;
} ZxRecordSlot;

static int make_records(ZxRuntime *r, ZxFrame *frame, const ZxLoop *loop,
                        ZxRecordSlot *slots, const ZxInstruction *op) {
  const uint32_t *a = op->args, *store = op[1].args;
  uint32_t first = loop->first_temp, end = loop->end_temp;
  if (op[1].op != ZX_OP_LUA_SET_INDEX || store[1] != first || store[2] != a[0] ||
      store[0] >= loop->limit || store[0] >= loop->counter || store[0] >= loop->step ||
      a[1] || a[2] || op->count < 5 || !(op->count & 1) ||
      op->count > 3 + 2 * RECORD_FIELDS || loop->count > 1024 || loop->stride != 1) {
    return 0;
  }
  unsigned fields = (op->count - 3) / 2;
  ZxValue keys[RECORD_FIELDS];
  ZxSeries series[RECORD_FIELDS];
  size_t hints[RECORD_FIELDS] = {0};
  for (unsigned i = 0; i < fields; i++) {
    uint32_t key = a[3 + i * 2], value = a[4 + i * 2];
    if (key <= first || key >= end || value < first || value >= end ||
        slots[key - first].kind != RECORD_KEY ||
        !slots[value - first].series.operation) {
      return 0;
    }
    keys[i] = slots[key - first].key;
    series[i] = slots[value - first].series;
    for (unsigned j = 0; j < i; j++) {
      if (zx_lua_raw_equal(keys[i], keys[j])) {
        return 0;
      }
    }
  }
  ZxValue *rows =
      zx_table_append_span(r, frame->registers[store[0]], loop->first, loop->count);
  if (!rows) {
    return 0;
  }
  rows[0] = zx_table(r, 0, fields);
  for (unsigned j = 0; j < fields; j++) {
    zx_table_set(r, rows[0], keys[j], zx_number(zx_series_at(series[j], 0)));
  }
  for (uint32_t i = 1; i < loop->count; i++) {
    rows[i] = zx_table_duplicate_record(r, rows[0]);
    for (unsigned j = 0; j < fields; j++) {
      if (series[j].operation != ZX_SERIES_CONSTANT) {
        zx_table_field_slot(rows[i], keys[j], &hints[j])->number =
            zx_series_at(series[j], i);
      }
    }
  }
  return 1;
}

static int record_body(ZxRuntime *r, ZxFrame *frame, const ZxLoop *outer,
                       const ZxLoop *loop, uint32_t repeats) {
  if (loop->end <= loop->body || loop->end_temp - loop->first_temp > RECORD_REGS) {
    return 0;
  }
  ZxRecordSlot slots[RECORD_REGS] = {0};
  ZxRecordPlan plan = {0};
  uint32_t first = loop->first_temp, end = loop->end_temp;
  slots[0].series = (ZxSeries){loop->first, loop->stride, 0, ZX_SERIES_LINEAR, 0};
  uint32_t sum = UINT32_MAX, pending = UINT32_MAX;
  if (loop->end > loop->body && loop->end[-1].op == ZX_OP_MOVE) {
    sum = loop->end[-1].args[0];
    if (repeats != 1 || loop != outer || sum >= loop->counter || sum >= loop->step ||
        sum >= loop->limit || frame->registers[sum].type != ZX_NUMBER) {
      return 0;
    }
    plan.sum = &frame->registers[sum];
  }
  for (const ZxInstruction *op = loop->body; op < loop->end; op++) {
    if (op->op == ZX_OP_LUA_DEBUG_SCOPE) {
      continue;
    }
    const uint32_t *a = op->args;
    if (!op->count ||
        (pending != UINT32_MAX && (op->op != ZX_OP_LUA_SET_INDEX || a[2] != pending))) {
      return 0;
    }
    if (op->op == ZX_OP_MOVE && op == loop->end - 1 && plan.sum) {
      if (a[1] <= first || a[1] >= end || slots[a[1] - first].kind != RECORD_SUM) {
        return 0;
      }
      return apply_record_plan(&plan, loop, 1);
    }
    if (a[0] <= first || a[0] >= end) {
      return 0;
    }
    ZxRecordSlot out = {0};
    if (op->op == ZX_OP_STRING && a[1] < r->program.string_count) {
      out.kind = RECORD_KEY;
      out.key = zx_lua_bytes(r, r->program.strings[a[1]]);
    } else if (op->op == ZX_OP_NUMBER) {
      out.series = series_constant(zx_number_bits(a[1] | (uint64_t)a[2] << 32).number);
    } else if (op->op == ZX_OP_LUA_UNARY && a[1] == ZX_LUA_UNM && a[2] == first) {
      out.series = slots[0].series;
      out.series.operation = ZX_SERIES_NEGATE;
    } else if (op->op == ZX_OP_LUA_TABLE && loop->end - op == 2 && !plan.n &&
               repeats == 1 && loop == outer && !plan.rows.heap) {
      return make_records(r, frame, loop, slots, op);
    } else if (op->op == ZX_OP_MOVE && a[1] > first && a[1] < end &&
               slots[a[1] - first].kind == RECORD_ROW) {
      out = slots[a[1] - first];
    } else if (op->op == ZX_OP_LUA_INDEX && a[2] == first && a[1] < outer->counter &&
               a[1] < outer->limit && a[1] < outer->step &&
               frame->registers[a[1]].type == ZX_TABLE) {
      ZxValue rows = frame->registers[a[1]];
      if (plan.rows.heap && plan.rows.heap != rows.heap) {
        return 0;
      }
      plan.rows = rows;
      out.kind = RECORD_ROW;
    } else if (op->op == ZX_OP_LUA_INDEX && a[1] > first && a[1] < end &&
               a[2] > first && a[2] < end && slots[a[1] - first].kind == RECORD_ROW &&
               slots[a[2] - first].kind == RECORD_KEY) {
      out.kind = RECORD_VALUE;
      out.key = slots[a[2] - first].key;
    } else if (op->op == ZX_OP_LUA_ARITH && a[1] == ZX_LUA_ADD && a[3] > first &&
               a[3] < end && slots[a[3] - first].kind == RECORD_VALUE) {
      ZxValue rhs = slots[a[3] - first].key;
      if (plan.sum) {
        if (plan.n == RECORD_FIELDS) {
          return 0;
        }
        if (!plan.n) {
          if (a[2] != sum) {
            return 0;
          }
        } else {
          if (a[2] <= first || a[2] >= end || slots[a[2] - first].kind != RECORD_SUM) {
            return 0;
          }
          slots[a[2] - first].kind = RECORD_EMPTY;
        }
        plan.fields[plan.n++].key = rhs;
        out.kind = RECORD_SUM;
      } else {
        if (a[2] <= first || a[2] >= end || slots[a[2] - first].kind != RECORD_VALUE) {
          return 0;
        }
        pending = a[0];
        out.kind = RECORD_ADD;
        out.key = slots[a[2] - first].key;
        out.delta = rhs;
      }
    } else if (op->op == ZX_OP_LUA_SET_INDEX && !plan.sum &&
               slots[a[0] - first].kind == RECORD_ROW && a[1] > first && a[1] < end &&
               a[2] > first && a[2] < end && slots[a[1] - first].kind == RECORD_KEY &&
               slots[a[2] - first].kind == RECORD_ADD) {
      if (pending != a[2]) {
        return 0;
      }
      pending = UINT32_MAX;
      ZxRecordSlot change = slots[a[2] - first];
      if (plan.n == RECORD_FIELDS ||
          !zx_lua_raw_equal(change.key, slots[a[1] - first].key) ||
          zx_lua_raw_equal(change.key, change.delta)) {
        return 0;
      }
      for (unsigned i = 0; i < plan.n; i++) {
        if (zx_lua_raw_equal(plan.fields[i].key, change.key) ||
            zx_lua_raw_equal(plan.fields[i].key, change.delta) ||
            zx_lua_raw_equal(plan.fields[i].delta, change.key)) {
          return 0;
        }
      }
      plan.fields[plan.n++] = (ZxRecordField){change.key, change.delta};
      continue;
    } else {
      return 0;
    }
    slots[a[0] - first] = out;
  }
  return pending == UINT32_MAX && !plan.sum && apply_record_plan(&plan, loop, repeats);
}

static int loop_records(ZxRuntime *r, ZxFrame *frame, const ZxInstruction *code,
                        const ZxLoop *outer) {
  if (outer->end <= outer->body || outer->end_temp - outer->first_temp > RECORD_REGS) {
    return 0;
  }
  ZxLoop inner;
  const ZxLoop *loop = outer;
  uint32_t repeats = 1;
  if (outer->end[-1].op == ZX_OP_JUMP) {
    if (!record_traversal(frame, code, outer, &inner)) {
      return 0;
    }
    loop = &inner;
    repeats = outer->count;
  }
  return record_body(r, frame, outer, loop, repeats);
}
#endif
