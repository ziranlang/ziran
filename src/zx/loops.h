#ifndef ZIRAN_ZX_LOOPS_H
#define ZIRAN_ZX_LOOPS_H

#include "heap.h"
#include "lua_entries.h"
#include "lua_fast.h"
#include "lua_ops.h"
#include "opcodes.h"
#include "runtime.h"
#include "trace_batch.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Counted loops in Lua lower to ordinary branches and register operations.
 * At a back edge we can batch the middle iterations if the whole body has
 * known effects, or replace an affine progression with its closed form.
 * Leave the final iteration to the interpreter so register lifetimes, the
 * exit test and source location remain exactly as compiled. */
typedef struct {
  uint32_t counter, top, step, limit, first_temp, end_temp;
  uint32_t first, stride, count, item, asc;
  const ZxInstruction *body, *end;
} ZxLoop;

static int loop_integer(double x) {
  return x >= 0 && x <= INT32_MAX && x == (uint32_t)x && !signbit(x);
}

/* The counted head dispatches on its direction, tests the counter against
 * the limit with both comparisons, exits through the shared branch and
 * copies the counter into the loop variable. The backedge adds the step
 * through one cleared temporary and restores the counter. */
static int loop_shape(ZxLoop *loop, const ZxFrame *frame, const ZxInstruction *code,
                      uint32_t top, uint32_t tail) {
  if (tail <= top || tail - top < 12) {
    return 0;
  }
  const ZxInstruction *head = code + top, *end = code + tail;
  if (head[0].op != ZX_OP_BRANCH || head[1].op != ZX_OP_JUMP ||
      head[2].op != ZX_OP_JUMP || head[3].op != ZX_OP_BINARY ||
      head[4].op != ZX_OP_JUMP || head[5].op != ZX_OP_BINARY ||
      head[6].op != ZX_OP_BRANCH || head[7].op != ZX_OP_MOVE ||
      end[-3].op != ZX_OP_CLEAR || end[-2].op != ZX_OP_BINARY ||
      end[-1].op != ZX_OP_MOVE) {
    return 0;
  }
  const uint32_t *test = head[3].args, *twin = head[5].args, *inc = end[-2].args;
  uint32_t asc = head->args[0], counter = test[2], limit = test[3], step = inc[3];
  uint32_t first = end[-3].args[0], width = end[-3].args[1];
  uint32_t item = head[7].args[0];
  /* The span registers are scratch the head clears on every trip; the
     counter, limit, step, direction flag and loop variable live outside it
     and must survive the clear. */
  uint32_t inside = first + width;
  if (!width || test[1] != ZX_GUARD_LE || twin[1] != ZX_GUARD_GE ||
      twin[0] != test[0] || twin[2] != counter || twin[3] != limit ||
      head[1].args[0] != top + 3 || head[2].args[0] != top + 5 ||
      head[4].args[0] != top + 6 || head[0].args[1] != top + 2 ||
      head[6].args[0] != test[0] || head[6].args[1] != tail + 1 ||
      head[7].args[1] != counter || inc[1] != ZX_GUARD_ADD || inc[2] != counter ||
      end[-1].args[1] != inc[0] || end[-1].args[0] != counter ||
      asc >= frame->nregisters || counter >= frame->nregisters ||
      limit >= frame->nregisters || step >= frame->nregisters ||
      inc[0] >= frame->nregisters || item >= frame->nregisters ||
      counter == limit || counter == step || counter == asc || limit == step ||
      limit == asc || step == asc || item == counter || item == asc ||
      item == limit || item == step ||
      (counter >= first && counter < inside) || (limit >= first && limit < inside) ||
      (step >= first && step < inside) || (asc >= first && asc < inside) ||
      (item >= first && item < inside) || test[0] < first ||
      test[0] >= inside || inc[0] < first || inc[0] >= inside ||
      test[0] <= counter || item <= counter) {
    return 0;
  }
  *loop = (ZxLoop){counter, top,  step,    limit,   first,   first + width,
                   0,       0,    0,       item,    asc,     head + 8,
                   end - 3};
  return 1;
}

/* The head dispatches on a direction flag whose true side leads to the
   descending twin, so an ascending range carries a false flag. Descending
   ranges keep the interpreter. */
static int loop_range(ZxLoop *loop, const ZxFrame *frame, uint32_t asc) {
  uint32_t counter = loop->counter, limit = loop->limit, step = loop->step;
  const ZxValue *v = frame->registers;
  if (v[asc].type != ZX_BOOLEAN || v[asc].number || v[counter].type != ZX_NUMBER ||
      v[step].type != ZX_NUMBER || v[limit].type != ZX_NUMBER ||
      !loop_integer(v[counter].number) || !loop_integer(v[step].number) ||
      !loop_integer(v[limit].number) || !v[step].number ||
      v[limit].number <= v[counter].number) {
    return 0;
  }
  uint32_t start = v[counter].number, stride = v[step].number;
  uint32_t count = ((uint32_t)v[limit].number - start) / stride;
  if (count < 16) {
    return 0;
  }
  loop->first = start;
  loop->stride = stride;
  loop->count = count;
  return 1;
}

/* A progression stores the first and last value of an affine expression.
 * Check both endpoints at every operation. With one constant factor in each
 * product, every intermediate value then fits exactly in a Lua number. */
typedef struct {
  double first, last;
  uint32_t modulus;
  int valid;
} ZxProgression;

static ZxProgression progression(unsigned op, ZxProgression x, ZxProgression y) {
  ZxProgression z = {0};
  if (!x.valid || !y.valid || x.modulus || y.modulus) {
    return z;
  }
  switch (op) {
  case ZX_LUA_ADD:
    z.first = x.first + y.first;
    z.last = x.last + y.last;
    break;
  case ZX_LUA_SUB:
    z.first = x.first - y.first;
    z.last = x.last - y.last;
    break;
  case ZX_LUA_MUL:
    if (x.first != x.last && y.first != y.last) {
      return z;
    }
    z.first = x.first * y.first;
    z.last = x.last * y.last;
    break;
  case ZX_LUA_MOD:
    if (y.first != y.last || !y.first) {
      return z;
    }
    z = x;
    z.modulus = y.first;
    break;
  default:
    return z;
  }
  z.valid = loop_integer(z.first) && loop_integer(z.last) && z.last >= z.first;
  return z;
}

/* Incrementing a residue requires at most one subtraction. The modulus and
 * the increment both fit in 31 bits, so their sum cannot wrap. */
static inline uint32_t loop_advance(uint32_t value, uint32_t delta, uint32_t modulus) {
  value += delta;
  return value >= modulus ? value - modulus : value;
}

/* Sum the residues of an increasing affine sequence. The progression proof
 * bounds its unreduced last term and the count by INT32_MAX, so even twice
 * the entire unreduced sum fits in uint64_t. The caller separately checks
 * that every prefix of the reduced sum is exact in a Lua number. */
static uint64_t loop_sum(uint64_t first, uint64_t delta, uint64_t modulus,
                         uint64_t count) {
  uint64_t total = count * (2 * first + (count - 1) * delta) / 2;
  uint64_t divisor = modulus, wraps = 0;
  /* Count pairs (i, j) with 0 <= i < count and 0 < j * modulus <=
     first + i * delta. Remove whole multiples, then count by columns
     instead of rows. Each transpose is a Euclidean algorithm step. */
  for (;;) {
    if (delta >= modulus) {
      wraps += count * (count - 1) / 2 * (delta / modulus);
      delta %= modulus;
    }
    if (first >= modulus) {
      wraps += count * (first / modulus);
      first %= modulus;
    }
    uint64_t end = count * delta + first;
    if (end < modulus) {
      return total - divisor * wraps;
    }
    count = end / modulus;
    first = end % modulus;
    uint64_t step = delta;
    delta = modulus;
    modulus = step;
  }
}

/* A fresh dense table can accept a complete consecutive span in one growth. */
ZxValue *zx_table_append_span(ZxRuntime *, ZxValue, size_t first, size_t count);

/* The operator of an entry call is a constant number the body defined. */
static const ZxInstruction *loop_number(const ZxInstruction *body,
                                        const ZxInstruction *op, uint32_t reg) {
  const ZxInstruction *found = NULL;
  for (const ZxInstruction *p = body; p < op; p++) {
    if (p->op == ZX_OP_NUMBER && p->count >= 3 && p->args[0] == reg) {
      found = p;
    }
  }
  return found;
}

/* The module entry a call loads into its callee register. */
static const ZxInstruction *loop_load(const ZxInstruction *body,
                                      const ZxInstruction *op, uint32_t reg) {
  const ZxInstruction *found = NULL;
  for (const ZxInstruction *p = body; p < op; p++) {
    if (p->op == ZX_OP_GLOBAL_GET && p->count >= 3 && p->args[0] == reg) {
      found = p;
    }
  }
  return found;
}

static double loop_constant(const ZxInstruction *number) {
  uint64_t bits = number->args[1] | (uint64_t)number->args[2] << 32;
  double value;
  memcpy(&value, &bits, sizeof value);
  return value;
}

/* Evaluate both arms of a conditional expression before reserving the table.
 * Only forward branches over constants, moves and entry calls are allowed.
 * Reads of the counter or any unknown register keep the expression in the
 * interpreter. */
typedef struct {
  const ZxInstruction *test, *stop;
  uint32_t pc, first, end, result;
} ZxChoice;

static ZxValue loop_choice(ZxRuntime *r, const ZxChoice *choice, int truth) {
  ZxValue values[32] = {0};
  const ZxInstruction *test = choice->test, *stop = choice->stop;
  uint32_t first = choice->first, end = choice->end, result = choice->result;
  if (end - first > 32 || test->args[0] < first || test->args[0] >= end ||
      result < first || result >= end) {
    return zx_void();
  }
  values[test->args[0] - first] = zx_boolean(truth);
  for (const ZxInstruction *op = test + 1; op < stop; op++) {
    const uint32_t *a = op->args;
    uint32_t pc = choice->pc + (uint32_t)(op - test);
    if (op->op == ZX_OP_JUMP) {
      if (a[0] <= pc || a[0] - pc > (size_t)(stop - op)) {
        return zx_void();
      }
      op += a[0] - pc - 1;
      continue;
    }
    if (!op->count || a[0] < first || a[0] >= end) {
      return zx_void();
    }
    ZxValue *out = &values[a[0] - first];
    if (op->op == ZX_OP_BRANCH) {
      if (out->type != ZX_BOOLEAN || a[1] <= pc || a[1] - pc > (size_t)(stop - op)) {
        return zx_void();
      }
      if (!out->number) {
        op += a[1] - pc - 1;
      }
    } else if (op->op == ZX_OP_GLOBAL_GET || op->op == ZX_OP_LINE) {
      /* Entry and name loads carry no conditional value. */
      continue;
    } else if (op->op == ZX_OP_STRING && a[1] < r->program.string_count) {
      *out = r->program.strings[a[1]];
    } else if (op->op == ZX_OP_NUMBER) {
      *out = zx_number_bits(a[1] | ((uint64_t)a[2] << 32));
    } else if (op->op == ZX_OP_BOOLEAN) {
      *out = zx_boolean(a[1]);
    } else if (op->op == ZX_OP_MOVE || op->op == ZX_OP_UNARY) {
      uint32_t source = a[op->op == ZX_OP_UNARY ? 2 : 1];
      if (source < first || source >= end || values[source - first].type == ZX_VOID) {
        return zx_void();
      }
      ZxValue v = values[source - first];
      if (op->op == ZX_OP_MOVE) {
        *out = v;
      } else if (!a[1]) {
        *out = zx_boolean(!zx_truth(v));
      } else {
        return zx_void();
      }
    } else if (op->op == ZX_OP_CALL && op->count == 3) {
      /* The test entry passes a proven boolean through unchanged. */
      if (a[2] < first || a[2] >= end || values[a[2] - first].type == ZX_VOID) {
        return zx_void();
      }
      *out = values[a[2] - first];
    } else if (op->op == ZX_OP_CALL && op->count == 4) {
      const ZxInstruction *load = NULL, *number = NULL;
      for (const ZxInstruction *p = test + 1; p < op; p++) {
        if (p->op == ZX_OP_GLOBAL_GET && p->count >= 3 && p->args[0] == op->args[1]) {
          load = p;
        }
        if (p->op == ZX_OP_NUMBER && p->args[0] == op->args[2]) {
          number = p;
        }
      }
      if (!load || !number ||
          zx_lua_entry_at(&r->program, load->args[1], load->args[2]) !=
              ZX_LUA_ENTRY_UNARY) {
        return zx_void();
      }
      uint64_t bits = number->args[1] | (uint64_t)number->args[2] << 32;
      double value;
      memcpy(&value, &bits, sizeof value);
      if (value != 1 || a[3] < first || a[3] >= end ||
          values[a[3] - first].type == ZX_VOID) {
        return zx_void();
      }
      *out = zx_boolean(!zx_lua_truth(values[a[3] - first]));
    } else {
      return zx_void();
    }
  }
  return values[result - first];
}

static int loop_progression(ZxRuntime *r, ZxFrame *frame, const ZxLoop *loop,
                            const ZxChoice *choice) {
  enum { MAX_TERMS = 32 };

  if (loop->end_temp - loop->first_temp > MAX_TERMS || loop->end <= loop->body) {
    return 0;
  }
  /* Scope-exit moves nil the loop variables after the last real effect. */
  const ZxInstruction *cut = loop->end;
  while (cut > loop->body && cut[-1].op == ZX_OP_MOVE && cut[-1].count == 2 &&
         !cut[-1].args[1]) {
    cut--;
  }
  if (cut < loop->body + 3) {
    return 0;
  }
  ZxProgression terms[MAX_TERMS] = {0};
  uint32_t first = loop->first_temp, end = loop->end_temp;
  terms[0] = (ZxProgression){loop->first,
                             loop->first + (loop->count - 1) * loop->stride, 0, 1};
  const ZxInstruction *op = loop->body;
  for (; op < cut; op++) {
    const uint32_t *a = op->args;
    if (op->op == ZX_OP_LINE || op->op == ZX_OP_GLOBAL_GET ||
        (op->op == ZX_OP_STRING && op->count == 2 && a[1] < r->program.string_count)) {
      continue;
    }
    if (!op->count) {
      break;
    }
    ZxProgression term;
    if (op->op == ZX_OP_NUMBER && a[0] >= first && a[0] < end) {
      double value = loop_constant(op);
      term = (ZxProgression){value, value, 0, loop_integer(value)};
    } else if (op->op == ZX_OP_MOVE && op->count == 2 && a[0] >= first &&
               a[0] < end) {
      /* The loop variable copy reads the counter's progression; any other
         out-of-span source stays unknown to the walk. */
      if (a[1] >= first && a[1] < end) {
        term = terms[a[1] - first];
      } else if (a[1] == loop->item) {
        term = terms[0];
      } else {
        break;
      }
    } else if (op->op == ZX_OP_CALL && op->count == 7 && a[0] >= first &&
               a[0] < end && a[2] >= first && a[2] < end && a[3] >= first &&
               a[3] < end && a[4] >= first && a[4] < end) {
      /* An arith entry call with a constant operator joins the walk. */
      const ZxInstruction *number = loop_number(loop->body, op, a[2]);
      const ZxInstruction *load = loop_load(loop->body, op, a[1]);
      if (!number || !load ||
          zx_lua_entry_at(&r->program, load->args[1], load->args[2]) !=
              ZX_LUA_ENTRY_ARITH ||
          loop_constant(number) != (double)(unsigned)loop_constant(number) ||
          (unsigned)loop_constant(number) > ZX_LUA_MOD) {
        break;
      }
      term = progression((unsigned)loop_constant(number), terms[a[3] - first],
                         terms[a[4] - first]);
    } else {
      break;
    }
    if (!term.valid) {
      break;
    }
    terms[a[0] - first] = term;
  }
  if (op >= cut || !op->count) {
    return 0;
  }
  uint32_t dest, source, compare = 0;
  ZxValue choices[2];
  int conditional = 0;
  int reduce = 0;
  /* The reduction reads the accumulator through a scratch copy, adds one
     proven term, and stores the result back: copy <- sum, arith call,
     sum <- result. The accumulator lives outside the temp span. */
  if (op->op == ZX_OP_MOVE && op->count == 2 && cut - op == 3 &&
      (op->args[1] < first || op->args[1] >= end) &&
      op[1].op == ZX_OP_CALL && op[1].count == 7 && op[2].op == ZX_OP_MOVE &&
      op[2].count == 2 && op[2].args[1] == op[1].args[0] &&
      op[2].args[0] == op->args[1]) {
    const uint32_t *c = op[1].args;
    const ZxInstruction *load = loop_load(loop->body, op + 1, c[1]);
    const ZxInstruction *number = loop_number(loop->body, op + 1, c[2]);
    /* Term and copy may appear in either operand order. */
    uint32_t copy_side = c[3] == op->args[0] ? 4 : c[4] == op->args[0] ? 3 : 0;
    if (load && number && copy_side && c[copy_side] >= first && c[copy_side] < end &&
        zx_lua_entry_at(&r->program, load->args[1], load->args[2]) ==
            ZX_LUA_ENTRY_ARITH &&
        loop_constant(number) == ZX_LUA_ADD) {
      reduce = 1;
      dest = op->args[1];
      source = c[copy_side];
      if (dest == loop->counter || dest == loop->limit || dest == loop->step ||
          dest == loop->asc || dest == loop->item ||
          (dest >= first && dest < end)) {
        return 0;
      }
    }
  }
  if (!reduce) {
    /* A span store writes one proven progression of the key. */
    const ZxInstruction *set = cut - 1;
    if (set->op != ZX_OP_CALL || set->count != 6) {
      return 0;
    }
    const ZxInstruction *set_load = loop_load(loop->body, set, set->args[1]);
    if (!set_load || loop->stride != 1 ||
        zx_lua_entry_at(&r->program, set_load->args[1], set_load->args[2]) !=
            ZX_LUA_ENTRY_SET_INDEX ||
        !terms[0].valid || terms[0].modulus || terms[0].first != loop->first ||
        terms[0].last != loop->first + loop->count - 1) {
      return 0;
    }
    dest = set->args[2];
    source = set->args[3];
    conditional = op->op == ZX_OP_CALL && op->count == 5;
    if (conditional) {
      const ZxInstruction *compare_load = loop_load(loop->body, op, op->args[1]);
      const ZxInstruction *compare_number = loop_number(loop->body, op, op->args[2]);
      if (!compare_load || !compare_number ||
          zx_lua_entry_at(&r->program, compare_load->args[1],
                          compare_load->args[2]) != ZX_LUA_ENTRY_COMPARE) {
        return 0;
      }
      double value = loop_constant(compare_number);
      if (value > ZX_LUA_NE || value != (unsigned)value || op->args[4] < first ||
          op->args[4] >= end) {
        return 0;
      }
      ZxProgression right = terms[op->args[4] - first];
      if (!right.valid || right.modulus || right.first != right.last) {
        return 0;
      }
      compare = right.first;
      ZxChoice local = {
          op,        cut - 1,     loop->top + 8 + (uint32_t)(op - loop->body),
          first + 1, end,         source};
      for (int equal = 0; equal < 2; equal++) {
        choices[equal] =
            loop_choice(r, choice ? choice : &local, equal ^ (value == ZX_LUA_NE));
        if (choices[equal].type == ZX_VOID) {
          return 0;
        }
      }
      source = op->args[3];
    } else if (op != set) {
      return 0;
    }
  }
  /* The store key may be the loop variable itself, held outside the span. */
  if (source != loop->item &&
      (source < first || source >= end || !terms[source - first].valid)) {
    return 0;
  }
  ZxProgression term = source == loop->item ? terms[0] : terms[source - first];
  uint32_t modulus = term.modulus ? term.modulus : UINT32_C(2147483648);
  uint32_t value = (uint32_t)term.first % modulus;
  uint32_t delta = ((uint32_t)(term.last - term.first) / (loop->count - 1)) % modulus;
  ZxValue *target = &frame->registers[dest];
  if (reduce) {
    double initial = target->number;
    if (target->type != ZX_NUMBER || !loop_integer(initial) ||
        (uint64_t)(modulus - 1) * loop->count + (uint64_t)initial >
            9007199254740991ull) {
      return 0;
    }
    target->number += (double)loop_sum(value, delta, modulus, loop->count);
    return 1;
  }
  ZxValue *out = zx_table_append_span(r, *target, loop->first, loop->count);
  if (!out) {
    return 0;
  }
  /* After one modulus the progression is back at its first residue.
     Repeat the proven values, including a possibly incomplete last cycle. */
  uint32_t period = delta ? modulus : 1;
  uint32_t prefix = period < loop->count ? period : loop->count;
  for (uint32_t i = 0; i < prefix; i++) {
    out[i] =
        conditional ? choices[value == compare] : (ZxValue){ZX_NUMBER, .number = value};
    value = loop_advance(value, delta, modulus);
  }
  zx_lua_repeat_prefix(out, (size_t)prefix * sizeof *out,
                       (size_t)loop->count * sizeof *out);
  return 1;
}

static int zx_loop_batch(ZxRuntime *r, ZxFrame *frame, uint32_t top, uint32_t tail) {
  if (r->lua_debug_event) {
    return 0;
  }
  const ZxInstruction *code =
      r->program.functions[frame->closure.heap->function].code;
  /* A proven affine body closes in constant time; anything else batches. */
  ZxLoop loop;
  if (loop_shape(&loop, frame, code, top, tail) &&
      loop_range(&loop, frame, code[top].args[0]) &&
      loop_progression(r, frame, &loop, NULL)) {
    frame->registers[loop.counter].number += loop.count * loop.stride;
    return 1;
  }
  int batched = zx_trace_batch(r, frame, top, tail);
  return batched;
}
#endif
