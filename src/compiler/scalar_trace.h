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
      fprintf(out,
              "      double t%u;\n      if (t%u < 0 || "
              "!zx_guard_numeric_element(t%u,t%u,&t%u)) break;\n",
              dst, s->right, s->left, s->right, dst);
    } else if (s->op == ZX_TRACE_LEN) {
      fprintf(out, "      double t%u;\n      if (!zx_trace_length(t%u, &t%u)) break;\n",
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

static void emit_trace_commit(FILE *out, const ZxScalarTrace *t) {
  if (t->store && zx_trace_boxed_key(t, t->key)) {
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
    fprintf(out, "      double next%u = t%u;\n      ", id, t->alias[id]);
    if (!t->commit) {
      fprintf(out, "last%u = t%u;\n", id, id);
    }
  }
  for (unsigned j = 0; j < t->carried; ++j) {
    fprintf(out, "      t%u = next%u;\n", t->carry[j], t->carry[j]);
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

/* Emit the same trace as the interpreter, using named C scalars. The host
   compiler can propagate the selectors and keep carried values in registers. */
static int emit_trace_path(FILE *out, const ZxProgram *p, const ZxFunction *f,
                           const Registers *regs, ZxScalarTrace *t, unsigned top,
                           unsigned tail, unsigned reverse) {
  ZxScalarTrace other;
  unsigned fork = zx_trace_fork(t, &other, p, f, top, tail, reverse);
  fputs("  {\n", out);
  if (t->binding_count) {
    fputs("  static const ZxTraceBinding path[] = {", out);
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
  for (unsigned i = 0; i < t->field_count; ++i) {
    const ZxTraceField *field = t->fields + i;
    if (field->kind == ZX_FIELD_DEFAULT) {
      fprintf(out,
              "  ZxValue default%u = zx_number_bits(UINT64_C(0x%016" PRIx64 "));\n", i,
              field->bits);
    }
  }
  fputs("  if (!r->lua_debug_event", out);
  for (unsigned i = 0; i < t->field_count; ++i) {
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
    fprintf(out, " && zx_trace_cells(&frame,%u,extra)", t->cells);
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
    fprintf(out, " && zx_trace_bindings(r,&frame,path,%u)", t->binding_count);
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
    trace_reference(out, p, f, regs, i);
    fputs(num ? ".number;\n" : ".heap;\n", out);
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
  fprintf(out, "    for (; batch < %u; ++batch) {\n", zx_trace_limit(t));
  if (fork < t->count) {
    emit_trace_steps(out, t, t->invariant, fork);
    fprintf(out, "      if (%st%u) {\n", t->steps[fork].op == ZX_TRACE_TRUE ? "" : "!",
            t->steps[fork].left);
    emit_trace_steps(out, t, fork + 1, t->count);
    emit_trace_commit(out, t);
    fputs("      } else {\n", out);
    emit_trace_steps(out, &other, fork + 1, other.count);
    emit_trace_commit(out, &other);
    fputs("      }\n", out);
  } else {
    emit_trace_steps(out, t, t->invariant, t->count);
    emit_trace_commit(out, t);
  }
  fputs("    }\n", out);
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
    fputs("    ", out);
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
  if (zx_trace_plan(&t, p, f, top, tail, 0, NULL)) {
    t.commit = zx_trace_can_commit(&t, f, top);
    if (entry && !t.commit) {
      return 0;
    }
    int joined = emit_trace_path(out, p, f, regs, &t, top, tail, 0);
    if (!joined && t.forks && zx_trace_plan(&t, p, f, top, tail, ~0u, NULL)) {
      emit_trace_path(out, p, f, regs, &t, top, tail, ~0u);
    }
    return 1;
  }
  return 0;
}
#endif
