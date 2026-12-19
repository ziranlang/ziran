/* Emit target-independent LLVM IR from the verified, reopened ZX graph.
 * Each body has its own CFG. Keep target ABI details in zx/compiled.c. */
#include "native_emit.h"
#include "../zx/i32.h"
#include "../zx/typed.h"
#include "../zx/opcodes.h"
#include "../zx/sha256.h"
#include <inttypes.h>
#include <math.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

static const char *const names[] = {
#define ZX_INSTRUCTION(name, id, count, ...) [id] = #name,
#include "../zx/instructions.def"
#undef ZX_INSTRUCTION
};

static void bytes(FILE *out, const char *name, const unsigned char *data, size_t n) {
  const char hex[] = "0123456789ABCDEF";
  fprintf(out, "@%s = hidden constant [%zu x i8] c\"", name, n);
  for (size_t i = 0; i < n;) {
    char buffer[3072];
    size_t used = 0;
    while (i < n && used < sizeof buffer) {
      unsigned x = data[i++];
      buffer[used++] = '\\';
      buffer[used++] = hex[x >> 4];
      buffer[used++] = hex[x & 15];
    }
    fwrite(buffer, 1, used, out);
  }
  fputs("\"\n", out);
}

enum { WORD_NONE = 0, WORD_I32 = 1, WORD_U32 = 2, WORD_BOTH = 3 };

typedef struct {
  unsigned char known;
  unsigned char tag;
  unsigned char is_const;
  unsigned char word;
  unsigned char fits_i64;
  unsigned char has_i32;
  uint32_t i32_id;
  uint32_t target; /* Capture-free function identity, plus one. */
  uint64_t bits;
} RegFact;

typedef struct {
  const ZxProgram *program;
  uint32_t **bindings;
  const uint32_t *runtime_ids;
  const CompilerNativeBinding *hints;
  uint32_t hint_count;
  const unsigned char *selected, *typed;
  unsigned char *scalar, *number_result;
} NativeCalls;

typedef struct {
  FILE *out;
  const NativeCalls *calls;
  const ZxFunction *f;
  uint32_t id;
  RegFact *facts;
  int uses_dense_slot;
  uint32_t byte_store;
  const ZxInstruction *line;
  uint32_t line_offset;
  uint32_t *operand_ops, operand_count, words;
  int direct_frames;
} Emitter;

static void address(FILE *out, uint32_t pc, const char *name, uint32_t reg) {
  fprintf(out, "  %%%s%u = getelementptr %%Value, ptr %%regs, i32 %u\n", name, pc, reg);
}

/* Only helper calls read operand arrays. Record their instructions in emission
 * order, including both sides of guarded operations. LLVM permits the constant
 * definition to follow its uses, so directly lowered operations need no slots. */
static uint32_t operands(Emitter *e, const ZxInstruction *op) {
  uint32_t offset = e->words;
  if (e->operand_count >= e->f->length || op->count > INT32_MAX - offset) {
    zx_error("native operand limit");
  }
  e->operand_ops[e->operand_count++] = (uint32_t)(op - e->f->code);
  e->words += op->count;
  return offset;
}

static void operation(Emitter *e, const ZxInstruction *op) {
  if (e->byte_store) {
    /* Arithmetic guard exits may coerce through user code or detach a view. */
    fputs("  store ptr null, ptr %borrow\n", e->out);
  }
  fprintf(e->out,
          "  call void @zx_op_%s(ptr %%ctx, ptr getelementptr (i32, ptr @args%u, i32 "
          "%u), i32 %u)\n",
          names[op->op], e->id, operands(e, op), op->count);
}

static void emit_line_call(Emitter *e) {
  /* Several guard exits can refer to the same pending source line. */
  if (e->line_offset == UINT32_MAX) {
    e->line_offset = operands(e, e->line);
  }
  fprintf(e->out,
          "  call void @zx_op_LINE(ptr %%ctx, ptr getelementptr (i32, ptr @args%u, i32 "
          "%u), i32 1)\n",
          e->id, e->line_offset);
}

static void flush_line(Emitter *e) {
  if (e->line) {
    emit_line_call(e);
    e->line = NULL;
  }
}

static void emit_operands(const Emitter *e) {
  if (!e->operand_count) {
    return;
  }
  fprintf(e->out, "@args%u = private unnamed_addr constant [%u x i32] [", e->id,
          e->words);
  uint32_t offset = 0;
  for (uint32_t i = 0; i < e->operand_count; i++) {
    const ZxInstruction *op = e->f->code + e->operand_ops[i];
    for (uint32_t j = 0; j < op->count; j++) {
      fprintf(e->out, "%si32 %u", offset++ ? "," : "", op->args[j]);
    }
  }
  fputs("]\n", e->out);
}

static void invalidate_all(Emitter *e) {
  memset(e->facts, 0, (e->f->registers ? e->f->registers : 1) * sizeof *e->facts);
}

static void clear_fact(Emitter *e, uint32_t reg) {
  if (reg < e->f->registers) {
    e->facts[reg] = (RegFact){0};
  }
}

static RegFact get_fact(const Emitter *e, uint32_t reg) {
  return reg < e->f->registers ? e->facts[reg] : (RegFact){0};
}

static int const_word(uint64_t bits, uint32_t *out) {
  double x;
  memcpy(&x, &bits, sizeof x);
  if (x >= -0x1p63 && x < 0x1p63) {
    *out = (uint32_t)(int64_t)x;
    return 1;
  }
  return 0;
}

static RegFact fact_number_const(uint64_t bits) {
  RegFact fact = {.known = 1, .tag = ZX_NUMBER, .is_const = 1, .bits = bits};
  double x;
  memcpy(&x, &bits, sizeof x);
  if (!(x == 0.0 && signbit(x))) {
    uint32_t w;
    if (const_word(bits, &w)) {
      if (x == (double)zx_i32_signed(w)) {
        fact.word |= WORD_I32;
      }
      if (x == (double)w) {
        fact.word |= WORD_U32;
      }
    }
  }
  return fact;
}

/* Tags, word ranges and guarded closure candidates cross control-flow edges. A register
 * still lives in the frame, with no LLVM temporary, literal or borrowed pointer carried
 * from a predecessor. Intersecting facts keeps exactly the common proofs. */
enum {
  FLOW_WORD_SHIFT = 3,
  FLOW_BOOL = 1,
  FLOW_NUMBER = 2,
  FLOW_FITS = FLOW_NUMBER | 4,
  FLOW_SIGNED = FLOW_FITS | (WORD_I32 << FLOW_WORD_SHIFT),
  FLOW_UNSIGNED = FLOW_FITS | (WORD_U32 << FLOW_WORD_SHIFT)
};

typedef struct {
  uint32_t target;
  unsigned char kind;
} FlowFact;

typedef struct {
  FlowFact **entry, *storage;
} RegisterFlow;

static uint32_t call_target(const NativeCalls *calls, uint32_t id);
static uint32_t binding_target(const NativeCalls *calls, uint32_t module,
                               uint32_t slot);

/* A sum or difference of two words has magnitude below 2^33. This only
 * proves that fptosi to i64 is safe, not that the result is a word. */
static int word_sum(unsigned op, unsigned x, unsigned y) {
  return op <= 1 && x && y;
}

static RegFact flow_fact(FlowFact value) {
  unsigned char kind = value.kind;
  if (kind & FLOW_NUMBER) {
    return (RegFact){.known = 1,
                     .tag = ZX_NUMBER,
                     .fits_i64 = (kind & FLOW_FITS) == FLOW_FITS,
                     .word = kind >> FLOW_WORD_SHIFT,
                     .target = value.target};
  }
  if (kind == FLOW_BOOL) {
    return (RegFact){.known = 1, .tag = ZX_BOOLEAN, .target = value.target};
  }
  return (RegFact){.target = value.target};
}

/* Classify successful results only. Dynamic operations still run, including
 * ToPrimitive, BigInt checks, throws and all reads through captured cells. */
static void flow_step(const ZxFunction *f, const ZxInstruction *op, FlowFact *state,
                      const NativeCalls *calls) {
  const uint32_t *a = op->args;
  unsigned char kind = 0;
  uint32_t target = 0;
  switch (op->op) {
  case ZX_OP_JUMP:
  case ZX_OP_BRANCH:
  case ZX_OP_RETURN:
  case ZX_OP_THROW:
  case ZX_OP_LINE:
  case ZX_OP_LOCAL_NEW:
  case ZX_OP_LOCAL_SET:
  case ZX_OP_GLOBAL_SET:
  case ZX_OP_CAPTURE_SET:
  case ZX_OP_SET:
    return;
  case ZX_OP_CLEAR:
    if (a[0] > f->registers || a[1] > f->registers - a[0]) {
      zx_error("bad native register range");
    }
    memset(state + a[0], 0, a[1] * sizeof *state);
    return;
  case ZX_OP_MOVE:
    kind = state[a[1]].kind;
    target = state[a[1]].target;
    break;
  case ZX_OP_GLOBAL_GET:
    target = calls ? binding_target(calls, a[1], a[2]) : 0;
    break;
  case ZX_OP_CLOSURE:
    target = calls && op->count == 2 ? call_target(calls, a[1]) : 0;
    break;
  case ZX_OP_NUMBER: {
    unsigned word = fact_number_const(((uint64_t)a[2] << 32) | a[1]).word;
    kind = word ? FLOW_FITS | (word << FLOW_WORD_SHIFT) : FLOW_NUMBER;
    break;
  }
  case ZX_OP_BOOLEAN:
    kind = FLOW_BOOL;
    break;
  case ZX_OP_ARGUMENT:
    if (a[1] < f->arity) {
      unsigned tag = f->parameters[a[1]];
      kind = tag == ZX_NUMBER ? FLOW_NUMBER : tag == ZX_BOOLEAN ? FLOW_BOOL : 0;
    }
    break;
  case ZX_OP_I32_ARGUMENT:
    kind = FLOW_UNSIGNED;
    break;
  case ZX_OP_I32:
    kind = a[1] == ZX01_COMPARE                ? FLOW_BOOL
           : a[1] == ZX01_CONVERT && a[2] == 3 ? FLOW_SIGNED
                                               : FLOW_UNSIGNED;
    break;
  case ZX_OP_UNARY:
    if (!a[1]) {
      kind = FLOW_BOOL;
    } else if (a[1] == 2 || (state[a[2]].kind & FLOW_NUMBER)) {
      kind = a[1] == 3 ? FLOW_SIGNED : FLOW_NUMBER;
    }
    break;
  case ZX_OP_BINARY: {
    unsigned x = state[a[2]].kind, y = state[a[3]].kind;
    if (a[1] >= 6 && a[1] <= 11) {
      kind = FLOW_BOOL;
    } else if (a[1] <= 5 && (x & y & FLOW_NUMBER)) {
      kind = word_sum(a[1], x >> FLOW_WORD_SHIFT, y >> FLOW_WORD_SHIFT) ? FLOW_FITS
                                                                        : FLOW_NUMBER;
    } else if (a[1] >= 12 && a[1] <= 17 && ((x | y) & FLOW_NUMBER)) {
      kind = a[1] == 17 ? FLOW_UNSIGNED : FLOW_SIGNED;
    }
    break;
  }
  default:
    /* The reader promotes private locals to MOVE. Loads of cells, globals
     * and properties are always unknown, even after a nearby store. */
    break;
  }
  if (op->count && a[0] < f->registers) {
    state[a[0]] = (FlowFact){.kind = kind, .target = target};
  }
}

static RegisterFlow register_flow(const ZxFunction *f, const unsigned char *label,
                                  const NativeCalls *calls) {
  RegisterFlow flow = {0};
  size_t width = f->registers;
  size_t blocks = 1;
  for (uint32_t i = 1; i < f->length; ++i) {
    blocks += label[i];
  }
  /* Keep the existing eight-million-slot proof budget for generated graphs. */
  if (blocks == 1 || !width || width > (8u << 20) / blocks) {
    return flow;
  }
  flow.entry = calloc(f->length, sizeof *flow.entry);
  flow.storage = calloc(blocks * width, sizeof *flow.storage);
  FlowFact *state = malloc(width * sizeof *state);
  unsigned char *queued = calloc(f->length, 1);
  uint32_t *work = calloc(blocks, sizeof *work);
  if (!flow.entry || !flow.storage || !state || !queued || !work) {
    zx_error("out of memory");
  }
  /* NULL is unreachable. The first incoming edge initializes a block. Later
   * edges can only lose bits, so loops converge without trusting a backedge. */
  flow.entry[0] = flow.storage;
  FlowFact *next = flow.storage + width;
  size_t count = 1;
  work[0] = 0;
  while (count) {
    uint32_t pc = work[--count];
    queued[pc] = 0;
    memcpy(state, flow.entry[pc], width * sizeof *state);
    do {
      flow_step(f, f->code + pc++, state, calls);
    } while (pc < f->length && !label[pc]);
    const ZxInstruction *last = f->code + pc - 1;
    uint32_t successors[2];
    unsigned n = 0;
    if (last->op == ZX_OP_BRANCH || last->op == ZX_OP_JUMP) {
      successors[n++] = last->args[last->op == ZX_OP_BRANCH];
    }
    if (pc < f->length && last->op != ZX_OP_JUMP && last->op != ZX_OP_RETURN &&
        last->op != ZX_OP_THROW) {
      successors[n++] = pc;
    }
    for (unsigned j = 0; j < n; ++j) {
      uint32_t dest = successors[j];
      FlowFact *old = flow.entry[dest];
      int changed = !old;
      if (!old) {
        flow.entry[dest] = memcpy(next, state, width * sizeof *state);
        next += width;
      } else {
        for (size_t k = 0; k < width; ++k) {
          unsigned char kind = old[k].kind & state[k].kind;
          uint32_t target = old[k].target == state[k].target ? old[k].target : 0;
          changed |= old[k].kind != kind || old[k].target != target;
          old[k] = (FlowFact){.kind = kind, .target = target};
        }
      }
      if (changed && !queued[dest]) {
        work[count++] = dest;
        queued[dest] = 1;
      }
    }
  }
  free(work);
  free(queued);
  free(state);
  return flow;
}

static void store_number_const(FILE *out, uint32_t pc, uint32_t dst, uint64_t bits) {
  address(out, pc, "d", dst);
  fprintf(out, "  store %%Value {i32 %u, double 0x%016" PRIX64 "}, ptr %%d%u\n",
          ZX_NUMBER, bits, pc);
}

static void copy_register(FILE *out, uint32_t pc, uint32_t dst, uint32_t src) {
  if (dst == src) {
    return;
  }
  address(out, pc, "a", src);
  address(out, pc, "d", dst);
  fprintf(out, "  %%v%u = load %%Value, ptr %%a%u\n  store %%Value %%v%u, ptr %%d%u\n",
          pc, pc, pc, pc);
}

/* Use the same truncation interval as zx_to_uint32. Ordered comparisons
 * keep NaN, infinities and out-of-range doubles out of fptosi. */
static void word_range_guard(FILE *out, uint32_t pc, int check_x, int check_y) {
  if (check_x) {
    fprintf(out,
            "  %%xlo%u = fcmp oge double %%x%u, 0xC3E0000000000000\n"
            "  %%xhi%u = fcmp olt double %%x%u, 0x43E0000000000000\n"
            "  %%xfit%u = and i1 %%xlo%u, %%xhi%u\n",
            pc, pc, pc, pc, pc, pc, pc);
  }
  if (check_y) {
    fprintf(out,
            "  %%ylo%u = fcmp oge double %%y%u, 0xC3E0000000000000\n"
            "  %%yhi%u = fcmp olt double %%y%u, 0x43E0000000000000\n"
            "  %%yfit%u = and i1 %%ylo%u, %%yhi%u\n",
            pc, pc, pc, pc, pc, pc, pc);
  }
  if (check_x && check_y) {
    fprintf(out, "  %%fits%u = and i1 %%xfit%u, %%yfit%u\n", pc, pc, pc);
  }
  if (check_x || check_y) {
    fprintf(out, "  br i1 %%%s%u, label %%word%u, label %%dyn%u\nword%u:\n",
            (check_x && check_y) ? "fits"
            : check_x            ? "xfit"
                                 : "yfit",
            pc, pc, pc, pc);
  }
}

static void word_binary(FILE *out, uint32_t k, uint32_t pc, int a_const, uint32_t xw,
                        int a_ssa, uint32_t a_id, int b_const, uint32_t yw, int b_ssa,
                        uint32_t b_id, int check_x, int check_y) {
  static const char *const words[] = {"and", "or", "xor", "shl", "ashr", "lshr"};
  word_range_guard(out, pc, check_x, check_y);
  char left_ref[32], right_ref[32];
  if (a_const) {
    snprintf(left_ref, sizeof left_ref, "%" PRId64, zx_i32_signed(xw));
  } else if (a_ssa) {
    snprintf(left_ref, sizeof left_ref, "%%res%u", a_id);
  } else {
    fprintf(out,
            "  %%xi%u = fptosi double %%x%u to i64\n"
            "  %%xw%u = trunc i64 %%xi%u to i32\n",
            pc, pc, pc, pc);
    snprintf(left_ref, sizeof left_ref, "%%xw%u", pc);
  }
  if (b_const) {
    uint32_t rhs = k >= 15 ? (yw & 31u) : yw;
    snprintf(right_ref, sizeof right_ref, "%" PRId64, zx_i32_signed(rhs));
  } else if (b_ssa) {
    if (k >= 15) {
      fprintf(out, "  %%shift%u = and i32 %%res%u, 31\n", pc, b_id);
      snprintf(right_ref, sizeof right_ref, "%%shift%u", pc);
    } else {
      snprintf(right_ref, sizeof right_ref, "%%res%u", b_id);
    }
  } else {
    fprintf(out,
            "  %%yi%u = fptosi double %%y%u to i64\n"
            "  %%yw%u = trunc i64 %%yi%u to i32\n",
            pc, pc, pc, pc);
    if (k >= 15) {
      fprintf(out, "  %%shift%u = and i32 %%yw%u, 31\n", pc, pc);
      snprintf(right_ref, sizeof right_ref, "%%shift%u", pc);
    } else {
      snprintf(right_ref, sizeof right_ref, "%%yw%u", pc);
    }
  }
  fprintf(out,
          "  %%res%u = %s i32 %s, %s\n"
          "  %%v%u = %sitofp i32 %%res%u to double\n",
          pc, words[k - 12], left_ref, right_ref, pc, k == 17 ? "u" : "s", pc);
}

/* Tagged operations on non-numbers still have the language's coercion and
 * exception semantics. Only the proven numeric edge uses IEEE operations. */
static const char *const number_ops[] = {
    "fadd",     "fsub",     "fmul",     "fdiv",     NULL,       NULL,
    "fcmp oeq", "fcmp une", "fcmp olt", "fcmp ole", "fcmp ogt", "fcmp oge"};

static void binary(Emitter *e, const ZxInstruction *op, uint32_t pc) {
  FILE *out = e->out;
  uint32_t k = op->args[1];
  int word = op->op == ZX_OP_BINARY && k >= 12 && k <= 17;
  if (!word && (k >= sizeof number_ops / sizeof *number_ops || !number_ops[k])) {
    flush_line(e);
    operation(e, op);
    clear_fact(e, op->args[0]);
    return;
  }
  uint32_t dst = op->args[0], left = op->args[2], right = op->args[3];
  RegFact fa = get_fact(e, left), fb = get_fact(e, right);
  uint32_t xw = 0, yw = 0;
  int a_const_word = word && fa.is_const && const_word(fa.bits, &xw);
  int b_const_word = word && fb.is_const && const_word(fb.bits, &yw);
  if (word && a_const_word && b_const_word) {
    uint32_t r = k == 12   ? (xw & yw)
                 : k == 13 ? (xw | yw)
                 : k == 14 ? (xw ^ yw)
                 : k == 15 ? (xw << (yw & 31u))
                 : k == 16 ? zx_i32_ashr(xw, yw)
                           : (xw >> (yw & 31u));
    double v = k == 17 ? (double)r : (double)zx_i32_signed(r);
    uint64_t bits;
    memcpy(&bits, &v, sizeof bits);
    store_number_const(out, pc, dst, bits);
    e->facts[dst] = fact_number_const(bits);
    return;
  }
  if (!word && k <= 2 && fa.is_const && fb.is_const) {
    double x, y;
    memcpy(&x, &fa.bits, sizeof x);
    memcpy(&y, &fb.bits, sizeof y);
    double v = k == 0 ? x + y : k == 1 ? x - y : x * y;
    if (isfinite(x) && isfinite(y) && isfinite(v)) {
      uint64_t bits;
      memcpy(&bits, &v, sizeof bits);
      store_number_const(out, pc, dst, bits);
      e->facts[dst] = fact_number_const(bits);
      return;
    }
  }
  if (word) {
    if (k == 17 && b_const_word && (yw & 31u) == 0 && (fa.word & WORD_U32)) {
      copy_register(out, pc, dst, left);
      e->facts[dst] = fa;
      return;
    }
    if (k == 12 && b_const_word && yw == UINT32_MAX && (fa.word & WORD_I32)) {
      copy_register(out, pc, dst, left);
      e->facts[dst] = fa;
      return;
    }
    if (k == 12 && a_const_word && xw == UINT32_MAX && (fb.word & WORD_I32)) {
      copy_register(out, pc, dst, right);
      e->facts[dst] = fb;
      return;
    }
  }
  int a_num = fa.known && fa.tag == ZX_NUMBER;
  int b_num = fb.known && fb.tag == ZX_NUMBER;
  int a_ssa = word && !a_const_word && fa.has_i32;
  int b_ssa = word && !b_const_word && fb.has_i32;
  int check_x = word && !a_const_word && !a_ssa && !fa.word && !fa.fits_i64;
  int check_y = word && !b_const_word && !b_ssa && !fb.word && !fb.fits_i64;
  int need_tag = !a_num || !b_num;
  int need_dyn = need_tag || check_x || check_y;
  if (!a_const_word && !a_ssa) {
    address(out, pc, "a", left);
  }
  if (!b_const_word && !b_ssa) {
    address(out, pc, "b", right);
  }
  address(out, pc, "d", dst);
  if (need_tag) {
    if (!a_num) {
      fprintf(out,
              "  %%ta%u = load i32, ptr %%a%u\n  %%na%u = icmp eq i32 %%ta%u, %u\n", pc,
              pc, pc, pc, ZX_NUMBER);
    }
    if (!b_num) {
      fprintf(out,
              "  %%tb%u = load i32, ptr %%b%u\n  %%nb%u = icmp eq i32 %%tb%u, %u\n", pc,
              pc, pc, pc, ZX_NUMBER);
    }
    if (!a_num && !b_num) {
      fprintf(out, "  %%ok%u = and i1 %%na%u, %%nb%u\n", pc, pc, pc);
    }
    fprintf(out, "  br i1 %%%s%u, label %%num%u, label %%dyn%u\nnum%u:\n",
            (!a_num && !b_num) ? "ok"
            : !a_num           ? "na"
                               : "nb",
            pc, pc, pc, pc);
  }
  if (!a_const_word && !a_ssa) {
    fprintf(out,
            "  %%ax%u = getelementptr %%Value, ptr %%a%u, i32 0, i32 1\n  %%x%u = load "
            "double, ptr %%ax%u\n",
            pc, pc, pc, pc);
  }
  if (!b_const_word && !b_ssa) {
    fprintf(out,
            "  %%bx%u = getelementptr %%Value, ptr %%b%u, i32 0, i32 1\n  %%y%u = load "
            "double, ptr %%bx%u\n",
            pc, pc, pc, pc);
  }
  if (word) {
    word_binary(out, k, pc, a_const_word, xw, a_ssa, fa.i32_id, b_const_word, yw, b_ssa,
                fb.i32_id, check_x, check_y);
  } else {
    fprintf(out, "  %%v%u = %s double %%x%u, %%y%u\n", pc, number_ops[k], pc, pc);
  }
  int comparison = !word && k >= 6;
  if (comparison) {
    fprintf(out, "  %%bool%u = uitofp i1 %%v%u to double\n", pc, pc);
  }
  fprintf(out,
          "  %%dx%u = getelementptr %%Value, ptr %%d%u, i32 0, i32 1\n  store i32 %u, "
          "ptr %%d%u\n  store double %%%s%u, ptr %%dx%u\n",
          pc, pc, comparison ? ZX_BOOLEAN : ZX_NUMBER, pc, comparison ? "bool" : "v",
          pc, pc);
  if (need_dyn) {
    fprintf(out, "  br label %%join%u\ndyn%u:\n", pc, pc);
    if (e->line) {
      emit_line_call(e);
    }
    operation(e, op);
    fprintf(out, "  br label %%join%u\njoin%u:\n", pc, pc);
  }
  if (comparison) {
    e->facts[dst] = (RegFact){.known = 1, .tag = ZX_BOOLEAN};
  } else if (word) {
    if (!need_dyn || a_num || b_num) {
      unsigned char w = k == 17 ? (b_const_word && (yw & 31u) ? WORD_BOTH : WORD_U32)
                        : k == 12 && ((a_const_word && xw <= INT32_MAX) ||
                                      (b_const_word && yw <= INT32_MAX))
                            ? WORD_BOTH
                            : WORD_I32;
      e->facts[dst] = (RegFact){.known = 1,
                                .tag = ZX_NUMBER,
                                .word = w,
                                .has_i32 = (unsigned char)!need_dyn,
                                .i32_id = pc};
    } else {
      clear_fact(e, dst);
    }
  } else if (!need_dyn) {
    e->facts[dst] = (RegFact){
        .known = 1, .tag = ZX_NUMBER, .fits_i64 = word_sum(k, fa.word, fb.word)};
  } else {
    clear_fact(e, dst);
  }
}

static void unary_number(Emitter *e, const ZxInstruction *op, uint32_t pc) {
  FILE *out = e->out;
  uint32_t dst = op->args[0], kind = op->args[1], src = op->args[2];
  RegFact fa = get_fact(e, src);
  uint32_t xw = 0;
  int c_word = kind == 3 && fa.is_const && const_word(fa.bits, &xw);
  if (c_word) {
    double v = (double)zx_i32_signed(~xw);
    uint64_t bits;
    memcpy(&bits, &v, sizeof bits);
    store_number_const(out, pc, dst, bits);
    e->facts[dst] = fact_number_const(bits);
    return;
  }
  if (kind == 1 && fa.is_const) {
    uint64_t bits = fa.bits ^ UINT64_C(0x8000000000000000);
    store_number_const(out, pc, dst, bits);
    e->facts[dst] = fact_number_const(bits);
    return;
  }
  if (kind == 2 && fa.known && fa.tag == ZX_NUMBER) {
    copy_register(out, pc, dst, src);
    e->facts[dst] = fa;
    return;
  }
  int a_num = fa.known && fa.tag == ZX_NUMBER;
  int a_ssa = kind == 3 && fa.has_i32;
  int check_x = kind == 3 && !a_ssa && !fa.word && !fa.fits_i64;
  int need_dyn = !a_num || check_x;
  if (!a_ssa) {
    address(out, pc, "a", src);
  }
  address(out, pc, "d", dst);
  if (!a_num) {
    fprintf(
        out,
        "  %%ta%u = load i32, ptr %%a%u\n  %%na%u = icmp eq i32 %%ta%u, %u\n  br i1 "
        "%%na%u, label %%num%u, label %%dyn%u\nnum%u:\n",
        pc, pc, pc, pc, ZX_NUMBER, pc, pc, pc, pc);
  }
  if (!a_ssa) {
    fprintf(out,
            "  %%ax%u = getelementptr %%Value, ptr %%a%u, i32 0, i32 1\n  %%x%u = load "
            "double, ptr %%ax%u\n",
            pc, pc, pc, pc);
  }
  if (kind == 3) {
    word_range_guard(out, pc, check_x, 0);
    if (a_ssa) {
      fprintf(out,
              "  %%res%u = xor i32 %%res%u, -1\n"
              "  %%v%u = sitofp i32 %%res%u to double\n",
              pc, fa.i32_id, pc, pc);
    } else {
      fprintf(out,
              "  %%xi%u = fptosi double %%x%u to i64\n"
              "  %%xw%u = trunc i64 %%xi%u to i32\n"
              "  %%res%u = xor i32 %%xw%u, -1\n"
              "  %%v%u = sitofp i32 %%res%u to double\n",
              pc, pc, pc, pc, pc, pc, pc, pc);
    }
  } else if (kind == 1) {
    fprintf(out, "  %%v%u = fneg double %%x%u\n", pc, pc);
  }
  fprintf(out,
          "  %%dx%u = getelementptr %%Value, ptr %%d%u, i32 0, i32 1\n  store i32 %u, "
          "ptr %%d%u\n  store double %%%s%u, ptr %%dx%u\n",
          pc, pc, ZX_NUMBER, pc, kind == 2 ? "x" : "v", pc, pc);
  if (need_dyn) {
    fprintf(out, "  br label %%join%u\ndyn%u:\n", pc, pc);
    if (e->line) {
      emit_line_call(e);
    }
    operation(e, op);
    fprintf(out, "  br label %%join%u\njoin%u:\n", pc, pc);
  }
  if (!need_dyn) {
    e->facts[dst] = (RegFact){.known = 1,
                              .tag = ZX_NUMBER,
                              .word = kind == 3 ? WORD_I32 : WORD_NONE,
                              .has_i32 = (unsigned char)(kind == 3),
                              .i32_id = pc};
  } else {
    clear_fact(e, dst);
  }
}

static int register_dead_after(const ZxFunction *f, const unsigned char *label,
                               uint32_t start, uint32_t reg) {
  for (uint32_t j = start; j < f->length && !label[j]; j++) {
    const ZxInstruction *op = f->code + j;
    const uint32_t *a = op->args;
    switch (op->op) {
    case ZX_OP_CLEAR:
      if (reg >= a[0] && reg < a[0] + a[1]) {
        return 1;
      }
      break;
    case ZX_OP_LINE:
      break;
    case ZX_OP_RETURN:
      return a[0] != reg;
    case ZX_OP_CALL:
      for (uint32_t k = 1; k < op->count; k++) {
        if (a[k] == reg) {
          return 0;
        }
      }
      if (a[0] == reg) {
        return 1;
      }
      break;
    case ZX_OP_LOCAL_SET:
    case ZX_OP_LOCAL_NEW:
      if (a[1] == reg) {
        return 0;
      }
      break;
    case ZX_OP_BUILTIN:
    case ZX_OP_LOCAL_GET:
    case ZX_OP_GLOBAL_GET:
    case ZX_OP_ARGUMENT:
    case ZX_OP_NUMBER:
    case ZX_OP_BOOLEAN:
    case ZX_OP_NULL:
    case ZX_OP_UNDEFINED:
      if (a[0] == reg) {
        return 1;
      }
      break;
    case ZX_OP_TYPED_UNBOX:
      if (a[2] == reg) {
        return 0;
      }
      if (a[0] == reg) {
        return 1;
      }
      break;
    case ZX_OP_I32:
    case ZX_OP_TYPED:
    case ZX_OP_TYPED_COMPARE:
      if (a[3] == reg || a[4] == reg) {
        return 0;
      }
      if (a[0] == reg) {
        return 1;
      }
      break;
    case ZX_OP_MOVE:
      if (a[1] == reg) {
        return 0;
      }
      if (a[0] == reg) {
        return 1;
      }
      break;
    case ZX_OP_BINARY:
      if (a[2] == reg || a[3] == reg) {
        return 0;
      }
      if (a[0] == reg) {
        return 1;
      }
      break;
    default:
      return 0;
    }
  }
  return 0;
}

/* The type intrinsic reads only the signed tag. Load it before writing the
 * result, since register allocation can reuse the argument slot. Keep the
 * builtin itself when another instruction can still observe its value. */
static void value_type_call(Emitter *e, const ZxInstruction *builtin,
                            const ZxInstruction *call, uint32_t pc, int dead) {
  FILE *out = e->out;
  uint32_t dst = call->args[0], src = call->args[2];
  if (!dead) {
    flush_line(e);
    operation(e, builtin);
  }
  clear_fact(e, builtin->args[0]);
  address(out, pc, "a", src);
  address(out, pc, "d", dst);
  fprintf(out,
          "  %%tag%u = load i32, ptr %%a%u\n"
          "  %%kind%u = sitofp i32 %%tag%u to double\n"
          "  %%dx%u = getelementptr %%Value, ptr %%d%u, i32 0, i32 1\n"
          "  store i32 %u, ptr %%d%u\n  store double %%kind%u, ptr %%dx%u\n",
          pc, pc, pc, pc, pc, pc, ZX_NUMBER, pc, pc, pc);
  e->facts[dst] = (RegFact){.known = 1, .tag = ZX_NUMBER};
}

/* Round a numeric argument exactly once. Preserve the original call for
 * coercions, including user code, and materialize a live builtin register. */
static void fround_call(Emitter *e, const ZxInstruction *builtin,
                        const ZxInstruction *call, uint32_t pc, int dead) {
  FILE *out = e->out;
  uint32_t dst = call->args[0], src = call->args[2];
  RegFact input = get_fact(e, src);
  int guard = !input.known || input.tag != ZX_NUMBER;
  if (!dead) {
    flush_line(e);
    operation(e, builtin);
  }
  clear_fact(e, builtin->args[0]);
  address(out, pc, "a", src);
  if (guard) {
    fprintf(out,
            "  %%ta%u = load i32, ptr %%a%u\n"
            "  %%na%u = icmp eq i32 %%ta%u, %u\n"
            "  br i1 %%na%u, label %%num%u, label %%dyn%u\nnum%u:\n",
            pc, pc, pc, pc, ZX_NUMBER, pc, pc, pc, pc);
  }
  address(out, pc, "d", dst);
  fprintf(out,
          "  %%ax%u = getelementptr %%Value, ptr %%a%u, i32 0, i32 1\n"
          "  %%x%u = load double, ptr %%ax%u\n"
          "  %%f%u = fptrunc double %%x%u to float\n"
          "  %%v%u = fpext float %%f%u to double\n"
          "  %%dx%u = getelementptr %%Value, ptr %%d%u, i32 0, i32 1\n"
          "  store i32 %u, ptr %%d%u\n  store double %%v%u, ptr %%dx%u\n",
          pc, pc, pc, pc, pc, pc, pc, pc, pc, pc, ZX_NUMBER, pc, pc, pc);
  if (guard) {
    fprintf(out, "  br label %%join%u\ndyn%u:\n", pc, pc);
    if (e->line) {
      emit_line_call(e);
    }
    if (dead) {
      operation(e, builtin);
    }
    operation(e, call);
    fprintf(out, "  br label %%join%u\njoin%u:\n", pc, pc);
  }
  e->facts[dst] = (RegFact){.known = 1, .tag = ZX_NUMBER};
}

static void imul_call(Emitter *e, const ZxInstruction *builtin,
                      const ZxInstruction *call, uint32_t pc) {
  FILE *out = e->out;
  uint32_t dst = call->args[0], left = call->args[2], right = call->args[3];
  RegFact fa = get_fact(e, left), fb = get_fact(e, right);
  uint32_t xw = 0, yw = 0;
  int a_const = fa.is_const && const_word(fa.bits, &xw);
  int b_const = fb.is_const && const_word(fb.bits, &yw);
  if (a_const && b_const) {
    double v = (double)zx_i32_signed(xw * yw);
    uint64_t bits;
    memcpy(&bits, &v, sizeof bits);
    store_number_const(out, pc, dst, bits);
    e->facts[dst] = fact_number_const(bits);
    return;
  }
  int a_num = fa.known && fa.tag == ZX_NUMBER;
  int b_num = fb.known && fb.tag == ZX_NUMBER;
  int a_ssa = !a_const && fa.has_i32;
  int b_ssa = !b_const && fb.has_i32;
  int check_x = !a_const && !a_ssa && !fa.word && !fa.fits_i64;
  int check_y = !b_const && !b_ssa && !fb.word && !fb.fits_i64;
  int need_tag = !a_num || !b_num;
  int need_dyn = need_tag || check_x || check_y;
  if (!a_const && !a_ssa) {
    address(out, pc, "a", left);
  }
  if (!b_const && !b_ssa) {
    address(out, pc, "b", right);
  }
  address(out, pc, "d", dst);
  if (need_tag) {
    if (!a_num) {
      fprintf(out,
              "  %%ta%u = load i32, ptr %%a%u\n  %%na%u = icmp eq i32 %%ta%u, %u\n", pc,
              pc, pc, pc, ZX_NUMBER);
    }
    if (!b_num) {
      fprintf(out,
              "  %%tb%u = load i32, ptr %%b%u\n  %%nb%u = icmp eq i32 %%tb%u, %u\n", pc,
              pc, pc, pc, ZX_NUMBER);
    }
    if (!a_num && !b_num) {
      fprintf(out, "  %%ok%u = and i1 %%na%u, %%nb%u\n", pc, pc, pc);
    }
    fprintf(out, "  br i1 %%%s%u, label %%num%u, label %%dyn%u\nnum%u:\n",
            (!a_num && !b_num) ? "ok"
            : !a_num           ? "na"
                               : "nb",
            pc, pc, pc, pc);
  }
  if (!a_const && !a_ssa) {
    fprintf(out,
            "  %%ax%u = getelementptr %%Value, ptr %%a%u, i32 0, i32 1\n  %%x%u = load "
            "double, ptr %%ax%u\n",
            pc, pc, pc, pc);
  }
  if (!b_const && !b_ssa) {
    fprintf(out,
            "  %%bx%u = getelementptr %%Value, ptr %%b%u, i32 0, i32 1\n  %%y%u = load "
            "double, ptr %%bx%u\n",
            pc, pc, pc, pc);
  }
  word_range_guard(out, pc, check_x, check_y);
  char left_ref[32], right_ref[32];
  if (a_const) {
    snprintf(left_ref, sizeof left_ref, "%" PRId64, zx_i32_signed(xw));
  } else if (a_ssa) {
    snprintf(left_ref, sizeof left_ref, "%%res%u", fa.i32_id);
  } else {
    fprintf(
        out,
        "  %%xi%u = fptosi double %%x%u to i64\n  %%xw%u = trunc i64 %%xi%u to i32\n",
        pc, pc, pc, pc);
    snprintf(left_ref, sizeof left_ref, "%%xw%u", pc);
  }
  if (b_const) {
    snprintf(right_ref, sizeof right_ref, "%" PRId64, zx_i32_signed(yw));
  } else if (b_ssa) {
    snprintf(right_ref, sizeof right_ref, "%%res%u", fb.i32_id);
  } else {
    fprintf(
        out,
        "  %%yi%u = fptosi double %%y%u to i64\n  %%yw%u = trunc i64 %%yi%u to i32\n",
        pc, pc, pc, pc);
    snprintf(right_ref, sizeof right_ref, "%%yw%u", pc);
  }
  fprintf(out,
          "  %%res%u = mul i32 %s, %s\n  %%v%u = sitofp i32 %%res%u to double\n"
          "  %%dx%u = getelementptr %%Value, ptr %%d%u, i32 0, i32 1\n  store i32 %u, "
          "ptr %%d%u\n  store double %%v%u, ptr %%dx%u\n",
          pc, left_ref, right_ref, pc, pc, pc, pc, ZX_NUMBER, pc, pc, pc);
  if (need_dyn) {
    fprintf(out, "  br label %%join%u\ndyn%u:\n", pc, pc);
    if (e->line) {
      emit_line_call(e);
    }
    operation(e, builtin);
    operation(e, call);
    fprintf(out, "  br label %%join%u\njoin%u:\n", pc, pc);
  }
  e->facts[dst] = (RegFact){.known = 1,
                            .tag = ZX_NUMBER,
                            .word = WORD_I32,
                            .has_i32 = (unsigned char)!need_dyn,
                            .i32_id = pc};
}

static void i32_load_operand(Emitter *e, uint32_t pc, char side, uint32_t reg,
                             char out_ref[32]) {
  RegFact f = get_fact(e, reg);
  uint32_t w = 0;
  if (f.is_const && const_word(f.bits, &w)) {
    snprintf(out_ref, 32, "%" PRId64, zx_i32_signed(w));
    return;
  }
  if (f.has_i32) {
    snprintf(out_ref, 32, "%%res%u", f.i32_id);
    return;
  }
  char aname[4] = {side, 0};
  address(e->out, pc, aname, reg);
  fprintf(e->out,
          "  %%%cp%u = getelementptr %%Value, ptr %%%c%u, i32 0, i32 1\n"
          "  %%%cd%u = load double, ptr %%%cp%u\n"
          "  %%%cw%u = fptoui double %%%cd%u to i32\n",
          side, pc, side, pc, side, pc, side, pc, side, pc, side, pc);
  snprintf(out_ref, 32, "%%%cw%u", side, pc);
}

/* Lower verified ZX01 i32 instructions directly to native LLVM i32.
   All verified i32 operands carry exact unsigned 32-bit patterns in Number slots.
   Trapping divisions and out-of-range float conversions defer to zx_op_I32. */
static void i32_op(Emitter *e, const ZxInstruction *op, uint32_t pc) {
  FILE *out = e->out;
  uint32_t dst = op->args[0], kind = op->args[1], mode = op->args[2];
  uint32_t left = op->args[3], right = op->args[4];
  if (kind == ZX01_CONVERT) {
    if (mode == 3 || mode == 4) {
      char lhs[32];
      i32_load_operand(e, pc, 'a', left, lhs);
      address(out, pc, "d", dst);
      fprintf(out,
              "  %%res%u = add i32 %s, 0\n"
              "  %%v%u = %sitofp i32 %%res%u to double\n"
              "  %%dx%u = getelementptr %%Value, ptr %%d%u, i32 0, i32 1\n"
              "  store i32 %u, ptr %%d%u\n"
              "  store double %%v%u, ptr %%dx%u\n",
              pc, lhs, pc, mode == 3 ? "s" : "u", pc, pc, pc, ZX_NUMBER, pc, pc, pc);
      e->facts[dst] = (RegFact){.known = 1,
                                .tag = ZX_NUMBER,
                                .word = mode == 3 ? WORD_I32 : WORD_U32,
                                .has_i32 = 1,
                                .i32_id = pc};
      return;
    }
    if (mode == 5 || mode == 6) {
      address(out, pc, "a", left);
      address(out, pc, "d", dst);
      fprintf(out,
              "  %%ap%u = getelementptr %%Value, ptr %%a%u, i32 0, i32 1\n"
              "  %%ad%u = load double, ptr %%ap%u\n"
              "  %%tr%u = call double @llvm.trunc.f64(double %%ad%u)\n"
              "  %%lo%u = fcmp oge double %%tr%u, %s\n"
              "  %%hi%u = fcmp ole double %%tr%u, %s\n"
              "  %%ok%u = and i1 %%lo%u, %%hi%u\n"
              "  br i1 %%ok%u, label %%hit%u, label %%dyn%u\nhit%u:\n",
              pc, pc, pc, pc, pc, pc, pc, pc,
              mode == 5 ? "0xC1E0000000000000" : "0x0000000000000000", pc, pc,
              mode == 5 ? "0x41DFFFFFFFC00000" : "0x41EFFFFFFFE00000", pc, pc, pc, pc,
              pc, pc, pc);
      fprintf(out,
              "  %%res%u = fpto%si double %%tr%u to i32\n"
              "  %%v%u = uitofp i32 %%res%u to double\n"
              "  %%dx%u = getelementptr %%Value, ptr %%d%u, i32 0, i32 1\n"
              "  store i32 %u, ptr %%d%u\n"
              "  store double %%v%u, ptr %%dx%u\n"
              "  br label %%join%u\ndyn%u:\n",
              pc, mode == 5 ? "s" : "u", pc, pc, pc, pc, pc, ZX_NUMBER, pc, pc, pc, pc,
              pc);
      if (e->line) {
        emit_line_call(e);
      }
      operation(e, op);
      fprintf(out, "  br label %%join%u\njoin%u:\n", pc, pc);
      e->facts[dst] = (RegFact){.known = 1, .tag = ZX_NUMBER, .word = WORD_U32};
      return;
    }
    flush_line(e);
    operation(e, op);
    clear_fact(e, dst);
    return;
  }
  if (kind == ZX01_COMPARE) {
    static const char *const preds[] = {"eq",  "ne",  "slt", "sle", "sgt",
                                        "sge", "ult", "ule", "ugt", "uge"};
    if (mode >= sizeof preds / sizeof *preds) {
      flush_line(e);
      operation(e, op);
      clear_fact(e, dst);
      return;
    }
    char lhs[32], rhs[32];
    i32_load_operand(e, pc, 'a', left, lhs);
    i32_load_operand(e, pc, 'b', right, rhs);
    address(out, pc, "d", dst);
    fprintf(out,
            "  %%cmp%u = icmp %s i32 %s, %s\n"
            "  %%v%u = uitofp i1 %%cmp%u to double\n"
            "  %%dx%u = getelementptr %%Value, ptr %%d%u, i32 0, i32 1\n"
            "  store i32 %u, ptr %%d%u\n"
            "  store double %%v%u, ptr %%dx%u\n",
            pc, preds[mode], lhs, rhs, pc, pc, pc, pc, ZX_BOOLEAN, pc, pc, pc);
    e->facts[dst] = (RegFact){.known = 1, .tag = ZX_BOOLEAN};
    return;
  }
  if (kind == ZX01_NEG) {
    char lhs[32];
    i32_load_operand(e, pc, 'a', left, lhs);
    address(out, pc, "d", dst);
    fprintf(out,
            "  %%res%u = sub i32 0, %s\n"
            "  %%v%u = uitofp i32 %%res%u to double\n"
            "  %%dx%u = getelementptr %%Value, ptr %%d%u, i32 0, i32 1\n"
            "  store i32 %u, ptr %%d%u\n"
            "  store double %%v%u, ptr %%dx%u\n",
            pc, lhs, pc, pc, pc, pc, ZX_NUMBER, pc, pc, pc);
    e->facts[dst] = (RegFact){
        .known = 1, .tag = ZX_NUMBER, .word = WORD_U32, .has_i32 = 1, .i32_id = pc};
    return;
  }
  if (kind == ZX01_SDIV || kind == ZX01_UDIV || kind == ZX01_SREM ||
      kind == ZX01_UREM) {
    char lhs[32], rhs[32];
    i32_load_operand(e, pc, 'a', left, lhs);
    i32_load_operand(e, pc, 'b', right, rhs);
    address(out, pc, "d", dst);
    fprintf(out,
            "  %%nz%u = icmp ne i32 %s, 0\n"
            "  br i1 %%nz%u, label %%hit%u, label %%dyn%u\nhit%u:\n",
            pc, rhs, pc, pc, pc, pc);
    if (kind == ZX01_SDIV || kind == ZX01_SREM) {
      /* Widen to i64 so INT32_MIN / -1 matches zx_i32 without UB. */
      fprintf(out,
              "  %%sx%u = sext i32 %s to i64\n"
              "  %%sy%u = sext i32 %s to i64\n"
              "  %%q%u = %s i64 %%sx%u, %%sy%u\n"
              "  %%res%u = trunc i64 %%q%u to i32\n",
              pc, lhs, pc, rhs, pc, kind == ZX01_SDIV ? "sdiv" : "srem", pc, pc, pc,
              pc);
    } else {
      fprintf(out, "  %%res%u = %s i32 %s, %s\n", pc,
              kind == ZX01_UDIV ? "udiv" : "urem", lhs, rhs);
    }
    fprintf(out,
            "  %%v%u = uitofp i32 %%res%u to double\n"
            "  %%dx%u = getelementptr %%Value, ptr %%d%u, i32 0, i32 1\n"
            "  store i32 %u, ptr %%d%u\n"
            "  store double %%v%u, ptr %%dx%u\n"
            "  br label %%join%u\ndyn%u:\n",
            pc, pc, pc, pc, ZX_NUMBER, pc, pc, pc, pc, pc);
    if (e->line) {
      emit_line_call(e);
    }
    operation(e, op);
    fprintf(out, "  br label %%join%u\njoin%u:\n", pc, pc);
    e->facts[dst] = (RegFact){.known = 1, .tag = ZX_NUMBER, .word = WORD_U32};
    return;
  }
  const char *mnemonic = kind == ZX01_ADD    ? "add"
                         : kind == ZX01_SUB  ? "sub"
                         : kind == ZX01_MUL  ? "mul"
                         : kind == ZX01_BAND ? "and"
                         : kind == ZX01_BOR  ? "or"
                         : kind == ZX01_XOR  ? "xor"
                         : kind == ZX01_SHL  ? "shl"
                         : kind == ZX01_LSHR ? "lshr"
                         : kind == ZX01_ASHR ? "ashr"
                                             : NULL;
  if (!mnemonic) {
    flush_line(e);
    operation(e, op);
    clear_fact(e, dst);
    return;
  }
  char lhs[32], rhs[32];
  i32_load_operand(e, pc, 'a', left, lhs);
  i32_load_operand(e, pc, 'b', right, rhs);
  if (kind == ZX01_SHL || kind == ZX01_LSHR || kind == ZX01_ASHR) {
    fprintf(out, "  %%sh%u = and i32 %s, 31\n", pc, rhs);
    snprintf(rhs, sizeof rhs, "%%sh%u", pc);
  }
  address(out, pc, "d", dst);
  fprintf(out,
          "  %%res%u = %s i32 %s, %s\n"
          "  %%v%u = uitofp i32 %%res%u to double\n"
          "  %%dx%u = getelementptr %%Value, ptr %%d%u, i32 0, i32 1\n"
          "  store i32 %u, ptr %%d%u\n"
          "  store double %%v%u, ptr %%dx%u\n",
          pc, mnemonic, lhs, rhs, pc, pc, pc, pc, ZX_NUMBER, pc, pc, pc);
  e->facts[dst] = (RegFact){
      .known = 1, .tag = ZX_NUMBER, .word = WORD_U32, .has_i32 = 1, .i32_id = pc};
}

static void i32_argument(Emitter *e, const ZxInstruction *op, uint32_t pc) {
  FILE *out = e->out;
  uint32_t dst = op->args[0], index = op->args[1];
  if (index >= e->f->arity) {
    flush_line(e);
    operation(e, op);
    e->facts[dst] = (RegFact){.known = 1, .tag = ZX_NUMBER, .word = WORD_U32};
    return;
  }
  int known_num = e->f->parameters[index] == ZX_NUMBER;
  fprintf(out, "  %%a%u = getelementptr %%Value, ptr %%args, i32 %u\n", pc, index);
  address(out, pc, "d", dst);
  if (!known_num) {
    fprintf(
        out,
        "  %%ta%u = load i32, ptr %%a%u\n  %%na%u = icmp eq i32 %%ta%u, %u\n  br i1 "
        "%%na%u, label %%num%u, label %%dyn%u\nnum%u:\n",
        pc, pc, pc, pc, ZX_NUMBER, pc, pc, pc, pc);
  }
  fprintf(out,
          "  %%ax%u = getelementptr %%Value, ptr %%a%u, i32 0, i32 1\n"
          "  %%x%u = load double, ptr %%ax%u\n"
          "  %%lo%u = fcmp oge double %%x%u, 0x0000000000000000\n"
          "  %%hi%u = fcmp ole double %%x%u, 0x41EFFFFFFFE00000\n"
          "  %%in%u = and i1 %%lo%u, %%hi%u\n"
          "  br i1 %%in%u, label %%rng%u, label %%dyn%u\nrng%u:\n"
          "  %%res%u = fptoui double %%x%u to i32\n"
          "  %%rt%u = uitofp i32 %%res%u to double\n"
          "  %%ex%u = fcmp oeq double %%rt%u, %%x%u\n"
          "  br i1 %%ex%u, label %%hit%u, label %%dyn%u\nhit%u:\n"
          "  %%dx%u = getelementptr %%Value, ptr %%d%u, i32 0, i32 1\n"
          "  store i32 %u, ptr %%d%u\n"
          "  store double %%rt%u, ptr %%dx%u\n"
          "  br label %%join%u\ndyn%u:\n",
          pc, pc, pc, pc, pc, pc, pc, pc, pc, pc, pc, pc, pc, pc, pc, pc, pc, pc, pc,
          pc, pc, pc, pc, pc, pc, pc, pc, pc, ZX_NUMBER, pc, pc, pc, pc, pc);
  if (e->line) {
    emit_line_call(e);
  }
  operation(e, op);
  fprintf(out, "  br label %%join%u\njoin%u:\n", pc, pc);
  e->facts[dst] = (RegFact){.known = 1, .tag = ZX_NUMBER, .word = WORD_U32};
}

static void predicate(Emitter *e, uint32_t i, uint32_t reg, int lua) {
  FILE *out = e->out;
  RegFact f = get_fact(e, reg);
  if (f.known && f.tag == ZX_BOOLEAN) {
    address(out, i, "a", reg);
    fprintf(out,
            "  %%p%u = getelementptr %%Value, ptr %%a%u, i32 0, i32 1\n  %%x%u = load "
            "double, ptr %%p%u\n  %%cond%u = fcmp une double %%x%u, 0.0\n",
            i, i, i, i, i, i);
    return;
  }
  if (!lua) {
    if (f.known && f.tag == ZX_NUMBER) {
      address(out, i, "a", reg);
      fprintf(
          out,
          "  %%p%u = getelementptr %%Value, ptr %%a%u, i32 0, i32 1\n  %%x%u = load "
          "double, ptr %%p%u\n  %%cond%u = fcmp one double %%x%u, 0.0\n",
          i, i, i, i, i, i);
      return;
    }
    if (f.known && (f.tag == ZX_VOID || f.tag == ZX_NULL)) {
      fprintf(out, "  %%cond%u = or i1 false, false\n", i);
      return;
    }
    address(out, i, "a", reg);
    fprintf(out,
            "  %%tag%u = load i32, ptr %%a%u\n  %%in%u = icmp eq i32 %%tag%u, %u\n  "
            "%%ib%u = icmp eq i32 %%tag%u, %u\n  %%inb%u = or i1 %%in%u, %%ib%u\n  "
            "br i1 %%inb%u, label %%pnum%u, label %%poth%u\npnum%u:\n",
            i, i, i, i, ZX_NUMBER, i, i, ZX_BOOLEAN, i, i, i, i, i, i, i);
    fprintf(out,
            "  %%p%u = getelementptr %%Value, ptr %%a%u, i32 0, i32 1\n  %%x%u = load "
            "double, ptr %%p%u\n  %%pn%u = fcmp one double %%x%u, 0.0\n  br label "
            "%%pjoin%u\npoth%u:\n",
            i, i, i, i, i, i, i, i);
    fprintf(out,
            "  %%iv%u = icmp eq i32 %%tag%u, %u\n  %%iu%u = icmp eq i32 %%tag%u, %u\n  "
            "%%ivn%u = or i1 %%iv%u, %%iu%u\n  br i1 %%ivn%u, label %%pjoin%u, label "
            "%%pdyn%u\npdyn%u:\n",
            i, i, ZX_VOID, i, i, ZX_NULL, i, i, i, i, i, i, i);
    fprintf(out,
            "  %%is%u = icmp eq i32 %%tag%u, %u\n  %%id%u = icmp eq i32 %%tag%u, %u\n  "
            "%%isd%u = or i1 %%is%u, %%id%u\n  br i1 %%isd%u, label %%pcall%u, label "
            "%%pjoin%u\npcall%u:\n",
            i, i, ZX_STRING, i, i, ZX_USERDATA, i, i, i, i, i, i, i);
    fprintf(
        out,
        "  %%t%u = call i32 @zx_ir_truth(ptr %%ctx, i32 %u)\n  %%pc%u = icmp ne i32 "
        "%%t%u, 0\n  br label %%pjoin%u\npjoin%u:\n  %%cond%u = phi i1 [ %%pn%u, "
        "%%pnum%u ], [ false, %%poth%u ], [ true, %%pdyn%u ], [ %%pc%u, %%pcall%u ]\n",
        i, reg, i, i, i, i, i, i, i, i, i, i, i);
    return;
  }
  address(out, i, "a", reg);
  fprintf(out,
          "  %%p%u = getelementptr %%Value, ptr %%a%u, i32 0, i32 1\n  %%x%u = load "
          "double, ptr %%p%u\n",
          i, i, i, i);
  fprintf(out,
          "  %%tag%u = load i32, ptr %%a%u\n  %%def%u = icmp ne i32 %%tag%u, %u\n  "
          "%%nn%u = icmp ne i32 %%tag%u, %u\n",
          i, i, i, i, ZX_VOID, i, i, ZX_NULL);
  fprintf(out,
          "  %%live%u = and i1 %%def%u, %%nn%u\n  %%bool%u = icmp eq i32 %%tag%u, %u\n "
          " %%nz%u = fcmp une double %%x%u, 0.0\n  %%cond%u = select i1 %%bool%u, i1 "
          "%%nz%u, i1 %%live%u\n",
          i, i, i, i, i, ZX_BOOLEAN, i, i, i, i, i, i);
}

static void test_value(Emitter *e, const ZxInstruction *op, uint32_t i) {
  uint32_t reg = op->args[2];
  predicate(e, i, reg, op->op != ZX_OP_UNARY);
  fprintf(e->out, "  %%inv%u = xor i1 %%cond%u, true\n", i, i);
  address(e->out, i, "d", op->args[0]);
  fprintf(e->out,
          "  %%v%u = uitofp i1 %%%s%u to double\n  %%dx%u = getelementptr %%Value, ptr "
          "%%d%u, i32 0, i32 1\n  store i32 %u, ptr %%d%u\n  store double %%v%u, ptr "
          "%%dx%u\n",
          i, "inv", i, i, i, ZX_BOOLEAN, i, i, i);
  e->facts[op->args[0]] = (RegFact){.known = 1, .tag = ZX_BOOLEAN};
}

/* Match the ZxHeap prefix through items. Its two size_t fields take a pointer
   slot each, so the target data layout determines their offsets and widths.
   Reject all special arrays, side records (including property descriptors),
   absent elements and holes. For proven unsigned words only UINT32_MAX is
   a property name instead of an array index. */
static void dense_slot(FILE *out) {
  _Static_assert(sizeof(size_t) == sizeof(void *) &&
                     offsetof(ZxHeap, builtin) == sizeof(void *) + 2 &&
                     sizeof(((ZxHeap *)0)->builtin) == 2 &&
                     offsetof(ZxHeap, length) == sizeof(void *) + 8 &&
                     offsetof(ZxHeap, data) == 3 * sizeof(void *) + 8 &&
                     offsetof(ZxHeap, items) == 4 * sizeof(void *) + 8,
                 "update the LLVM array prefix for this heap layout");
  fputs("%Array = type {ptr, i16, i16, i32, ptr, ptr, ptr, ptr}\n"
        "define internal ptr @zx_dense_slot(ptr %base, ptr %key, i1 %unsigned) "
        "alwaysinline {\n"
        "entry:\n"
        "  %tag = load i32, ptr %base\n"
        "  %ktag = load i32, ptr %key\n",
        out);
  fprintf(out,
          "  %%array = icmp eq i32 %%tag, %u\n"
          "  %%number = icmp eq i32 %%ktag, %u\n",
          ZX_ARRAY, ZX_NUMBER);
  fputs("  %tags = and i1 %array, %number\n"
        "  br i1 %tags, label %index, label %miss\n"
        "index:\n"
        "  %kp = getelementptr %Value, ptr %key, i32 0, i32 1\n"
        "  %x = load double, ptr %kp\n"
        "  br i1 %unsigned, label %shape, label %check\n"
        "check:\n"
        "  %lo = fcmp oge double %x, 0.0\n"
        "  %hi = fcmp olt double %x, 0x41EFFFFFFFE00000\n"
        "  %range = and i1 %lo, %hi\n"
        "  br i1 %range, label %shape, label %miss\n"
        "shape:\n"
        "  %i = fptoui double %x to i32\n"
        "  %roundtrip = uitofp i32 %i to double\n"
        "  %exact = fcmp oeq double %roundtrip, %x\n"
        "  %hp = getelementptr %Value, ptr %base, i32 0, i32 1\n"
        "  %h = load ptr, ptr %hp\n"
        "  %bp = getelementptr %Array, ptr %h, i32 0, i32 2\n"
        "  %builtin = load i16, ptr %bp\n"
        "  %plain = icmp eq i16 %builtin, 0\n"
        "  %dp = getelementptr %Array, ptr %h, i32 0, i32 6\n"
        "  %data = load ptr, ptr %dp\n"
        "  %simple = icmp eq ptr %data, null\n"
        "  %lp = getelementptr %Array, ptr %h, i32 0, i32 4\n"
        "  %size = load ptr, ptr %lp\n"
        "  %length = ptrtoint ptr %size to i64\n"
        "  %offset = zext i32 %i to i64\n"
        "  %inside = icmp ult i64 %offset, %length\n"
        "  %element_index = icmp ne i32 %i, -1\n"
        "  %accepted = select i1 %unsigned, i1 %element_index, i1 %exact\n"
        "  %valid = and i1 %accepted, %inside\n"
        "  %dense = and i1 %plain, %simple\n"
        "  %ok = and i1 %valid, %dense\n"
        "  br i1 %ok, label %element, label %miss\n"
        "element:\n"
        "  %ip = getelementptr %Array, ptr %h, i32 0, i32 7\n"
        "  %items = load ptr, ptr %ip\n"
        "  %slot = getelementptr %Value, ptr %items, i64 %offset\n"
        "  %kind = load i32, ptr %slot\n",
        out);
  fprintf(out, "  %%present = icmp ne i32 %%kind, %u\n", ZX_VOID);
  fputs("  %result = select i1 %present, ptr %slot, ptr null\n"
        "  ret ptr %result\n"
        "miss:\n"
        "  ret ptr null\n"
        "}\n",
        out);
  /* Only the view constructor sets fixed_words. Check the live detach flag
   * before each access and consume the address here, never across a call. */
  _Static_assert(offsetof(ZxHeap, fixed_words) == sizeof(void *) + 4 &&
                     offsetof(ZxViewSpan, data) == 0 &&
                     offsetof(ZxViewSpan, detached) == sizeof(void *) &&
                     sizeof(int) == 4,
                 "update the LLVM fixed view layout");
  fprintf(out,
          "define internal i1 @zx_fixed_word(ptr %%base, ptr %%key, ptr %%reg, i1 "
          "%%read) alwaysinline {\n"
          "entry:\n"
          "  %%tag = load i32, ptr %%base\n"
          "  %%view = icmp eq i32 %%tag, %u\n"
          "  %%ktag = load i32, ptr %%key\n"
          "  %%number = icmp eq i32 %%ktag, %u\n"
          "  %%tags = and i1 %%view, %%number\n"
          "  br i1 %%tags, label %%index, label %%miss\n",
          ZX_USERDATA, ZX_NUMBER);
  fputs("index:\n"
        "  %hp = getelementptr %Value, ptr %base, i32 0, i32 1\n"
        "  %h = load ptr, ptr %hp\n"
        "  %lp = getelementptr %Array, ptr %h, i32 0, i32 3\n"
        "  %len = load i32, ptr %lp\n"
        "  %end = uitofp i32 %len to double\n"
        "  %kp = getelementptr %Value, ptr %key, i32 0, i32 1\n"
        "  %x = load double, ptr %kp\n"
        "  %lo = fcmp oge double %x, 0.0\n"
        "  %hi = fcmp olt double %x, %end\n"
        "  %range = and i1 %lo, %hi\n"
        "  br i1 %range, label %bounds, label %miss\n"
        "bounds:\n"
        "  %i = fptoui double %x to i32\n"
        "  %roundtrip = uitofp i32 %i to double\n"
        "  %exact = fcmp oeq double %roundtrip, %x\n"
        "  %dp = getelementptr %Array, ptr %h, i32 0, i32 6\n"
        "  %span = load ptr, ptr %dp\n"
        "  %flag = getelementptr ptr, ptr %span, i32 1\n"
        "  %address = load ptr, ptr %flag\n"
        "  %detached = load i32, ptr %address\n"
        "  %attached = icmp eq i32 %detached, 0\n"
        "  %ok = and i1 %exact, %attached\n"
        "  br i1 %ok, label %access, label %miss\n"
        "access:\n"
        "  %bytes = load ptr, ptr %span\n"
        "  %slot = getelementptr i32, ptr %bytes, i32 %i\n"
        "  %payload = getelementptr %Value, ptr %reg, i32 0, i32 1\n"
        "  br i1 %read, label %get, label %set\n"
        "get:\n"
        "  %bits = load i32, ptr %slot, align 1\n"
        "  %value = uitofp i32 %bits to double\n"
        "  store double %value, ptr %payload\n",
        out);
  fprintf(out,
          "  store i32 %u, ptr %%reg\n"
          "  ret i1 true\n"
          "set:\n"
          "  %%type = load i32, ptr %%reg\n"
          "  %%numeric = icmp eq i32 %%type, %u\n"
          "  br i1 %%numeric, label %%convert, label %%miss\n",
          ZX_NUMBER, ZX_NUMBER);
  /* zx_to_uint32 truncates signed values toward zero before wrapping. */
  fputs("convert:\n"
        "  %v = load double, ptr %payload\n"
        "  %min = fcmp oge double %v, 0xC3E0000000000000\n"
        "  %max = fcmp olt double %v, 0x43E0000000000000\n"
        "  %fits = and i1 %min, %max\n"
        "  br i1 %fits, label %write, label %miss\n"
        "write:\n"
        "  %wide = fptosi double %v to i64\n"
        "  %word = trunc i64 %wide to i32\n"
        "  store i32 %word, ptr %slot, align 1\n"
        "  ret i1 true\n"
        "miss:\n"
        "  ret i1 false\n"
        "}\n",
        out);
}

/* A borrowed slot is valid only on a straight-line edge where neither input
   is replaced. Only direct numeric operations and register copies may intervene.
   operation() clears the slot on the dynamic edge of each guarded operation. */
static uint32_t paired_store(const ZxFunction *f, const unsigned char *label,
                             uint32_t pc) {
  const uint32_t *get = f->code[pc].args;
  if (get[0] == get[1] || get[0] == get[2]) {
    return 0;
  }
  for (uint32_t i = pc + 1; i < f->length && !label[i]; i++) {
    const ZxInstruction *op = f->code + i;
    const uint32_t *a = op->args;
    if (op->op == ZX_OP_SET) {
      return a[0] == get[1] && a[1] == get[2] ? i : 0;
    }
    if ((op->op != ZX_OP_MOVE && op->op != ZX_OP_NUMBER && op->op != ZX_OP_BINARY) ||
        a[0] == get[1] || a[0] == get[2]) {
      break;
    }
  }
  return 0;
}

/* Use the low byte of a proven word. If the producer needed a dynamic
   edge, its signed or unsigned result still fits in i64 at the join. */
static void store_byte(Emitter *e, uint32_t pc, uint32_t src) {
  FILE *out = e->out;
  RegFact value = get_fact(e, src);
  fprintf(out,
          "  %%byte%u = load ptr, ptr %%borrow\n"
          "  %%held%u = icmp ne ptr %%byte%u, null\n"
          "  br i1 %%held%u, label %%write%u, label %%lookup%u\nwrite%u:\n",
          pc, pc, pc, pc, pc, pc, pc);
  if (value.has_i32) {
    fprintf(out, "  %%low%u = trunc i32 %%res%u to i8\n", pc, value.i32_id);
  } else {
    address(out, pc, "src", src);
    fprintf(out,
            "  %%xp%u = getelementptr %%Value, ptr %%src%u, i32 0, i32 1\n"
            "  %%x%u = load double, ptr %%xp%u\n"
            "  %%word%u = fptosi double %%x%u to i64\n"
            "  %%low%u = trunc i64 %%word%u to i8\n",
            pc, pc, pc, pc, pc, pc, pc, pc);
  }
  fprintf(out,
          "  store i8 %%low%u, ptr %%byte%u\n"
          "  br label %%join%u\nlookup%u:\n",
          pc, pc, pc, pc);
}

static void indexed(Emitter *e, const ZxInstruction *op, uint32_t pc,
                    const unsigned char *label) {
  FILE *out = e->out;
  int read = op->op == ZX_OP_GET;
  const uint32_t *a = op->args;
  uint32_t key = a[read ? 2 : 1];
  RegFact fact = get_fact(e, key);
  int dense = fact.known && fact.tag == ZX_NUMBER;
  uint32_t pair = read ? paired_store(e->f, label, pc) : 0;
  int reuse = !read && e->byte_store && e->byte_store == pc && get_fact(e, a[2]).word;
  e->byte_store = 0;
  if (reuse) {
    store_byte(e, pc, a[2]);
  }
  if (dense) {
    e->uses_dense_slot = 1;
    address(out, pc, "base", a[read ? 1 : 0]);
    address(out, pc, "key", key);
    address(out, pc, "reg", a[read ? 0 : 2]);
    fprintf(out,
            "  %%slot%u = call ptr @zx_dense_slot(ptr %%base%u, ptr %%key%u, i1 %s)\n"
            "  %%ok%u = icmp ne ptr %%slot%u, null\n"
            "  br i1 %%ok%u, label %%hit%u, label %%typed%u\nhit%u:\n"
            "  %%v%u = load %%Value, ptr %%%s%u\n"
            "  store %%Value %%v%u, ptr %%%s%u\n",
            pc, pc, pc, fact.word & WORD_U32 ? "true" : "false", pc, pc, pc, pc, pc, pc,
            pc, read ? "slot" : "reg", pc, pc, read ? "reg" : "slot", pc);
    fprintf(out,
            "  br label %%direct%u\ntyped%u:\n"
            "  %%done%u = call i1 @zx_fixed_word(ptr %%base%u, ptr %%key%u, ptr "
            "%%reg%u, i1 %s)\n"
            "  br i1 %%done%u, label %%direct%u, label %%dyn%u\ndirect%u:\n",
            pc, pc, pc, pc, pc, pc, read ? "true" : "false", pc, pc, pc, pc);
    if (pair) {
      fputs("  store ptr null, ptr %borrow\n", out);
    }
    fprintf(out, "  br label %%join%u\ndyn%u:\n", pc, pc);
  }
  if (dense || reuse) {
    if (e->line) {
      emit_line_call(e);
    }
  } else {
    flush_line(e);
  }
  if (pair) {
    fprintf(out,
            "  %%access%u = call ptr @zx_ir_byte_get(ptr %%ctx, ptr getelementptr "
            "(i32, ptr @args%u, i32 %u))\n",
            pc, e->id, operands(e, op));
    fprintf(out, "  store ptr %%access%u, ptr %%borrow\n", pc);
    e->byte_store = pair;
  } else {
    operation(e, op);
  }
  if (dense || reuse) {
    fprintf(out, "  br label %%join%u\njoin%u:\n", pc, pc);
  }
  if (read) {
    clear_fact(e, a[0]);
  }
}

/* Use the same conservative CFG facts as body emission. A numeric result must
 * be established at every return; a signature, recursive edge or one incoming
 * block argument cannot supply this proof. Debug scopes can mutate live slots. */
static int number_result(const ZxFunction *f) {
  unsigned char *label = calloc((size_t)f->length + 1, 1);
  FlowFact *state = calloc(f->registers ? f->registers : 1, sizeof *state);
  if (!label || !state) {
    zx_error("out of memory");
  }
  int returns = 0, number = 1;
  for (uint32_t pc = 0; pc < f->length; pc++) {
    const ZxInstruction *op = f->code + pc;
    if (op->op == ZX_OP_BRANCH || op->op == ZX_OP_JUMP) {
      label[op->args[op->op == ZX_OP_BRANCH]] = 1;
    }
    if (op->op == ZX_OP_BRANCH || op->op == ZX_OP_JUMP || op->op == ZX_OP_RETURN) {
      label[pc + 1] = 1;
    }
  }
  RegisterFlow flow = number ? register_flow(f, label, NULL) : (RegisterFlow){0};
  for (uint32_t pc = 0; number && pc < f->length; pc++) {
    if (label[pc]) {
      if (flow.entry && flow.entry[pc]) {
        memcpy(state, flow.entry[pc], f->registers * sizeof *state);
      } else {
        memset(state, 0, f->registers * sizeof *state);
      }
    }
    const ZxInstruction *op = f->code + pc;
    if (op->op == ZX_OP_RETURN) {
      returns++;
      number &= (state[op->args[0]].kind & FLOW_NUMBER) != 0;
    }
    flow_step(f, op, state, NULL);
  }
  free(flow.entry);
  free(flow.storage);
  free(label);
  free(state);
  return number && returns;
}

/* A straight-line leaf may use only numeric values and operations that cannot
 * allocate, throw, call, poll or inspect a frame. This deliberately excludes
 * division, conversions, branches, debug scopes and all heap/global accesses.
 * Use the same walk for proof and emission so an accepted opcode cannot gain
 * an unchecked lowering. Zero denotes an unknown slot; other IDs name SSA
 * arguments or numeric instructions, preserving aliases and local rebinding. */
static void leaf_value(FILE *out, uint32_t value, uint32_t arity) {
  if (value <= arity) {
    fprintf(out, "%%arg%u", value - 1);
  } else {
    fprintf(out, "%%leafv%u", value);
  }
}

static int scalar_leaf(FILE *out, const ZxFunction *f) {
  uint32_t *regs = calloc(f->registers ? f->registers : 1, sizeof *regs);
  uint32_t *locals = calloc(f->locals ? f->locals : 1, sizeof *locals);
  if (!regs || !locals) {
    zx_error("out of memory");
  }
  for (uint32_t i = 0; i < f->arity; i++) {
    locals[i] = i + 1;
  }
  int returned = 0, valid = 1;
  for (uint32_t pc = 0; valid && pc < f->length; pc++) {
    const ZxInstruction *op = f->code + pc;
    const uint32_t *a = op->args;
    uint32_t value = f->arity + pc + 1;
    if (returned) {
      valid = 0;
      break;
    }
    switch (op->op) {
    case ZX_OP_LINE:
      break;
    case ZX_OP_UNDEFINED:
      regs[a[0]] = 0;
      break;
    case ZX_OP_CLEAR:
      memset(regs + a[0], 0, a[1] * sizeof *regs);
      break;
    case ZX_OP_ARGUMENT:
      regs[a[0]] = a[1] < f->arity ? a[1] + 1 : 0;
      break;
    case ZX_OP_LOCAL_GET:
      regs[a[0]] = locals[a[1]];
      break;
    case ZX_OP_LOCAL_SET:
    case ZX_OP_LOCAL_NEW:
      locals[a[0]] = regs[a[1]];
      break;
    case ZX_OP_MOVE:
      regs[a[0]] = regs[a[1]];
      break;
    case ZX_OP_NUMBER:
      if (out) {
        fprintf(out, "  %%leafv%u = bitcast i64 %" PRIu64 " to double\n", value,
                (uint64_t)a[1] | ((uint64_t)a[2] << 32));
      }
      regs[a[0]] = value;
      break;
    case ZX_OP_BINARY:
      if (a[1] > 2 || !regs[a[2]] || !regs[a[3]]) {
        valid = 0;
        break;
      }
      if (out) {
        fprintf(out, "  %%leafv%u = %s double ", value, number_ops[a[1]]);
        leaf_value(out, regs[a[2]], f->arity);
        fputs(", ", out);
        leaf_value(out, regs[a[3]], f->arity);
        fputc('\n', out);
      }
      regs[a[0]] = value;
      break;
    case ZX_OP_UNARY:
      if ((a[1] != 1 && a[1] != 2) || !regs[a[2]]) {
        valid = 0;
        break;
      }
      if (a[1] == 2) {
        regs[a[0]] = regs[a[2]];
      } else {
        if (out) {
          fprintf(out, "  %%leafv%u = fneg double ", value);
          leaf_value(out, regs[a[2]], f->arity);
          fputc('\n', out);
        }
        regs[a[0]] = value;
      }
      break;
    case ZX_OP_RETURN:
      valid = regs[a[0]] != 0;
      returned = 1;
      if (out && valid) {
        fputs("  ret double ", out);
        leaf_value(out, regs[a[0]], f->arity);
        fputc('\n', out);
      }
      break;
    default:
      valid = 0;
      break;
    }
  }
  free(regs);
  free(locals);
  return valid && returned;
}

static int scalar_function(const ZxFunction *f) {
  if (!f->arity || f->arity > 8 || f->captures || f->result == ZX_RESULT_ASYNC ||
      f->result == ZX_RESULT_PACK) {
    return 0;
  }
  for (uint32_t a = 0; a < f->arity; a++) {
    if (f->parameters[a] != ZX_NUMBER) {
      return 0;
    }
  }
  return 1;
}

/* Group ordinals name LLVM symbols; guards and runtime frames retain original
 * verified function IDs. Snapshot bindings are hints checked at every call. */
static uint32_t call_target(const NativeCalls *calls, uint32_t id) {
  if (!calls->runtime_ids) {
    return id + 1;
  }
  for (uint32_t i = 0; i < calls->program->function_count; i++) {
    if (calls->runtime_ids[i] == id) {
      return i + 1;
    }
  }
  return 0;
}

static uint32_t binding_target(const NativeCalls *calls, uint32_t module,
                               uint32_t slot) {
  if (calls->bindings) {
    return calls->bindings[module][slot];
  }
  for (uint32_t i = 0; i < calls->hint_count; i++) {
    const CompilerNativeBinding *hint = calls->hints + i;
    if (hint->module == module && hint->slot == slot) {
      return hint->function + 1;
    }
  }
  return 0;
}

/* Select candidate identities from module slots whose sole write publishes a
 * fresh capture-free closure. Exported slots qualify the same way, so calls
 * that cross a module boundary through an import keep the guard: a live
 * identity check at the call covers rebinding, host mutation and early
 * reads. Never infer identity from a signature. */
static NativeCalls native_calls(const ZxProgram *p, const unsigned char *selected,
                                const unsigned char *typed) {
  NativeCalls calls = {.program = p, .selected = selected, .typed = typed};
  calls.bindings = calloc(p->module_count, sizeof *calls.bindings);
  calls.scalar = calloc(p->function_count, 1);
  calls.number_result = calloc(p->function_count, 1);
  if (!calls.bindings || !calls.scalar || !calls.number_result) {
    zx_error("out of memory");
  }
  for (uint32_t m = 0; m < p->module_count; m++) {
    calls.bindings[m] =
        calloc(p->modules[m].slots ? p->modules[m].slots : 1, sizeof **calls.bindings);
    if (!calls.bindings[m]) {
      zx_error("out of memory");
    }
  }
  for (uint32_t id = 0; id < p->function_count; id++) {
    const ZxFunction *f = p->functions + id;
    calls.scalar[id] = scalar_function(f) && (!selected || selected[id]);
    calls.number_result[id] = calls.scalar[id] && number_result(f);
    for (uint32_t pc = 0; pc < f->length; pc++) {
      const ZxInstruction *op = f->code + pc;
      if (op->op != ZX_OP_GLOBAL_SET) {
        continue;
      }
      const uint32_t *a = op->args;
      uint32_t *slot = &calls.bindings[a[0]][a[1]];
      uint32_t target = 0;
      if (pc && p->modules[a[0]].init == id) {
        const ZxInstruction *make = op - 1;
        if (make->op == ZX_OP_CLOSURE && make->count == 2 && make->args[0] == a[2] &&
            !p->functions[make->args[1]].captures) {
          target = make->args[1] + 1;
        }
      }
      *slot = *slot ? UINT32_MAX : target ? target : UINT32_MAX;
    }
  }
  for (uint32_t m = 0; m < p->module_count; m++) {
    for (uint32_t i = 0; i < p->modules[m].slots; i++) {
      if (calls.bindings[m][i] == UINT32_MAX) {
        calls.bindings[m][i] = 0;
      }
    }
  }
  return calls;
}

/* A direct edge or a proven module-slot call runs its capture-free target
 * through the frame fast path when the target carries a general-shape body:
 * scalar targets keep their unboxed path and typed bodies their own calling
 * convention, so only the remaining compiled bodies enter here. */
static int direct_body_target(const NativeCalls *calls, uint32_t t) {
  return calls && t < calls->program->function_count && !calls->scalar[t] &&
         (!calls->selected || calls->selected[t]) && !(calls->typed && calls->typed[t]);
}

/* Scalar parameters cross this LLVM-only ABI unboxed. A result stays boxed
 * unless every return has an independent numeric proof. Reuse managed slots so
 * large recursive frames retain the ordinary executor's native stack budget. */
static void scalar_entry(FILE *out, const ZxFunction *f, uint32_t id,
                         uint32_t runtime_id, uint32_t context_size, int numeric) {
  fprintf(out, "define internal %s @scalar_zx_%u(ptr %%parent, ptr %%closure",
          numeric ? "double" : "%Value", id);
  for (uint32_t i = 0; i < f->arity; i++) {
    fprintf(out, ", double %%arg%u", i);
  }
  fputs(") {\nentry:\n", out);
  if (numeric && scalar_leaf(NULL, f)) {
    fprintf(out,
            "  %%leaf = call i32 @zx_ir_scalar_leaf(ptr %%parent, i32 %u)\n"
            "  %%fast = icmp ne i32 %%leaf, 0\n"
            "  br i1 %%fast, label %%leaf_body, label %%managed\nleaf_body:\n",
            runtime_id);
    scalar_leaf(out, f);
    fputs("managed:\n", out);
  }
  if (context_size) {
    fprintf(out, "  %%ctx = alloca i8, i32 %u, align 16\n", context_size);
  } else {
    fputs("  %size = load i32, ptr @zx_ir_context_size\n"
          "  %ctx = alloca i8, i32 %size, align 16\n",
          out);
  }
  fprintf(out,
          "  %%regsp = alloca ptr\n"
          "  %%localsp = alloca ptr\n"
          "  %%args = alloca [%u x %%Value], align 16\n",
          f->arity);
  for (uint32_t i = 0; i < f->arity; i++) {
    fprintf(out,
            "  %%ap%u = getelementptr %%Value, ptr %%args, i32 %u\n"
            "  %%av%u = insertvalue %%Value {i32 %u, double 0.0}, double "
            "%%arg%u, 1\n"
            "  store %%Value %%av%u, ptr %%ap%u\n",
            i, i, i, ZX_NUMBER, i, i, i);
  }
  fprintf(out,
          "  call void @zx_ir_scalar_enter(ptr %%parent, ptr %%ctx, ptr %%closure, "
          "ptr %%regsp, ptr %%localsp, ptr %%args, i32 %u)\n"
          "  %%regs = load ptr, ptr %%regsp\n"
          "  %%locals = load ptr, ptr %%localsp\n"
          "  %%slot = call i32 @fn_zx_%u(ptr %%ctx, ptr %%regs, ptr %%args, "
          "ptr %%locals, i32 %u)\n"
          "  %%result = getelementptr %%Value, ptr %%regs, i32 %%slot\n"
          "  call void @zx_ir_scalar_leave(ptr %%ctx, ptr %%result)\n"
          "  %%value = load %%Value, ptr %%result\n",
          runtime_id, id, f->arity);
  fputs(numeric ? "  %scalar = extractvalue %Value %value, 1\n  ret double "
                  "%scalar\n}\n"
                : "  ret %Value %value\n}\n",
        out);
}

static int scalar_call(Emitter *e, const ZxInstruction *op, uint32_t pc) {
  if (!e->calls || op->op != ZX_OP_CALL) {
    return 0;
  }
  const uint32_t *a = op->args;
  uint32_t target = get_fact(e, a[1]).target;
  if (!target || !e->calls->scalar[target - 1]) {
    return 0;
  }
  const ZxFunction *callee = e->calls->program->functions + target - 1;
  if (op->count != callee->arity + 2) {
    return 0;
  }
  flush_line(e);
  /* Args with a proven number fact need no check. A proven non-number can
   * never pass the scalar body's number-typed parameters, so only the
   * ordinary call remains for it. An unknown fact instead goes through a
   * run-time tag check; a mismatch takes the ordinary call, whose full
   * semantics include the callee's own type errors. */
  uint32_t checked = 0;
  for (uint32_t j = 0; j < callee->arity; j++) {
    RegFact fact = get_fact(e, a[j + 2]);
    if (fact.known && fact.tag != ZX_NUMBER) {
      return 0;
    }
    if (!fact.known) {
      checked |= 1u << j;
    }
  }
  if (e->byte_store) {
    fputs("  store ptr null, ptr %borrow\n", e->out);
  }
  /* Match the semantic CALL safepoint before reading its live operands. */
  fputs("  call void @zx_ir_poll(ptr %ctx)\n", e->out);
  address(e->out, pc, "callee", a[1]);
  fprintf(e->out,
          "  %%target%u = call i32 @zx_ir_scalar_target(ptr %%callee%u, i32 %u)\n"
          "  %%valid%u = icmp ne i32 %%target%u, 0\n",
          pc, pc,
          e->calls->runtime_ids ? e->calls->runtime_ids[target - 1] : target - 1, pc,
          pc);
  char predicate[32];
  snprintf(predicate, sizeof predicate, "%%valid%u", pc);
  for (uint32_t j = 0; j < callee->arity; j++) {
    if (!(checked & (1u << j))) {
      continue;
    }
    fprintf(e->out,
            "  %%ta%u_%u = getelementptr %%Value, ptr %%regs, i32 %u, i32 0\n"
            "  %%tn%u_%u = load i32, ptr %%ta%u_%u\n"
            "  %%tt%u_%u = icmp eq i32 %%tn%u_%u, %u\n",
            pc, j, a[j + 2], pc, j, pc, j, pc, j, pc, j, ZX_NUMBER);
    fprintf(e->out, "  %%ok%u_%u = and i1 %s, %%tt%u_%u\n", pc, j, predicate, pc, j);
    snprintf(predicate, sizeof predicate, "%%ok%u_%u", pc, j);
  }
  fprintf(e->out, "  br i1 %s, label %%scalar%u, label %%ordinary%u\nscalar%u:\n",
          predicate, pc, pc, pc);
  for (uint32_t j = 0; j < callee->arity; j++) {
    fprintf(e->out,
            "  %%ca%u_%u = getelementptr %%Value, ptr %%regs, i32 %u, i32 1\n"
            "  %%cv%u_%u = load double, ptr %%ca%u_%u\n",
            pc, j, a[j + 2], pc, j, pc, j);
  }
  int numeric = e->calls->number_result[target - 1];
  fprintf(e->out, "  %%call%u = call %s @scalar_zx_%u(ptr %%ctx, ptr %%callee%u", pc,
          numeric ? "double" : "%Value", target - 1, pc);
  for (uint32_t j = 0; j < callee->arity; j++) {
    fprintf(e->out, ", double %%cv%u_%u", pc, j);
  }
  fputs(")\n", e->out);
  address(e->out, pc, "d", a[0]);
  if (numeric) {
    fprintf(
        e->out,
        "  %%boxed%u = insertvalue %%Value {i32 %u, double 0.0}, double %%call%u, 1\n"
        "  store %%Value %%boxed%u, ptr %%d%u\n",
        pc, ZX_NUMBER, pc, pc, pc);
  } else {
    fprintf(e->out, "  store %%Value %%call%u, ptr %%d%u\n", pc, pc);
  }
  fprintf(e->out, "  br label %%called%u\nordinary%u:\n", pc, pc);
  operation(e, op);
  fprintf(e->out, "  br label %%called%u\ncalled%u:\n", pc, pc);
  clear_fact(e, a[0]);
  return 1;
}

/* ---------- typed native functions ---------- */

/* A decoded function whose every value is a bool, integer or float compiles
 * to one native function with typed parameters and result. Each register
 * holds one LLVM slot per type stored into it; a verified graph never reads a
 * slot before the matching write, and LLVM promotes the slots to SSA. Direct
 * calls between such functions are native calls. The executor's call depth
 * limit and error messages are preserved; nothing here allocates or polls. */
static const char *typed_ir(uint32_t type) {
  switch (type) {
  case ZX01_BOOL:
    return "i1";
  case ZX01_I32:
    return "i32";
  case ZX01_I64:
    return "i64";
  case ZX01_F32:
    return "float";
  case ZX01_F64:
    return "double";
  default:
    return "void";
  }
}

static int typed_operation(const ZxFunction *f, const unsigned char *typed,
                           uint32_t pc) {
  const ZxInstruction *op = f->code + pc;
  switch (op->op) {
  case ZX_OP_NUMBER:
  case ZX_OP_BOOLEAN:
  case ZX_OP_TYPED_CONST:
  case ZX_OP_ARGUMENT:
  case ZX_OP_I32_ARGUMENT:
  case ZX_OP_TYPED_ARGUMENT:
  case ZX_OP_MOVE:
  case ZX_OP_I32:
  case ZX_OP_TYPED:
  case ZX_OP_TYPED_COMPARE:
  case ZX_OP_TYPED_CONVERT:
  case ZX_OP_TYPED_SELECT:
  case ZX_OP_UNARY:
  case ZX_OP_JUMP:
  case ZX_OP_BRANCH:
  case ZX_OP_RETURN:
  case ZX_OP_LINE:
  case ZX_OP_CLEAR:
  case ZX_OP_UNDEFINED:
    return 1;
  case ZX_OP_BINARY:
    return op->args[1] <= 4 || (op->args[1] >= 6 && op->args[1] <= 11);
  case ZX_OP_TYPED_LOAD:
    return op->args[1] != ZX_LOAD_VALUE;
  case ZX_OP_TYPED_STORE:
    return op->args[0] != ZX_STORE_VALUE;
  case ZX_OP_TYPED_MEMORY:
    return op->args[1] != ZX_MEMORY_TEXT && op->args[1] != ZX_MEMORY_DATA &&
           op->args[1] != ZX_MEMORY_UTF8 && op->args[1] != ZX_MEMORY_TEXT_BYTES &&
           op->args[1] != ZX_MEMORY_ARRAY && op->args[1] < ZX_MEMORY_OPERATIONS;
  case ZX_OP_DIRECT:
    return typed[op->args[1]];
  case ZX_OP_GLOBAL_GET:
  case ZX_OP_GLOBAL_SET:
    return 1;
  default:
    return 0;
  }
}

/* Start from every decoded scalar function, then drop those whose body or
   direct callee cannot be compiled this way until nothing changes. */
static unsigned char *typed_functions(const ZxProgram *p,
                                      const unsigned char *selected) {
  unsigned char *typed = calloc(p->function_count ? p->function_count : 1, 1);
  if (!typed) {
    zx_error("out of memory");
  }
  for (uint32_t i = 0; i < p->function_count; i++) {
    const ZxFunction *f = p->functions + i;
    typed[i] = f->types && f->arity <= 64 && (!selected || selected[i]);
  }
  for (int changed = 1; changed;) {
    changed = 0;
    for (uint32_t i = 0; i < p->function_count; i++) {
      const ZxFunction *f = p->functions + i;
      for (uint32_t pc = 0; typed[i] && pc < f->length; pc++) {
        if (!typed_operation(f, typed, pc)) {
          typed[i] = 0;
          changed = 1;
        }
      }
    }
  }
  return typed;
}

/* Growable in-memory text for an emitted body. Bodies are formatted before
 * the entry block is known, and open_memstream does not exist on Windows, so
 * the typed emitter formats into this buffer on every host. */
typedef struct {
  char *text;
  size_t used, size;
} TypedText;

static void typed_printf(TypedText *out, const char *format, ...) {
  va_list args, again;
  va_start(args, format);
  va_copy(again, args);
  int needed = vsnprintf(NULL, 0, format, args);
  va_end(args);
  if (needed < 0) {
    zx_error("cannot format emitted text");
  }
  if (out->used + (size_t)needed + 1 > out->size) {
    size_t size = out->size ? out->size * 2 : 256;
    char *grown;
    while (size < out->used + (size_t)needed + 1) {
      size *= 2;
    }
    grown = realloc(out->text, size);
    if (!grown) {
      zx_error("out of memory");
    }
    out->text = grown;
    out->size = size;
  }
  vsnprintf(out->text + out->used, (size_t)needed + 1, format, again);
  va_end(again);
  out->used += (size_t)needed;
}

static void typed_puts(TypedText *out, const char *text) {
  typed_printf(out, "%s", text);
}

typedef struct {
  TypedText *out;
  const ZxFunction *f;
  const ZxProgram *p;
  unsigned char *slots; /* bit per type for each register */
  uint32_t pc, next, line;
} TypedEmitter;

static uint32_t typed_load(TypedEmitter *t, uint32_t reg, uint32_t type) {
  uint32_t v = t->next++;
  t->slots[reg] |= (unsigned char)(1u << type);
  typed_printf(t->out, "  %%t%u = load %s, ptr %%r%u_%u\n", v, typed_ir(type), reg,
               type);
  return v;
}

static void typed_store(TypedEmitter *t, uint32_t reg, uint32_t type, uint32_t v) {
  t->slots[reg] |= (unsigned char)(1u << type);
  typed_printf(t->out, "  store %s %%t%u, ptr %%r%u_%u\n", typed_ir(type), v, reg,
               type);
}

static uint32_t typed_temp(TypedEmitter *t) {
  return t->next++;
}

/* LLVM spells float and double constants by their exact double value. */
static void typed_constant(TypedEmitter *t, uint32_t reg, uint32_t type,
                           uint64_t bits) {
  t->slots[reg] |= (unsigned char)(1u << type);
  typed_printf(t->out, "  store %s ", typed_ir(type));
  if (type == ZX01_F32 || type == ZX01_F64) {
    double value;
    if (type == ZX01_F32) {
      uint32_t word = (uint32_t)bits;
      float single;
      memcpy(&single, &word, sizeof single);
      value = single;
    } else {
      memcpy(&value, &bits, sizeof value);
    }
    uint64_t exact;
    memcpy(&exact, &value, sizeof exact);
    typed_printf(t->out, "0x%016" PRIX64, exact);
  } else if (type == ZX01_BOOL) {
    typed_puts(t->out, bits ? "true" : "false");
  } else {
    typed_printf(t->out, "%" PRIu64,
                 type == ZX01_I32 ? (uint64_t)(uint32_t)bits : bits);
  }
  typed_printf(t->out, ", ptr %%r%u_%u\n", reg, type);
}

static void typed_trap(TypedEmitter *t, uint32_t condition, uint32_t code) {
  typed_printf(t->out,
               "  br i1 %%t%u, label %%trap%u_%u, label %%ok%u_%u\n"
               "trap%u_%u:\n  call void @zx_ir_typed_trap(ptr %%mem, i32 %u, i32 %u)\n"
               "  unreachable\nok%u_%u:\n",
               condition, t->pc, code, t->pc, code, t->pc, code, code, t->line, t->pc,
               code);
}

/* Integer division traps on zero. The minimum value divided by minus one
   yields that minimum with a zero remainder, as in the executor. */
static uint32_t typed_divide(TypedEmitter *t, uint32_t type, uint32_t op, uint32_t x,
                             uint32_t y) {
  const char *ir = typed_ir(type);
  uint32_t zero = typed_temp(t);
  typed_printf(t->out, "  %%t%u = icmp eq %s %%t%u, 0\n", zero, ir, y);
  typed_trap(t, zero, type == ZX01_I64 ? 2 : 1);
  uint32_t result = typed_temp(t);
  if (op == ZX01_UDIV || op == ZX01_UREM) {
    typed_printf(t->out, "  %%t%u = %s %s %%t%u, %%t%u\n", result,
                 op == ZX01_UDIV ? "udiv" : "urem", ir, x, y);
    return result;
  }
  const char *minimum = type == ZX01_I64 ? "-9223372036854775808" : "-2147483648";
  uint32_t low = typed_temp(t), minus = typed_temp(t), both = typed_temp(t),
           safe = typed_temp(t), raw = typed_temp(t);
  typed_printf(
      t->out,
      "  %%t%u = icmp eq %s %%t%u, %s\n  %%t%u = icmp eq %s %%t%u, -1\n"
      "  %%t%u = and i1 %%t%u, %%t%u\n  %%t%u = select i1 %%t%u, %s 1, %s %%t%u\n"
      "  %%t%u = %s %s %%t%u, %%t%u\n",
      low, ir, x, minimum, minus, ir, y, both, low, minus, safe, both, ir, ir, y, raw,
      op == ZX01_SDIV ? "sdiv" : "srem", ir, x, safe);
  typed_printf(t->out, "  %%t%u = select i1 %%t%u, %s %s, %s %%t%u\n", result, both, ir,
               op == ZX01_SDIV ? minimum : "0", ir, raw);
  return result;
}

static uint32_t typed_integer_op(TypedEmitter *t, uint32_t type, uint32_t op,
                                 uint32_t x, uint32_t y) {
  const char *ir = typed_ir(type);
  uint32_t result = typed_temp(t);
  switch (op) {
  case ZX01_SDIV:
  case ZX01_UDIV:
  case ZX01_SREM:
  case ZX01_UREM:
    t->next--;
    return typed_divide(t, type, op, x, y);
  case ZX01_NEG:
    typed_printf(t->out, "  %%t%u = sub %s 0, %%t%u\n", result, ir, x);
    return result;
  case ZX01_SHL:
  case ZX01_LSHR:
  case ZX01_ASHR: {
    uint32_t count = typed_temp(t);
    typed_printf(t->out, "  %%t%u = and %s %%t%u, %u\n", count, ir, y,
                 type == ZX01_I64 ? 63 : 31);
    result = typed_temp(t);
    typed_printf(t->out, "  %%t%u = %s %s %%t%u, %%t%u\n", result,
                 op == ZX01_SHL    ? "shl"
                 : op == ZX01_LSHR ? "lshr"
                                   : "ashr",
                 ir, x, count);
    return result;
  }
  default: {
    const char *name = op == ZX01_ADD    ? "add"
                       : op == ZX01_SUB  ? "sub"
                       : op == ZX01_MUL  ? "mul"
                       : op == ZX01_BAND ? "and"
                       : op == ZX01_BOR  ? "or"
                       : op == ZX01_XOR  ? "xor"
                                         : NULL;
    if (!name) {
      zx_error("unknown typed integer operation");
    }
    typed_printf(t->out, "  %%t%u = %s %s %%t%u, %%t%u\n", result, name, ir, x, y);
    return result;
  }
  }
}

static uint32_t typed_float_op(TypedEmitter *t, uint32_t type, uint32_t op, uint32_t x,
                               uint32_t y) {
  const char *ir = typed_ir(type);
  uint32_t result = typed_temp(t);
  if (op == ZX01_NEG) {
    typed_printf(t->out, "  %%t%u = fneg %s %%t%u\n", result, ir, x);
    return result;
  }
  const char *name = op == ZX01_ADD   ? "fadd"
                     : op == ZX01_SUB ? "fsub"
                     : op == ZX01_MUL ? "fmul"
                     : op == ZX01_DIV ? "fdiv"
                                      : "frem";
  typed_printf(t->out, "  %%t%u = %s %s %%t%u, %%t%u\n", result, name, ir, x, y);
  return result;
}

static uint32_t typed_compare(TypedEmitter *t, uint32_t type, uint32_t predicate,
                              uint32_t x, uint32_t y) {
  static const char *const integer[] = {"eq",  "ne",  "slt", "sle", "sgt",
                                        "sge", "ult", "ule", "ugt", "uge"};
  static const char *const floating[] = {"olt", "ole", "ogt", "oge"};
  uint32_t result = typed_temp(t);
  if (type == ZX01_F32 || type == ZX01_F64) {
    const char *name = predicate == 0   ? "oeq"
                       : predicate == 1 ? "une"
                                        : floating[predicate - 10];
    typed_printf(t->out, "  %%t%u = fcmp %s %s %%t%u, %%t%u\n", result, name,
                 typed_ir(type), x, y);
  } else {
    typed_printf(t->out, "  %%t%u = icmp %s %s %%t%u, %%t%u\n", result,
                 integer[predicate], typed_ir(type), x, y);
  }
  return result;
}

/* Truncate toward zero and trap unless the result is representable. */
static uint32_t typed_float_integer(TypedEmitter *t, uint32_t from, uint32_t x,
                                    uint32_t to, int is_signed, uint32_t code) {
  uint32_t wide = x;
  if (from == ZX01_F32) {
    wide = typed_temp(t);
    typed_printf(t->out, "  %%t%u = fpext float %%t%u to double\n", wide, x);
  }
  const char *low = is_signed
                        ? (to == ZX01_I64 ? "0xC3E0000000000000" : "0xC1E0000000000000")
                        : "0.0";
  const char *high = to == ZX01_I64
                         ? (is_signed ? "0x43E0000000000000" : "0x43F0000000000000")
                         : (is_signed ? "0x41E0000000000000" : "0x41F0000000000000");
  uint32_t whole = typed_temp(t), above = typed_temp(t), below = typed_temp(t),
           valid = typed_temp(t), invalid = typed_temp(t), result = typed_temp(t);
  typed_printf(
      t->out,
      "  %%t%u = call double @llvm.trunc.f64(double %%t%u)\n"
      "  %%t%u = fcmp oge double %%t%u, %s\n  %%t%u = fcmp olt double %%t%u, %s\n"
      "  %%t%u = and i1 %%t%u, %%t%u\n  %%t%u = xor i1 %%t%u, true\n",
      whole, wide, above, whole, low, below, whole, high, valid, above, below, invalid,
      valid);
  typed_trap(t, invalid, code);
  typed_printf(t->out, "  %%t%u = %s double %%t%u to %s\n", result,
               is_signed ? "fptosi" : "fptoui", whole, typed_ir(to));
  return result;
}

static uint32_t typed_convert(TypedEmitter *t, uint32_t mode, uint32_t from,
                              uint32_t to, uint32_t x, uint32_t code) {
  if (mode == 5 || mode == 6) {
    return typed_float_integer(t, from, x, to, mode == 5, code);
  }
  static const char *const casts[] = {"trunc", "sext", "zext",  "sitofp",  "uitofp",
                                      "",      "",     "fpext", "fptrunc", "bitcast"};
  uint32_t result = typed_temp(t);
  typed_printf(t->out, "  %%t%u = %s %s %%t%u to %s\n", result, casts[mode],
               typed_ir(from), x, typed_ir(to));
  return result;
}

/* An address is an unsigned offset from the memory's current base. The
   base is reread after any call that may grow the memory; the TBAA tags let
   LLVM keep it across ordinary loads and stores of C data. */
static uint32_t typed_pointer(TypedEmitter *t, uint32_t address) {
  uint32_t base = typed_temp(t), offset = typed_temp(t), pointer = typed_temp(t);
  typed_printf(
      t->out,
      "  %%t%u = load ptr, ptr %%mem, !tbaa !2\n  %%t%u = zext i32 %%t%u to i64\n"
      "  %%t%u = getelementptr i8, ptr %%t%u, i64 %%t%u\n",
      base, offset, address, pointer, base, offset);
  return pointer;
}

/* The address of a field of a module slot. The runtime owning %mem keeps
   its module table fixed while code runs. */
static uint32_t typed_slot(TypedEmitter *t, uint32_t module, uint32_t slot,
                           uint32_t field) {
  /* The runtime helper recovers the module globals table with the target's
   * own struct layout, and the slot address is a %Value GEP resolved per
   * target. No host offsets or strides reach the IR. */
  uint32_t globals = typed_temp(t), at = typed_temp(t);
  typed_printf(t->out,
               "  %%t%u = call ptr @zx_ir_typed_globals(ptr %%mem, i32 %u)\n"
               "  %%t%u = getelementptr %%Value, ptr %%t%u, i32 %u, i32 %u\n",
               globals, module, at, globals, slot, field);
  return at;
}

static uint32_t typed_load_memory(TypedEmitter *t, uint32_t kind, uint32_t address) {
  static const char *const stored[] = {"i8",  "i8",    "i16",    "i16", "i32",
                                       "i64", "float", "double", "i32"};
  uint32_t pointer = typed_pointer(t, address), raw = typed_temp(t);
  typed_printf(t->out, "  %%t%u = load %s, ptr %%t%u, align 1, !tbaa !4\n", raw,
               stored[kind], pointer);
  if (kind > ZX_LOAD_S16) {
    return raw;
  }
  uint32_t value = typed_temp(t);
  typed_printf(t->out, "  %%t%u = %s %s %%t%u to i32\n", value,
               kind == ZX_LOAD_U8 || kind == ZX_LOAD_U16 ? "zext" : "sext",
               stored[kind], raw);
  return value;
}

static void typed_store_memory(TypedEmitter *t, uint32_t kind, uint32_t address,
                               uint32_t value) {
  static const char *const stored[] = {"i8",    "i16",    "i32", "i64",
                                       "float", "double", "i64"};
  uint32_t pointer = typed_pointer(t, address), raw = value;
  if (kind == ZX_STORE_I8 || kind == ZX_STORE_I16 || kind == ZX_STORE_POINTER) {
    raw = typed_temp(t);
    typed_printf(t->out, "  %%t%u = %s i32 %%t%u to %s\n", raw,
                 kind == ZX_STORE_POINTER ? "zext" : "trunc", value, stored[kind]);
  }
  typed_printf(t->out, "  store %s %%t%u, ptr %%t%u, align 1, !tbaa !4\n", stored[kind],
               raw, pointer);
}

static void typed_body(FILE *out, const ZxProgram *p, const ZxFunction *f,
                       uint32_t id) {
  const unsigned char *types = f->types, *results = f->types + f->arity + 1;
  uint32_t result_type = types[f->arity];
  unsigned char *label = calloc((size_t)f->length + 1, 1);
  unsigned char *slots = calloc(f->registers ? f->registers : 1, 1);
  if (!label || !slots) {
    zx_error("out of memory");
  }
  for (uint32_t pc = 0; pc < f->length; pc++) {
    const ZxInstruction *op = f->code + pc;
    if (op->op == ZX_OP_JUMP || op->op == ZX_OP_BRANCH) {
      label[op->args[op->op == ZX_OP_BRANCH]] = 1;
      label[pc + 1] = 1;
    }
    if (op->op == ZX_OP_RETURN) {
      label[pc + 1] = 1;
    }
  }
  /* Emit the body to memory first: the entry block declares every slot. */
  TypedText body = {.text = NULL, .used = 0, .size = 0};
  TypedEmitter t = {.out = &body, .f = f, .p = p, .slots = slots};
  int terminated = 0;
  for (uint32_t pc = 0; pc < f->length; pc++) {
    const ZxInstruction *op = f->code + pc;
    const uint32_t *a = op->args;
    uint32_t type = results[pc];
    t.pc = pc;
    if (label[pc]) {
      if (!terminated) {
        typed_printf(&body, "  br label %%L%u\n", pc);
      }
      typed_printf(&body, "L%u:\n", pc);
    }
    terminated = 0;
    switch (op->op) {
    case ZX_OP_LINE:
      t.line = a[0];
      break;
    case ZX_OP_CLEAR:
    case ZX_OP_UNDEFINED:
      break;
    case ZX_OP_NUMBER: {
      uint64_t bits = (uint64_t)a[1] | ((uint64_t)a[2] << 32);
      if (type == ZX01_I32) {
        double value;
        memcpy(&value, &bits, sizeof value);
        bits = (uint32_t)value;
      } else if (type != ZX01_F64) {
        zx_error("untyped native constant");
      }
      typed_constant(&t, a[0], type, bits);
      break;
    }
    case ZX_OP_BOOLEAN:
      typed_constant(&t, a[0], ZX01_BOOL, a[1]);
      break;
    case ZX_OP_TYPED_CONST:
      typed_constant(&t, a[0], a[1], (uint64_t)a[2] | ((uint64_t)a[3] << 32));
      break;
    case ZX_OP_ARGUMENT:
    case ZX_OP_I32_ARGUMENT:
    case ZX_OP_TYPED_ARGUMENT:
      t.slots[a[0]] |= (unsigned char)(1u << types[a[1]]);
      typed_printf(&body, "  store %s %%a%u, ptr %%r%u_%u\n", typed_ir(types[a[1]]),
                   a[1], a[0], types[a[1]]);
      break;
    case ZX_OP_MOVE:
      if (!type) {
        zx_error("untyped native move");
      }
      typed_store(&t, a[0], type, typed_load(&t, a[1], type));
      break;
    case ZX_OP_I32: {
      uint32_t x =
          typed_load(&t, a[3], a[1] == ZX01_CONVERT && a[2] >= 5 ? ZX01_F64 : ZX01_I32);
      uint32_t v;
      if (a[1] == ZX01_CONVERT) {
        v = a[2] >= 5 ? typed_convert(&t, a[2], ZX01_F64, ZX01_I32, x, 3)
                      : typed_convert(&t, a[2], ZX01_I32, ZX01_F64, x, 3);
      } else if (a[1] == ZX01_COMPARE) {
        v = typed_compare(&t, ZX01_I32, a[2], x, typed_load(&t, a[4], ZX01_I32));
      } else {
        uint32_t y = a[1] == ZX01_NEG ? x : typed_load(&t, a[4], ZX01_I32);
        v = typed_integer_op(&t, ZX01_I32, a[1], x, y);
      }
      typed_store(&t, a[0], type, v);
      break;
    }
    case ZX_OP_TYPED: {
      uint32_t x = typed_load(&t, a[3], a[1]);
      uint32_t y = a[2] == ZX01_NEG ? x : typed_load(&t, a[4], a[1]);
      uint32_t v = a[1] == ZX01_F32 || a[1] == ZX01_F64
                       ? typed_float_op(&t, a[1], a[2], x, y)
                       : typed_integer_op(&t, a[1], a[2], x, y);
      typed_store(&t, a[0], a[1], v);
      break;
    }
    case ZX_OP_TYPED_COMPARE: {
      uint32_t x = typed_load(&t, a[3], a[1]), y = typed_load(&t, a[4], a[1]);
      typed_store(&t, a[0], ZX01_BOOL, typed_compare(&t, a[1], a[2], x, y));
      break;
    }
    case ZX_OP_TYPED_CONVERT: {
      uint32_t x = typed_load(&t, a[4], a[2]);
      typed_store(&t, a[0], a[3], typed_convert(&t, a[1], a[2], a[3], x, 4));
      break;
    }
    case ZX_OP_TYPED_SELECT: {
      uint32_t c = typed_load(&t, a[1], ZX01_BOOL);
      uint32_t x = typed_load(&t, a[2], type), y = typed_load(&t, a[3], type);
      uint32_t v = typed_temp(&t);
      typed_printf(&body, "  %%t%u = select i1 %%t%u, %s %%t%u, %s %%t%u\n", v, c,
                   typed_ir(type), x, typed_ir(type), y);
      typed_store(&t, a[0], type, v);
      break;
    }
    case ZX_OP_BINARY: {
      uint32_t x = typed_load(&t, a[2], ZX01_F64), y = typed_load(&t, a[3], ZX01_F64);
      if (a[1] <= 4) {
        static const uint32_t ops[] = {ZX01_ADD, ZX01_SUB, ZX01_MUL, ZX01_DIV,
                                       ZX01_FREM};
        typed_store(&t, a[0], ZX01_F64, typed_float_op(&t, ZX01_F64, ops[a[1]], x, y));
      } else {
        static const uint32_t predicates[] = {0, 1, 10, 11, 12, 13};
        typed_store(&t, a[0], ZX01_BOOL,
                    typed_compare(&t, ZX01_F64, predicates[a[1] - 6], x, y));
      }
      break;
    }
    case ZX_OP_UNARY: {
      uint32_t operand = a[1] == 1 ? ZX01_F64 : ZX01_BOOL;
      uint32_t x = typed_load(&t, a[2], operand), v = typed_temp(&t);
      if (a[1] == 1) {
        typed_printf(&body, "  %%t%u = fneg double %%t%u\n", v, x);
      } else {
        typed_printf(&body, "  %%t%u = xor i1 %%t%u, true\n", v, x);
      }
      typed_store(&t, a[0], operand, v);
      break;
    }
    case ZX_OP_GLOBAL_GET: {
      /* A scalar function reads only typed slots, kept as Numbers or i64 words. */
      uint32_t slot = typed_slot(&t, a[1], a[2], 1);
      uint32_t raw = typed_temp(&t);
      const char *stored = type == ZX01_I64 ? "i64" : "double";
      typed_printf(&body, "  %%t%u = load %s, ptr %%t%u, !tbaa !6\n", raw, stored,
                   slot);
      uint32_t v = raw;
      if (type == ZX01_I32 || type == ZX01_F32) {
        v = typed_temp(&t);
        typed_printf(&body, "  %%t%u = %s double %%t%u to %s\n", v,
                     type == ZX01_I32 ? "fptoui" : "fptrunc", raw, typed_ir(type));
      } else if (type != ZX01_I64 && type != ZX01_F64) {
        zx_error("unsupported typed global");
      }
      typed_store(&t, a[0], type, v);
      break;
    }
    case ZX_OP_GLOBAL_SET: {
      const ZxModule *module = &p->modules[a[0]];
      uint32_t slot_type = module->types ? module->types[a[1]] : ZX01_DYN;
      uint32_t value = typed_load(&t, a[2], slot_type), raw = value;
      const char *stored = slot_type == ZX01_I64 ? "i64" : "double";
      if (slot_type == ZX01_I32 || slot_type == ZX01_F32) {
        raw = typed_temp(&t);
        typed_printf(&body, "  %%t%u = %s %s %%t%u to double\n", raw,
                     slot_type == ZX01_I32 ? "uitofp" : "fpext", typed_ir(slot_type),
                     value);
      } else if (slot_type != ZX01_I64 && slot_type != ZX01_F64) {
        zx_error("unsupported typed global");
      }
      uint32_t tag = typed_slot(&t, a[0], a[1], 0);
      uint32_t payload = typed_slot(&t, a[0], a[1], 1);
      typed_printf(&body,
                   "  store i32 %d, ptr %%t%u, !tbaa !6\n  store %s %%t%u, ptr %%t%u, "
                   "!tbaa !6\n",
                   slot_type == ZX01_I64 ? ZX_WORD : ZX_NUMBER, tag, stored, raw,
                   payload);
      break;
    }
    case ZX_OP_TYPED_LOAD:
      typed_store(&t, a[0], zx01_load_type(a[1]),
                  typed_load_memory(&t, a[1], typed_load(&t, a[2], ZX01_I32)));
      break;
    case ZX_OP_TYPED_STORE: {
      uint32_t address = typed_load(&t, a[1], ZX01_I32);
      typed_store_memory(&t, a[0], address,
                         typed_load(&t, a[2], zx01_store_type(a[0])));
      break;
    }
    case ZX_OP_TYPED_MEMORY: {
      uint32_t types[3], result, operands[3];
      uint32_t count = zx01_memory_shape(a[1], types, &result);
      for (uint32_t k = 0; k < 3; k++) {
        operands[k] = k < count ? typed_load(&t, a[k + 2], ZX01_I32) : operands[0];
      }
      uint32_t v = typed_temp(&t);
      typed_printf(
          &body,
          "  %%t%u = call i32 @zx_ir_memory(ptr %%mem, i32 %u, i32 %%t%u, i32 %%t%u, "
          "i32 %%t%u)\n",
          v, a[1], operands[0], operands[1], operands[2]);
      if (result) {
        typed_store(&t, a[0], ZX01_I32, v);
      }
      break;
    }
    case ZX_OP_DIRECT: {
      const ZxFunction *callee = p->functions + a[1];
      uint32_t args[64];
      for (uint32_t k = 0; k < callee->arity; k++) {
        args[k] = typed_load(&t, a[k + 2], callee->types[k]);
      }
      uint32_t callee_result = callee->types[callee->arity];
      uint32_t v = typed_temp(&t);
      if (callee_result) {
        typed_printf(&body, "  %%t%u = call %s @zx_t%u(i32 %%depth1, ptr %%mem", v,
                     typed_ir(callee_result), a[1]);
      } else {
        typed_printf(&body, "  call void @zx_t%u(i32 %%depth1, ptr %%mem", a[1]);
      }
      for (uint32_t k = 0; k < callee->arity; k++) {
        typed_printf(&body, ", %s %%t%u", typed_ir(callee->types[k]), args[k]);
      }
      typed_puts(&body, ")\n");
      if (callee_result) {
        typed_store(&t, a[0], callee_result, v);
      }
      break;
    }
    case ZX_OP_JUMP:
      typed_printf(&body, "  br label %%L%u\n", a[0]);
      terminated = 1;
      break;
    case ZX_OP_BRANCH: {
      uint32_t c = typed_load(&t, a[0], ZX01_BOOL);
      typed_printf(&body, "  br i1 %%t%u, label %%L%u, label %%L%u\n", c, pc + 1, a[1]);
      terminated = 1;
      break;
    }
    case ZX_OP_RETURN:
      if (result_type) {
        uint32_t v = typed_load(&t, a[0], result_type);
        typed_printf(&body, "  ret %s %%t%u\n", typed_ir(result_type), v);
      } else {
        typed_puts(&body, "  ret void\n");
      }
      terminated = 1;
      break;
    default:
      zx_error("unsupported typed native instruction");
    }
  }
  if (!terminated) {
    typed_puts(&body, "  call void @zx_ir_missing_return()\n  unreachable\n");
  }
  fprintf(out, "define internal %s @zx_t%u(i32 %%depth, ptr %%mem",
          typed_ir(result_type), id);
  for (uint32_t k = 0; k < f->arity; k++) {
    fprintf(out, ", %s %%a%u", typed_ir(types[k]), k);
  }
  fputs(") {\nentry:\n", out);
  for (uint32_t reg = 0; reg < f->registers; reg++) {
    for (uint32_t type = 0; type < 8; type++) {
      if (slots[reg] & (1u << type)) {
        fprintf(out, "  %%r%u_%u = alloca %s\n", reg, type, typed_ir(type));
      }
    }
  }
  uint32_t first_line = 0;
  for (uint32_t pc = 0; pc < f->length && !first_line; pc++) {
    if (f->code[pc].op == ZX_OP_LINE) {
      first_line = f->code[pc].args[0];
    }
  }
  fprintf(
      out,
      "  %%depth1 = add i32 %%depth, 1\n  %%deep = icmp ugt i32 %%depth1, 512\n"
      "  br i1 %%deep, label %%overflow, label %%L0\noverflow:\n"
      "  call void @zx_ir_typed_trap(ptr %%mem, i32 0, i32 %u)\n  unreachable\nL0:\n",
      first_line);
  if (body.used) {
    fwrite(body.text, 1, body.used, out);
  }
  fputs("}\n", out);
  free(body.text);
  free(label);
  free(slots);
}

/* The managed entry used by the executor and dynamic callers. Arguments keep
 * the executor's checks; the result returns in the first register. */
static void typed_entry(FILE *out, const ZxFunction *f, uint32_t id) {
  const unsigned char *types = f->types;
  uint32_t result = types[f->arity];
  fprintf(
      out,
      "define internal i32 @fn_zx_%u(ptr %%ctx, ptr %%regs, ptr %%args, ptr %%locals, "
      "i32 %%argc) {\nentry:\n  %%depths = call ptr @zx_ir_typed_depth(ptr %%ctx)\n"
      "  %%depth = load i32, ptr %%depths\n"
      "  %%mem = call ptr @zx_ir_typed_memory(ptr %%ctx)\n",
      id);
  for (uint32_t k = 0; k < f->arity; k++) {
    switch (types[k]) {
    case ZX01_I32:
      fprintf(out, "  %%a%u = call i32 @zx_ir_typed_i32(ptr %%args, i32 %u)\n", k, k);
      break;
    case ZX01_I64:
      fprintf(out, "  %%a%u = call i64 @zx_ir_typed_i64(ptr %%args, i32 %u)\n", k, k);
      break;
    default:
      fprintf(out, "  %%p%u = getelementptr %%Value, ptr %%args, i32 %u, i32 1\n", k,
              k);
      if (types[k] == ZX01_F32) {
        fprintf(out,
                "  %%n%u = load double, ptr %%p%u\n"
                "  %%a%u = fptrunc double %%n%u to float\n",
                k, k, k, k);
      } else if (types[k] == ZX01_BOOL) {
        fprintf(
            out,
            "  %%n%u = load double, ptr %%p%u\n  %%a%u = fcmp une double %%n%u, 0.0\n",
            k, k, k, k);
      } else {
        fprintf(out, "  %%a%u = load double, ptr %%p%u\n", k, k);
      }
    }
  }
  if (result) {
    fprintf(out, "  %%v = call %s @zx_t%u(i32 %%depth, ptr %%mem", typed_ir(result),
            id);
  } else {
    fprintf(out, "  call void @zx_t%u(i32 %%depth, ptr %%mem", id);
  }
  for (uint32_t k = 0; k < f->arity; k++) {
    fprintf(out, ", %s %%a%u", typed_ir(types[k]), k);
  }
  fputs(")\n", out);
  int tag = ZX_VOID;
  const char *payload = "0.0";
  switch (result) {
  case ZX01_I32:
    fputs("  %n = uitofp i32 %v to double\n", out);
    tag = ZX_NUMBER;
    payload = "%n";
    break;
  case ZX01_I64:
    fputs("  %n = bitcast i64 %v to double\n", out);
    tag = ZX_WORD;
    payload = "%n";
    break;
  case ZX01_F32:
    fputs("  %n = fpext float %v to double\n", out);
    tag = ZX_NUMBER;
    payload = "%n";
    break;
  case ZX01_F64:
    tag = ZX_NUMBER;
    payload = "%v";
    break;
  case ZX01_BOOL:
    fputs("  %n = uitofp i1 %v to double\n", out);
    tag = ZX_BOOLEAN;
    payload = "%n";
    break;
  }
  fprintf(out,
          "  %%boxed = insertvalue %%Value {i32 %d, double 0.0}, double %s, 1\n"
          "  store %%Value %%boxed, ptr %%regs\n  ret i32 0\n}\n",
          tag, payload);
}

static int body(FILE *out, const ZxFunction *f, uint32_t id, int heat, int exported,
                const NativeCalls *calls) {
  uint32_t *operand_ops = calloc(f->length ? f->length : 1, sizeof *operand_ops);
  unsigned char *label = calloc((size_t)f->length + 1, 1);
  unsigned char *boxed = calloc(f->locals ? f->locals : 1, 1);
  RegFact *facts = calloc(f->registers ? f->registers : 1, sizeof *facts);
  if (!label || !boxed || !facts || !operand_ops) {
    zx_error("out of memory");
  }
  int has_set = 0;
  for (uint32_t i = 0; i < f->length; i++) {
    const ZxInstruction *op = f->code + i;
    if (op->op >= sizeof names / sizeof *names || !names[op->op]) {
      zx_error("unknown native instruction");
    }
    has_set |= op->op == ZX_OP_SET;
    if (op->op == ZX_OP_CELL_LOCAL) {
      if (op->args[1] >= f->locals) {
        zx_error("bad native local");
      }
      boxed[op->args[1]] = 1;
    }
    if (op->op == ZX_OP_JUMP || op->op == ZX_OP_BRANCH) {
      uint32_t target = op->args[op->op == ZX_OP_BRANCH];
      if (target >= f->length) {
        zx_error("bad native jump");
      }
      label[target] = 1;
    }
    if (op->op == ZX_OP_JUMP || op->op == ZX_OP_BRANCH || op->op == ZX_OP_RETURN) {
      label[i + 1] = 1;
    }
  }
  fprintf(out,
          "define %si32 @fn_zx_%u(ptr %%ctx, ptr %%regs, ptr %%args, ptr "
          "%%locals, i32 %%argc) %s "
          "{\nentry:\n",
          exported ? "" : "internal ", id,
          f->length > 16384   ? "noinline optnone"
          : f->length >= 8192 ? "noinline optsize"
          : heat > 0          ? "hot"
          : heat < 0          ? "cold"
                              : "");
  if (has_set) {
    /* One local shared by disjoint pairs. LLVM promotes it to SSA across
       arithmetic guards, with null on every exit that ran the runtime. */
    fputs("  %borrow = alloca ptr\n", out);
  }
  Emitter e = {.out = out,
               .calls = calls,
               .f = f,
               .id = id,
               .operand_ops = operand_ops,
               .facts = facts};
  /* Fast direct frames need a child invocation, one shared argument buffer
     sized by the largest fast call in the body, and the register/locals
     out-pointers — all allocated once at entry so a loop of fast calls never
     grows the C stack. */
  uint32_t direct_args = 0;
  e.direct_frames = 0;
  for (uint32_t i = 0; i < f->length; i++) {
    const ZxInstruction *pre_op = f->code + i;
    int fast = pre_op->op == ZX_OP_CALL || (pre_op->op == ZX_OP_DIRECT &&
                                            direct_body_target(calls, pre_op->args[1]));
    if (fast) {
      e.direct_frames = 1;
      uint32_t n = pre_op->count - 2;
      if (n > direct_args) {
        direct_args = n;
      }
    }
  }
  if (e.direct_frames) {
    fprintf(out,
            "  %%dsz = load i32, ptr @zx_ir_context_size\n"
            "  %%dctxa = alloca i8, i32 %%dsz, align 16\n"
            "  %%dbuf = alloca [%u x %%Value], align 16\n"
            "  %%drp = alloca ptr\n"
            "  %%dlp = alloca ptr\n"
            "  %%dres = alloca %%Value, align 16\n"
            "  %%cres = alloca %%Value, align 16\n",
            direct_args ? direct_args : 1);
  }
  RegisterFlow flow = register_flow(f, label, calls);
  int terminated = 0;
  uint32_t typed_end = 0;
  for (uint32_t i = 0; i < f->length; i++) {
    const ZxInstruction *op = f->code + i;
    const uint32_t *a = op->args;
    /* Keep typed loops in generated code. Replaying their arithmetic through
       the host's scalar trace dispatch can cost much more than the loop itself.
       A one-past index covers nested loops without rescanning each backedge. */
    switch (op->op) {
    case ZX_OP_I32:
    case ZX_OP_TYPED:
    case ZX_OP_TYPED_COMPARE:
    case ZX_OP_TYPED_CONVERT:
    case ZX_OP_TYPED_LOAD:
    case ZX_OP_TYPED_STORE:
      typed_end = i + 1;
      break;
    }
    if (label[i]) {
      if (!terminated) {
        if (op->op != ZX_OP_LINE) {
          flush_line(&e);
        }
        fprintf(out, "  br label %%L%u\n", i);
      }
      fprintf(out, "L%u:\n", i);
      e.line = NULL;
      if (flow.entry && flow.entry[i]) {
        for (uint32_t j = 0; j < f->registers; ++j) {
          facts[j] = flow_fact(flow.entry[i][j]);
        }
      } else {
        invalidate_all(&e);
      }
    }
    terminated = 0;
    /* Fuse only a straight-line [...rest] whose temporary pack and spread
       flag cannot be observed later. A jump into the sequence, a live pack
       or an aliased input keeps the ordinary instructions. */
    if (op->op == ZX_OP_VARARGS && f->length - i >= 3 && !label[i + 1] &&
        !label[i + 2] && op[1].op == ZX_OP_BOOLEAN && op[1].args[1] &&
        op[2].op == ZX_OP_SPREAD_ARRAY && op[2].count == 3 && op[2].args[1] == a[0] &&
        op[2].args[2] == op[1].args[0] && a[0] != op[1].args[0]) {
      uint32_t dst = op[2].args[0], flag = op[1].args[0];
      if ((dst == a[0] || register_dead_after(f, label, i + 3, a[0])) &&
          (dst == flag || register_dead_after(f, label, i + 3, flag))) {
        flush_line(&e);
        fprintf(out, "  call void @zx_ir_rest_array(ptr %%ctx, i32 %u, i32 %u)\n", dst,
                a[1]);
        clear_fact(&e, a[0]);
        clear_fact(&e, flag);
        clear_fact(&e, dst);
        i += 2;
        continue;
      }
    }
    if (op->op == ZX_OP_BUILTIN &&
        (a[1] == ZX_BUILTIN_FROUND || a[1] == ZX_BUILTIN_VALUE_TYPE) &&
        i + 1 < f->length && !label[i + 1] && op[1].op == ZX_OP_CALL &&
        op[1].count == 3 && op[1].args[1] == a[0] && op[1].args[2] != a[0]) {
      int dead = op[1].args[0] == a[0] || register_dead_after(f, label, i + 2, a[0]);
      if (a[1] == ZX_BUILTIN_VALUE_TYPE) {
        value_type_call(&e, op, op + 1, i, dead);
      } else {
        fround_call(&e, op, op + 1, i, dead);
      }
      i++;
      continue;
    }
    if (op->op == ZX_OP_BUILTIN && a[1] == ZX_BUILTIN_IMUL && i + 1 < f->length &&
        !label[i + 1] && op[1].op == ZX_OP_CALL && op[1].count == 4 &&
        op[1].args[1] == a[0] && op[1].args[2] != a[0] && op[1].args[3] != a[0] &&
        (op[1].args[0] == a[0] || register_dead_after(f, label, i + 2, a[0]))) {
      imul_call(&e, op, op + 1, i);
      i++;
      continue;
    }
    if (scalar_call(&e, op, i)) {
      continue;
    }
    switch (op->op) {
    case ZX_OP_GLOBAL_GET:
    case ZX_OP_CLOSURE:
      flush_line(&e);
      operation(&e, op);
      clear_fact(&e, a[0]);
      if (calls) {
        facts[a[0]].target = op->op == ZX_OP_GLOBAL_GET
                                 ? binding_target(calls, a[1], a[2])
                             : op->count == 2 ? call_target(calls, a[1])
                                              : 0;
      }
      break;
    case ZX_OP_RETURN:
      flush_line(&e);
      fprintf(out, "  ret i32 %u\n", a[0]);
      terminated = 1;
      break;
    case ZX_OP_JUMP:
      if (f->code[a[0]].op != ZX_OP_LINE) {
        flush_line(&e);
      }
      e.line = NULL;
      if (a[0] < i && a[0] >= typed_end) {
        fprintf(out, "  call void @zx_ir_backedge(ptr %%ctx, i32 %u, i32 %u)\n", a[0],
                i);
      } else if (a[0] <= i) {
        fputs("  call void @zx_ir_poll(ptr %ctx)\n", out);
      }
      fprintf(out, "  br label %%L%u\n", a[0]);
      terminated = 1;
      break;
    case ZX_OP_BRANCH:
      if (a[1] <= i) {
        fputs("  call void @zx_ir_poll(ptr %ctx)\n", out);
      }
      predicate(&e, i, a[0], 0);
      if (i + 1 >= f->length || f->code[i + 1].op != ZX_OP_LINE ||
          f->code[a[1]].op != ZX_OP_LINE) {
        flush_line(&e);
      }
      e.line = NULL;
      fprintf(out, "  br i1 %%cond%u, label %%L%u, label %%L%u\n", i, i + 1, a[1]);
      terminated = 1;
      break;
    case ZX_OP_LINE:
      e.line = op;
      e.line_offset = UINT32_MAX;
      break;
    case ZX_OP_NUMBER:
    case ZX_OP_BOOLEAN:
    case ZX_OP_NULL:
    case ZX_OP_UNDEFINED: {
      unsigned tag = op->op == ZX_OP_NUMBER    ? ZX_NUMBER
                     : op->op == ZX_OP_BOOLEAN ? ZX_BOOLEAN
                     : op->op == ZX_OP_NULL    ? ZX_NULL
                                               : ZX_VOID;
      uint64_t bits = tag == ZX_NUMBER            ? ((uint64_t)a[2] << 32) | a[1]
                      : tag == ZX_BOOLEAN && a[1] ? UINT64_C(0x3ff0000000000000)
                                                  : 0;
      address(out, i, "d", a[0]);
      fprintf(out, "  store %%Value {i32 %u, double 0x%016" PRIX64 "}, ptr %%d%u\n",
              tag, bits, i);
      if (tag == ZX_NUMBER) {
        facts[a[0]] = fact_number_const(bits);
      } else {
        facts[a[0]] = (RegFact){.known = 1, .tag = (unsigned char)tag};
      }
      break;
    }
    case ZX_OP_UNARY:
      if (!a[1]) {
        test_value(&e, op, i);
      } else if (a[1] >= 1 && a[1] <= 3) {
        unary_number(&e, op, i);
      } else {
        flush_line(&e);
        operation(&e, op);
        clear_fact(&e, a[0]);
      }
      break;
    case ZX_OP_CLEAR:
      if (a[0] > f->registers || a[1] > f->registers - a[0]) {
        zx_error("bad native register range");
      }
      if (a[1] > 16) {
        address(out, i, "d", a[0]);
        fprintf(out,
                "  %%szp%u = getelementptr %%Value, ptr null, i32 %u\n"
                "  %%sz%u = ptrtoint ptr %%szp%u to i64\n"
                "  call void @llvm.memset.p0.i64(ptr %%d%u, i8 0, i64 %%sz%u, i1 "
                "false)\n",
                i, a[1], i, i, i, i);
      } else if (a[1]) {
        address(out, i, "d", a[0]);
        fprintf(out, "  store [%u x %%Value] zeroinitializer, ptr %%d%u\n", a[1], i);
      }
      for (uint32_t j = 0; j < a[1]; j++) {
        facts[a[0] + j] = (RegFact){.known = 1, .tag = ZX_VOID};
      }
      break;
    case ZX_OP_GET:
    case ZX_OP_SET:
      indexed(&e, op, i, label);
      break;
    case ZX_OP_LOCAL_GET:
    case ZX_OP_LOCAL_SET:
    case ZX_OP_LOCAL_NEW: {
      /* A captured local may be rebound by a callback. Use the live cell
         helper in that case. All other locals are fixed slots in this frame. */
      int read = op->op == ZX_OP_LOCAL_GET;
      uint32_t slot = a[read ? 1 : 0];
      if (slot >= f->locals) {
        zx_error("bad native local");
      }
      if (boxed[slot] && op->op != ZX_OP_LOCAL_NEW) {
        flush_line(&e);
        operation(&e, op);
        if (read) {
          clear_fact(&e, a[0]);
        }
        break;
      }
      address(out, i, read ? "d" : "a", a[read ? 0 : 1]);
      fprintf(out, "  %%%s%u = getelementptr %%Value, ptr %%locals, i32 %u\n",
              read ? "a" : "d", i, slot);
      fprintf(out,
              "  %%v%u = load %%Value, ptr %%a%u\n  store %%Value %%v%u, ptr %%d%u\n",
              i, i, i, i);
      if (read) {
        clear_fact(&e, a[0]);
      }
      break;
    }
    case ZX_OP_ARGUMENT:
    case ZX_OP_MOVE:
      if (op->op == ZX_OP_ARGUMENT) {
        if (a[1] >= f->arity) {
          address(out, i, "d", a[0]);
          fprintf(out,
                  "  %%has%u = icmp ugt i32 %%argc, %u\n  br i1 %%has%u, label "
                  "%%present%u, label %%absent%u\npresent%u:\n",
                  i, a[1], i, i, i, i);
          fprintf(out,
                  "  %%a%u = getelementptr %%Value, ptr %%args, i32 %u\n  %%v%u = load "
                  "%%Value, ptr %%a%u\n  store %%Value %%v%u, ptr %%d%u\n",
                  i, a[1], i, i, i, i);
          fprintf(out,
                  "  br label %%join%u\nabsent%u:\n  store %%Value zeroinitializer, "
                  "ptr %%d%u\n  br label %%join%u\njoin%u:\n",
                  i, i, i, i, i);
          clear_fact(&e, a[0]);
          break;
        }
        fprintf(out, "  %%a%u = getelementptr %%Value, ptr %%args, i32 %u\n", i, a[1]);
        address(out, i, "d", a[0]);
        fprintf(out,
                "  %%v%u = load %%Value, ptr %%a%u\n  store %%Value %%v%u, ptr %%d%u\n",
                i, i, i, i);
        unsigned char ptype = f->parameters[a[1]];
        if (ptype == ZX_NUMBER || ptype == ZX_BOOLEAN) {
          facts[a[0]] = (RegFact){.known = 1, .tag = ptype};
        } else {
          clear_fact(&e, a[0]);
        }
      } else {
        copy_register(out, i, a[0], a[1]);
        facts[a[0]] = get_fact(&e, a[1]);
      }
      break;
    case ZX_OP_BINARY:
      binary(&e, op, i);
      break;
    case ZX_OP_TYPED_UNBOX: {
      /* A matching unbox is the identity. Unproven inputs still take the
       * checked operation so type errors retain their source location. */
      RegFact input = get_fact(&e, a[2]);
      if (input.known && ((a[1] == ZX01_F64 && input.tag == ZX_NUMBER) ||
                          (a[1] == ZX01_BOOL && input.tag == ZX_BOOLEAN))) {
        copy_register(out, i, a[0], a[2]);
        facts[a[0]] = input;
      } else {
        flush_line(&e);
        operation(&e, op);
        clear_fact(&e, a[0]);
      }
      break;
    }
    case ZX_OP_I32:
      i32_op(&e, op, i);
      break;
    case ZX_OP_I32_ARGUMENT:
      i32_argument(&e, op, i);
      break;
    case ZX_OP_DIRECT: {
      if (direct_body_target(calls, a[1])) {
        uint32_t t = a[1];
        uint32_t rt = calls->runtime_ids ? calls->runtime_ids[t] : t;
        uint32_t n = op->count - 2;
        fputs("  call void @zx_ir_poll(ptr %ctx)\n", e.out);
        for (uint32_t j = 0; j < n; j++) {
          fprintf(e.out,
                  "  %%d%u_%u_r = getelementptr %%Value, ptr %%regs, i32 %u\n"
                  "  %%d%u_%u_v = load %%Value, ptr %%d%u_%u_r\n"
                  "  %%d%u_%u_b = getelementptr %%Value, ptr %%dbuf, i32 %u\n"
                  "  store %%Value %%d%u_%u_v, ptr %%d%u_%u_b\n",
                  i, j, a[j + 2], i, j, i, j, i, j, j, i, j, i, j);
        }
        fprintf(e.out,
                "  call void @zx_ir_direct_enter_id(ptr %%ctx, ptr %%dctxa, i32 %u, "
                "ptr %%dbuf, i32 %u, ptr %%drp, ptr %%dlp)\n",
                rt, n);
        fprintf(
            e.out,
            "  %%d%u_regs_v = load ptr, ptr %%drp\n"
            "  %%d%u_locv = load ptr, ptr %%dlp\n"
            "  %%d%u_slot = call i32 @fn_zx_%u(ptr %%dctxa, ptr %%d%u_regs_v, "
            "ptr %%dbuf, ptr %%d%u_locv, i32 %u)\n"
            "  %%d%u_res = getelementptr %%Value, ptr %%d%u_regs_v, i32 %%d%u_slot\n"
            "  %%d%u_val = load %%Value, ptr %%d%u_res\n"
            "  store %%Value %%d%u_val, ptr %%dres\n"
            "  call void @zx_ir_direct_leave(ptr %%dctxa, ptr %%dres)\n"
            "  %%d%u_out = load %%Value, ptr %%dres\n",
            i, i, i, t, i, i, n, i, i, i, i, i, i, i);
        address(e.out, i, "d", a[0]);
        fprintf(e.out, "  store %%Value %%d%u_out, ptr %%d%u\n", i, i);
        clear_fact(&e, a[0]);
        break;
      }
      flush_line(&e);
      operation(&e, op);
      if (op->count) {
        clear_fact(&e, a[0]);
      }
      break;
    }
    case ZX_OP_CALL: {
      uint32_t target = calls ? get_fact(&e, a[1]).target : 0;
      if (target && direct_body_target(calls, target - 1)) {
        const ZxFunction *callee = calls->program->functions + target - 1;
        if (callee->result != ZX_RESULT_ASYNC && callee->result != ZX_RESULT_PACK) {
          uint32_t t = target - 1;
          uint32_t rt = calls->runtime_ids ? calls->runtime_ids[t] : t;
          uint32_t n = op->count - 2;
          flush_line(&e);
          fputs("  call void @zx_ir_poll(ptr %ctx)\n", e.out);
          address(e.out, i, "callee", a[1]);
          fprintf(e.out,
                  "  %%c%u_ok = call i32 @zx_ir_scalar_target(ptr %%callee%u, i32 "
                  "%u)\n"
                  "  %%c%u_live = icmp ne i32 %%c%u_ok, 0\n"
                  "  br i1 %%c%u_live, label %%c%u_fast, label %%c%u_slow\n"
                  "c%u_slow:\n",
                  i, i, rt, i, i, i, i, i, i);
          flush_line(&e);
          operation(&e, op);
          fprintf(e.out, "  br label %%c%u_done\nc%u_fast:\n", i, i);
          for (uint32_t j = 0; j < n; j++) {
            fprintf(e.out,
                    "  %%c%u_%u_r = getelementptr %%Value, ptr %%regs, i32 %u\n"
                    "  %%c%u_%u_v = load %%Value, ptr %%c%u_%u_r\n"
                    "  %%c%u_%u_b = getelementptr %%Value, ptr %%dbuf, i32 %u\n"
                    "  store %%Value %%c%u_%u_v, ptr %%c%u_%u_b\n",
                    i, j, a[j + 2], i, j, i, j, i, j, j, i, j, i, j);
          }
          fprintf(e.out,
                  "  call void @zx_ir_direct_enter_value(ptr %%ctx, ptr %%dctxa, "
                  "ptr %%callee%u, ptr %%dbuf, i32 %u, i32 %u, ptr %%drp, "
                  "ptr %%dlp)\n",
                  i, n, rt);
          fprintf(e.out,
                  "  %%c%u_regs_v = load ptr, ptr %%drp\n"
                  "  %%c%u_locv = load ptr, ptr %%dlp\n"
                  "  %%c%u_slot = call i32 @fn_zx_%u(ptr %%dctxa, ptr %%c%u_regs_v, "
                  "ptr %%dbuf, ptr %%c%u_locv, i32 %u)\n"
                  "  %%c%u_res = getelementptr %%Value, ptr %%c%u_regs_v, i32 "
                  "%%c%u_slot\n"
                  "  %%c%u_val = load %%Value, ptr %%c%u_res\n"
                  "  store %%Value %%c%u_val, ptr %%cres\n"
                  "  call void @zx_ir_direct_leave(ptr %%dctxa, ptr %%cres)\n"
                  "  %%c%u_out = load %%Value, ptr %%cres\n"
                  "  %%c%u_dst = getelementptr %%Value, ptr %%regs, i32 %u\n"
                  "  store %%Value %%c%u_out, ptr %%c%u_dst\n",
                  i, i, i, t, i, i, n, i, i, i, i, i, i, i, i, a[0], i, i);
          fprintf(e.out, "  br label %%c%u_done\nc%u_done:\n", i, i);
          clear_fact(&e, a[0]);
          break;
        }
      }
      flush_line(&e);
      operation(&e, op);
      if (op->count) {
        clear_fact(&e, a[0]);
      }
      break;
    }
    default:
      flush_line(&e);
      operation(&e, op);
      if (op->count) {
        clear_fact(&e, a[0]);
      }
      break;
    }
  }
  if (terminated && f->length && f->code[f->length - 1].op == ZX_OP_BRANCH) {
    fprintf(out, "L%u:\n", f->length);
    terminated = 0;
  }
  if (!terminated) {
    flush_line(&e);
    fputs("  call void @zx_ir_missing_return()\n  unreachable\n", out);
  }
  fputs("}\n", out);
  emit_operands(&e);
  free(flow.entry);
  free(flow.storage);
  free(operand_ops);
  free(facts);
  free(boxed);
  free(label);
  return e.uses_dense_slot;
}

static void declarations(FILE *out) {
  fputs(
      "declare void @llvm.memset.p0.i64(ptr nocapture writeonly, i8, i64, i1 immarg)\n"
      "declare double @llvm.trunc.f64(double)\n"
      "@zx_ir_context_size = external hidden constant i32\n"
      "declare hidden void @zx_ir_scalar_enter(ptr,ptr,ptr,ptr,ptr,ptr,i32)\n"
      "declare hidden void @zx_ir_scalar_leave(ptr,ptr)\n"
      "declare hidden i32 @zx_ir_scalar_target(ptr,i32)\n"
      "declare hidden i32 @zx_ir_scalar_leaf(ptr,i32)\n"
      "declare hidden void @zx_ir_field(ptr,ptr,i32)\n"
      "declare hidden void @zx_ir_rest_array(ptr,i32,i32)\n"
      "declare hidden ptr @zx_ir_byte_get(ptr,ptr)\n"
      "declare hidden i32 @zx_ir_truth(ptr, i32)\ndeclare hidden void "
      "@zx_ir_poll(ptr)\ndeclare hidden void @zx_ir_backedge(ptr,i32,i32)\ndeclare "
      "hidden void @zx_ir_missing_return()\n"
      "declare hidden void @zx_ir_direct_enter_id(ptr,ptr,i32,ptr,i32,ptr,ptr)\n"
      "declare hidden void @zx_ir_direct_enter_value(ptr,ptr,ptr,ptr,i32,i32,ptr,"
      "ptr)\n"
      "declare hidden void @zx_ir_direct_leave(ptr,ptr)\n"
      "declare hidden ptr @zx_ir_typed_depth(ptr)\n"
      "declare hidden i32 @zx_ir_typed_i32(ptr,i32)\n"
      "declare hidden i64 @zx_ir_typed_i64(ptr,i32)\n"
      "declare hidden void @zx_ir_typed_trap(ptr,i32,i32) noreturn\n"
      "declare hidden ptr @zx_ir_typed_memory(ptr)\n"
      "declare hidden ptr @zx_ir_typed_globals(ptr,i32)\n"
      "declare hidden i32 @zx_ir_memory(ptr,i32,i32,i32,i32)\n"
      "!0 = !{!\"zx linear memory\"}\n!1 = !{!\"zx memory base\", !0, i64 0}\n"
      "!2 = !{!1, !1, i64 0}\n!3 = !{!\"zx memory data\", !0, i64 0}\n"
      "!4 = !{!3, !3, i64 0}\n!5 = !{!\"zx module slot\", !0, i64 0}\n"
      "!6 = !{!5, !5, i64 0}\n",
      out);
#define ZX_COMPILED_OPS
#define ZX_INSTRUCTION(name, id, count, ...)                                           \
  fputs("declare hidden void @zx_op_" #name "(ptr,ptr,i32)\n", out);
#include "../zx/instructions.def"
#undef ZX_INSTRUCTION
#undef ZX_COMPILED_OPS
}

/* An in-process compiler needs one externally addressable entry, without
   the image, profile selection or application-wide dispatch table. */
void compiler_llvm_body(FILE *out, const ZxFunction *f, uint32_t id) {
  fputs("%Value = type {i32, double}\n", out);
  declarations(out);
  if (body(out, f, id, 1, 1, NULL)) {
    dense_slot(out);
  }
}

/* The owner supplies an immutable bounded group, with its root at ordinal zero.
 * No live program, heap, module slots or host pointers reach the worker. */
void compiler_llvm_guest(FILE *out, const ZxFunction *functions,
                         const uint32_t *runtime_ids, uint32_t count,
                         const CompilerNativeBinding *hints, uint32_t hint_count,
                         uint32_t context_size) {
  if (!count || !context_size) {
    zx_error("invalid guest native snapshot");
  }
  ZxProgram program = {.functions = (ZxFunction *)functions, .function_count = count};
  NativeCalls calls = {.program = &program,
                       .runtime_ids = runtime_ids,
                       .hints = hints,
                       .hint_count = hint_count};
  calls.scalar = calloc(count, 1);
  calls.number_result = calloc(count, 1);
  if (!calls.scalar || !calls.number_result) {
    zx_error("out of memory");
  }
  fputs("%Value = type {i32, double}\n", out);
  declarations(out);
  for (uint32_t i = 0; i < count; i++) {
    calls.scalar[i] = scalar_function(functions + i);
    calls.number_result[i] = calls.scalar[i] && number_result(functions + i);
    if (calls.scalar[i]) {
      scalar_entry(out, functions + i, i, runtime_ids[i], context_size,
                   calls.number_result[i]);
    }
  }
  int uses_dense_slot = 0;
  for (uint32_t i = 0; i < count; i++) {
    uses_dense_slot |= body(out, functions + i, i, 1, i == 0, &calls);
  }
  if (uses_dense_slot) {
    dense_slot(out);
  }
  free(calls.scalar);
  free(calls.number_result);
}

void compiler_llvm(FILE *out, const ZxProgram *p, CompilerImage image,
                   int functions_only, const char *app_root, const signed char *heat,
                   const char *profile) {
  char digest[65];
  zx_sha256_hex((const char *)image.data, image.length, digest);
  unsigned char *selected = profile ? NULL : compiler_native_selection(p, digest);
  fprintf(out,
          "source_filename = \"ZX-%s\"\n%%Value = type {i32, double}\n@zx_image_digest "
          "= hidden constant [65 x i8] c\"%s\\00\"\n@zx_body_count = hidden constant "
          "i32 %u\n",
          digest, digest, p->function_count);
  if (profile && heat) {
    fprintf(out, "@zx_aot_profile_sha256 = constant [65 x i8] c\"%s\\00\"\n", profile);
  }
  if (!functions_only) {
    bytes(out, "zx_image", image.data, image.length);
    fprintf(out, "@zx_image_size = hidden constant i64 %zu\n", image.length);
    if (app_root) {
      bytes(out, "zx_app_root", (const unsigned char *)app_root, strlen(app_root) + 1);
    }
  }
  if (compiler_ui_features(p) & COMPILER_UI_3D) {
    fputs("; ZIRAN_UI_3D\n", out);
  }
  int scalar = 0;
  for (uint32_t i = 0; i < p->function_count && !scalar; i++) {
    const ZxFunction *f = &p->functions[i];
    for (uint32_t j = 0; j < f->length; j++) {
      const ZxInstruction *op = f->code + j;
      if (op->op == ZX_OP_BUILTIN && (op->args[1] == 12 || op->args[1] == 13)) {
        scalar = 1;
        break;
      }
    }
  }
  if (scalar) {
    fputs("; ZIRAN_SCALAR_DATA\n", out);
  }
  declarations(out);
  unsigned char *typed = typed_functions(p, selected);
  NativeCalls calls = native_calls(p, selected, typed);
  for (uint32_t i = 0; i < p->function_count; i++) {
    if (typed[i]) {
      typed_body(out, p, p->functions + i, i);
    }
  }
  for (uint32_t i = 0; i < p->function_count; i++) {
    if (calls.scalar[i]) {
      scalar_entry(out, p->functions + i, i, i, 0, calls.number_result[i]);
    }
  }
  int uses_dense_slot = 0;
  for (int level = heat ? 1 : 0; level >= (heat ? -1 : 0); --level) {
    for (uint32_t i = 0; i < p->function_count; i++) {
      if (typed[i] && (!heat || heat[i] == level)) {
        typed_entry(out, p->functions + i, i);
      } else if ((!selected || selected[i]) && (!heat || heat[i] == level)) {
        uses_dense_slot |= body(out, p->functions + i, i, level, 0, &calls);
      }
    }
  }
  if (uses_dense_slot) {
    dense_slot(out);
  }
  fprintf(out, "@zx_bodies = hidden constant [%u x ptr] [", p->function_count);
  for (uint32_t i = 0; i < p->function_count; i++) {
    if (i) {
      fputc(',', out);
    }
    if (selected && !selected[i]) {
      fputs("ptr null", out);
    } else {
      fprintf(out, "ptr @fn_zx_%u", i);
    }
  }
  fputs("]\n", out);
  for (uint32_t i = 0; i < p->module_count; i++) {
    free(calls.bindings[i]);
  }
  free(calls.bindings);
  free(calls.scalar);
  free(calls.number_result);
  free(typed);
  free(selected);
}
