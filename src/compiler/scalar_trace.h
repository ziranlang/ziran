#ifndef ZIRAN_COMPILER_SCALAR_TRACE_H
#define ZIRAN_COMPILER_SCALAR_TRACE_H
#include "../zx/scalar_trace.h"

static void trace_reference(FILE *out, const ZxProgram *p, const ZxFunction *f,
                            const Registers *regs, unsigned id) {
  if (id < f->registers) {
    reference(out, p, f, regs, 'R', id);
  } else {
    fprintf(out, "(*extra[%u])", id - f->registers);
  }
}

static void emit_trace_key(FILE *out, const ZxScalarTrace *t, unsigned key) {
  if (zx_trace_boxed_key(t, key)) {
    fprintf(out, "*t%u", key);
  } else {
    fprintf(out, "(ZxValue){ZX_NUMBER, .number=t%u}", key);
  }
}

static void emit_trace_steps(FILE *out, const ZxScalarTrace *t, unsigned start,
                             unsigned end) {
  for (unsigned i = start; i < end; ++i) {
    const ZxTraceStep *s = t->steps + i;
    unsigned dst = ZX_TRACE_REGS + i;
    if (s->op == ZX_TRACE_CONSTANT) {
      fprintf(out,
              "      double t%u = zx_scalar_constant(UINT64_C(0x%016" PRIx64 "));\n",
              dst, s->bits);
    } else if (s->op == ZX_TRACE_NOT) {
      fprintf(out, "      double t%u = !t%u;\n", dst, s->left);
    } else if (s->op == ZX_TRACE_ROW) {
      ZxTraceProjection p = t->projection;
      fprintf(out,
              "      if (cursor + batch >= state[0].heap->length) break;\n"
              "      const ZxTraceRow *row = zx_trace_row(rows,"
              "(ZxTraceProjection){%d,%d,%d},state[0].heap->items[cursor+batch],",
              p.change, p.key, p.number);
      if (t->store) {
        fprintf(out, "t%u", t->store - 1);
      } else {
        fputs("NULL", out);
      }
      fprintf(out, ");\n      if (!row) break;\n      double t%u = row->number;\n",
              dst);
    } else if (s->op == ZX_TRACE_ROW_GET) {
      fprintf(out, "      double t%u = row->slot->number;\n", dst);
    } else if (s->op == ZX_TRACE_SPLIT) {
      fprintf(out,
              "      ZxTraceWords words;\n      if (!zx_trace_words(&words,*t%u,%u)) "
              "break;\n",
              s->left, (unsigned)s->bits);
    } else if (s->op == ZX_TRACE_WORD) {
      fprintf(out,
              "      const ZxValue *t%u = zx_trace_word(&words,t%u);\n      if (!t%u) "
              "break;\n",
              dst, s->right, dst);
    } else if (s->op == ZX_TRACE_INT) {
      fprintf(out, "      double t%u;\n      if (!zx_plain_int(*t%u,&t%u)) break;\n",
              dst, s->left, dst);
    } else if (s->op == ZX_TRACE_KEY_NEXT || s->op == ZX_TRACE_KEY_AT) {
      fprintf(out, "      const ZxValue *t%u = zx_trace_key_at(", dst);
      if (s->op == ZX_TRACE_KEY_NEXT) {
        fputs("state[0].heap, (ZxValue){ZX_NUMBER, .number=cursor + batch}", out);
      } else {
        fprintf(out, "t%u, ", s->left);
        emit_trace_key(out, t, s->right);
      }
      fprintf(out, ");\n      if (!t%u) break;\n", dst);
    } else if (s->op == ZX_GUARD_MAP_GET || s->op == ZX_GUARD_MAP_GET_DEFAULT) {
      fprintf(out, "      double t%u;\n      if (!zx_trace_get(t%u, ", dst, s->left);
      emit_trace_key(out, t, s->right);
      fprintf(out, ", %d, UINT64_C(0x%016" PRIx64 "), &t%u,%s)) break;\n",
              s->op == ZX_GUARD_MAP_GET_DEFAULT, s->bits, dst,
              t->store == s->left + 1u && zx_trace_boxed_key(t, t->key) ? "slots"
                                                                        : "NULL");
    } else if (s->op == ZX_GUARD_INDEX || s->op == ZX_TRACE_INDEX_LENGTH) {
      fprintf(out, "      double t%u;\n      if (!zx_trace_index(t%u, ", dst, s->left);
      emit_trace_key(out, t, s->right);
      fprintf(out, ", %d, &t%u)) break;\n", s->op == ZX_TRACE_INDEX_LENGTH, dst);
    } else if (s->op == ZX_TRACE_NEXT) {
      fprintf(out,
              "      double t%u;\n      if "
              "(!zx_trace_next(state,cursor+batch,&t%u)) break;\n",
              dst, dst);
    } else if (s->op == ZX_TRACE_JS_ITEM) {
      fprintf(out, "      double t%u;\n      if (", dst);
      if (t->byte_source) {
        fprintf(out, "bytes.data ? !zx_trace_read_byte(&bytes,t%u,&t%u) : ", s->right,
                dst);
      }
      fprintf(out, "t%u < 0 || !zx_guard_numeric_element(t%u,t%u,&t%u)) break;\n",
              s->right, s->left, s->right, dst);
    } else if (s->op == ZX_TRACE_LEN) {
      fprintf(out, "      double t%u;\n      if (!zx_trace_length(t%u, &t%u)) break;\n",
              dst, s->left, dst);
    } else if (s->op == ZX_TRACE_PREDICATE) {
      fprintf(out,
              "      double t%u;\n      if (!zx_trace_predicate(predicate,t%u,&t%u)) "
              "break;\n",
              dst, s->left, dst);
    } else if (s->op == ZX_TRACE_FLOOR) {
      fprintf(out, "      double t%u = floor(t%u);\n", dst, s->left);
    } else if (s->op == ZX_TRACE_TRUE || s->op == ZX_TRACE_FALSE) {
      fprintf(out, "      if (%st%u) break;\n", s->op == ZX_TRACE_TRUE ? "!" : "",
              s->left);
    } else {
      fprintf(out, "      double t%u;\n      if (!", dst);
      if (s->op == ZX_TRACE_BYTE) {
        fputs("zx_trace_byte(", out);
      } else if (s->op == ZX_TRACE_XOR) {
        fputs("zx_trace_xor(", out);
      } else if (s->op == ZX_TRACE_ITEM) {
        fputs("zx_trace_item(", out);
      } else {
        fprintf(out, "zx_guard_number(%u, ", s->op);
      }
      fprintf(out, "t%u, t%u, &t%u)) break;\n", s->left, s->right, dst);
    }
  }
}

static void emit_trace_commit(FILE *out, const ZxScalarTrace *t, unsigned wide) {
  if (wide != ZX_TRACE_REGS) {
    fprintf(out, "      if (!zx_accumulator_step(&total,&previous,t%u)) break;\n",
            t->alias[wide]);
  }
  if (t->store && t->row) {
    fprintf(out,
            "      undo = (ZxTraceWrite){row->slot,row->slot->number,NULL};\n"
            "      row->slot->number = t%u;\n",
            t->element);
  } else if (t->store && zx_trace_boxed_key(t, t->key)) {
    fprintf(out, "      if (!zx_trace_key_store(t%u,*t%u,t%u,&undo,slots)) break;\n",
            t->store - 1, t->key, t->element);
  } else if (t->store) {
    fprintf(out, "      if (!zx_trace_store(t%u,t%u,t%u,&undo)) break;\n", t->store - 1,
            t->key, t->element);
  }
  if (t->append) {
    fprintf(out, "      if (!zx_trace_append(t%u, &pending, ", t->append - 1);
    if (t->element == 255) {
      fputs("zx_void()", out);
    } else {
      fprintf(out, "(ZxValue){ZX_NUMBER,.number=t%u}", t->element);
    }
    fputs(")) break;\n", out);
  }
  for (unsigned j = 0; j < t->carried; ++j) {
    unsigned id = t->carry[j];
    if (id == wide) {
      continue;
    }
    fprintf(out, "      double next%u = t%u;\n      ", id, t->alias[id]);
    if (!t->commit) {
      fprintf(out, "last%u = t%u;\n", id, id);
    }
  }
  for (unsigned j = 0; j < t->carried; ++j) {
    if (t->carry[j] != wide) {
      fprintf(out, "      t%u = next%u;\n", t->carry[j], t->carry[j]);
    }
  }
}

/* Keep a runtime-sized numeric inner loop inside the generated outer loop.
   One forward exit must follow the backedge immediately. Its predicate is
   the only way to finish the row. All other exits replay the original row. */
static int plan_trace_nest(ZxTraceNest *nest, const ZxProgram *p, const ZxFunction *f,
                           unsigned top, unsigned tail) {
  if (f->result == ZX_RESULT_PACK || f->registers > ZX_TRACE_REGS || top >= tail ||
      tail - top > ZX_TRACE_STEPS) {
    return 0;
  }
  for (unsigned pc = top + 1; pc < tail; ++pc) {
    const ZxInstruction *ins = &f->code[pc];
    if (ins->op == ZX_OP_JUMP && ins->args[0] > top && ins->args[0] < pc) {
      nest->top = ins->args[0];
      nest->tail = pc;
      break;
    }
  }
  ZxScalarTrace *body = &nest->body;
  if (!nest->tail || !zx_trace_plan(body, p, f, nest->top, nest->tail, 0, NULL) ||
      body->forks || body->cells || body->iterator || body->store || body->append ||
      body->field_count || body->method_count || body->callee_count ||
      body->binding_count || body->reads_array || body->missing || body->length_name) {
    return 0;
  }
  for (unsigned i = 0; i < f->registers; ++i) {
    if (body->type[i] && body->type[i] != ZX_NUMBER) {
      return 0;
    }
  }
  int exit = 0;
  for (unsigned pc = nest->top; pc < nest->tail; ++pc) {
    const ZxInstruction *ins = &f->code[pc];
    if (ins->op == ZX_OP_LINE) {
      continue;
    }
    if (ins->op == ZX_OP_BRANCH) {
      if (ins->args[1] == nest->tail + 1 && !exit) {
        exit = 1;
        continue;
      }
      /* The inner plan has no forks. The numeric type guards already
         proved the outcome of internal branches such as ++ on Number. */
      if (!exit || ins->args[1] <= pc || ins->args[1] > nest->tail) {
        return 0;
      }
      continue;
    }
    if (exit && ins->op == ZX_OP_JUMP && ins->args[0] > pc &&
        ins->args[0] <= nest->tail) {
      continue;
    }
    /* The header executes again at exit. It may overwrite scratch slots,
       but must leave all carried outputs untouched. */
    switch (ins->op) {
    case ZX_OP_MOVE:
    case ZX_OP_BUILTIN:
    case ZX_OP_CALL:
    case ZX_OP_GLOBAL_GET:
    case ZX_OP_STRING:
    case ZX_OP_NUMBER:
    case ZX_OP_BOOLEAN:
    case ZX_OP_BINARY:
    case ZX_OP_UNARY:
    case ZX_OP_GUARDED:
      break;
    default:
      return 0;
    }
    unsigned dst = ins->args[0];
    nest->written[dst] = 1;
    for (unsigned j = 0; !exit && j < body->carried; ++j) {
      if (body->carry[j] == dst) {
        return 0;
      }
    }
  }
  for (unsigned i = body->invariant; exit && i < body->count; ++i) {
    if (body->steps[i].op == ZX_TRACE_TRUE) {
      nest->test = i;
      body->commit = 1;
      return 1;
    }
  }
  return 0;
}

static void emit_trace_nest(FILE *out, const ZxTraceNest *nest) {
  const ZxScalarTrace *body = &nest->body;
  for (unsigned i = 0; i < body->slots; ++i) {
    if (body->type[i]) {
      fprintf(out, "      double in%u = t%u;\n", i, nest->input[i]);
    }
  }
  for (unsigned j = 0; j < body->carried; ++j) {
    fprintf(out, "      double row%u;\n", j);
  }
  fputs("      {\n      int finished = 0;\n", out);
  for (unsigned i = 0; i < body->slots; ++i) {
    if (body->type[i]) {
      fprintf(out, "      double t%u = in%u;\n", i, i);
    }
  }
  emit_trace_steps(out, body, 0, body->invariant);
  fputs("      for (;;) {\n", out);
  emit_trace_steps(out, body, body->invariant, nest->test);
  fprintf(out, "      if (!t%u) { finished = 1; break; }\n",
          body->steps[nest->test].left);
  fputs("      if (!remaining) break;\n      --remaining;\n", out);
  emit_trace_steps(out, body, nest->test + 1, body->count);
  emit_trace_commit(out, body, ZX_TRACE_REGS);
  fputs("      }\n      if (!finished) break;\n", out);
  for (unsigned j = 0; j < body->carried; ++j) {
    fprintf(out, "      row%u = t%u;\n", j, body->carry[j]);
  }
  fputs("      }\n", out);
  for (unsigned j = 0; j < body->carried; ++j) {
    fprintf(out, "      double t%u = row%u;\n", ZX_TRACE_REGS + nest->start + j, j);
  }
}

/* Only a changed binding needs another plan. Keep the usual compiled path
   free of counters. Pace unsuccessful attempts per activation, and let a
   successful batch immediately continue at the next backedge. */
static void emit_trace_miss(FILE *out, const ZxFunction *f, const Registers *regs,
                            unsigned top, unsigned tail) {
  fputs(" else if (!r->lua_debug_event && !(trace_misses++ & 63)) {\n", out);
  if (regs->count < f->registers) {
    unsigned local = regs->count;
    fputs("    static const uint8_t map[] = {", out);
    for (unsigned i = 0; i < f->registers; ++i) {
      unsigned slot = regs->slots[i];
      fprintf(out, "%u,", slot == UINT32_MAX ? local++ : slot);
    }
    fputs("};\n    ZxValue *const locals[] = {", out);
    for (unsigned i = 0; i < f->registers; ++i) {
      if (regs->slots[i] == UINT32_MAX) {
        fprintf(out, "&v%u,", i);
      }
    }
    fputs("};\n", out);
  }
  fprintf(out, "    if (zx_native_trace(r,&frame,%u,%u,%s)) trace_misses = 0;\n  }",
          top, tail, regs->count < f->registers ? "map,locals" : "NULL,NULL");
}

/* A read-only loop over consecutive Lua array entries can check its bounds
   once. Keep the tag and the branch on each element. Stop before the first
   miss, preserving the ordinary trace's last-iteration replay convention. */
static void emit_trace_scan(FILE *out, const ZxScalarTrace *t) {
  if (t->carried != 1 || t->store || t->append || t->iterator || t->row ||
      t->count < t->invariant + 6) {
    return;
  }
  unsigned id = t->carry[0], first = t->invariant, value = ZX_TRACE_REGS + first;
  const ZxTraceStep *s = t->steps + first;
  const ZxTraceStep *step = t->steps + t->count - 1;
  if (s[0].op != ZX_GUARD_LE || s[0].left != id || s[0].right == id ||
      s[1].op != ZX_TRACE_TRUE || s[1].left != value || s[2].op != ZX_TRACE_ITEM ||
      s[2].right != id || step->op != ZX_TRACE_PLAIN || step->left != id ||
      step->right == id || step->right >= value ||
      t->alias[id] != ZX_TRACE_REGS + t->count - 1) {
    return;
  }
  /* Only expressions depending on the element or an invariant may be
     copied into the pointer loop. The counter stays live at batch exits. */
  for (unsigned i = first + 3; i < t->count - 1; ++i) {
    const ZxTraceStep *op = t->steps + i;
    if (op->left == id || (op->left >= value && op->left < value + 2)) {
      return;
    }
    switch (op->op) {
    case ZX_TRACE_NOT:
    case ZX_TRACE_TRUE:
    case ZX_TRACE_FALSE:
    case ZX_TRACE_PREDICATE:
      break;
    case ZX_GUARD_EQ:
    case ZX_GUARD_NE:
    case ZX_GUARD_LT:
    case ZX_GUARD_LE:
    case ZX_GUARD_GT:
    case ZX_GUARD_GE:
      if (op->right == id || (op->right >= value && op->right < value + 2)) {
        return;
      }
      break;
    default:
      return;
    }
  }
  fprintf(out,
          "    unsigned count = zx_trace_scan_count(t%u,t%u,t%u,t%u,%u);\n"
          "    if (count) {\n"
          "      const ZxValue *scan = t%u->items + ((uint32_t)t%u - 1);\n"
          "      for (; batch < count; ++batch) {\n"
          "        if (scan[batch].type != ZX_NUMBER) break;\n"
          "        double t%u = scan[batch].number;\n",
          s[2].left, id, s->right, step->right, zx_trace_limit(t), s[2].left, id,
          value + 2);
  emit_trace_steps(out, t, first + 3, t->count - 1);
  fputs("      }\n", out);
  if (!t->commit) {
    fprintf(out, "      if (batch) last%u = t%u + batch - 1;\n", id, id);
  }
  fprintf(out, "      t%u += batch;\n    }\n", id);
}

static void emit_trace_loop(FILE *out, const ZxScalarTrace *t,
                            const ZxScalarTrace *other, unsigned fork,
                            const ZxTraceNest *nest, unsigned wide) {
  if (nest) {
    fprintf(
        out,
        "    for (unsigned remaining = %u; remaining; ++batch) {\n      --remaining;\n",
        ZX_TRACE_BATCH);
  } else {
    if (fork >= t->count && wide == ZX_TRACE_REGS) {
      emit_trace_scan(out, t);
    }
    fprintf(out, "    for (; batch < %u; ++batch) {\n", zx_trace_limit(t));
  }
  if (nest) {
    emit_trace_steps(out, t, 0, nest->start);
    emit_trace_nest(out, nest);
    emit_trace_steps(out, t, nest->start + nest->body.carried, t->count);
    emit_trace_commit(out, t, wide);
  } else if (fork < t->count) {
    emit_trace_steps(out, t, t->invariant, fork);
    fprintf(out, "      if (%st%u) {\n", t->steps[fork].op == ZX_TRACE_TRUE ? "" : "!",
            t->steps[fork].left);
    emit_trace_steps(out, t, fork + 1, t->count);
    emit_trace_commit(out, t, wide);
    fputs("      } else {\n", out);
    emit_trace_steps(out, other, fork + 1, other->count);
    emit_trace_commit(out, other, wide);
    fputs("      }\n", out);
  } else {
    emit_trace_steps(out, t, t->invariant, t->count);
    emit_trace_commit(out, t, wide);
  }
  fputs("    }\n", out);
}

/* Emit the same trace as the interpreter, using named C scalars. The host
   compiler can propagate the selectors and keep carried values in registers. */
static int emit_trace_path(FILE *out, const ZxProgram *p, const ZxFunction *f,
                           const Registers *regs, ZxScalarTrace *t, unsigned top,
                           unsigned tail, unsigned reverse, const ZxTraceNest *nest) {
  ZxScalarTrace other;
  unsigned fork = zx_trace_fork(t, &other, p, f, top, tail, reverse);
  fputs("  {\n", out);
  t->byte_source = zx_trace_byte_source(t, fork);
  if (t->byte_source) {
    fputs("  ZxTraceBytes bytes = {0};\n", out);
  }
  /* Only a rooted slot can receive a boxed result. Plan both arms before
     using zero in place of the accumulator to compute each increment. */
  unsigned wide = ZX_TRACE_REGS;
  for (unsigned j = 0; !nest && j < t->carried; ++j) {
    unsigned id = t->carry[j];
    if (t->type[id] == ZX_NUMBER &&
        (id >= f->registers || (regs->slots && regs->slots[id] != UINT32_MAX)) &&
        zx_trace_reduction(t, id) &&
        (fork == ZX_TRACE_STEPS || zx_trace_reduction(&other, id))) {
      wide = id;
      fputs("  ZxAccumulator total = {0}, previous = {0};\n  int wide = 0;\n", out);
      break;
    }
  }
  if (t->binding_count) {
    fputs("  const ZxScalarCache *predicate = NULL;\n  static const ZxTraceBinding "
          "path[] = {",
          out);
    for (unsigned i = 0; i < t->binding_count; ++i) {
      const ZxTraceBinding *b = t->bindings + i;
      fprintf(out, "{%u,%u,%u},", b->source, b->key, b->intrinsic);
    }
    fputs("};\n", out);
  }
  if (t->iterator) {
    fputs("  ZxValue *state;\n", out);
  }
  if (t->cells || t->field_count) {
    fputs("  ZxValue *extra[ZX_TRACE_EXTRA];\n", out);
  }
  for (unsigned i = 0; i < t->globals; ++i) {
    const ZxTraceField *field = t->fields + i;
    fprintf(out, "  extra[%u] = zx_global(r,%u,%u);\n", i, field->object, field->key);
  }
  for (unsigned i = t->globals; i < t->field_count; ++i) {
    const ZxTraceField *field = t->fields + i;
    if (field->kind == ZX_FIELD_DEFAULT) {
      fprintf(out,
              "  ZxValue default%u = zx_number_bits(UINT64_C(0x%016" PRIx64 "));\n", i,
              field->bits);
    }
  }
  fputs("  if (!r->lua_debug_event", out);
  for (unsigned i = t->globals; i < t->field_count; ++i) {
    const ZxTraceField *field = t->fields + i;
    fprintf(out, " && zx_trace_field(extra,%u,", i);
    reference(out, p, f, regs, 'R', field->object);
    fprintf(out, ",r->program.strings[%u],%u,", field->key, field->kind);
    if (field->kind == ZX_FIELD_DEFAULT) {
      fprintf(out, "&default%u)", i);
    } else {
      fputs("NULL)", out);
    }
  }
  if (t->cells) {
    fprintf(out, " && zx_trace_cells(&frame,%u,extra + %u)", t->cells, t->globals);
  }
  if (t->missing) {
    fputs(" && ", out);
    reference(out, p, f, regs, 'R', t->missing - 1);
    fputs(".type == ZX_VOID", out);
  }
  if (t->length_name) {
    fputs(" && zx_trace_length_name(", out);
    reference(out, p, f, regs, 'R', t->length_name - 1);
    fputs(")", out);
  }
  if (t->iterator) {
    fputs(" && (state = zx_iterator_values(r,", out);
    reference(out, p, f, regs, 'R', t->next - 1);
    fputs(",", out);
    reference(out, p, f, regs, 'R', t->iterator - 1);
    fputs("))", out);
  }
  for (unsigned i = 0; i < t->slots; ++i) {
    if (!t->type[i]) {
      continue;
    }
    if (i == wide) {
      fputs(" && (", out);
      trace_reference(out, p, f, regs, i);
      fputs(".type == ZX_NUMBER || (r->depth < 504 && (wide = zx_accumulator_start(",
            out);
      trace_reference(out, p, f, regs, i);
      fputs(",&total))))", out);
      continue;
    }
    if (t->byte_source == i + 1) {
      fputs(" && (", out);
      trace_reference(out, p, f, regs, i);
      fputs(".type == ZX_ARRAY || zx_trace_borrow_bytes(", out);
      trace_reference(out, p, f, regs, i);
      fputs(",&bytes))", out);
      continue;
    }
    if (t->type[i] == ZX_TRACE_INDEXABLE || t->type[i] == ZX_TRACE_SIZED) {
      fputs(t->type[i] == ZX_TRACE_SIZED ? " && zx_trace_sized("
                                         : " && zx_trace_indexable(",
            out);
      trace_reference(out, p, f, regs, i);
      fputs(")", out);
      continue;
    }
    fputs(" && ", out);
    trace_reference(out, p, f, regs, i);
    fprintf(out, ".type == %s",
            t->type[i] == ZX_NUMBER    ? "ZX_NUMBER"
            : t->type[i] == ZX_BOOLEAN ? "ZX_BOOLEAN"
            : t->type[i] == ZX_STRING  ? "ZX_STRING"
            : t->type[i] == ZX_TABLE   ? "ZX_TABLE"
                                       : "ZX_ARRAY");
  }
  if (t->iterator && t->append) {
    fputs(" && state[0].heap != ", out);
    trace_reference(out, p, f, regs, t->append - 1);
    fputs(".heap", out);
  }
  for (unsigned i = 0; i < t->method_count; ++i) {
    const ZxTraceMethod *m = t->methods + i;
    fputs(" && zx_bound_binding(r,", out);
    reference(out, p, f, regs, 'R', m->object);
    fprintf(out, ",%u,%u,%u,UINT64_C(%" PRIu64 "),%u,%u)", m->marker, m->name, m->id,
            m->captures, m->receiver, m->prepend);
  }
  for (unsigned i = 0; i < t->callee_count; ++i) {
    const ZxTraceCallee *c = t->callees + i;
    fprintf(out, " && zx_numeric_binding(r,%u,%u,%u,UINT64_C(%" PRIu64 "))", c->module,
            c->slot, c->id, c->captures);
  }
  if (t->binding_count) {
    fprintf(out, " && zx_trace_bindings(r,&frame,path,%u,&predicate)",
            t->binding_count);
  }
  fputs(") {\n", out);
  if (t->iterator) {
    fputs("    size_t cursor = (size_t)state[1].number;\n", out);
  }
  for (unsigned i = 0; i < t->slots; ++i) {
    if (!t->type[i]) {
      continue;
    }
    int num = t->type[i] == ZX_NUMBER || t->type[i] == ZX_BOOLEAN;
    fprintf(out, "    %s t%u = ",
            num                                         ? "double"
            : (t->append == i + 1 || t->store == i + 1) ? "ZxHeap *"
                                                        : "const ZxHeap *",
            i);
    if (i == wide) {
      fputs("wide ? 0 : ", out);
    }
    trace_reference(out, p, f, regs, i);
    fputs(num ? ".number;\n" : ".heap;\n", out);
  }
  if (zx_trace_byte_range(t)) {
    const ZxTraceStep *test = t->steps + t->invariant;
    fprintf(out, "    zx_trace_check_range(&bytes,t%u,t%u);\n", test->left,
            test->right);
  }
  if (t->row) {
    fputs("    ZxTraceRow rows[ZX_TRACE_ROWS] = {0};\n", out);
  }
  if (t->store) {
    fputs("    ZxTraceWrite undo = {0};\n", out);
    if (zx_trace_boxed_key(t, t->key)) {
      if (t->split) {
        fputs("    ZxTraceMapSlot *slots = NULL;\n", out);
      } else {
        fputs("    ZxTraceMapSlot slots[ZX_TRACE_MAP_SLOTS] = {0};\n", out);
      }
    }
  }
  if (t->append) {
    fputs("    ZxValue pending = {ZX_VOID};\n", out);
  }
  for (unsigned j = 0; !t->commit && j < t->carried; ++j) {
    fprintf(out, "    double last%u = t%u;\n", t->carry[j], t->carry[j]);
  }
  fputs("    unsigned batch = 0;\n", out);
  if (t->invariant) {
    fputs("    do {\n", out);
    emit_trace_steps(out, t, 0, t->invariant);
  }
  /* Select once per batch. Keep the ordinary numeric loop independent of
     integer widening so the C optimizer can keep its original register plan. */
  if (wide != ZX_TRACE_REGS) {
    fputs("    if (wide) {\n", out);
    emit_trace_loop(out, t, &other, fork, NULL, wide);
    fputs("    } else {\n", out);
  }
  emit_trace_loop(out, t, &other, fork, nest, ZX_TRACE_REGS);
  if (wide != ZX_TRACE_REGS) {
    fputs("    }\n", out);
  }
  if (t->invariant) {
    fputs("    } while (0);\n", out);
  }
  /* Save the last completed outputs when the scratch values are dead.
     Otherwise resume one iteration earlier to reconstruct live registers. */
  if (t->iterator) {
    fputs("    if (batch) state[1].number = cursor + batch - 1;\n", out);
  }
  for (unsigned j = 0; j < t->carried; ++j) {
    unsigned id = t->carry[j];
    if (id == wide) {
      fprintf(out, "    if (wide) { if (batch > %u) ", (unsigned)!t->commit);
      trace_reference(out, p, f, regs, id);
      fprintf(out, " = zx_accumulator_result(r,%s); } else ",
              t->commit ? "total" : "previous");
    } else {
      fputs("    ", out);
    }
    trace_reference(out, p, f, regs, id);
    fprintf(out, ".number = %s%u;\n", t->commit ? "t" : "last", id);
  }
  if (t->store) {
    fputs("    zx_trace_restore(undo);\n", out);
  }
  fputs("  }", out);
  if (t->method_count || t->callee_count) {
    emit_trace_miss(out, f, regs, top, tail);
  }
  fputs("\n  }\n", out);
  /* Inverting a single fully joined fork would emit the same loop twice. */
  return fork < t->count && t->forks == 1 && other.forks == 1;
}

static int emit_scalar_trace(FILE *out, const ZxProgram *p, const ZxFunction *f,
                             const Registers *regs, unsigned tail, int entry) {
  unsigned top = f->code[tail].args[0];
  ZxScalarTrace t;
  ZxTraceNest nest, *nested = NULL;
  if (!zx_trace_plan(&t, p, f, top, tail, 0, NULL)) {
    memset(&nest, 0, sizeof nest);
    if (!plan_trace_nest(&nest, p, f, top, tail) ||
        !zx_trace_plan_body(&t, p, f, top, tail, 0, NULL, &nest)) {
      return 0;
    }
    nested = &nest;
  }
  t.commit = zx_trace_can_commit(&t, f, top);
  if (entry && !t.commit) {
    return 0;
  }
  int joined = emit_trace_path(out, p, f, regs, &t, top, tail, 0, nested);
  if (!joined && t.forks && zx_trace_plan(&t, p, f, top, tail, ~0u, NULL)) {
    emit_trace_path(out, p, f, regs, &t, top, tail, ~0u, NULL);
  }
  return 1;
}
#endif
