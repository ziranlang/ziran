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
  for (unsigned i = 0; i < frame->nregisters; ++i) {
    if (!t->type[i]) {
      continue;
    }
    if (regs[i].type != t->type[i]) {
      return 0;
    }
    if (t->type[i] == ZX_NUMBER || t->type[i] == ZX_BOOLEAN) {
      v[i] = regs[i].number;
    }
  }
  if (t->callee &&
      !zx_numeric_binding(r, t->module, t->slot, t->callee - 1, t->captures)) {
    return 0;
  }
  if (t->binding_count && !zx_trace_bindings(r, frame, t->bindings, t->binding_count)) {
    return 0;
  }
  ZxScalarTrace other;
  unsigned fork = zx_trace_fork(t, &other, &r->program, fn, top, tail, reverse);
  ZxTraceWrite undo = {0};
  double pending = 0;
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
      regs[id].number = v[id];
    }
    for (unsigned j = 0; j < t->carried; ++j) {
      v[t->carry[j]] = next[j];
    }
  }
done:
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
  if (zx_trace_plan(&t, &r->program, fn, top, tail, 0)) {
    if (zx_trace_run(r, &t, frame, fn, top, tail, 0)) {
      return 1;
    }
    if (t.forks) {
      return zx_trace_plan(&t, &r->program, fn, top, tail, ~0u) &&
             zx_trace_run(r, &t, frame, fn, top, tail, ~0u);
    }
  }
  return 0;
}
#endif
