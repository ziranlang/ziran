#ifndef ZIRAN_ZX_TRACE_REDUCE_H
#define ZIRAN_ZX_TRACE_REDUCE_H

/* Dispatch an independent arithmetic operation once for a column of inputs.
   Keep additions and appends in order. Nothing in a rejected column can
   change the loop header, including a guard on a filtered-out lane. */
enum { ZX_REDUCE_WIDTH = 32, ZX_REDUCE_STEPS = 16 };

typedef struct {
  unsigned op;
  const double *left, *right;
  double *out;
} ZxColumn;

#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__))
#include <immintrin.h>

/* Only independent columns enter this kernel. Do not reassociate a sum or
   publish any lane before every guard in the group has succeeded. */
__attribute__((target("avx"))) static int zx_reduce_vector(const ZxColumn *c) {
  unsigned op = c->op;
  const __m256d sign = _mm256_set1_pd(-0.0);
  const __m256d limit = _mm256_set1_pd(9007199254740991.0);
  for (unsigned i = 0; i < ZX_REDUCE_WIDTH; i += 4) {
    __m256d a = _mm256_loadu_pd(c->left + i), b = _mm256_loadu_pd(c->right + i);
    __m256d result;
    if (op <= ZX_GUARD_MUL) {
      result = op == ZX_GUARD_ADD   ? _mm256_add_pd(a, b)
               : op == ZX_GUARD_SUB ? _mm256_sub_pd(a, b)
                                    : _mm256_mul_pd(a, b);
      __m256d magnitude = _mm256_andnot_pd(sign, result);
      if (_mm256_movemask_pd(_mm256_cmp_pd(magnitude, limit, _CMP_NLE_UQ))) {
        return 0;
      }
    } else {
      if (_mm256_movemask_pd(_mm256_cmp_pd(b, _mm256_setzero_pd(), _CMP_EQ_OQ))) {
        return 0;
      }
      result = _mm256_div_pd(a, b);
      if (op != ZX_GUARD_DIV) {
        result = _mm256_floor_pd(result);
        if (op == ZX_GUARD_FLOOR_MOD) {
          result = _mm256_sub_pd(a, _mm256_mul_pd(result, b));
        }
      }
    }
    if ((op == ZX_GUARD_MUL || op == ZX_GUARD_FLOOR_DIV) &&
        _mm256_movemask_pd(_mm256_and_pd(
            _mm256_cmp_pd(result, _mm256_setzero_pd(), _CMP_EQ_OQ), result))) {
      return 0;
    }
    _mm256_storeu_pd(c->out + i, result);
  }
  return 1;
}
#endif

static int zx_reduce_column(const ZxColumn *c, unsigned n) {
#if defined(__x86_64__) && (defined(__GNUC__) || defined(__clang__))
  if (n == ZX_REDUCE_WIDTH && c->op <= ZX_GUARD_FLOOR_MOD &&
      __builtin_cpu_supports("avx")) {
    return zx_reduce_vector(c);
  }
#endif
  double *restrict out = c->out;
  switch (c->op) {
#define ZX_COLUMN_OP(op)                                                               \
  case op:                                                                             \
    for (unsigned i = 0; i < n; ++i) {                                                 \
      if (!zx_guard_number(op, c->left[i], c->right[i], out + i)) {                    \
        return 0;                                                                      \
      }                                                                                \
    }                                                                                  \
    return 1
    ZX_COLUMN_OP(ZX_TRACE_PLAIN + 0);
    ZX_COLUMN_OP(ZX_TRACE_PLAIN + 1);
    ZX_COLUMN_OP(ZX_TRACE_PLAIN + 2);
    ZX_COLUMN_OP(ZX_TRACE_PLAIN + 3);
    ZX_COLUMN_OP(ZX_TRACE_REMAINDER);
    ZX_COLUMN_OP(ZX_GUARD_ADD);
    ZX_COLUMN_OP(ZX_GUARD_SUB);
    ZX_COLUMN_OP(ZX_GUARD_MUL);
    ZX_COLUMN_OP(ZX_GUARD_DIV);
    ZX_COLUMN_OP(ZX_GUARD_BIT_AND);
    ZX_COLUMN_OP(ZX_GUARD_BIT_OR);
    ZX_COLUMN_OP(ZX_GUARD_BIT_XOR);
    ZX_COLUMN_OP(ZX_GUARD_LEFT_SHIFT);
    ZX_COLUMN_OP(ZX_GUARD_RIGHT_SHIFT);
    ZX_COLUMN_OP(ZX_GUARD_INT);
    ZX_COLUMN_OP(ZX_GUARD_FLOAT);
    ZX_COLUMN_OP(ZX_GUARD_ABS);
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
      out[i] = !c->left[i];
    }
    return 1;
  default:
    return 0;
  }
}

/* Each term has at most 53 magnitude bits. A whole column, including
   the subtotal before its final lane, fits in one signed word. Keep the
   two-limb total unchanged until every selected term has passed. */
typedef char
    ZxSubtotalFits[ZX_REDUCE_WIDTH <= INT64_MAX / INT64_C(9007199254740991) ? 1 : -1];

static int zx_reduce_integers(const double *terms, const double *filter, int take,
                              unsigned n, int subtract, ZxAccumulator *total,
                              ZxAccumulator *previous) {
  int64_t delta = 0, last = 0;
  for (unsigned j = 0; j < n; ++j) {
    double term = !filter || (filter[j] != 0) == take ? terms[j] : 0;
    if (!(fabs(term) <= 9007199254740991.0) || (int64_t)term != term) {
      return 0;
    }
    last = (int64_t)term;
    delta += last;
  }
  *previous = *total;
  zx_accumulate(previous, subtract ? last - delta : delta - last);
  zx_accumulate(total, subtract ? -delta : delta);
  return 1;
}

/* A store is visible only after the following iteration succeeds. Stop
   at capacity even when the next item is filtered out, as for a single
   zx_trace_append. Return the number of consumed lanes for replay. */
static unsigned zx_reduce_append(ZxHeap *list, ZxValue *pending, const double *terms,
                                 const double *filter, int take, unsigned n) {
  size_t limit = list->capacity < UINT32_MAX ? list->capacity : UINT32_MAX;
  if (list->data || list->array_prototype || list->length >= limit) {
    return 0;
  }
  size_t length = list->length;
  if (pending->type == ZX_NUMBER) {
    list->items[length++] = *pending;
  }
  unsigned j = 0;
  while (j + 1 < n && length < limit) {
    if (!filter || (filter[j] != 0) == take) {
      list->items[length++] = (ZxValue){ZX_NUMBER, .number = terms[j]};
    }
    ++j;
  }
  list->length = length;
  *pending = !filter || (filter[j] != 0) == take
                 ? (ZxValue){ZX_NUMBER, .number = terms[j]}
                 : (ZxValue){.type = ZX_VOID};
  return j + 1;
}

/* A range ends in a fixed counter advance. An iterator advances through
   the common pull instead. The idle arm cannot perform any other work. */
static int zx_reduce_tail(const ZxScalarTrace *t, unsigned counter, unsigned first,
                          const double *v, double *stride) {
  unsigned end = t->count;
  if (!t->iterator) {
    if (!end || t->alias[counter] != ZX_TRACE_REGS + end - 1) {
      return 0;
    }
    const ZxTraceStep *step = t->steps + --end;
    if (step->op != ZX_TRACE_PLAIN || step->left != counter) {
      return 0;
    }
    unsigned id = step->right;
    if (id < ZX_TRACE_REGS && t->type[id] == ZX_NUMBER && t->alias[id] == id) {
      /* The merged carry set also covers a write on the other arm. */
      for (unsigned j = 0; j < t->carried; ++j) {
        if (t->carry[j] == id) {
          return 0;
        }
      }
      *stride = v[id];
    } else if (!zx_trace_sample(t, id, NULL, 0, stride)) {
      return 0;
    }
    if (!*stride) {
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

/* Only the counter and a copy of the current item can change alongside
   a single sum or a write-only list. Preserve the final append for replay
   even when a filter skipped the write or the list just reached capacity. */
static int zx_trace_columns(ZxRuntime *r, const ZxScalarTrace *primary,
                            const ZxScalarTrace *other, unsigned fork, ZxFrame *frame,
                            ZxValue **extra, const double *v, unsigned wide,
                            ZxValue *state, size_t cursor, ZxHeap *destination) {
  unsigned k = primary->invariant;
  unsigned body = k + (state ? 1 : 2);
  int chain = primary->unrolled && primary->count > ZX_REDUCE_STEPS;
  if (primary->carried > 3 || primary->count < body ||
      primary->count > ZX_TRACE_STEPS ||
      (chain && (state || destination || wide != ZX_TRACE_REGS ||
                 fork != ZX_TRACE_STEPS || primary->store || primary->append ||
                 primary->row || primary->split || primary->reads_array)) ||
      (fork < ZX_TRACE_STEPS && (fork < body || other->count > ZX_REDUCE_STEPS))) {
    return 0;
  }
  const ZxTraceStep *test = primary->steps + k;
  unsigned counter = state ? ZX_TRACE_REGS + k : test->left;
  unsigned bound = state ? 255 : test->right;
  double end = 0;
  if (state) {
    if (test->op != ZX_TRACE_NEXT || primary->commit) {
      return 0;
    }
  } else if ((test->op != ZX_GUARD_LT && test->op != ZX_GUARD_GT) ||
             test[1].op != ZX_TRACE_TRUE || test[1].left != ZX_TRACE_REGS + k ||
             counter >= ZX_TRACE_REGS || primary->type[counter] != ZX_NUMBER) {
    return 0;
  } else if (bound < ZX_TRACE_REGS) {
    if (primary->type[bound] != ZX_NUMBER || primary->alias[bound] != bound) {
      return 0;
    }
    end = v[bound];
  } else if (!zx_trace_sample(primary, bound, NULL, 0, &end)) {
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
  const ZxScalarTrace *t = primary;
  const ZxScalarTrace *idle = fork < ZX_TRACE_STEPS ? other : NULL;
  const ZxTraceStep *update = NULL;
  unsigned term = 0;
  if (destination) {
    if (sum != ZX_TRACE_REGS || wide != ZX_TRACE_REGS || primary->commit ||
        primary->store || primary->reads_array || primary->row || primary->split ||
        primary->method_count || primary->callee_count) {
      return 0;
    }
    if (idle && primary->element == 255) {
      t = other;
      idle = primary;
    }
    if (t->element == 255 || (idle && idle->element != 255)) {
      return 0;
    }
    term = t->element;
  } else {
    if (primary->field_count != primary->globals || primary->method_count ||
        primary->callee_count || sum == ZX_TRACE_REGS ||
        (wide != ZX_TRACE_REGS && wide != sum) ||
        (!chain && !zx_trace_sum(primary, sum, wide == ZX_TRACE_REGS)) ||
        (idle && !zx_trace_sum(other, sum, wide == ZX_TRACE_REGS))) {
      return 0;
    }
    if (idle && primary->alias[sum] == sum) {
      t = other;
      idle = primary;
    }
    if (t->alias[sum] < ZX_TRACE_REGS || (idle && idle->alias[sum] != sum)) {
      return 0;
    }
    if (!chain) {
      update = t->steps + (t->alias[sum] - ZX_TRACE_REGS);
      term = update->left == sum ? update->right : update->left;
    }
  }
  double stride = 0, skip = 0;
  if (!zx_reduce_tail(t, counter, t->count, v, &stride) ||
      (idle &&
       (!zx_reduce_tail(idle, counter, fork + 1, v, &skip) || skip != stride))) {
    return 0;
  }
  /* Bound scratch by the validated trace length, including unrolled copies. */
  double input[ZX_REDUCE_WIDTH], rows[t->count][ZX_REDUCE_WIDTH];
  const double *sources[ZX_TRACE_REGS + ZX_TRACE_STEPS] = {0}, *filter = NULL;
  /* Only broadcast numbers that remain unchanged on both backedges.
     The sign of a runtime stride is itself an entry guard. */
  double stable[4][ZX_REDUCE_WIDTH];
  unsigned used = 0;
  for (unsigned id = 0; id < primary->slots; ++id) {
    if (primary->type[id] != ZX_NUMBER || primary->alias[id] != id ||
        (idle && other->alias[id] != id) || id == counter || id == sum) {
      continue;
    }
    if (used == 4) {
      return 0;
    }
    for (unsigned j = 0; j < ZX_REDUCE_WIDTH; ++j) {
      stable[used][j] = v[id];
    }
    sources[id] = stable[used++];
  }
  sources[counter] = input;
  ZxColumn columns[t->count];
  const double *increments[ZX_REDUCE_STEPS];
  unsigned count = 0, partial = sum, additions = 0, subtract = 0;
  for (unsigned i = 0; i < t->count - !state; ++i) {
    const ZxTraceStep *s = t->steps + i;
    if (s->op == ZX_TRACE_CONSTANT) {
      for (unsigned j = 0; j < ZX_REDUCE_WIDTH; ++j) {
        rows[i][j] = zx_scalar_constant(s->bits);
      }
    } else if (i < k) {
      if (s->left >= ZX_TRACE_REGS + i || !sources[s->left] || s->left == counter) {
        return 0;
      }
      double left = sources[s->left][0];
      if (s->op == ZX_TRACE_TRUE || s->op == ZX_TRACE_FALSE) {
        if ((left != 0) != (s->op == ZX_TRACE_TRUE)) {
          return 0;
        }
        continue;
      }
      if (s->op > ZX_GUARD_TRUTH || s->right >= ZX_TRACE_REGS + i ||
          !sources[s->right] || s->right == counter ||
          !zx_guard_number(s->op, left, sources[s->right][0], rows[i])) {
        return 0;
      }
      for (unsigned j = 1; j < ZX_REDUCE_WIDTH; ++j) {
        rows[i][j] = rows[i][0];
      }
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
      int unary = s->op == ZX_TRACE_NOT || zx_guard_unary(s->op);
      if (s->left >= ZX_TRACE_REGS + i || (!unary && s->right >= ZX_TRACE_REGS + i)) {
        return 0;
      }
      const double *a = sources[s->left], *b = unary ? a : sources[s->right];
      /* The only consumer of a partial total may be the next addition or
         subtraction. Never give it a column, so stale uses and terms that
         depend on a partial total fail the ordinary source checks. */
      if (chain && !unary && (s->left == partial || s->right == partial)) {
        const double *increment = s->left == partial ? b : a;
        if (!increment || additions == ZX_REDUCE_STEPS ||
            (s->op != ZX_GUARD_ADD && !(s->op == ZX_GUARD_SUB && s->left == partial))) {
          return 0;
        }
        if (s->op == ZX_GUARD_SUB) {
          subtract |= 1u << additions;
        }
        increments[additions++] = increment;
        partial = ZX_TRACE_REGS + i;
        continue;
      }
      if (!a || !b) {
        return 0;
      }
      columns[count++] = (ZxColumn){s->op, a, b, rows[i]};
    }
    sources[ZX_TRACE_REGS + i] = rows[i];
  }
  const double *terms =
      !chain && term < ZX_TRACE_REGS + t->count ? sources[term] : NULL;
  if (chain ? !additions || partial != t->alias[sum] : !terms) {
    return 0;
  }
  ZxValue pending = {.type = ZX_VOID};
  ZxAccumulator total = {0}, previous = {0};
  if (wide != ZX_TRACE_REGS) {
    ZxValue *acc = sum < frame->nregisters ? frame->registers + sum
                                           : extra[sum - frame->nregisters];
    if (r->depth >= 504 || r->lua_debug_event || !zx_accumulator_start(*acc, &total)) {
      return 0;
    }
  }
  double value = destination ? 0 : v[sum], before = 0, last = 0, prior = 0;
  double x = state ? 0 : v[counter];
  unsigned completed = 0, limit = zx_trace_limit(primary);
  int take = filter && t->steps[fork].op == ZX_TRACE_TRUE;
  /* For an exact integer range entirely inside the bound we can form
     independent inputs. Keep the original first value, including -0. */
  int exact = !state && fabs(x) <= 0x1p52 && fabs(stride) <= 0x1p52 / ZX_TRACE_BATCH &&
              (int64_t)x == x && (int64_t)stride == stride &&
              (test->op == ZX_GUARD_LT ? stride > 0 && x + (limit - 1) * stride < end
                                       : stride < 0 && x + (limit - 1) * stride > end);
  while (completed < limit) {
    unsigned n = 0, room = limit - completed;
    if (room > ZX_REDUCE_WIDTH) {
      room = ZX_REDUCE_WIDTH;
    }
    if (exact) {
      input[0] = x;
      for (unsigned j = 1; j < room; ++j) {
        input[j] = x + j * stride;
      }
      n = room;
    } else if (state) {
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
    if (destination) {
      n = zx_reduce_append(destination, &pending, terms, filter, take, n);
      if (!n) {
        break;
      }
    } else if (wide == sum) {
      if (!zx_reduce_integers(terms, filter, take, n, update->op == ZX_GUARD_SUB,
                              &total, &previous)) {
        break;
      }
    } else if (chain) {
      /* Retire entire outer iterations in order. On widening, replay the
         group from its original header, including any earlier inner steps. */
      double next = value, old = value;
      for (unsigned j = 0; j < n; ++j) {
        old = next;
        for (unsigned m = 0; m < additions; ++m) {
          double delta = increments[m][j];
          next = (subtract & (1u << m)) ? next - delta : next + delta;
          if (!(fabs(next) <= 9007199254740991.0)) {
            goto done;
          }
        }
      }
      before = old;
      value = next;
    } else if (update->op >= ZX_TRACE_PLAIN) {
      /* Keep each rounding and the original operand order. IEEE arithmetic
         does not widen when the result leaves the exact integer range. */
      for (unsigned j = 0; j < n; ++j) {
        before = value;
        if (!filter || (filter[j] != 0) == take) {
          value = update->op == ZX_TRACE_PLAIN + 1 ? value - terms[j]
                  : update->left == sum            ? value + terms[j]
                                                   : terms[j] + value;
        }
      }
    } else {
      /* Floating point additions must stay ordered, including every
         intermediate widening check and the sign of a skipped zero. */
      double next = value, old = value;
      for (unsigned j = 0; j < n; ++j) {
        old = next;
        if (!filter || (filter[j] != 0) == take) {
          next = update->op == ZX_GUARD_SUB ? next - terms[j] : next + terms[j];
          if (!(fabs(next) <= 9007199254740991.0)) {
            goto done;
          }
        }
      }
      before = old;
      value = next;
    }
    prior = n > 1 ? input[n - 2] : last;
    last = input[n - 1];
    x = last + stride;
    completed += n;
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
  return primary->commit ? ZX_TRACE_COMMITTED : ZX_TRACE_REPLAY;
}
#endif
