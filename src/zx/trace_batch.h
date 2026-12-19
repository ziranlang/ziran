#ifndef ZIRAN_ZX_TRACE_BATCH_H
#define ZIRAN_ZX_TRACE_BATCH_H
#include "scalar_trace.h"
#include "guarded.h"
#include "trace_llvm.h"
#include <limits.h>
#include <stdlib.h>

/* Save only the instruction plan. Every entry still validates this frame's
   registers, callable identities, fields, iterators and captured cells. */
typedef struct ZxTraceSite {
  uint32_t function, top, tail, fork;
  ZxScalarTrace primary, other;
} ZxTraceSite;

static inline ZxHeap *zx_trace_container(const ZxFrame *frame, ZxValue **extra,
                                         unsigned id) {
  return id < frame->nregisters ? frame->registers[id].heap
                                : extra[id - frame->nregisters]->heap;
}

#ifdef ZX_TRACE_LLVM
/* Parsing a prefix has no visible effects. Unsupported input ends it before
   any later row is observed. Numeric values in map slots stay live. */
static unsigned zx_loop_rows(const ZxLoopCode *code, ZxTraceProjection projection,
                             ZxHeap *target, const ZxHeap *source, size_t cursor,
                             ZxValue **slots) {
  ZxTraceRow rows[ZX_TRACE_ROWS] = {0};
  double *numbers = (double *)(slots + ZX_TRACE_BATCH);
  size_t available = source->length - cursor;
  unsigned count = 0;
  while (count < code->lookahead && count < available) {
    const ZxTraceRow *row =
        zx_trace_row(rows, projection, source->items[cursor + count], target);
    if (!row) {
      break;
    }
    slots[count] = row->slot;
    numbers[count++] = row->number;
  }
  return count;
}

/* Resolve addresses only. Each iteration reads the latest value, even
   after an aliased write. No call, insertion or collection can relocate
   these slots. Never prefetch keys from an array the trace can modify. */
static unsigned zx_loop_slots(const ZxLoopCode *code, ZxHeap *target,
                              const ZxHeap *source, size_t cursor, ZxValue **slots) {
  int map = target->type == ZX_USERDATA;
  if (map ? target->items[2].type != ZX_VOID : code->map_only || target == source) {
    return 0;
  }
  ZxTraceMapSlot seen[ZX_TRACE_MAP_SLOTS] = {0};
  size_t available = source->length - cursor;
  unsigned count = 0;
  while (count < code->lookahead && count < available) {
    ZxValue key = source->items[cursor + count];
    if (key.type != ZX_NUMBER && !(map && key.type == ZX_STRING)) {
      break;
    }
    ZxValue *value = map ? zx_trace_map_slot(target, key, seen)
                         : zx_guard_element(target, key.number);
    if (!value || value->type != ZX_NUMBER) {
      break;
    }
    slots[count++] = value;
  }
  return count;
}
#endif

/* A map read followed by arithmetic and a write through the same iterator
   key needs a single address lookup. A missing key, a nonnumeric slot or
   a failed arithmetic guard ends the prefix before that write. The caller
   restores the final successful write for ordinary last-iteration replay. */
static inline int zx_trace_update_map(const ZxScalarTrace *t, ZxHeap *map,
                                      const ZxHeap *source, size_t cursor,
                                      unsigned limit, double *values,
                                      ZxTraceMapSlot *slots, ZxTraceRow *rows,
                                      ZxTraceWrite *undo, unsigned *iteration) {
  if (t->carried || t->forks || t->append || t->commit || map->type != ZX_USERDATA ||
      map->items[2].type != ZX_VOID || t->count != t->invariant + 3 ||
      t->element != ZX_TRACE_REGS + t->count - 1) {
    return 0;
  }
  unsigned input = ZX_TRACE_REGS + t->invariant;
  const ZxTraceStep *pull = t->steps + t->invariant, *load = pull + 1, *op = load + 1;
  if (t->row) {
    if (pull->op != ZX_TRACE_ROW || load->op != ZX_TRACE_ROW_GET) {
      return 0;
    }
  } else if (pull->op != ZX_TRACE_KEY_NEXT || t->key != input ||
             (load->op != ZX_GUARD_MAP_GET && load->op != ZX_GUARD_MAP_GET_DEFAULT &&
              load->op != ZX_GUARD_INDEX) ||
             load->left + 1u != t->store || load->right != input) {
    return 0;
  }
  int reverse = op->right == input + 1;
  unsigned operand = reverse ? op->left : op->right;
  if (op->op > ZX_GUARD_FLOOR_MOD || (!reverse && op->left != input + 1) ||
      operand > input || (operand == input && !t->row)) {
    return 0;
  }
  for (unsigned i = 0; i < t->invariant; ++i) {
    if (t->steps[i].op != ZX_TRACE_CONSTANT) {
      return 0;
    }
    values[ZX_TRACE_REGS + i] = zx_scalar_constant(t->steps[i].bits);
  }
  double amount = operand == input ? 0 : values[operand];
  size_t available = source->length - cursor;
  unsigned i = 0;
  for (; i < limit && i < available; ++i) {
    ZxValue key = source->items[cursor + i];
    ZxValue *slot;
    if (t->row) {
      const ZxTraceRow *row = zx_trace_row(rows, t->projection, key, map);
      if (!row) {
        break;
      }
      slot = row->slot;
      if (operand == input) {
        amount = row->number;
      }
    } else {
      if (key.type != ZX_NUMBER && key.type != ZX_STRING) {
        break;
      }
      slot = zx_trace_map_slot(map, key, slots);
      if (!slot || slot->type != ZX_NUMBER) {
        break;
      }
    }
    double current = slot->number, result;
    if (!zx_guard_number(op->op, reverse ? amount : current, reverse ? current : amount,
                         &result)) {
      break;
    }
    *undo = (ZxTraceWrite){slot, current, NULL};
    slot->number = result;
  }
  *iteration = i;
  return 1;
}

#include "trace_reduce.h"

/* Evaluate only scalar steps. Keep all changes private until an exact
   restart point is available, then box at most one integer per batch. */
static int zx_trace_wide(ZxRuntime *r, const ZxScalarTrace *primary,
                         const ZxScalarTrace *other, unsigned fork, ZxFrame *frame,
                         ZxValue **extra, double *v, unsigned id, ZxValue *state,
                         size_t cursor, size_t slot, unsigned *initial) {
  ZxValue *regs = frame->registers;
  ZxValue *acc = id < frame->nregisters ? regs + id : extra[id - frame->nregisters];
  ZxAccumulator total, previous;
  if (r->depth >= 504 || r->lua_debug_event || !zx_accumulator_start(*acc, &total) ||
      !zx_trace_reduction(primary, id) ||
      (fork < ZX_TRACE_STEPS && !zx_trace_reduction(other, id))) {
    return 0;
  }
  double next[ZX_TRACE_REGS], last[ZX_TRACE_REGS];
  unsigned iteration = 0, limit = zx_trace_limit(primary);
#ifdef ZX_TRACE_LLVM
  ZxLoopCompiler *compiler = zx_loop_compiler;
  ZxLoopCode *code = zx_loop_code(compiler, r, slot);
  if (code && code->wide.entry && code->wide_slot == id &&
      code->heat >= ZX_JIT_THRESHOLD) {
    ZxLoopOutput output = {.total = total};
    if (state) {
      output.input = state[0].heap->items + cursor;
      output.end = state[0].heap->items + state[0].heap->length;
    }
    iteration = loop_entry(code, 1)(v, last, &output);
    compiler->entries++;
    compiler->iterations += iteration;
    if (iteration <= !primary->commit) {
      code->heat = 0;
      return 0;
    }
    total = previous = output.total;
    if (!primary->commit) {
      /* Undo only the last exact term, including zero on a skipped arm. */
      zx_accumulate(&previous, -output.term);
    }
    goto done;
  }
  limit = zx_loop_trial(compiler, r, initial, limit, primary->commit);
#else
  (void)slot;
  (void)initial;
#endif
  for (; iteration < limit; ++iteration) {
    const ZxScalarTrace *t = primary;
    for (unsigned i = iteration ? t->invariant : 0; i < t->count; ++i) {
      const ZxTraceStep *s = t->steps + i;
      double *out = v + ZX_TRACE_REGS + i;
      if (s->op == ZX_TRACE_CONSTANT) {
        *out = zx_scalar_constant(s->bits);
      } else if (s->op == ZX_TRACE_TRUE || s->op == ZX_TRACE_FALSE) {
        if ((v[s->left] != 0) != (s->op == ZX_TRACE_TRUE)) {
          if (i != fork) {
            goto done;
          }
          t = other;
        }
      } else if (s->op == ZX_TRACE_NEXT) {
        if (!state || !zx_trace_next(state, cursor + iteration, out)) {
          goto done;
        }
      } else if (s->op == ZX_TRACE_NOT) {
        *out = !v[s->left];
      } else if (!zx_guard_number(s->op, v[s->left],
                                  zx_guard_unary(s->op) ? 0 : v[s->right], out)) {
        goto done;
      }
    }
    if (!zx_accumulator_step(&total, &previous, v[t->alias[id]])) {
      break;
    }
    for (unsigned j = 0; j < t->carried; ++j) {
      unsigned reg = t->carry[j];
      last[j] = v[reg];
      next[j] = v[t->alias[reg]];
    }
    for (unsigned j = 0; j < t->carried; ++j) {
      v[t->carry[j]] = next[j];
    }
    v[id] = 0;
  }
done:
  if (iteration <= !primary->commit) {
    return 0;
  }
#ifdef ZX_TRACE_LLVM
  zx_loop_heat(code, initial, iteration - !primary->commit);
#endif
  for (unsigned j = 0; j < primary->carried; ++j) {
    unsigned reg = primary->carry[j];
    if (reg != id) {
      ZxValue *value =
          reg < frame->nregisters ? regs + reg : extra[reg - frame->nregisters];
      value->number = primary->commit ? v[reg] : last[j];
    }
  }
  if (state) {
    /* Iterator batches always replay the last successful pull. */
    state[1].number = cursor + iteration - 1;
  }
  *acc = zx_accumulator_result(r, primary->commit ? total : previous);
  return primary->commit ? ZX_TRACE_COMMITTED : ZX_TRACE_REPLAY;
}

/* A counted search reads consecutive numeric slots until a comparison
   changes direction. The trace has already validated the
   table, captures and callee. Check the range once and keep the last complete
   iteration for ordinary execution, including its debug location and locals. */
static int zx_trace_scan(const ZxScalarTrace *t, ZxFrame *frame, ZxValue **extra,
                         const double *v) {
  if (t->carried != 1 || t->store || t->append || t->iterator || t->row || t->commit ||
      t->split || t->unrolled || !t->invariant || t->invariant > 2 || t->count != 8) {
    return 0;
  }
  unsigned id = t->carry[0], base = ZX_TRACE_REGS + t->invariant;
  const ZxTraceStep *s = t->steps + t->invariant;
  const ZxTraceStep *inc = t->steps + t->count - 1;
  if (id >= frame->nregisters || t->type[id] != ZX_NUMBER ||
      t->steps[0].op != ZX_TRACE_TRUE || t->steps[0].left >= ZX_TRACE_REGS ||
      t->steps[0].left == id || !v[t->steps[0].left] || s[0].op != ZX_GUARD_LE ||
      s[0].left != id || s[0].right >= ZX_TRACE_REGS || s[0].right == id ||
      s[1].op != ZX_TRACE_TRUE || s[1].left != base || s[2].op != ZX_TRACE_ITEM ||
      s[2].right != id || s[2].left >= ZX_TRACE_REGS ||
      t->type[s[2].left] != ZX_TABLE || s[3].left != base + 2 ||
      inc->op != ZX_TRACE_PLAIN || inc->left != id || inc->right >= ZX_TRACE_REGS ||
      inc->right == id || t->alias[id] != ZX_TRACE_REGS + t->count - 1) {
    return 0;
  }
  const ZxHeap *table = zx_trace_container(frame, extra, s[2].left);
  double first = v[id];
  unsigned n =
      zx_trace_scan_count(table, first, v[s->right], v[inc->right], zx_trace_limit(t));
  if (n < 2) {
    return 0;
  }
  const ZxValue *items = table->items + ((uint32_t)first - 1);
  unsigned i = 0;
  if (t->invariant == 2 && t->steps[1].op == ZX_TRACE_CONSTANT &&
      (s[3].op == ZX_GUARD_EQ || s[3].op == ZX_GUARD_NE) && s[3].right == base - 1 &&
      (s[4].op == ZX_TRACE_TRUE || s[4].op == ZX_TRACE_FALSE) &&
      s[4].left == base + 3) {
    double needle = zx_scalar_constant(t->steps[1].bits);
    int equal = (s[3].op == ZX_GUARD_EQ) == (s[4].op == ZX_TRACE_TRUE);
    while (i < n && items[i].type == ZX_NUMBER &&
           (items[i].number == needle) == equal) {
      ++i;
    }
  }
  if (i < 2) {
    return 0;
  }
  frame->registers[id].number = first + i - 1;
  return 1;
}

static int zx_trace_run(ZxRuntime *r, const ZxScalarTrace *primary, ZxFrame *frame,
                        const ZxScalarTrace *other, unsigned fork, size_t slot,
                        unsigned *initial) {
  const ZxScalarTrace *t = primary;
  ZxTraceBytes bytes = {0};
  double v[ZX_TRACE_REGS + ZX_TRACE_STEPS], next[ZX_TRACE_REGS];
  const ZxValue *keys[ZX_TRACE_STEPS];
  ZxValue *regs = frame->registers;
  ZxValue *extra[ZX_TRACE_EXTRA], defaults[ZX_TRACE_EXTRA];
  for (unsigned i = 0; i < t->globals; ++i) {
    const ZxTraceField *field = t->fields + i;
    extra[i] = zx_global(r, field->object, field->key);
  }
  for (unsigned i = t->globals; i < t->field_count; ++i) {
    const ZxTraceField *field = t->fields + i;
    if (field->kind == ZX_FIELD_DEFAULT) {
      defaults[i] = zx_number_bits(field->bits);
    }
    if (!zx_trace_field(extra, i, regs[field->object], r->program.strings[field->key],
                        field->kind, defaults + i)) {
      return 0;
    }
  }
  if ((t->cells && !zx_trace_cells(frame, t->cells, extra + t->globals)) ||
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
  unsigned wide = ZX_TRACE_REGS;
  for (unsigned i = 0; i < t->slots; ++i) {
    if (!t->type[i]) {
      continue;
    }
    const ZxValue *value =
        i < frame->nregisters ? regs + i : extra[i - frame->nregisters];
    if (t->type[i] == ZX_TRACE_INDEXABLE ? !zx_trace_indexable(*value)
        : t->type[i] == ZX_TRACE_SIZED   ? !zx_trace_sized(*value)
                                         : value->type != t->type[i]) {
      if (t->byte_source == i + 1 && zx_trace_borrow_bytes(*value, &bytes)) {
        continue;
      }
      if (wide == ZX_TRACE_REGS && t->type[i] == ZX_NUMBER &&
          value->type == ZX_USERDATA &&
          (i < frame->nregisters + t->globals || t->cells) && frame == r->frame &&
          !r->program.functions[frame->closure.heap->function].native) {
        wide = i;
        v[i] = 0;
        continue;
      }
      return 0;
    }
    if (t->type[i] == ZX_NUMBER || t->type[i] == ZX_BOOLEAN) {
      v[i] = value->number;
    }
  }
  if (bytes.data && wide == ZX_TRACE_REGS && zx_trace_byte_range(t)) {
    const ZxTraceStep *test = t->steps + t->invariant;
    zx_trace_check_range(&bytes, v[test->left], v[test->right]);
  }
  /* The delayed append must never hide a new element from the iterator.
     The source and destination remain fixed until the batch retires. */
  ZxHeap *destination =
      t->append ? zx_trace_container(frame, extra, t->append - 1) : NULL;
  if (state && destination == state[0].heap) {
    return 0;
  }
  for (unsigned i = 0; i < t->method_count; ++i) {
    const ZxTraceMethod *m = t->methods + i;
    if (m->marker == UINT32_MAX) {
      const ZxValue *fn =
          m->name == UINT32_MAX
              ? regs + m->object
              : zx_plain_field(regs[m->object], r->program.strings[m->name]);
      if (!fn ||
          !zx_call_binding(r, *fn, regs[m->object], m->id, m->receiver, m->arity)) {
        return 0;
      }
      continue;
    }
    if (!zx_bound_binding(r, regs[m->object], m->marker, m->name, m->id, m->captures,
                          m->receiver, m->prepend, m->arity)) {
      return 0;
    }
  }
  for (unsigned i = 0; i < t->map_method_count; ++i) {
    const ZxTraceMapMethod *method = t->map_methods + i;
    ZxValue object = method->object < frame->nregisters
                         ? regs[method->object]
                         : *extra[method->object - frame->nregisters];
    ZxValue same = method->same < frame->nregisters
                       ? regs[method->same]
                       : *extra[method->same - frame->nregisters];
    if (object.type != same.type || object.heap != same.heap ||
        !zx_trace_map_method(r, object, r->program.strings[method->name],
                             method->write)) {
      return 0;
    }
  }
  for (unsigned i = 0; i < t->callee_count; ++i) {
    const ZxTraceCallee *c = t->callees + i;
    if (!zx_numeric_binding(r, c->module, c->slot, c->id, c->captures)) {
      return 0;
    }
  }
  /* The ziran/lua entries must still be the exact natives the plan pinned;
     a rebound global replays in the interpreter. */
  for (unsigned i = 0; i < t->native_count; ++i) {
    const ZxTraceNative *n = t->natives + i;
    if (!zx_lua_entry_live(r, n->module, n->slot, n->native) ||
        zx_lua_entry_at(&r->program, n->module, n->slot) != (int)n->entry) {
      return 0;
    }
  }
  ZxValue mapping = zx_void();
  unsigned mapping_limit = ZX_TRACE_BATCH;
  if (t->mapping_count) {
    if (!state || !t->store || wide != ZX_TRACE_REGS || fork != ZX_TRACE_STEPS) {
      return 0;
    }
    for (unsigned i = 0; i < t->mapping_count; ++i) {
      const ZxTraceMapping *m = t->mappings + i;
      ZxValue object = m->object < frame->nregisters
                           ? regs[m->object]
                           : *extra[m->object - frame->nregisters];
      const ZxValue *globals = r->program.modules[m->module].globals;
      if (!globals || !zx_mapping_binding(r, globals[m->slot], object, m->write) ||
          (mapping.type != ZX_VOID &&
           (mapping.type != object.type || mapping.heap != object.heap))) {
        return 0;
      }
      mapping = object;
    }
    mapping_limit = zx_mapping_prefix(mapping, state[0].heap, cursor, ZX_TRACE_BATCH);
    if (mapping_limit < 2) {
      return 0;
    }
  }
  if (t->binding_count && !zx_trace_bindings(r, frame, t->bindings, t->binding_count)) {
    return 0;
  }
#ifdef ZX_TRACE_LLVM
  ZxLoopCompiler *compiler = zx_loop_compiler;
  ZxLoopCode *code = zx_loop_code(compiler, r, slot);
  if (code) {
    zx_loop_poll(compiler, code);
  }
  /* Wait for another entry before spending a compilation attempt. This also
     avoids compiling a long trace whose final batch exhausted the loop. */
  if (code && code->heat >= ZX_JIT_THRESHOLD && !code->attempted &&
      compiler->attempts < ZX_JIT_BUDGET) {
    zx_jit_compile(compiler, code, primary, other, fork);
  }
  int portable = !compiler || (code && code->attempted && !code->native.entry);
#else
  int portable = 1;
#endif
  if (!t->mapping_count && portable && fork == ZX_TRACE_STEPS &&
      wide == ZX_TRACE_REGS && zx_trace_scan(primary, frame, extra, v)) {
    return ZX_TRACE_REPLAY;
  }
  if (!t->mapping_count && portable && (primary->carried || destination) &&
      (primary->count <= ZX_REDUCE_STEPS || primary->unrolled)) {
    int reduced = zx_trace_columns(r, primary, other, fork, frame, extra, v, wide,
                                   state, cursor, destination);
    if (reduced) {
      return reduced;
    }
  }
  if (wide != ZX_TRACE_REGS) {
    return zx_trace_wide(r, primary, other, fork, frame, extra, v, wide, state, cursor,
                         slot, initial);
  }
#ifdef ZX_TRACE_LLVM
  if (code && code->native.entry && code->heat >= ZX_JIT_THRESHOLD) {
    double previous[6];
    ZxLoopOutput output = {.items = compiler->output};
    unsigned array = llvm_loop_array_source(t);
    if (array) {
      const ZxHeap *source = zx_trace_container(frame, extra, array - 1);
      if (!llvm_loop_array_input(&output, source)) {
        return 0;
      }
    } else if (t->store || t->row) {
      output.slots = compiler->output;
      ZxHeap *target = t->store ? zx_trace_container(frame, extra, t->store - 1) : NULL;
      output.capacity =
          t->row ? zx_loop_rows(code, t->projection, target, state[0].heap, cursor,
                                output.slots)
                 : zx_loop_slots(code, target, state[0].heap, cursor, output.slots);
      if (output.capacity > mapping_limit) {
        output.capacity = mapping_limit;
      }
      if (!output.capacity) {
        return 0;
      }
    } else if (state) {
      const ZxHeap *source = state[0].heap;
      output.input = source->items + cursor;
      output.end = source->items + source->length;
    }
    if (destination) {
      size_t limit =
          destination->capacity < UINT32_MAX ? destination->capacity : UINT32_MAX;
      if (destination->data || destination->array_prototype ||
          destination->length >= limit) {
        return 0;
      }
      size_t room = limit - destination->length;
      output.capacity = room < ZX_TRACE_BATCH ? (uint32_t)room : ZX_TRACE_BATCH;
    }
    unsigned completed = loop_entry(code, 0)(v, previous, &output);
    compiler->entries++;
    compiler->iterations += completed;
    if (t->store || t->row) {
      /* Stop speculating far ahead of an arithmetic guard that keeps
         failing. Grow back to a full batch after successful entries. */
      if (completed < output.capacity) {
        code->lookahead = completed < 16 ? 16 : completed;
      } else if (completed == code->lookahead) {
        code->lookahead =
            completed < ZX_TRACE_BATCH / 2 ? completed * 2 : ZX_TRACE_BATCH;
      }
    }
    /* A side exit can retire no work, including when its only iteration
       must be replayed. Requalify the existing page through successful
       scalar batches before speculating again on the current inputs. */
    if (!completed || (!t->commit && completed == 1)) {
      code->heat = 0;
    }
    if (!completed) {
      return 0;
    }
    if (state) {
      state[1].number = cursor + completed - 1;
    }
    if (t->store) {
      output.slots[completed - 1]->number = output.overwritten;
    }
    /* The shared plan excludes every read of the destination, so all
       retired appends are visible together before the next safepoint. */
    for (unsigned i = 0; i < output.previous; i++) {
      destination->items[destination->length++] =
          (ZxValue){ZX_NUMBER, .number = output.items[i]};
    }
    for (unsigned j = 0; j < t->carried; j++) {
      unsigned id = t->carry[j];
      ZxValue *value =
          id < frame->nregisters ? regs + id : extra[id - frame->nregisters];
      value->number = t->commit ? v[id] : previous[j];
    }
    if (mapping.type != ZX_VOID) {
      zx_mapping_finish(mapping);
    }
    return t->commit ? ZX_TRACE_COMMITTED : (completed > 1 ? ZX_TRACE_REPLAY : 0);
  }
#else
  (void)slot;
  (void)initial;
#endif
  ZxTraceMapSlot slots[ZX_TRACE_MAP_SLOTS];
  ZxTraceMapSlot *cache = NULL;
  ZxTraceWords words;
  ZxTraceRow rows[ZX_TRACE_ROWS];
  const ZxTraceRow *row = NULL;
  ZxHeap *row_target = NULL;
  if (t->row) {
    memset(rows, 0, sizeof rows);
    if (t->store) {
      row_target = zx_trace_container(frame, extra, t->store - 1);
    }
  }
  if (!t->split && t->store && zx_trace_boxed_key(t, t->key)) {
    memset(slots, 0, sizeof slots);
    cache = slots;
  }
  ZxTraceWrite undo = {0};
  ZxValue pending = {.type = ZX_VOID};
  double last[ZX_TRACE_EXTRA];
  unsigned iteration = 0;
  unsigned limit = zx_trace_limit(primary);
  if (limit > mapping_limit) {
    limit = mapping_limit;
  }
#ifdef ZX_TRACE_LLVM
  limit = zx_loop_trial(compiler, r, initial, limit, primary->commit);
#endif
  if (state && t->store &&
      zx_trace_update_map(t, zx_trace_container(frame, extra, t->store - 1),
                          state[0].heap, cursor, limit, v, cache, rows, &undo,
                          &iteration)) {
    goto done;
  }
  for (; iteration < limit; ++iteration) {
    t = primary;
    const ZxTraceStep *write = NULL;
    for (unsigned i = iteration ? t->invariant : 0; i < t->count; ++i) {
      const ZxTraceStep *s = &t->steps[i];
      if (i == fork) {
        if ((v[s->left] != 0) != (s->op == ZX_TRACE_TRUE)) {
          t = other;
        }
        continue;
      }
      double *out = &v[ZX_TRACE_REGS + i];
      switch (s->op) {
        /* A constant selector lets the C compiler inline the arithmetic and
           its exact guard without a second dispatch through zx_guard_number. */
#define ZX_NUMBER_STEP(selector)                                                       \
  case selector:                                                                       \
    if (!zx_guard_number(selector, v[s->left], v[s->right], out)) {                    \
      goto done;                                                                       \
    }                                                                                  \
    break
        ZX_NUMBER_STEP(ZX_GUARD_ADD);
        ZX_NUMBER_STEP(ZX_GUARD_SUB);
        ZX_NUMBER_STEP(ZX_GUARD_MUL);
        ZX_NUMBER_STEP(ZX_GUARD_FLOOR_MOD);
        ZX_NUMBER_STEP(ZX_GUARD_FLOOR_DIV);
        ZX_NUMBER_STEP(ZX_GUARD_DIV);
        ZX_NUMBER_STEP(ZX_GUARD_LT);
        ZX_NUMBER_STEP(ZX_GUARD_LE);
        ZX_NUMBER_STEP(ZX_GUARD_GT);
        ZX_NUMBER_STEP(ZX_GUARD_GE);
        ZX_NUMBER_STEP(ZX_GUARD_EQ);
        ZX_NUMBER_STEP(ZX_GUARD_NE);
        ZX_NUMBER_STEP(ZX_GUARD_TRUTH);
        ZX_NUMBER_STEP(ZX_TRACE_PLAIN + 0);
        ZX_NUMBER_STEP(ZX_TRACE_PLAIN + 1);
        ZX_NUMBER_STEP(ZX_TRACE_PLAIN + 2);
        ZX_NUMBER_STEP(ZX_TRACE_PLAIN + 3);
#undef ZX_NUMBER_STEP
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
      case ZX_TRACE_ROW:
        if (!state || cursor + iteration >= state[0].heap->length ||
            !(row =
                  zx_trace_row(rows, t->projection,
                               state[0].heap->items[cursor + iteration], row_target))) {
          goto done;
        }
        *out = row->number;
        break;
      case ZX_TRACE_ROW_GET:
        *out = row->slot->number;
        break;
      case ZX_TRACE_I32:
      case ZX_TRACE_TYPED_STEP:
      case ZX_TRACE_TYPED_CMP: {
        /* Typed scalar steps. The plan whitelisted the portable results;
           only the dynamic error edges remain to replay. */
        unsigned type = (unsigned)s->bits & 255;
        unsigned v3 = ((unsigned)s->bits >> 8) & 255;
        unsigned mode = (unsigned)s->bits >> 16;
        if (s->op == ZX_TRACE_TYPED_CMP) {
          ZxValue flag =
              zx_typed_compare(type, v3, (ZxValue){ZX_NUMBER, .number = v[s->left]},
                               (ZxValue){ZX_NUMBER, .number = v[s->right]});
          if (flag.type != ZX_BOOLEAN) {
            goto done;
          }
          *out = flag.number;
          break;
        }
        if (type == ZX01_I32 &&
            (v3 == ZX01_SDIV || v3 == ZX01_UDIV || v3 == ZX01_SREM ||
             v3 == ZX01_UREM) &&
            !(uint32_t)v[s->right]) {
          goto done;
        }
        if (s->op == ZX_TRACE_I32 && v3 == ZX01_CONVERT && mode >= 5) {
          double value = trunc(v[s->left]);
          if (!(mode == 5 ? value >= -0x1p31 && value < 0x1p31
                          : value >= 0 && value < 0x1p32)) {
            goto done;
          }
        }
        ZxValue computed =
            s->op == ZX_TRACE_I32
                ? zx_i32(v3, mode, (ZxValue){ZX_NUMBER, .number = v[s->left]},
                         (ZxValue){ZX_NUMBER, .number = v[s->right]})
                : zx_typed(type, v3, (ZxValue){ZX_NUMBER, .number = v[s->left]},
                           (ZxValue){ZX_NUMBER, .number = v[s->right]});
        if (computed.type != ZX_NUMBER && computed.type != ZX_BOOLEAN) {
          goto done;
        }
        *out = computed.number;
        break;
      }
      case ZX_TRACE_TYPED_CONV: {
        unsigned mode = (unsigned)s->bits & 255;
        unsigned from = ((unsigned)s->bits >> 8) & 255;
        unsigned to = (unsigned)s->bits >> 16;
        if (mode == 5 || mode == 6) {
          double value = trunc(v[s->left]);
          if (to == ZX01_I32) {
            if (!(mode == 5 ? value >= -0x1p31 && value < 0x1p31
                            : value >= 0 && value < 0x1p32)) {
              goto done;
            }
          } else if (!(mode == 5 ? value >= -0x1p63 && value < 0x1p63
                                 : value >= 0 && value < 0x1p64)) {
            goto done;
          }
        }
        ZxValue converted = zx_typed_convert(
            mode, from, to, (ZxValue){ZX_NUMBER, .number = v[s->left]});
        if (converted.type != ZX_NUMBER) {
          goto done;
        }
        *out = converted.number;
        break;
      }
      case ZX_TRACE_MEM_LOAD: {
        /* Linear memory: the block identity is read live every step, so a
           grown or moved block between plan and batch stays correct; an
           out-of-range address replays in the interpreter. */
        static const unsigned char widths[ZX_LOAD_VALUE + 1] = {
            [ZX_LOAD_U8] = 1,  [ZX_LOAD_S8] = 1,      [ZX_LOAD_U16] = 2,
            [ZX_LOAD_S16] = 2, [ZX_LOAD_I32] = 4,     [ZX_LOAD_F32] = 4,
            [ZX_LOAD_F64] = 8, [ZX_LOAD_POINTER] = 4, [ZX_LOAD_VALUE] = 4};
        uint32_t at = (uint32_t)v[s->left];
        unsigned width =
            s->bits < sizeof widths && widths[s->bits] ? widths[s->bits] : 0;
        if (!width || at >= r->memory.size || width > r->memory.size - at) {
          goto done;
        }
        ZxValue loaded = zx_typed_load(r, (unsigned)s->bits,
                                       (ZxValue){ZX_NUMBER, .number = v[s->left]});
        if (loaded.type != ZX_NUMBER) {
          goto done;
        }
        *out = loaded.number;
        break;
      }
      case ZX_TRACE_MEM_STORE: {
        static const unsigned char widths[ZX_STORE_VALUE + 1] = {
            [ZX_STORE_I8] = 1,   [ZX_STORE_I16] = 2, [ZX_STORE_I32] = 4,
            [ZX_STORE_F32] = 4,  [ZX_STORE_F64] = 8, [ZX_STORE_POINTER] = 8,
            [ZX_STORE_VALUE] = 4};
        uint32_t at = (uint32_t)v[s->left];
        unsigned width =
            s->bits < sizeof widths && widths[s->bits] ? widths[s->bits] : 0;
        if (!width || at >= r->memory.size || width > r->memory.size - at) {
          goto done;
        }
        write = s;
        break;
      }
      case ZX_TRACE_SPLIT:
        if (!zx_trace_words(&words, *keys[s->left - ZX_TRACE_REGS], s->bits)) {
          goto done;
        }
        break;
      case ZX_TRACE_WORD:
        if (!(keys[i] = zx_trace_word(&words, v[s->right]))) {
          goto done;
        }
        break;
      case ZX_TRACE_INT:
        if (!zx_plain_int(*keys[s->left - ZX_TRACE_REGS], out)) {
          goto done;
        }
        break;
      case ZX_TRACE_KEY_NEXT:
        if (!state ||
            !(keys[i] = zx_trace_key_at(
                  state[0].heap, (ZxValue){ZX_NUMBER, .number = cursor + iteration}))) {
          goto done;
        }
        break;
      case ZX_TRACE_KEY_AT:
      case ZX_TRACE_INDEX_LENGTH:
      case ZX_GUARD_INDEX:
      case ZX_GUARD_MAP_GET:
      case ZX_GUARD_MAP_GET_DEFAULT: {
        ZxValue key = zx_trace_boxed_key(t, s->right)
                          ? *keys[s->right - ZX_TRACE_REGS]
                          : (ZxValue){ZX_NUMBER, .number = v[s->right]};
        ZxHeap *h = zx_trace_container(frame, extra, s->left);
        if (s->op == ZX_TRACE_KEY_AT) {
          if (!(keys[i] = zx_trace_key_at(h, key))) {
            goto done;
          }
        } else if (s->op == ZX_GUARD_INDEX || s->op == ZX_TRACE_INDEX_LENGTH) {
          if (!zx_trace_index(h, key, s->op == ZX_TRACE_INDEX_LENGTH, out)) {
            goto done;
          }
        } else if (!zx_trace_get(h, key, s->op == ZX_GUARD_MAP_GET_DEFAULT, s->bits,
                                 out, t->store == s->left + 1u ? cache : NULL)) {
          goto done;
        }
        break;
      }
      case ZX_TRACE_NEXT:
        if (!state || !zx_trace_next(state, cursor + iteration, out)) {
          goto done;
        }
        break;
      case ZX_TRACE_JS_ITEM:
        if (bytes.data
                ? !zx_trace_read_byte(&bytes, v[s->right], out)
                : v[s->right] < 0 || !zx_guard_numeric_element(
                                         zx_trace_container(frame, extra, s->left),
                                         v[s->right], out)) {
          goto done;
        }
        break;
      case ZX_TRACE_LEN:
        if (!zx_trace_length(zx_trace_container(frame, extra, s->left), out)) {
          goto done;
        }
        break;
      case ZX_TRACE_ITEM:
        if (!zx_trace_item(zx_trace_container(frame, extra, s->left), v[s->right],
                           out)) {
          goto done;
        }
        break;
      default:
        if (!zx_guard_number(s->op, v[s->left], v[s->right], out)) {
          goto done;
        }
      }
    }
    if (t->append) {
      ZxValue item =
          t->element == 255 ? zx_void() : (ZxValue){ZX_NUMBER, .number = v[t->element]};
      if (!zx_trace_append(destination, &pending, item)) {
        break;
      }
    }
    if (row_target) {
      undo = (ZxTraceWrite){row->slot, row->slot->number, NULL};
      row->slot->number = v[t->element];
    } else if (t->store) {
      ZxHeap *h = zx_trace_container(frame, extra, t->store - 1);
      if (zx_trace_boxed_key(t, t->key)
              ? !zx_trace_key_store(h, *keys[t->key - ZX_TRACE_REGS], v[t->element],
                                    &undo, cache)
              : !zx_trace_store(h, v[t->key], v[t->element], &undo)) {
        break;
      }
    }
    if (write) {
      zx_typed_store(r, (unsigned)write->bits,
                     (ZxValue){ZX_NUMBER, .number = v[write->left]},
                     (ZxValue){ZX_NUMBER, .number = v[write->right]});
    }
    /* Parallel copy. The previous state is exactly the restart point. */
    for (unsigned j = 0; j < t->carried; ++j) {
      unsigned id = t->carry[j];
      next[j] = v[t->alias[id]];
      if (t->commit) {
        continue;
      }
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
#ifdef ZX_TRACE_LLVM
  if (iteration) {
    zx_loop_heat(code, initial, iteration - !primary->commit);
  }
#endif
  if (primary->commit) {
    for (unsigned j = 0; j < primary->carried; ++j) {
      unsigned id = primary->carry[j];
      regs[id].number = v[id];
    }
    return iteration ? ZX_TRACE_COMMITTED : 0;
  }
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
  if (mapping.type != ZX_VOID) {
    zx_mapping_finish(mapping);
  }
  return iteration > 1 ? ZX_TRACE_REPLAY : 0;
}

static size_t zx_trace_slot(ZxRuntime *r, unsigned function, unsigned tail) {
  return (function * 31u + tail) % (sizeof r->trace_sites / sizeof *r->trace_sites);
}

static int zx_trace_site_matches(const ZxTraceSite *site, unsigned function,
                                 unsigned top, unsigned tail) {
  return site && site->function == function && site->top == top && site->tail == tail;
}

/* Plans contain instruction and binding descriptors, never borrowed guest
   pointers. Equality only deduplicates cache storage; every execution still
   passes zx_trace_run's live guards, including method and callee identities. */
static int zx_trace_site_plan(const ZxTraceSite *site, unsigned fork,
                              const ZxScalarTrace *primary,
                              const ZxScalarTrace *other) {
  return site->fork == fork && !memcmp(&site->primary, primary, sizeof *primary) &&
         (fork == ZX_TRACE_STEPS || !memcmp(&site->other, other, sizeof *other));
}

static size_t zx_trace_cache_store(ZxRuntime *r, unsigned function, unsigned top,
                                   unsigned tail, const ZxScalarTrace *primary,
                                   const ZxScalarTrace *other, unsigned fork,
                                   unsigned initial) {
#ifndef ZX_TRACE_LLVM
  (void)initial;
#endif
  size_t count = sizeof r->trace_sites / sizeof *r->trace_sites;
  size_t first = zx_trace_slot(r, function, tail), slot = SIZE_MAX;
  for (size_t i = 0; i < count; ++i) {
    size_t candidate = (first + i) % count;
    ZxTraceSite *site = r->trace_sites[candidate];
    if (zx_trace_site_matches(site, function, top, tail) &&
        zx_trace_site_plan(site, fork, primary, other)) {
#ifdef ZX_TRACE_LLVM
      if (zx_loop_compiler && zx_loop_compiler->runtime == r) {
        zx_loop_heat(zx_loop_compiler->slots + candidate, NULL, initial);
      }
#endif
      return candidate;
    }
    if (!site && slot == SIZE_MAX) {
      slot = candidate;
    }
  }
  /* Keep alternate live bindings in the existing bounded cache. Only a full
     cache evicts the hashed slot; its code and pending job retire together. */
  if (slot == SIZE_MAX) {
    slot = first;
  }
  ZxTraceSite *site = r->trace_sites[slot];
#ifdef ZX_TRACE_LLVM
  ZxLoopCompiler *compiler = zx_loop_compiler;
  if (site && compiler && compiler->runtime == r && compiler->worker->diagnostic &&
      compiler->slots[slot].pending) {
    fprintf(stderr,
            "ZX01 LLVM replacement site=%zu old_function=%u function=%u "
            "old_top=%u top=%u old_tail=%u tail=%u same_plan=0 "
            "old_callees=%u callees=%u old_methods=%u methods=%u "
            "old_callee=%u callee=%u old_method=%u method=%u\n",
            slot, site->function, function, site->top, top, site->tail, tail,
            site->primary.callee_count, primary->callee_count,
            site->primary.method_count, primary->method_count,
            site->primary.callee_count ? site->primary.callees[0].id : UINT_MAX,
            primary->callee_count ? primary->callees[0].id : UINT_MAX,
            site->primary.method_count ? site->primary.methods[0].id : UINT_MAX,
            primary->method_count ? primary->methods[0].id : UINT_MAX);
  }
#endif
  if (!site) {
    site = malloc(sizeof *site);
    if (!site) {
      zx_error("out of memory");
    }
    r->allocation_bytes += sizeof *site;
    r->trace_sites[slot] = site;
  }
#ifdef ZX_TRACE_LLVM
  zx_jit_retire(r, slot);
  if (compiler && compiler->runtime == r) {
    compiler->slots[slot].heat = initial;
  }
#endif
  site->function = function;
  site->top = top;
  site->tail = tail;
  site->primary = *primary;
  site->fork = fork;
  if (fork < ZX_TRACE_STEPS) {
    site->other = *other;
  }
  return slot;
}

static inline int zx_trace_enter(ZxRuntime *r, ZxFrame *frame, unsigned function,
                                 unsigned top, unsigned tail) {
  if (r->lua_debug_event) {
    return 0;
  }
  size_t count = sizeof r->trace_sites / sizeof *r->trace_sites;
  size_t first = zx_trace_slot(r, function, tail);
  for (size_t i = 0; i < count; ++i) {
    size_t slot = (first + i) % count;
    ZxTraceSite *site = r->trace_sites[slot];
    if (zx_trace_site_matches(site, function, top, tail) && site->primary.commit &&
        zx_trace_run(r, &site->primary, frame, &site->other, site->fork, slot, NULL)) {
      return 1;
    }
  }
  return 0;
}

static int zx_trace_batch(ZxRuntime *r, ZxFrame *frame, unsigned top, unsigned tail) {
  const ZxFunction *fn = &r->program.functions[frame->closure.heap->function];
  if (fn->registers != frame->nregisters || fn->registers > ZX_TRACE_REGS ||
      tail - top >
          (fn->result == ZX_RESULT_PACK ? ZX_TRACE_LUA_SPAN : ZX_TRACE_STEPS)) {
    return 0;
  }
  unsigned function = frame->closure.heap->function;
  size_t count = sizeof r->trace_sites / sizeof *r->trace_sites;
  size_t first = zx_trace_slot(r, function, tail);
  unsigned found = 0, dynamic = 0;
  for (size_t i = 0; i < count; ++i) {
    size_t slot = (first + i) % count;
    ZxTraceSite *site = r->trace_sites[slot];
    if (!zx_trace_site_matches(site, function, top, tail)) {
      continue;
    }
    int result =
        zx_trace_run(r, &site->primary, frame, &site->other, site->fork, slot, NULL);
    if (result) {
      return result;
    }
    found = 1;
    dynamic |= site->primary.sampled || site->primary.forks ||
               site->primary.callee_count || site->primary.method_count;
  }
  /* Instruction-only map plans need no rebuild after a receiver, method or
     alias guard misses. Sampled bounds and live call bindings can need a new
     variant, after all retained variants have passed their full entry guards. */
  if (found && !dynamic) {
    return 0;
  }
  ZxScalarTrace t, other;
  for (unsigned reverse = 0;; reverse = ~0u) {
    if (!zx_trace_plan(&t, &r->program, fn, top, tail, reverse, frame->registers)) {
      return 0;
    }
    unsigned fork = zx_trace_fork(&t, &other, &r->program, fn, top, tail, reverse);
    t.byte_source = zx_trace_byte_source(&t, fork);
    t.commit = zx_trace_can_commit(&t, fn, top);
    /* Replaying a completed iteration would repeat its memory mutation.
       A fork can also choose an arm with a different write. */
    if (!t.commit &&
        (t.memory_store || (fork != ZX_TRACE_STEPS && other.memory_store))) {
      return 0;
    }
    unsigned initial = 0;
    int result = zx_trace_run(r, &t, frame, &other, fork, SIZE_MAX, &initial);
    if (result) {
      zx_trace_cache_store(r, function, top, tail, &t, &other, fork, initial);
      return result;
    }
    if (reverse || !t.forks) {
      return 0;
    }
  }
}
#endif
