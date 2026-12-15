#ifndef ZIRAN_ZX_LOOPS_H
#define ZIRAN_ZX_LOOPS_H

#include "heap.h"
#include "lua_ops.h"
#include "lua_fast.h"
#include "trace_batch.h"
#include "opcodes.h"
#include <math.h>
#include <string.h>

/* Counted loops in Lua lower to ordinary branches and register operations.
 * At a back edge we can batch the middle iterations if the whole body has
 * known effects. Leave the final iteration to the interpreter so register
 * lifetimes, the exit test and source location remain exactly as compiled. */
typedef struct {
  uint32_t counter, top, step, limit, first_temp, end_temp;
  uint32_t first, stride, count;
  const ZxInstruction *body, *end;
} ZxLoop;

static int loop_integer(double x) {
  return x >= 0 && x <= INT32_MAX && x == (uint32_t)x && !signbit(x);
}

static int loop_shape(ZxLoop *loop, const ZxFrame *frame, const ZxInstruction *code,
                      uint32_t top, uint32_t tail) {
  if (tail <= top || tail - top < 12) {
    return 0;
  }
  const ZxInstruction *head = code + top, *end = code + tail;
  if (head[0].op != ZX_OP_BRANCH || head[1].op != ZX_OP_BINARY ||
      head[2].op != ZX_OP_MOVE || head[3].op != ZX_OP_JUMP ||
      head[3].args[0] != top + 6 || head[6].op != ZX_OP_BRANCH ||
      head[7].op != ZX_OP_MOVE || end[-3].op != ZX_OP_CLEAR ||
      end[-2].op != ZX_OP_BINARY || end[-1].op != ZX_OP_MOVE) {
    return 0;
  }
  const uint32_t *test = head[1].args, *inc = end[-2].args;
  uint32_t asc = head->args[0], counter = test[2], limit = test[3], step = inc[3];
  uint32_t first = end[-3].args[0], width = end[-3].args[1];
  if (first >= frame->nregisters || width > frame->nregisters - first || asc >= first ||
      counter >= first || limit >= first || step >= first || counter == limit ||
      counter == step || test[1] != 9 || inc[1] != 0 || inc[2] != counter ||
      end[-1].args[1] != inc[0] || end[-1].args[0] != counter ||
      head[2].args[1] != test[0] || head[6].args[0] != head[2].args[0] ||
      head[7].args[1] != counter || head[7].args[0] != first || !width ||
      test[0] >= first || head[2].args[0] >= first || inc[0] != first + width ||
      asc <= counter || test[0] <= counter || head[2].args[0] <= counter ||
      inc[0] >= frame->nregisters) {
    return 0;
  }
  uint32_t state[] = {asc, counter, limit, step};
  for (size_t i = 0; i < 4; i++) {
    if (state[i] == test[0] || state[i] == head[2].args[0]) {
      return 0;
    }
  }
  *loop = (ZxLoop){counter, top, step, limit,    first,  first + width,
                   0,       0,   0,    head + 8, end - 3};
  return 1;
}

static int loop_range(ZxLoop *loop, const ZxFrame *frame, uint32_t asc) {
  uint32_t counter = loop->counter, limit = loop->limit, step = loop->step;
  const ZxValue *v = frame->registers;
  if (v[asc].type != ZX_BOOLEAN || !v[asc].number || v[counter].type != ZX_NUMBER ||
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

/* Evaluate both arms of a conditional expression before reserving the table.
 * Only forward branches over constants and moves are allowed. Reads of the
 * counter or any unknown register keep the expression in the interpreter. */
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
    } else if (op->op == ZX_OP_STRING && a[1] < r->program.string_count) {
      *out = r->program.strings[a[1]];
    } else if (op->op == ZX_OP_NUMBER) {
      *out = zx_number_bits(a[1] | ((uint64_t)a[2] << 32));
    } else if (op->op == ZX_OP_BOOLEAN) {
      *out = zx_boolean(a[1]);
    } else if (op->op == ZX_OP_MOVE || op->op == ZX_OP_LUA_TEST ||
               (op->op == ZX_OP_UNARY && !a[1]) ||
               (op->op == ZX_OP_LUA_UNARY && a[1] == ZX_LUA_NOT)) {
      uint32_t source = a[op->op == ZX_OP_LUA_UNARY || op->op == ZX_OP_UNARY ? 2 : 1];
      if (source < first || source >= end || values[source - first].type == ZX_VOID) {
        return zx_void();
      }
      ZxValue v = values[source - first];
      if (op->op == ZX_OP_MOVE) {
        *out = v;
      } else if (op->op == ZX_OP_UNARY) {
        *out = zx_boolean(!zx_truth(v));
      } else {
        *out = zx_boolean(zx_lua_truth(v) ^ (op->op == ZX_OP_LUA_UNARY));
      }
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
  ZxProgression terms[MAX_TERMS] = {0};
  uint32_t first = loop->first_temp, end = loop->end_temp;
  terms[0] = (ZxProgression){loop->first,
                             loop->first + (loop->count - 1) * loop->stride, 0, 1};
  const ZxInstruction *op = loop->body;
  for (; op < loop->end; op++) {
    if (op->op == ZX_OP_LUA_DEBUG_SCOPE) {
      continue;
    }
    const uint32_t *a = op->args;
    if (a[0] < first || a[0] >= end) {
      break;
    }
    ZxProgression term;
    if (op->op == ZX_OP_NUMBER) {
      uint64_t bits = a[1] | (uint64_t)a[2] << 32;
      double value;
      memcpy(&value, &bits, sizeof value);
      term = (ZxProgression){value, value, 0, loop_integer(value)};
    } else if (op->op == ZX_OP_MOVE && a[1] >= first && a[1] < end) {
      term = terms[a[1] - first];
    } else if (op->op == ZX_OP_LUA_ARITH && a[2] >= first && a[2] < end &&
               a[3] >= first && a[3] < end) {
      term = progression(a[1], terms[a[2] - first], terms[a[3] - first]);
    } else {
      break;
    }
    if (!term.valid) {
      return 0;
    }
    terms[a[0] - first] = term;
  }
  if (op == loop->end) {
    return 0;
  }
  const uint32_t *a = op->args;
  int reduce = op->op == ZX_OP_LUA_ARITH && a[1] == ZX_LUA_ADD;
  uint32_t dest, source, compare = 0;
  ZxValue choices[2];
  int conditional = op->op == ZX_OP_LUA_COMPARE;
  if (reduce && loop->end - op == 2 && op[1].op == ZX_OP_MOVE &&
      op[1].args[1] == a[0] && a[0] >= first && a[0] < end) {
    dest = op[1].args[0];
    if (a[2] != dest && a[3] != dest) {
      return 0;
    }
    source = a[2] == dest ? a[3] : a[2];
  } else if (loop->end[-1].op == ZX_OP_LUA_SET_INDEX &&
             loop->end[-1].args[1] == first && loop->stride == 1 &&
             terms[0].first == loop->first && !terms[0].modulus &&
             terms[0].last == loop->first + loop->count - 1) {
    dest = loop->end[-1].args[0];
    source = loop->end[-1].args[2];
    if (conditional) {
      if (a[1] > ZX_LUA_NE || a[3] < first || a[3] >= end) {
        return 0;
      }
      ZxProgression right = terms[a[3] - first];
      if (!right.valid || right.modulus || right.first != right.last) {
        return 0;
      }
      compare = right.first;
      ZxChoice local = {
          op,        loop->end - 1, loop->top + 8 + (uint32_t)(op - loop->body),
          first + 1, end,           source};
      for (int equal = 0; equal < 2; equal++) {
        choices[equal] =
            loop_choice(r, choice ? choice : &local, equal ^ (a[1] == ZX_LUA_NE));
        if (choices[equal].type == ZX_VOID) {
          return 0;
        }
      }
      source = a[2];
    } else if (op != loop->end - 1) {
      return 0;
    }
  } else {
    return 0;
  }
  if (source < first || source >= end || !terms[source - first].valid ||
      dest >= loop->counter || dest >= loop->limit || dest >= loop->step) {
    return 0;
  }
  ZxProgression term = terms[source - first];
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

#include "series_loop.h"
#include "byte_loop.h"
#include "record_loop.h"
#include "row_loop.h"
#include "block_loop.h"

static int zx_loop_batch(ZxRuntime *r, ZxFrame *frame, const ZxInstruction *code,
                         uint32_t top, uint32_t tail) {
  ZxLoop loop;
  if (r->lua_debug_event) {
    return 0;
  }
  /* A while loop can start with the same scope marker as a generic for.
     Only the latter pulls a result pack from a Lua iterator. */
  if (code[top].op == ZX_OP_LUA_DEBUG_SCOPE && code[top + 1].op == ZX_OP_LUA_CALL) {
    return loop_iterator(r, frame, code, top, tail) ||
           block_iterator(r, frame, code, top, tail);
  }
  if (code[top].op == ZX_OP_LUA_DEBUG_SCOPE && code[top + 1].op == ZX_OP_MOVE &&
      block_iterator(r, frame, code, top, tail)) {
    return 1;
  }
  if (code[0].op == ZX_OP_LUA_DEBUG_INFO && block_loop(r, frame, code, top, tail)) {
    return 1;
  }
  int result = zx_trace_batch(r, frame, top, tail);
  if (result) {
    return result;
  }
  if (!loop_shape(&loop, frame, code, top, tail) ||
      !loop_range(&loop, frame, code[top].args[0]) ||
      (!loop_progression(r, frame, &loop, NULL) && !loop_series(r, frame, &loop) &&
       !loop_byte_fold(r, frame, &loop) && !loop_records(r, frame, code, &loop) &&
       !loop_rows(r, frame, code, &loop))) {
    return 0;
  }
  frame->registers[loop.counter].number += loop.count * loop.stride;
  return 1;
}
#endif
