#ifndef ZIRAN_ZX_TRACE_LLVM_H
#define ZIRAN_ZX_TRACE_LLVM_H
#include "trace_compiler.h"
#ifdef ZX_TRACE_LLVM
#include "execution_profile.h"
#include <stdarg.h>
#include <stddef.h>
#include <stdlib.h>

/* No VM address is embedded in the IR. Each invocation borrows the already
   validated scalar slots and output buffer until the next exact replay point. */
typedef struct {
  union {
    double *items;
    ZxValue **slots;
  };

  uint32_t capacity, count, previous;
  const ZxValue *input, *end;
  double overwritten;
  ZxAccumulator total;
  int64_t term;
} ZxLoopOutput;

/* One invariant plain Array borrows the existing input/capacity fields.
   Its identity is rooted by the checked frame for this invocation only.
   Iterator/output protocols retain exclusive use of those same fields. */
static inline unsigned llvm_loop_array_source(const ZxScalarTrace *t) {
  if (!t->reads_array || t->iterator || t->store || t->append || t->row || t->split ||
      t->cells) {
    return 0;
  }
  unsigned source = 0;
  for (unsigned i = 0; i < t->count; ++i) {
    const ZxTraceStep *step = t->steps + i;
    if (step->op != ZX_TRACE_LEN && step->op != ZX_TRACE_JS_ITEM) {
      continue;
    }
    unsigned id = step->left;
    if (id >= t->slots || id >= ZX_TRACE_REGS || t->type[id] != ZX_ARRAY ||
        t->alias[id] != id || !t->read[id] || (source && source != id + 1)) {
      return 0;
    }
    source = id + 1;
  }
  return source;
}

static inline int llvm_loop_array_input(ZxLoopOutput *output, const ZxHeap *source) {
  if (!source || source->type != ZX_ARRAY || source->data || source->array_prototype ||
      (source->length && !source->items)) {
    return 0;
  }
#if SIZE_MAX > UINT32_MAX
  if (source->length > UINT32_MAX) {
    return 0;
  }
#endif
  output->input = source->items;
  output->capacity = (uint32_t)source->length;
  return 1;
}

typedef unsigned (*ZxLoopEntry)(double *, double *, ZxLoopOutput *);

static inline ZxLoopEntry loop_entry(const ZxLoopCode *code, int wide) {
  return (ZxLoopEntry)(wide ? code->wide.entry : code->native.entry);
}

typedef struct {
  FILE *out;
  unsigned next, wide;
} ZxLoopIR;

static unsigned llvm_loop_ir(ZxLoopIR *b, const char *format, ...) {
  unsigned id = ++b->next;
  fprintf(b->out, "  %%n%u = ", id);
  va_list args;
  va_start(args, format);
  vfprintf(b->out, format, args);
  va_end(args);
  fputc('\n', b->out);
  return id;
}

static unsigned llvm_loop_value(ZxLoopIR *b, unsigned slot) {
  return llvm_loop_ir(b, "load double, ptr %%v%u", slot);
}

static unsigned llvm_loop_pointer(ZxLoopIR *b, const char *base, size_t offset) {
  return llvm_loop_ir(b, "getelementptr i8, ptr %s, i64 %zu", base, offset);
}

static unsigned llvm_loop_output(ZxLoopIR *b, size_t offset) {
  return llvm_loop_pointer(b, "%output", offset);
}

/* Only the selected arm runs. A failing guard exits before the iteration's
   effects or carried values change. The fork guard selects the other arm. */
static void llvm_loop_guard(ZxLoopIR *b, unsigned test, unsigned alternate) {
  unsigned next = ++b->next;
  fprintf(b->out, "  br i1 %%n%u, label %%L%u, label %%", test, next);
  if (alternate) {
    fprintf(b->out, "L%u\n", alternate);
  } else {
    fputs("exit\n", b->out);
  }
  fprintf(b->out, "L%u:\n", next);
}

static void llvm_loop_range(ZxLoopIR *b, unsigned value) {
  unsigned magnitude =
      llvm_loop_ir(b, "call double @llvm.fabs.f64(double %%n%u)", value);
  llvm_loop_guard(
      b, llvm_loop_ir(b, "fcmp ole double %%n%u, 0x433FFFFFFFFFFFFF", magnitude), 0);
}

static void llvm_loop_unsigned_zero(ZxLoopIR *b, unsigned value) {
  unsigned bits = llvm_loop_ir(b, "bitcast double %%n%u to i64", value);
  llvm_loop_guard(b, llvm_loop_ir(b, "icmp ne i64 %%n%u, -9223372036854775808", bits),
                  0);
}

static unsigned llvm_loop_integer(ZxLoopIR *b, unsigned value, int word) {
  if (word) {
    unsigned low = llvm_loop_ir(b, "fcmp oge double %%n%u, -2.147483648e+09", value);
    unsigned high = llvm_loop_ir(b, "fcmp ole double %%n%u, 2.147483647e+09", value);
    llvm_loop_guard(b, llvm_loop_ir(b, "and i1 %%n%u, %%n%u", low, high), 0);
  } else {
    llvm_loop_range(b, value);
  }
  unsigned integer = llvm_loop_ir(b, "fptosi double %%n%u to i64", value);
  unsigned roundtrip = llvm_loop_ir(b, "sitofp i64 %%n%u to double", integer);
  llvm_loop_guard(b, llvm_loop_ir(b, "fcmp oeq double %%n%u, %%n%u", value, roundtrip),
                  0);
  return integer;
}

static unsigned llvm_loop_element(ZxLoopIR *b, unsigned iteration) {
  unsigned address = llvm_loop_output(b, offsetof(ZxLoopOutput, slots));
  unsigned slots = llvm_loop_ir(b, "load ptr, ptr %%n%u", address);
  unsigned index = llvm_loop_ir(b, "zext i32 %%n%u to i64", iteration);
  unsigned pointer =
      llvm_loop_ir(b, "getelementptr ptr, ptr %%n%u, i64 %%n%u", slots, index);
  return llvm_loop_ir(b, "load ptr, ptr %%n%u", pointer);
}

static void llvm_loop_capacity(ZxLoopIR *b, unsigned iteration) {
  unsigned address = llvm_loop_output(b, offsetof(ZxLoopOutput, capacity));
  unsigned capacity = llvm_loop_ir(b, "load i32, ptr %%n%u", address);
  llvm_loop_guard(b, llvm_loop_ir(b, "icmp ult i32 %%n%u, %%n%u", iteration, capacity),
                  0);
}

static int llvm_loop_step(ZxLoopIR *b, const ZxTraceStep *s, unsigned slot,
                          unsigned alternate) {
  unsigned op = s->op, result = 0;
  unsigned x = llvm_loop_value(b, s->left), y = llvm_loop_value(b, s->right);
  if (op == ZX_TRACE_CONSTANT) {
    result = llvm_loop_ir(b, "bitcast i64 %" PRIu64 " to double", s->bits);
  } else if (op == ZX_TRACE_TRUE || op == ZX_TRACE_FALSE) {
    unsigned check = llvm_loop_ir(b, "fcmp %s double %%n%u, 0.0",
                                  op == ZX_TRACE_TRUE ? "une" : "oeq", x);
    llvm_loop_guard(b, check, alternate);
    return 1;
  } else if (op == ZX_TRACE_LEN) {
    unsigned address = llvm_loop_output(b, offsetof(ZxLoopOutput, capacity));
    unsigned length = llvm_loop_ir(b, "load i32, ptr %%n%u", address);
    result = llvm_loop_ir(b, "uitofp i32 %%n%u to double", length);
  } else if (op == ZX_TRACE_JS_ITEM) {
    /* Check the index and tag before loading a value or committing work.
       Holes, accessors and coercing values return to the exact replay. */
    unsigned index = llvm_loop_integer(b, y, 0);
    llvm_loop_guard(b, llvm_loop_ir(b, "icmp sge i64 %%n%u, 0", index), 0);
    unsigned address = llvm_loop_output(b, offsetof(ZxLoopOutput, capacity));
    unsigned length = llvm_loop_ir(b, "load i32, ptr %%n%u", address);
    unsigned bound = llvm_loop_ir(b, "zext i32 %%n%u to i64", length);
    llvm_loop_guard(b, llvm_loop_ir(b, "icmp ult i64 %%n%u, %%n%u", index, bound), 0);
    address = llvm_loop_output(b, offsetof(ZxLoopOutput, input));
    unsigned input = llvm_loop_ir(b, "load ptr, ptr %%n%u", address);
    unsigned offset = llvm_loop_ir(b, "mul i64 %%n%u, %zu", index, sizeof(ZxValue));
    unsigned item =
        llvm_loop_ir(b, "getelementptr i8, ptr %%n%u, i64 %%n%u", input, offset);
    unsigned typep = llvm_loop_ir(b, "getelementptr i8, ptr %%n%u, i64 %zu", item,
                                  offsetof(ZxValue, type));
    unsigned type = llvm_loop_ir(b, "load i32, ptr %%n%u", typep);
    llvm_loop_guard(b, llvm_loop_ir(b, "icmp eq i32 %%n%u, %u", type, ZX_NUMBER), 0);
    unsigned numberp = llvm_loop_ir(b, "getelementptr i8, ptr %%n%u, i64 %zu", item,
                                    offsetof(ZxValue, number));
    result = llvm_loop_ir(b, "load double, ptr %%n%u", numberp);
  } else if (zx_guard_comparison(op)) {
    const char *predicates[] = {"oeq", "une", "olt", "ole", "ogt", "oge"};
    unsigned check = llvm_loop_ir(b, "fcmp %s double %%n%u, %%n%u",
                                  predicates[op - ZX_GUARD_EQ], x, y);
    result = llvm_loop_ir(b, "uitofp i1 %%n%u to double", check);
  } else if (op == ZX_TRACE_NOT || op == ZX_GUARD_TRUTH) {
    unsigned check = llvm_loop_ir(b, "fcmp %s double %%n%u, 0.0",
                                  op == ZX_TRACE_NOT ? "oeq" : "one", x);
    result = llvm_loop_ir(b, "uitofp i1 %%n%u to double", check);
  } else if (zx_guard_unary(op)) {
    result = x;
    if (op == ZX_GUARD_ABS) {
      result = llvm_loop_ir(b, "call double @llvm.fabs.f64(double %%n%u)", x);
    } else if (op == ZX_GUARD_INT) {
      unsigned magnitude =
          llvm_loop_ir(b, "call double @llvm.fabs.f64(double %%n%u)", x);
      llvm_loop_guard(
          b, llvm_loop_ir(b, "fcmp olt double %%n%u, 0x7FF0000000000000", magnitude),
          0);
      unsigned truncated =
          llvm_loop_ir(b, "call double @llvm.trunc.f64(double %%n%u)", x);
      result = llvm_loop_ir(b, "fadd double %%n%u, 0.0", truncated);
    }
  } else if (zx_guard_bits(op)) {
    unsigned left = llvm_loop_integer(b, x, 0), right = llvm_loop_integer(b, y, 0);
    if (op <= ZX_GUARD_BIT_XOR) {
      const char *names[] = {"and", "or", "xor"};
      unsigned bits = llvm_loop_ir(b, "%s i64 %%n%u, %%n%u",
                                   names[op - ZX_GUARD_BIT_AND], left, right);
      result = llvm_loop_ir(b, "sitofp i64 %%n%u to double", bits);
    } else {
      llvm_loop_guard(b, llvm_loop_ir(b, "icmp ule i64 %%n%u, 52", right), 0);
      if (op == ZX_GUARD_LEFT_SHIFT) {
        unsigned scale = llvm_loop_ir(b, "shl i64 1, %%n%u", right);
        unsigned number = llvm_loop_ir(b, "sitofp i64 %%n%u to double", scale);
        unsigned integer = llvm_loop_ir(b, "sitofp i64 %%n%u to double", left);
        result = llvm_loop_ir(b, "fmul double %%n%u, %%n%u", integer, number);
      } else {
        unsigned bits = llvm_loop_ir(b, "ashr i64 %%n%u, %%n%u", left, right);
        result = llvm_loop_ir(b, "sitofp i64 %%n%u to double", bits);
      }
    }
    llvm_loop_range(b, result);
  } else if (op == ZX_TRACE_REMAINDER) {
    unsigned right = llvm_loop_integer(b, y, 1), left = llvm_loop_integer(b, x, 1);
    llvm_loop_guard(b, llvm_loop_ir(b, "icmp ne i64 %%n%u, 0", right), 0);
    unsigned remainder = llvm_loop_ir(b, "srem i64 %%n%u, %%n%u", left, right);
    unsigned number = llvm_loop_ir(b, "sitofp i64 %%n%u to double", remainder);
    result = llvm_loop_ir(
        b, "call double @llvm.copysign.f64(double %%n%u, double %%n%u)", number, x);
  } else if (op == ZX_TRACE_FLOOR || op == ZX_GUARD_FLOOR_DIV ||
             op == ZX_GUARD_FLOOR_MOD) {
    unsigned number = x;
    if (op != ZX_TRACE_FLOOR) {
      llvm_loop_guard(b, llvm_loop_ir(b, "fcmp une double %%n%u, 0.0", y), 0);
      number = llvm_loop_ir(b, "fdiv double %%n%u, %%n%u", x, y);
    }
    result = llvm_loop_ir(b, "call double @llvm.floor.f64(double %%n%u)", number);
    if (op == ZX_GUARD_FLOOR_DIV) {
      llvm_loop_unsigned_zero(b, result);
    }
    if (op == ZX_GUARD_FLOOR_MOD) {
      unsigned product = llvm_loop_ir(b, "fmul double %%n%u, %%n%u", result, y);
      result = llvm_loop_ir(b, "fsub double %%n%u, %%n%u", x, product);
    }
  } else if (op <= ZX_GUARD_DIV || (op >= ZX_TRACE_PLAIN && op < ZX_TRACE_PLAIN + 4)) {
    const char *names[] = {"fadd", "fsub", "fmul", "fdiv"};
    if (op == ZX_GUARD_DIV) {
      llvm_loop_guard(b, llvm_loop_ir(b, "fcmp une double %%n%u, 0.0", y), 0);
    }
    result = llvm_loop_ir(b, "%s double %%n%u, %%n%u",
                          names[op >= ZX_TRACE_PLAIN ? op - ZX_TRACE_PLAIN : op], x, y);
    if (op < ZX_GUARD_DIV) {
      llvm_loop_range(b, result);
    }
    if (op == ZX_GUARD_MUL) {
      llvm_loop_unsigned_zero(b, result);
    }
  } else {
    return 0;
  }
  fprintf(b->out, "  store double %%n%u, ptr %%v%u\n", result, slot);
  return 1;
}

static int llvm_loop_path(ZxLoopIR *b, const ZxScalarTrace *t, unsigned first,
                          unsigned fork, unsigned alternate) {
  int pulled = first && t->iterator;
  for (unsigned i = first; i < t->count; ++i) {
    if (i == t->invariant) {
      fputs("  br label %header\nheader:\n", b->out);
    }
    const ZxTraceStep *s = t->steps + i;
    unsigned result = 0, slot = ZX_TRACE_REGS + i;
    if (s->op == ZX_TRACE_NEXT) {
      if (!t->iterator || t->store || pulled || i < t->invariant || i >= fork) {
        return 0;
      }
      pulled = 1;
      unsigned iteration = llvm_loop_ir(b, "load i32, ptr %%iteration");
      unsigned address = llvm_loop_output(b, offsetof(ZxLoopOutput, input));
      unsigned input = llvm_loop_ir(b, "load ptr, ptr %%n%u", address);
      unsigned index = llvm_loop_ir(b, "zext i32 %%n%u to i64", iteration);
      unsigned offset = llvm_loop_ir(b, "mul i64 %%n%u, %zu", index, sizeof(ZxValue));
      unsigned item =
          llvm_loop_ir(b, "getelementptr i8, ptr %%n%u, i64 %%n%u", input, offset);
      address = llvm_loop_output(b, offsetof(ZxLoopOutput, end));
      unsigned end = llvm_loop_ir(b, "load ptr, ptr %%n%u", address);
      llvm_loop_guard(b, llvm_loop_ir(b, "icmp ult ptr %%n%u, %%n%u", item, end), 0);
      unsigned typep = llvm_loop_ir(b, "getelementptr i8, ptr %%n%u, i64 %zu", item,
                                    offsetof(ZxValue, type));
      unsigned type = llvm_loop_ir(b, "load i32, ptr %%n%u", typep);
      llvm_loop_guard(b, llvm_loop_ir(b, "icmp eq i32 %%n%u, %u", type, ZX_NUMBER), 0);
      unsigned numberp = llvm_loop_ir(b, "getelementptr i8, ptr %%n%u, i64 %zu", item,
                                      offsetof(ZxValue, number));
      result = llvm_loop_ir(b, "load double, ptr %%n%u", numberp);
    } else if (s->op == ZX_TRACE_ROW || s->op == ZX_TRACE_KEY_NEXT) {
      if (pulled || i < t->invariant || !t->iterator ||
          (s->op == ZX_TRACE_ROW ? (!t->row || fork < ZX_TRACE_STEPS || t->append)
                                 : (!t->store || t->key != slot))) {
        return 0;
      }
      pulled = 1;
      unsigned iteration = llvm_loop_ir(b, "load i32, ptr %%iteration");
      llvm_loop_capacity(b, iteration);
      if (t->store) {
        unsigned pointer = llvm_loop_element(b, iteration);
        fprintf(b->out, "  store ptr %%n%u, ptr %%element\n", pointer);
      }
      if (s->op == ZX_TRACE_ROW) {
        unsigned address = llvm_loop_output(b, offsetof(ZxLoopOutput, slots));
        unsigned items = llvm_loop_ir(b, "load ptr, ptr %%n%u", address);
        unsigned start = llvm_loop_ir(b, "getelementptr i8, ptr %%n%u, i64 %zu", items,
                                      ZX_TRACE_BATCH * sizeof(ZxValue *));
        unsigned index = llvm_loop_ir(b, "zext i32 %%n%u to i64", iteration);
        unsigned pointer =
            llvm_loop_ir(b, "getelementptr double, ptr %%n%u, i64 %%n%u", start, index);
        result = llvm_loop_ir(b, "load double, ptr %%n%u", pointer);
      }
    } else if (s->op == ZX_TRACE_ROW_GET || s->op == ZX_GUARD_INDEX ||
               s->op == ZX_GUARD_MAP_GET || s->op == ZX_GUARD_MAP_GET_DEFAULT) {
      if (!t->store || !pulled ||
          (s->op == ZX_TRACE_ROW_GET
               ? !t->row
               : (s->left + 1u != t->store || s->right != t->key))) {
        return 0;
      }
      unsigned element = llvm_loop_ir(b, "load ptr, ptr %%element");
      unsigned pointer = llvm_loop_ir(b, "getelementptr i8, ptr %%n%u, i64 %zu",
                                      element, offsetof(ZxValue, number));
      result = llvm_loop_ir(b, "load double, ptr %%n%u", pointer);
    } else if (!llvm_loop_step(b, s, slot, i == fork ? alternate : 0)) {
      return 0;
    }
    if (result) {
      fprintf(b->out, "  store double %%n%u, ptr %%v%u\n", result, slot);
    }
  }
  if (t->iterator && !pulled) {
    return 0;
  }
  /* Validate the wide term before committing any iteration effects. */
  unsigned term = 0;
  if (b->wide != ZX_TRACE_REGS) {
    term = llvm_loop_integer(b, llvm_loop_value(b, t->alias[b->wide]), 0);
  }
  if (t->append) {
    unsigned address = llvm_loop_output(b, offsetof(ZxLoopOutput, count));
    unsigned count = llvm_loop_ir(b, "load i32, ptr %%n%u", address);
    llvm_loop_capacity(b, count);
    unsigned previous = llvm_loop_output(b, offsetof(ZxLoopOutput, previous));
    fprintf(b->out, "  store i32 %%n%u, ptr %%n%u\n", count, previous);
    if (t->element != 255) {
      unsigned items = llvm_loop_output(b, offsetof(ZxLoopOutput, items));
      unsigned base = llvm_loop_ir(b, "load ptr, ptr %%n%u", items);
      unsigned index = llvm_loop_ir(b, "zext i32 %%n%u to i64", count);
      unsigned pointer =
          llvm_loop_ir(b, "getelementptr double, ptr %%n%u, i64 %%n%u", base, index);
      unsigned value = llvm_loop_value(b, t->element);
      fprintf(b->out, "  store double %%n%u, ptr %%n%u\n", value, pointer);
      unsigned next = llvm_loop_ir(b, "add i32 %%n%u, 1", count);
      fprintf(b->out, "  store i32 %%n%u, ptr %%n%u\n", next, address);
    }
  }
  if (t->store) {
    unsigned element = llvm_loop_ir(b, "load ptr, ptr %%element");
    unsigned pointer = llvm_loop_ir(b, "getelementptr i8, ptr %%n%u, i64 %zu", element,
                                    offsetof(ZxValue, number));
    unsigned old = llvm_loop_ir(b, "load double, ptr %%n%u", pointer);
    unsigned undo = llvm_loop_output(b, offsetof(ZxLoopOutput, overwritten));
    fprintf(b->out, "  store double %%n%u, ptr %%n%u\n", old, undo);
    unsigned value = llvm_loop_value(b, t->element);
    fprintf(b->out, "  store double %%n%u, ptr %%n%u\n", value, pointer);
  }
  if (term) {
    if (!t->commit) {
      unsigned address = llvm_loop_output(b, offsetof(ZxLoopOutput, term));
      fprintf(b->out, "  store i64 %%n%u, ptr %%n%u\n", term, address);
    }
    unsigned address = llvm_loop_output(b, offsetof(ZxLoopOutput, total.lo));
    unsigned low = llvm_loop_ir(b, "load i64, ptr %%n%u", address);
    unsigned sum = llvm_loop_ir(b, "add i64 %%n%u, %%n%u", low, term);
    unsigned carry = llvm_loop_ir(b, "icmp ult i64 %%n%u, %%n%u", sum, low);
    unsigned extended = llvm_loop_ir(b, "zext i1 %%n%u to i64", carry);
    unsigned sign = llvm_loop_ir(b, "ashr i64 %%n%u, 63", term);
    fprintf(b->out, "  store i64 %%n%u, ptr %%n%u\n", sum, address);
    unsigned upper = llvm_loop_output(b, offsetof(ZxLoopOutput, total.hi));
    unsigned high = llvm_loop_ir(b, "load i64, ptr %%n%u", upper);
    unsigned step = llvm_loop_ir(b, "add i64 %%n%u, %%n%u", extended, sign);
    unsigned result = llvm_loop_ir(b, "add i64 %%n%u, %%n%u", high, step);
    fprintf(b->out, "  store i64 %%n%u, ptr %%n%u\n", result, upper);
  }
  unsigned values[6];
  for (unsigned j = 0; j < t->carried; ++j) {
    unsigned id = t->carry[j];
    if (id != b->wide) {
      values[j] = llvm_loop_value(b, t->alias[id]);
    }
  }
  for (unsigned j = 0; j < t->carried; ++j) {
    unsigned id = t->carry[j];
    if (id == b->wide) {
      continue;
    }
    if (!t->commit) {
      unsigned old = llvm_loop_value(b, id);
      unsigned previous =
          llvm_loop_ir(b, "getelementptr double, ptr %%previous, i64 %u", j);
      fprintf(b->out, "  store double %%n%u, ptr %%n%u\n", old, previous);
    }
    fprintf(b->out, "  store double %%n%u, ptr %%v%u\n", values[j], id);
  }
  unsigned iteration = llvm_loop_ir(b, "load i32, ptr %%iteration");
  unsigned next = llvm_loop_ir(b, "add i32 %%n%u, 1", iteration);
  fprintf(b->out, "  store i32 %%n%u, ptr %%iteration\n", next);
  unsigned again = llvm_loop_ir(b, "icmp ult i32 %%n%u, %u", next, zx_trace_limit(t));
  fprintf(b->out, "  br i1 %%n%u, label %%header, label %%exit\n", again);
  return 1;
}

static int llvm_loop_valid(const ZxScalarTrace *t, unsigned fork) {
  if ((!t->carried && !t->iterator) || t->carried > 6 || t->count > ZX_TRACE_STEPS ||
      t->invariant >= t->count || (t->iterator && t->commit) ||
      (t->store &&
       (!t->iterator || fork < ZX_TRACE_STEPS || t->append || t->store > t->slots ||
        t->type[t->store - 1] != ZX_TRACE_INDEXABLE)) ||
      (t->append && (t->commit || t->reads_array))) {
    return 0;
  }
  unsigned array = llvm_loop_array_source(t);
  for (unsigned i = 0; i < t->count; ++i) {
    if (((t->steps[i].op == ZX_TRACE_LEN || t->steps[i].op == ZX_TRACE_JS_ITEM) &&
         !array) ||
        t->steps[i].left >= ZX_TRACE_REGS + i ||
        t->steps[i].right >= ZX_TRACE_REGS + i) {
      return 0;
    }
  }
  for (unsigned j = 0; j < t->carried; ++j) {
    unsigned id = t->carry[j];
    if (id >= ZX_TRACE_REGS || t->alias[id] >= ZX_TRACE_REGS + t->count) {
      return 0;
    }
  }
  return !(t->store || (t->append && t->element != 255)) ||
         t->element < ZX_TRACE_REGS + t->count;
}

static int llvm_loop_emit(FILE *out, const ZxScalarTrace *t, const ZxScalarTrace *other,
                          unsigned fork, unsigned wide) {
  if (!llvm_loop_valid(t, fork) ||
      (fork < ZX_TRACE_STEPS &&
       (!other || !llvm_loop_valid(other, fork) || other->iterator != t->iterator ||
        other->append != t->append || fork < t->invariant || fork >= t->count ||
        fork >= other->count ||
        (t->steps[fork].op != ZX_TRACE_TRUE && t->steps[fork].op != ZX_TRACE_FALSE) ||
        llvm_loop_array_source(other) != llvm_loop_array_source(t) ||
        other->invariant != t->invariant || other->commit != t->commit ||
        other->carried != t->carried || memcmp(t->carry, other->carry, t->carried)))) {
    return 0;
  }
  ZxLoopIR b = {.out = out, .wide = wide};
  fputs("declare double @llvm.fabs.f64(double)\n"
        "declare double @llvm.floor.f64(double)\n"
        "declare double @llvm.trunc.f64(double)\n"
        "declare double @llvm.copysign.f64(double, double)\n"
        "define i32 @fn_zx_0(ptr %slots, ptr %previous, ptr %output) {\nentry:\n"
        "  %iteration = alloca i32\n  store i32 0, ptr %iteration\n"
        "  %element = alloca ptr\n",
        out);
  for (unsigned i = 0; i < ZX_TRACE_FIRST_LIST; ++i) {
    fprintf(out, "  %%v%u = alloca double\n", i);
  }
  for (unsigned i = 0; i < ZX_TRACE_REGS; ++i) {
    unsigned pointer = llvm_loop_ir(&b, "getelementptr double, ptr %%slots, i64 %u", i);
    unsigned value = llvm_loop_ir(&b, "load double, ptr %%n%u", pointer);
    fprintf(out, "  store double %%n%u, ptr %%v%u\n", value, i);
  }
  unsigned alternate = fork < ZX_TRACE_STEPS ? ++b.next : 0;
  if (!llvm_loop_path(&b, t, 0, fork, alternate)) {
    return 0;
  }
  if (alternate) {
    fprintf(out, "L%u:\n", alternate);
    if (!llvm_loop_path(&b, other, fork + 1, ZX_TRACE_STEPS, 0)) {
      return 0;
    }
  }
  fputs("exit:\n", out);
  for (unsigned j = 0; j < t->carried; ++j) {
    unsigned id = t->carry[j];
    unsigned pointer =
        llvm_loop_ir(&b, "getelementptr double, ptr %%slots, i64 %u", id);
    unsigned value = llvm_loop_value(&b, id);
    fprintf(out, "  store double %%n%u, ptr %%n%u\n", value, pointer);
  }
  unsigned iteration = llvm_loop_ir(&b, "load i32, ptr %%iteration");
  fprintf(out, "  ret i32 %%n%u\n}\n", iteration);
  return !ferror(out);
}

static char *llvm_loop_source(const ZxScalarTrace *t, const ZxScalarTrace *other,
                              unsigned fork, unsigned wide, size_t *length) {
  char *ir = NULL;
  FILE *out = open_memstream(&ir, length);
  if (!out) {
    zx_error("cannot allocate ZX01 loop IR");
  }
  int valid = llvm_loop_emit(out, t, other, fork, wide);
  if (fclose(out)) {
    valid = 0;
  }
  if (!valid || *length > 128 * 1024) {
    free(ir);
    return NULL;
  }
  return ir;
}

static __attribute__((noinline)) void
zx_jit_compile(ZxLoopCompiler *compiler, ZxLoopCode *code, const ZxScalarTrace *t,
               const ZxScalarTrace *other, unsigned fork) {
  ZxLoopWorker *worker = compiler->worker;
  if (__atomic_exchange_n(&worker->busy, 1, __ATOMIC_ACQ_REL)) {
    return;
  }
  if (worker->started) {
    int error = pthread_join(worker->thread, NULL);
    if (error) {
      zx_error("cannot join ZX01 LLVM compiler: %s", strerror(error));
    }
    worker->started = 0;
  }
  if (*worker->error) {
    zx_error("%s", worker->error);
  }
  code->attempted = 1;
  ++compiler->attempts;
  ZxLoopJob *job = calloc(1, sizeof *job);
  if (!job) {
    zx_error("cannot allocate ZX01 LLVM job");
  }
  job->worker = worker;
  job->epoch = compiler->attempts;
  job->site = (unsigned)(code - compiler->slots);
  __atomic_add_fetch(&worker->refs, 1, __ATOMIC_RELAXED);
  job->refs = 1;
  job->ir[0] = llvm_loop_source(t, other, fork, ZX_TRACE_REGS, job->length);
  if (!job->ir[0]) {
    zx_loop_job_drop(job);
    __atomic_store_n(&worker->busy, 0, __ATOMIC_RELEASE);
    return;
  }
  for (unsigned j = 0; j < t->carried; ++j) {
    unsigned id = t->carry[j];
    if (t->type[id] == ZX_NUMBER && zx_trace_reduction(t, id) &&
        (fork == ZX_TRACE_STEPS || zx_trace_reduction(other, id))) {
      job->ir[1] = llvm_loop_source(t, other, fork, id, job->length + 1);
      job->wide_slot = id;
      break;
    }
  }
  job->lookahead = (t->append || t->store || t->row) ? ZX_TRACE_BATCH : 0;
  if (t->store || t->row) {
    for (unsigned i = 0; i < t->count; ++i) {
      unsigned op = t->steps[i].op;
      job->map_only |= op == ZX_GUARD_MAP_GET || op == ZX_GUARD_MAP_GET_DEFAULT;
    }
  }
  job->refs = 2;
  zx_loop_event(job, "queued", job->length[0], job->ir[1] != NULL);
  int error = pthread_create(&worker->thread, NULL, zx_loop_work, job);
  if (error) {
    job->refs = 1;
    zx_loop_job_drop(job);
    __atomic_store_n(&worker->busy, 0, __ATOMIC_RELEASE);
    zx_error("cannot start ZX01 LLVM compiler: %s", strerror(error));
  }
  worker->started = 1;
  code->pending = job;
}
#endif
#endif
