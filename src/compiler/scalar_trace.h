#ifndef ZIRAN_COMPILER_SCALAR_TRACE_H
#define ZIRAN_COMPILER_SCALAR_TRACE_H
#include "../zx/scalar_trace.h"

static void emit_trace_steps(FILE *out, const ZxScalarTrace *t, unsigned start,
                             unsigned end) {
  for (unsigned i = start; i < end; ++i) {
    const ZxTraceStep *s = t->steps + i;
    unsigned dst = ZX_TRACE_REGS + i;
    if (s->op == ZX_TRACE_CONSTANT) {
      fprintf(out,
              "      double t%u = zx_scalar_constant(UINT64_C(0x%016" PRIx64 "));\n",
              dst, s->bits);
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
      } else if (s->op == ZX_GUARD_INDEX) {
        fputs("zx_guard_numeric_element(", out);
      } else {
        fprintf(out, "zx_guard_number(%u, ", s->op);
      }
      fprintf(out, "t%u, t%u, &t%u)) break;\n", s->left, s->right, dst);
    }
  }
}

static void emit_trace_commit(FILE *out, const ZxProgram *p, const ZxFunction *f,
                              const Registers *regs, const ZxScalarTrace *t) {
  if (t->store) {
    fprintf(out, "      if (!zx_trace_store(t%u,t%u,t%u,&undo)) break;\n", t->store - 1,
            t->key, t->element);
  }
  if (t->append) {
    fprintf(out, "      if (!zx_trace_append(t%u, &pending, t%u, batch)) break;\n",
            t->append - 1, t->element);
  }
  for (unsigned j = 0; j < t->carried; ++j) {
    unsigned id = t->carry[j];
    fprintf(out, "      double next%u = t%u;\n      ", id, t->alias[id]);
    reference(out, p, f, regs, 'R', id);
    fprintf(out, ".number = t%u;\n", id);
  }
  for (unsigned j = 0; j < t->carried; ++j) {
    fprintf(out, "      t%u = next%u;\n", t->carry[j], t->carry[j]);
  }
}

/* Emit the same trace as the interpreter, using named C scalars. The host
   compiler can propagate the selectors and keep carried values in registers. */
static void emit_trace_path(FILE *out, const ZxProgram *p, const ZxFunction *f,
                            const Registers *regs, const ZxScalarTrace *t, unsigned top,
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
  fputs("  if (!r->lua_debug_event", out);
  for (unsigned i = 0; i < f->registers; ++i) {
    if (!t->type[i]) {
      continue;
    }
    fputs(" && ", out);
    reference(out, p, f, regs, 'R', i);
    fprintf(out, ".type == %s",
            t->type[i] == ZX_NUMBER    ? "ZX_NUMBER"
            : t->type[i] == ZX_BOOLEAN ? "ZX_BOOLEAN"
            : t->type[i] == ZX_STRING  ? "ZX_STRING"
            : t->type[i] == ZX_TABLE   ? "ZX_TABLE"
                                       : "ZX_ARRAY");
  }
  if (t->callee) {
    fprintf(out, " && zx_numeric_binding(r,%u,%u,%u,UINT64_C(%" PRIu64 "))", t->module,
            t->slot, t->callee - 1, t->captures);
  }
  if (t->binding_count) {
    fprintf(out, " && zx_trace_bindings(r,&frame,path,%u)", t->binding_count);
  }
  fputs(") {\n", out);
  for (unsigned i = 0; i < f->registers; ++i) {
    if (!t->type[i]) {
      continue;
    }
    int num = t->type[i] == ZX_NUMBER || t->type[i] == ZX_BOOLEAN;
    fprintf(out, "    %s t%u = ",
            num                                         ? "double"
            : (t->append == i + 1 || t->store == i + 1) ? "ZxHeap *"
                                                        : "const ZxHeap *",
            i);
    reference(out, p, f, regs, 'R', i);
    fputs(num ? ".number;\n" : ".heap;\n", out);
  }
  if (t->store) {
    fputs("    ZxTraceWrite undo = {0};\n", out);
  }
  if (t->append) {
    fputs("    double pending = 0;\n", out);
  }
  fprintf(out, "    for (unsigned batch = 0; batch < %u; ++batch) {\n", ZX_TRACE_BATCH);
  if (fork < t->count) {
    emit_trace_steps(out, t, 0, fork);
    fprintf(out, "      if (%st%u) {\n", t->steps[fork].op == ZX_TRACE_TRUE ? "" : "!",
            t->steps[fork].left);
    emit_trace_steps(out, t, fork + 1, t->count);
    emit_trace_commit(out, p, f, regs, t);
    fputs("      } else {\n", out);
    emit_trace_steps(out, &other, fork + 1, other.count);
    emit_trace_commit(out, p, f, regs, &other);
    fputs("      }\n", out);
  } else {
    emit_trace_steps(out, t, 0, t->count);
    emit_trace_commit(out, p, f, regs, t);
  }
  fputs("    }\n", out);
  if (t->store) {
    fputs("    zx_trace_restore(undo);\n", out);
  }
  fputs("  }\n  }\n", out);
}

static void emit_scalar_trace(FILE *out, const ZxProgram *p, const ZxFunction *f,
                              const Registers *regs, unsigned tail) {
  unsigned top = f->code[tail].args[0];
  ZxScalarTrace t;
  if (zx_trace_plan(&t, p, f, top, tail, 0)) {
    emit_trace_path(out, p, f, regs, &t, top, tail, 0);
    if (t.forks && zx_trace_plan(&t, p, f, top, tail, ~0u)) {
      emit_trace_path(out, p, f, regs, &t, top, tail, ~0u);
    }
  }
}
#endif
