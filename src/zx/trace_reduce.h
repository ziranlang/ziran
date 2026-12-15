#ifndef ZIRAN_ZX_TRACE_REDUCE_H
#define ZIRAN_ZX_TRACE_REDUCE_H

/* Dispatch an independent arithmetic operation once for a column of inputs.
   Only the reduction itself is ordered. Nothing in a rejected column can
   change the loop header, including a guard on a filtered-out lane. */
enum { ZX_REDUCE_WIDTH = 32, ZX_REDUCE_STEPS = 16 };

typedef struct {
  unsigned op;
  const double *left, *right;
  double *out;
} ZxColumn;

static int zx_reduce_column(const ZxColumn *c, unsigned n) {
  switch (c->op) {
#define ZX_COLUMN_OP(op)                                                               \
  case op:                                                                             \
    for (unsigned i = 0; i < n; ++i) {                                                 \
      if (!zx_guard_number(op, c->left[i], c->right[i], c->out + i)) {                 \
        return 0;                                                                      \
      }                                                                                \
    }                                                                                  \
    return 1
    ZX_COLUMN_OP(ZX_GUARD_ADD);
    ZX_COLUMN_OP(ZX_GUARD_SUB);
    ZX_COLUMN_OP(ZX_GUARD_MUL);
    ZX_COLUMN_OP(ZX_GUARD_FLOOR_MOD);
    ZX_COLUMN_OP(ZX_GUARD_FLOOR_DIV);
    ZX_COLUMN_OP(ZX_GUARD_TRUTH);
    ZX_COLUMN_OP(ZX_GUARD_LT);
    ZX_COLUMN_OP(ZX_GUARD_GT);
    ZX_COLUMN_OP(ZX_GUARD_LE);
    ZX_COLUMN_OP(ZX_GUARD_GE);
    ZX_COLUMN_OP(ZX_GUARD_EQ);
    ZX_COLUMN_OP(ZX_GUARD_NE);
#undef ZX_COLUMN_OP
  case ZX_TRACE_NOT:
    for (unsigned i = 0; i < n; ++i) {
      c->out[i] = !c->left[i];
    }
    return 1;
  default:
    return 0;
  }
}

/* A range ends in a fixed counter advance. An iterator advances through
   the common pull instead. The idle arm cannot perform any other work. */
static int zx_reduce_tail(const ZxScalarTrace *t, unsigned counter, unsigned first,
                          double *stride) {
  unsigned end = t->count;
  if (!t->iterator) {
    if (!end || t->alias[counter] != ZX_TRACE_REGS + end - 1) {
      return 0;
    }
    const ZxTraceStep *step = t->steps + --end;
    if (step->op != ZX_TRACE_PLAIN || step->left != counter ||
        !zx_trace_sample(t, step->right, NULL, 0, stride) || !*stride) {
      return 0;
    }
  }
  for (unsigned i = first; i < end; ++i) {
    if (t->steps[i].op != ZX_TRACE_CONSTANT) {
      return 0;
    }
  }
  return 1;
}

/* The input and an optional copy of the current item are the only state
   carried alongside the sum. Neither the bound nor the stride can change. */
static int zx_trace_reduce(ZxRuntime *r, const ZxScalarTrace *primary,
                           const ZxScalarTrace *other, unsigned fork, ZxFrame *frame,
                           ZxValue **extra, const double *v, unsigned wide,
                           ZxValue *state, size_t cursor) {
  unsigned k = primary->invariant;
  unsigned body = k + (state ? 1 : 2);
  if (primary->carried > 3 || primary->count < body ||
      primary->count > ZX_REDUCE_STEPS ||
      (fork < ZX_TRACE_STEPS && (fork < body || other->count > ZX_REDUCE_STEPS))) {
    return 0;
  }
  const ZxTraceStep *test = primary->steps + k;
  unsigned counter = state ? ZX_TRACE_REGS + k : test->left;
  unsigned bound = state ? 255 : test->right;
  if (state) {
    if (test->op != ZX_TRACE_NEXT || primary->commit) {
      return 0;
    }
  } else if ((test->op != ZX_GUARD_LT && test->op != ZX_GUARD_GT) ||
             test[1].op != ZX_TRACE_TRUE || test[1].left != ZX_TRACE_REGS + k ||
             counter >= ZX_TRACE_REGS || bound >= ZX_TRACE_REGS ||
             primary->type[counter] != ZX_NUMBER || primary->type[bound] != ZX_NUMBER ||
             primary->alias[bound] != bound) {
    return 0;
  }
  unsigned sum = ZX_TRACE_REGS;
  for (unsigned j = 0; j < primary->carried; ++j) {
    unsigned id = primary->carry[j];
    if (id == counter) {
      continue;
    }
    if (id == bound) {
      return 0;
    }
    if (primary->alias[id] == counter &&
        (fork == ZX_TRACE_STEPS || other->alias[id] == counter)) {
      continue;
    }
    if (sum != ZX_TRACE_REGS) {
      return 0;
    }
    sum = id;
  }
  if (sum == ZX_TRACE_REGS || (wide != ZX_TRACE_REGS && wide != sum) ||
      !zx_trace_reduction(primary, sum)) {
    return 0;
  }
  const ZxScalarTrace *t = primary;
  double stride = 0;
  const ZxScalarTrace *idle = NULL;
  if (fork < ZX_TRACE_STEPS) {
    if (!zx_trace_reduction(other, sum)) {
      return 0;
    }
    idle = other;
    if (primary->alias[sum] == sum) {
      t = other;
      idle = primary;
    }
  }
  double skip = 0;
  if (t->alias[sum] < ZX_TRACE_REGS || !zx_reduce_tail(t, counter, t->count, &stride) ||
      (idle && (idle->alias[sum] != sum ||
                !zx_reduce_tail(idle, counter, fork + 1, &skip) || skip != stride))) {
    return 0;
  }
  const ZxTraceStep *update = t->steps + (t->alias[sum] - ZX_TRACE_REGS);
  unsigned term = update->left == sum ? update->right : update->left;
  double input[ZX_REDUCE_WIDTH], rows[ZX_REDUCE_STEPS][ZX_REDUCE_WIDTH];
  const double *sources[ZX_TRACE_REGS + ZX_REDUCE_STEPS] = {0}, *filter = NULL;
  sources[counter] = input;
  ZxColumn columns[ZX_REDUCE_STEPS];
  unsigned count = 0;
  for (unsigned i = 0; i < t->count - !state; ++i) {
    const ZxTraceStep *s = t->steps + i;
    if (s->op == ZX_TRACE_CONSTANT) {
      for (unsigned j = 0; j < ZX_REDUCE_WIDTH; ++j) {
        rows[i][j] = zx_scalar_constant(s->bits);
      }
    } else if (i < k) {
      return 0;
    } else if (i < body || s == update) {
      continue;
    } else if (i == fork) {
      if (s->left >= ZX_TRACE_REGS + i) {
        return 0;
      }
      filter = sources[s->left];
      if (!filter) {
        return 0;
      }
      continue;
    } else {
      if (s->left >= ZX_TRACE_REGS + i || s->right >= ZX_TRACE_REGS + i) {
        return 0;
      }
      const double *a = sources[s->left],
                   *b = s->op == ZX_TRACE_NOT ? a : sources[s->right];
      if (!a || !b) {
        return 0;
      }
      columns[count++] = (ZxColumn){s->op, a, b, rows[i]};
    }
    sources[ZX_TRACE_REGS + i] = rows[i];
  }
  if (term >= ZX_TRACE_REGS + t->count) {
    return 0;
  }
  const double *terms = sources[term];
  if (!terms) {
    return 0;
  }
  ZxValue *acc =
      sum < frame->nregisters ? frame->registers + sum : extra[sum - frame->nregisters];
  ZxAccumulator total = {0}, previous = {0};
  if (wide == sum &&
      (r->depth >= 504 || r->lua_debug_event || !zx_accumulator_start(*acc, &total))) {
    return 0;
  }
  double value = v[sum], before = 0, last = 0, prior = 0;
  double x = state ? 0 : v[counter], end = state ? 0 : v[bound];
  unsigned completed = 0, limit = zx_trace_limit(primary);
  while (completed < limit) {
    unsigned n = 0, room = limit - completed;
    if (room > ZX_REDUCE_WIDTH) {
      room = ZX_REDUCE_WIDTH;
    }
    if (state) {
      while (n < room && zx_trace_next(state, cursor + completed + n, input + n)) {
        ++n;
      }
    } else {
      double next = x;
      while (n < room && (test->op == ZX_GUARD_LT ? next < end : next > end)) {
        input[n++] = next;
        next += stride;
      }
    }
    if (!n) {
      break;
    }
    for (unsigned j = 0; j < count; ++j) {
      if (!zx_reduce_column(columns + j, n)) {
        goto done;
      }
    }
    for (unsigned j = 0; j < n; ++j) {
      double old = value;
      if (!filter || ((filter[j] != 0) == (t->steps[fork].op == ZX_TRACE_TRUE))) {
        if (wide == sum) {
          if (!zx_accumulator_step(&total, &previous,
                                   update->op == ZX_GUARD_SUB ? -terms[j] : terms[j])) {
            goto done;
          }
        } else {
          double result;
          if (!zx_guard_number(update->op, value, terms[j], &result)) {
            goto done;
          }
          value = result;
        }
      } else {
        previous = total;
      }
      before = old;
      prior = last;
      last = input[j];
      x = last + stride;
      ++completed;
    }
    if (n < ZX_REDUCE_WIDTH) {
      break;
    }
  }
done:
  if (completed <= !primary->commit) {
    return 0;
  }
  for (unsigned j = 0; j < primary->carried; ++j) {
    unsigned id = primary->carry[j];
    ZxValue *slot =
        id < frame->nregisters ? frame->registers + id : extra[id - frame->nregisters];
    if (id == sum) {
      if (wide == sum) {
        *slot = zx_accumulator_result(r, primary->commit ? total : previous);
      } else {
        slot->number = primary->commit ? value : before;
      }
    } else if (id == counter) {
      slot->number = primary->commit ? x : last;
    } else {
      slot->number = primary->commit ? last : prior;
    }
  }
  if (state) {
    state[1].number = cursor + completed - 1;
  }
  return primary->commit ? ZX_TRACE_COMMITTED : 1;
}
#endif
