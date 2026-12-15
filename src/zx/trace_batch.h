#ifndef ZIRAN_ZX_TRACE_BATCH_H
#define ZIRAN_ZX_TRACE_BATCH_H
#include "scalar_trace.h"
#include "guarded.h"

static int zx_trace_run(ZxRuntime *r, const ZxScalarTrace *primary, ZxFrame *frame,
                        const ZxFunction *fn, unsigned top, unsigned tail,
                        unsigned reverse) {
  const ZxScalarTrace *t = primary;
  double v[ZX_TRACE_REGS + ZX_TRACE_STEPS], next[ZX_TRACE_REGS];
  ZxValue *regs = frame->registers;
  ZxValue *extra[ZX_TRACE_EXTRA], defaults[ZX_TRACE_EXTRA];
  for (unsigned i = 0; i < t->field_count; ++i) {
    const ZxTraceField *field = t->fields + i;
    if (field->kind == ZX_FIELD_DEFAULT) {
      defaults[i] = zx_literal_number(field->bits);
    }
    if (!zx_trace_field(extra, i, regs[field->object], r->program.strings[field->key],
                        field->kind, defaults + i)) {
      return 0;
    }
  }
  if ((t->cells && !zx_trace_cells(frame, t->cells, extra)) ||
      (t->missing && regs[t->missing - 1].type != ZX_VOID) ||
      (t->length_name && !zx_trace_length_name(regs[t->length_name - 1]))) {
    return 0;
  }
  ZxValue *state = NULL;
  size_t cursor = 0;
  if (t->iterator) {
    state = zx_iterator_values(r, regs[t->next - 1], regs[t->iterator - 1]);
    if (!state) {
      return 0;
    }
    cursor = (size_t)state[1].number;
  }
  for (unsigned i = 0; i < t->slots; ++i) {
    if (!t->type[i]) {
      continue;
    }
    const ZxValue *value =
        i < frame->nregisters ? regs + i : extra[i - frame->nregisters];
    if (t->type[i] == ZX_TRACE_INDEXABLE ? !zx_trace_indexable(*value)
                                         : value->type != t->type[i]) {
      return 0;
    }
    if (t->type[i] == ZX_NUMBER || t->type[i] == ZX_BOOLEAN) {
      v[i] = value->number;
    }
  }
  if (t->bound) {
    if (!zx_bound_binding(r, regs[t->bound - 1], t->marker, t->name, t->callee - 1,
                          t->captures, t->receiver, t->prepend)) {
      return 0;
    }
  } else if (t->callee &&
             !zx_numeric_binding(r, t->module, t->slot, t->callee - 1, t->captures)) {
    return 0;
  }
  if (t->binding_count && !zx_trace_bindings(r, frame, t->bindings, t->binding_count)) {
    return 0;
  }
  ZxScalarTrace other;
  unsigned fork = zx_trace_fork(t, &other, &r->program, fn, top, tail, reverse);
  ZxTraceWrite undo = {0};
  double pending = 0, last[ZX_TRACE_EXTRA];
  unsigned iteration = 0;
  for (; iteration < ZX_TRACE_BATCH; ++iteration) {
    t = primary;
    for (unsigned i = 0; i < t->count; ++i) {
      const ZxTraceStep *s = &t->steps[i];
      if (i == fork) {
        if ((v[s->left] != 0) != (s->op == ZX_TRACE_TRUE)) {
          t = &other;
        }
        continue;
      }
      double *out = &v[ZX_TRACE_REGS + i];
      switch (s->op) {
      case ZX_TRACE_CONSTANT:
        memcpy(out, &s->bits, sizeof *out);
        break;
      case ZX_TRACE_TRUE:
        if (!v[s->left]) {
          goto done;
        }
        break;
      case ZX_TRACE_FALSE:
        if (v[s->left]) {
          goto done;
        }
        break;
      case ZX_TRACE_NOT:
        *out = !v[s->left];
        break;
      case ZX_TRACE_NEXT:
        if (!state || !zx_trace_next(state, cursor + iteration, out)) {
          goto done;
        }
        break;
      case ZX_TRACE_JS_ITEM:
        if (v[s->right] < 0 ||
            !zx_guard_numeric_element(regs[s->left].heap, v[s->right], out)) {
          goto done;
        }
        break;
      case ZX_TRACE_LEN:
        if (!zx_trace_length(regs[s->left].heap, out)) {
          goto done;
        }
        break;
      case ZX_TRACE_ITEM:
        if (!zx_trace_item(regs[s->left].heap, v[s->right], out)) {
          goto done;
        }
        break;
      case ZX_TRACE_BYTE:
        if (!zx_trace_byte(regs[s->left].heap, v[s->right], out)) {
          goto done;
        }
        break;
      case ZX_TRACE_XOR:
        if (!zx_trace_xor(v[s->left], v[s->right], out)) {
          goto done;
        }
        break;
      case ZX_TRACE_FLOOR:
        *out = floor(v[s->left]);
        break;
      case ZX_TRACE_INDEX_LENGTH:
        if (!zx_index_length(regs[s->left].heap, v[s->right], out)) {
          goto done;
        }
        break;
      case ZX_GUARD_INDEX:
        if (!zx_guard_numeric_element(regs[s->left].heap, v[s->right], out)) {
          goto done;
        }
        break;
      default:
        if (!zx_guard_number(s->op, v[s->left], v[s->right], out)) {
          goto done;
        }
      }
    }
    if (t->append && !zx_trace_append(regs[t->append - 1].heap, &pending, v[t->element],
                                      iteration)) {
      break;
    }
    if (t->store &&
        !zx_trace_store(regs[t->store - 1].heap, v[t->key], v[t->element], &undo)) {
      break;
    }
    /* Parallel copy. The previous state is exactly the restart point. */
    for (unsigned j = 0; j < t->carried; ++j) {
      unsigned id = t->carry[j];
      next[j] = v[t->alias[id]];
      if (id < frame->nregisters) {
        regs[id].number = v[id];
      } else {
        last[id - frame->nregisters] = v[id];
      }
    }
    for (unsigned j = 0; j < t->carried; ++j) {
      v[t->carry[j]] = next[j];
    }
  }
done:
  if (state && iteration) {
    state[1].number = cursor + iteration - 1;
  }
  if (iteration && (t->field_count || t->cells)) {
    for (unsigned j = 0; j < t->carried; ++j) {
      unsigned id = t->carry[j];
      if (id >= frame->nregisters) {
        unsigned cell = id - frame->nregisters;
        extra[cell]->number = last[cell];
      }
    }
  }
  zx_trace_restore(undo);
  return iteration > 1;
}

static int zx_trace_batch(ZxRuntime *r, ZxFrame *frame, unsigned top, unsigned tail) {
  const ZxFunction *fn = &r->program.functions[frame->closure.heap->function];
  if (fn->registers != frame->nregisters || fn->registers > ZX_TRACE_REGS ||
      tail - top > ZX_TRACE_STEPS) {
    return 0;
  }
  ZxScalarTrace t;
  if (zx_trace_plan(&t, &r->program, fn, top, tail, 0, frame->registers)) {
    if (zx_trace_run(r, &t, frame, fn, top, tail, 0)) {
      return 1;
    }
    if (t.forks) {
      return zx_trace_plan(&t, &r->program, fn, top, tail, ~0u, frame->registers) &&
             zx_trace_run(r, &t, frame, fn, top, tail, ~0u);
    }
  }
  return 0;
}
#endif
