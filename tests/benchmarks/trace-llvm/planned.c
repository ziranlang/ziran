/* Invoke generated loop entries directly. No timing and no source-pattern oracle.
   Compile after the parent installs trace_llvm.h and trace_compiler.h together:
   cc -std=gnu11 -O2 -D_GNU_SOURCE -DZIRAN_POSIX_RUNNER -DZIRAN_GUEST_LLVM \
      -ffunction-sections -fdata-sections -Isrc/zx planned.c \
      -Wl,--gc-sections -pthread -ldl -lm -o planned
   Run with ZIRAN_ZX01_LLVM=/absolute/path/libzxguest.so.
*/
#include "scalar_trace.h"
#include "trace_llvm.h"
#include <dlfcn.h>
#include <float.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

#ifndef ZX_TRACE_LLVM
#error "This test requires the LLVM loop implementation"
#endif

_Thread_local ZxLoopCompiler *zx_loop_compiler;
static unsigned assertions, native_entries, compiled;
static unsigned async_checks;

_Noreturn void zx_error(const char *format, ...) {
  va_list args;
  va_start(args, format);
  vfprintf(stderr, format, args);
  va_end(args);
  fputc('\n', stderr);
  exit(2);
}

#define CHECK(test)                                                                    \
  do {                                                                                 \
    ++assertions;                                                                      \
    if (!(test)) {                                                                     \
      fprintf(stderr, "planned.c:%d: %s\n", __LINE__, #test);                          \
      exit(1);                                                                         \
    }                                                                                  \
  } while (0)

static uint64_t bits(double value) {
  uint64_t result;
  memcpy(&result, &value, sizeof result);
  return result;
}

static int same(double left, double right) {
  /* NaN payloads are not observable; signed zeros and all finite bits are. */
  return bits(left) == bits(right) || (isnan(left) && isnan(right));
}

static void init(ZxScalarTrace *t) {
  memset(t, 0, sizeof *t);
  for (unsigned i = 0; i < ZX_TRACE_REGS; ++i) {
    t->alias[i] = i;
  }
  t->slots = 8;
  t->carried = 2;
  t->carry[0] = 0;
  t->carry[1] = 1;
  t->type[0] = t->type[1] = ZX_NUMBER;
}

/* Deadlines only bound failed synchronization; they measure no performance. */
static void pause_until(uint64_t deadline) {
  if (zx_loop_ticks() >= deadline) {
    zx_error("async test synchronization timed out");
  }
  struct timespec interval = {.tv_nsec = 1000000};
  nanosleep(&interval, NULL);
}

static void idle(ZxLoopCompiler *compiler) {
  uint64_t deadline = zx_loop_ticks() + UINT64_C(10000000000);
  while (__atomic_load_n(&compiler->worker->busy, __ATOMIC_ACQUIRE)) {
    pause_until(deadline);
  }
}

static void ready(ZxLoopCompiler *compiler, ZxLoopCode *code) {
  uint64_t deadline = zx_loop_ticks() + UINT64_C(10000000000);
  while (code->pending) {
    zx_loop_poll(compiler, code);
    if (code->pending) {
      pause_until(deadline);
    }
  }
  idle(compiler);
}

static ZxLoopCode *generate(ZxLoopCompiler *compiler, const ZxScalarTrace *t,
                            const ZxScalarTrace *other, unsigned fork) {
  zx_jit_retire(compiler->runtime, 0);
  CHECK(!compiler->slots[0].native.entry && !compiler->slots[0].wide.entry);
  unsigned before = compiler->compiled;
  zx_jit_compile(compiler, compiler->slots, t, other, fork);
  CHECK(compiler->slots[0].pending);
  CHECK(!compiler->slots[0].native.entry);
  ready(compiler, compiler->slots);
  CHECK(compiler->compiled == before + 1);
  CHECK(compiler->slots[0].native.entry);
  CHECK(compiler->slots[0].native.text + compiler->slots[0].wide.text <= ZX_JIT_BYTES);
  ++compiled;
  return compiler->slots;
}

static unsigned enter(ZxLoopCode *code, double *values, double *previous,
                      ZxLoopOutput *output) {
  ++native_entries;
  return loop_entry(code, 0)(values, previous, output);
}

static int reference(unsigned op, double x, double y, double *result) {
  if (op == ZX_TRACE_NOT) {
    *result = x == 0;
    return 1;
  }
  if (op == ZX_TRACE_REMAINDER &&
      (!isfinite(x) || !isfinite(y) || x < INT32_MIN || x > INT32_MAX ||
       y < INT32_MIN || y > INT32_MAX || trunc(x) != x || trunc(y) != y || y == 0)) {
    return 0;
  }
  return zx_guard_number(op, x, y, result);
}

static void numbers(ZxLoopCompiler *compiler) {
  const unsigned ops[] = {
      ZX_GUARD_ADD,         ZX_GUARD_SUB,       ZX_GUARD_MUL,       ZX_GUARD_DIV,
      ZX_GUARD_FLOOR_DIV,   ZX_GUARD_FLOOR_MOD, ZX_GUARD_EQ,        ZX_GUARD_NE,
      ZX_GUARD_LT,          ZX_GUARD_LE,        ZX_GUARD_GT,        ZX_GUARD_GE,
      ZX_GUARD_BIT_AND,     ZX_GUARD_BIT_OR,    ZX_GUARD_BIT_XOR,   ZX_GUARD_LEFT_SHIFT,
      ZX_GUARD_RIGHT_SHIFT, ZX_TRACE_PLAIN,     ZX_TRACE_PLAIN + 1, ZX_TRACE_PLAIN + 2,
      ZX_TRACE_PLAIN + 3,   ZX_TRACE_NOT,       ZX_TRACE_REMAINDER};
  const double values[] = {-INFINITY,
                           -9007199254740991.,
                           -4294967295.,
                           -2147483648.,
                           -2147483647.,
                           -53.,
                           -1.5,
                           -1.,
                           -0.5,
                           -0.,
                           0.,
                           0.5,
                           1.,
                           1.5,
                           31.,
                           52.,
                           53.,
                           2147483647.,
                           2147483648.,
                           4294967295.,
                           9007199254740991.,
                           -9007199254740992.,
                           9007199254740992.,
                           -9007199254740994.,
                           9007199254740994.,
                           -1e308,
                           1e308,
                           -DBL_MAX,
                           DBL_MAX,
                           -DBL_MIN,
                           DBL_MIN,
                           -0x1p-1074,
                           0x1p-1074,
                           INFINITY,
                           NAN};
  for (unsigned op = 0; op < sizeof ops / sizeof *ops; ++op) {
    ZxScalarTrace t;
    init(&t);
    t.count = 4;
    t.steps[0] = (ZxTraceStep){ZX_GUARD_LT, 0, 4, 0};
    t.steps[1] = (ZxTraceStep){ZX_TRACE_TRUE, ZX_TRACE_REGS, 0, 0};
    t.steps[2] = (ZxTraceStep){ops[op], 2, 3, 0};
    t.steps[3] = (ZxTraceStep){ZX_GUARD_ADD, 0, 5, 0};
    t.alias[0] = ZX_TRACE_REGS + 3;
    t.alias[1] = ZX_TRACE_REGS + 2;
    ZxLoopCode *code = generate(compiler, &t, NULL, ZX_TRACE_STEPS);
    for (unsigned x = 0; x < sizeof values / sizeof *values; ++x) {
      for (unsigned y = 0; y < sizeof values / sizeof *values; ++y) {
        double v[ZX_TRACE_FIRST_LIST] = {0}, previous[6] = {-101, -103};
        v[1] = -107;
        v[2] = values[x];
        v[3] = values[y];
        v[4] = 3;
        v[5] = 1;
        double expected = 0;
        int accepts = reference(ops[op], v[2], v[3], &expected);
        ZxLoopOutput output = {0};
        unsigned completed = enter(code, v, previous, &output);
        if (completed != (accepts ? 3u : 0u)) {
          fprintf(stderr, "op=%u x=%a y=%a accepted=%d completed=%u\n", ops[op],
                  values[x], values[y], accepts, completed);
          CHECK(0);
        }
        if (accepts) {
          CHECK(v[0] == 3 && previous[0] == 2);
          CHECK(same(v[1], expected) && same(previous[1], expected));
        } else {
          CHECK(v[0] == 0 && v[1] == -107);
          CHECK(previous[0] == -101 && previous[1] == -103);
        }
      }
    }
  }
}

/* Simultaneous carried assignments cannot observe each other's new values. */
static void swap(ZxLoopCompiler *compiler) {
  ZxScalarTrace t;
  init(&t);
  t.carried = 3;
  t.carry[2] = 2;
  t.count = 3;
  t.steps[0] = (ZxTraceStep){ZX_GUARD_LT, 0, 4, 0};
  t.steps[1] = (ZxTraceStep){ZX_TRACE_TRUE, ZX_TRACE_REGS, 0, 0};
  t.steps[2] = (ZxTraceStep){ZX_GUARD_ADD, 0, 5, 0};
  t.alias[0] = ZX_TRACE_REGS + 2;
  t.alias[1] = 2;
  t.alias[2] = 1;
  ZxLoopCode *code = generate(compiler, &t, NULL, ZX_TRACE_STEPS);
  double v[ZX_TRACE_FIRST_LIST] = {0, -0., 17, 0, 3, 1}, previous[6] = {0};
  ZxLoopOutput output = {0};
  CHECK(enter(code, v, previous, &output) == 3);
  CHECK(v[0] == 3 && v[1] == 17 && same(v[2], -0.));
  CHECK(previous[0] == 2 && same(previous[1], -0.) && previous[2] == 17);
}

/* All slots deliberately alias: every iteration must reload the last write.
   Restore just the final write and replay it, matching trace_batch.h. */
static void alias_slots(ZxLoopCompiler *compiler) {
  ZxScalarTrace t;
  init(&t);
  t.carried = 0;
  t.iterator = 1;
  t.store = 1;
  t.type[0] = ZX_TRACE_INDEXABLE;
  t.key = ZX_TRACE_REGS;
  t.element = ZX_TRACE_REGS + 2;
  t.count = 3;
  t.steps[0] = (ZxTraceStep){ZX_TRACE_KEY_NEXT, 0, 0, 0};
  t.steps[1] = (ZxTraceStep){ZX_GUARD_MAP_GET, 0, ZX_TRACE_REGS, 0};
  t.steps[2] = (ZxTraceStep){ZX_GUARD_ADD, ZX_TRACE_REGS + 1, 1, 0};
  ZxLoopCode *code = generate(compiler, &t, NULL, ZX_TRACE_STEPS);
  ZxValue cell = {ZX_NUMBER, .number = 7};
  ZxValue *slots[257];
  for (unsigned i = 0; i < 257; ++i) {
    slots[i] = &cell;
  }
  double v[ZX_TRACE_FIRST_LIST] = {0, 1}, previous[6] = {0};
  ZxLoopOutput output = {.slots = slots, .capacity = 257};
  unsigned completed = enter(code, v, previous, &output);
  CHECK(completed == 257 && cell.number == 264 && output.overwritten == 263);
  slots[completed - 1]->number = output.overwritten;
  CHECK(cell.number == 263);
  cell.number += 1; /* normal interpreter replay of the last completed iteration */
  CHECK(cell.number == 264);
  cell.number = 9007199254740990.;
  output.capacity = 257;
  completed = enter(code, v, previous, &output);
  CHECK(completed == 1 && cell.number == 9007199254740991.);
  CHECK(output.overwritten == 9007199254740990.);
  cell.number = output.overwritten;
  CHECK(cell.number + 1 == 9007199254740991.);
}

static void append(ZxLoopCompiler *compiler) {
  ZxScalarTrace t;
  init(&t);
  t.carried = 1;
  t.iterator = 1;
  t.append = 2;
  t.element = ZX_TRACE_REGS + 1;
  t.count = 3;
  t.steps[0] = (ZxTraceStep){ZX_TRACE_NEXT, 0, 0, 0};
  t.steps[1] = (ZxTraceStep){ZX_GUARD_MUL, ZX_TRACE_REGS, 2, 0};
  t.steps[2] = (ZxTraceStep){ZX_GUARD_ADD, 0, 3, 0};
  t.alias[0] = ZX_TRACE_REGS + 2;
  ZxLoopCode *code = generate(compiler, &t, NULL, ZX_TRACE_STEPS);
  ZxValue source[] = {{ZX_NUMBER, .number = 1.},
                      {ZX_NUMBER, .number = 3},
                      {ZX_NUMBER, .number = 7},
                      {ZX_NUMBER, .number = INFINITY}};
  double items[8] = {0}, v[ZX_TRACE_FIRST_LIST] = {0, 0, 2, 1}, previous[6] = {0};
  ZxLoopOutput output = {
      .items = items, .capacity = 8, .input = source, .end = source + 4};
  unsigned completed = enter(code, v, previous, &output);
  if (completed != 3) {
    fprintf(stderr, "append completed=%u count=%u previous=%u items=%a %a %a\n",
            completed, output.count, output.previous, items[0], items[1], items[2]);
  }
  CHECK(completed == 3);
  CHECK(v[0] == 3 && previous[0] == 2);
  CHECK(output.count == 3 && output.previous == 2);
  CHECK(items[0] == 2 && items[1] == 6 && items[2] == 14);
  CHECK(output.input == source); /* caller cursor remains private until replay */
  unsigned length = output.previous;
  items[length++] = source[2].number * 2;
  CHECK(length == 3 && items[2] == 14);
  /* Exhaustion and zero-work exits keep outputs exact. */
  memset(v, 0, sizeof v);
  v[2] = 2;
  v[3] = 1;
  output =
      (ZxLoopOutput){.items = items, .capacity = 1, .input = source, .end = source + 4};
  CHECK(enter(code, v, previous, &output) == 1);
  CHECK(output.count == 1 && output.previous == 0 && items[0] == 2);
  /* Signed-zero multiplication defers to replay; the cursor stays put. */
  source[0] = (ZxValue){ZX_NUMBER, .number = -0.};
  memset(v, 0, sizeof v);
  v[2] = 2;
  v[3] = 1;
  output =
      (ZxLoopOutput){.items = items, .capacity = 8, .input = source, .end = source + 4};
  CHECK(enter(code, v, previous, &output) == 0);
  CHECK(output.count == 0 && output.previous == 0);
  source[0].type = ZX_VOID;
  output =
      (ZxLoopOutput){.items = items, .capacity = 8, .input = source, .end = source + 4};
  CHECK(enter(code, v, previous, &output) == 0);
  CHECK(output.count == 0 && output.previous == 0);
}

/* A fork shares one iterator pull. Filtered arms still advance previous. */
static void filtered(ZxLoopCompiler *compiler) {
  ZxScalarTrace t, other;
  init(&t);
  t.carried = 1;
  t.iterator = 1;
  t.append = 2;
  t.count = 4;
  t.element = ZX_TRACE_REGS;
  t.steps[0] = (ZxTraceStep){ZX_TRACE_NEXT, 0, 0, 0};
  t.steps[1] = (ZxTraceStep){ZX_GUARD_GT, ZX_TRACE_REGS, 2, 0};
  t.steps[2] = (ZxTraceStep){ZX_TRACE_TRUE, ZX_TRACE_REGS + 1, 0, 0};
  t.steps[3] = (ZxTraceStep){ZX_GUARD_ADD, 0, 3, 0};
  t.alias[0] = ZX_TRACE_REGS + 3;
  other = t;
  other.element = 255;
  other.steps[2].op = ZX_TRACE_FALSE;
  ZxLoopCode *code = generate(compiler, &t, &other, 2);
  ZxValue source[] = {{ZX_NUMBER, .number = 2},
                      {ZX_NUMBER, .number = -3},
                      {ZX_NUMBER, .number = 4},
                      {ZX_NUMBER, .number = -5}};
  double v[ZX_TRACE_FIRST_LIST] = {0, 0, 0, 1}, previous[6] = {0};
  double items[8] = {0};
  ZxLoopOutput output = {
      .items = items, .capacity = 8, .input = source, .end = source + 4};
  CHECK(enter(code, v, previous, &output) == 4);
  CHECK(v[0] == 4 && previous[0] == 3);
  CHECK(output.count == 2 && output.previous == 2);
  CHECK(items[0] == 2 && items[1] == 4);
  /* Zero work when the first numeric pull is rejected. */
  source[0].type = ZX_VOID;
  v[0] = 0;
  output =
      (ZxLoopOutput){.items = items, .capacity = 8, .input = source, .end = source + 4};
  CHECK(enter(code, v, previous, &output) == 0 && output.count == 0);
  source[0].type = ZX_NUMBER;
  /* A filtered-only batch appends nothing but completes every iteration. */
  for (unsigned i = 0; i < 4; ++i) {
    source[i].number = -1;
  }
  v[0] = 0;
  output =
      (ZxLoopOutput){.items = items, .capacity = 8, .input = source, .end = source + 4};
  CHECK(enter(code, v, previous, &output) == 4);
  CHECK(output.count == 0 && output.previous == 0 && v[0] == 4);
}

/* Native wide code keeps the carried sum at zero, records the signed last
   term, and updates both limbs with carry/borrow before interpreter replay. */
static void wide(ZxLoopCompiler *compiler) {
  ZxScalarTrace t;
  init(&t);
  t.iterator = 1;
  t.count = 3;
  t.steps[0] = (ZxTraceStep){ZX_TRACE_NEXT, 0, 0, 0};
  t.steps[1] = (ZxTraceStep){ZX_GUARD_ADD, 1, ZX_TRACE_REGS, 0};
  t.steps[2] = (ZxTraceStep){ZX_GUARD_ADD, 0, 2, 0};
  t.alias[0] = ZX_TRACE_REGS + 2;
  t.alias[1] = ZX_TRACE_REGS + 1;
  ZxLoopCode *code = generate(compiler, &t, NULL, ZX_TRACE_STEPS);
  CHECK(code->wide.entry && code->wide_slot == 1);
  ZxValue input[ZX_TRACE_BATCH];
  for (unsigned i = 0; i < ZX_TRACE_BATCH; ++i) {
    input[i] = (ZxValue){ZX_NUMBER, .number = 9007199254740991.};
  }
  double v[ZX_TRACE_FIRST_LIST] = {0, 0, 1}, previous[6] = {0};
  ZxLoopOutput output = {.input = input, .end = input + ZX_TRACE_BATCH};
  ++native_entries;
  CHECK(loop_entry(code, 1)(v, previous, &output) == ZX_TRACE_BATCH);
  /* (2^53-1) * 2^12 = 2^65-2^12. */
  CHECK(output.total.hi == 1 && output.total.lo == UINT64_MAX - 4095);
  CHECK(output.term == INT64_C(9007199254740991));
  CHECK(v[0] == ZX_TRACE_BATCH && v[1] == 0 && previous[0] == ZX_TRACE_BATCH - 1);
  for (unsigned i = 0; i < ZX_TRACE_BATCH; ++i) {
    input[i].number = -9007199254740991.;
  }
  memset(v, 0, sizeof v);
  v[2] = 1;
  output = (ZxLoopOutput){.input = input, .end = input + ZX_TRACE_BATCH};
  ++native_entries;
  CHECK(loop_entry(code, 1)(v, previous, &output) == ZX_TRACE_BATCH);
  CHECK(output.total.hi == UINT64_MAX - 1 && output.total.lo == 4096);
  CHECK(output.term == -INT64_C(9007199254740991));
  /* Guard failure after one term preserves the last completed replay term. */
  input[1].number = INFINITY;
  memset(v, 0, sizeof v);
  v[2] = 1;
  output = (ZxLoopOutput){.input = input, .end = input + ZX_TRACE_BATCH};
  ++native_entries;
  CHECK(loop_entry(code, 1)(v, previous, &output) == 1);
  CHECK(output.total.hi == UINT64_MAX &&
        output.total.lo == UINT64_C(18437736874454810625));
  CHECK(output.term == -INT64_C(9007199254740991));
  CHECK(v[0] == 1 && previous[0] == 0);
}

/* A retired selector must not retain a scalar implementation, even when a
 * caller constructs a trace directly instead of reading a saved image. */
static void retired_steps(void) {
  const unsigned retired[] = {12, 14, 15, 16, 18, 19, 20, 21, 22,
                              23, 25, 26, 27, 28, 29, 35, 36};
  const double values[] = {-INFINITY, -1.5, -0., 0., 1., INFINITY, NAN};
  for (unsigned i = 0; i < sizeof retired / sizeof *retired; ++i) {
    ZxScalarTrace t;
    init(&t);
    t.count = 1;
    t.steps[0] = (ZxTraceStep){retired[i], 0, 0, 0};
    t.alias[0] = ZX_TRACE_REGS;
    size_t length = 0;
    CHECK(!llvm_loop_source(&t, NULL, ZX_TRACE_STEPS, ZX_TRACE_REGS, &length));
    for (unsigned j = 0; j < sizeof values / sizeof *values; ++j) {
      double result;
      CHECK(!zx_guard_number(retired[i], values[j], 0, &result));
    }
  }
}

static void interleaved_slots(ZxLoopCompiler *compiler) {
  ZxScalarTrace t;
  init(&t);
  t.carried = 1;
  t.carry[0] = 1;
  t.iterator = 1;
  t.store = 1;
  t.type[0] = ZX_TRACE_INDEXABLE;
  t.key = ZX_TRACE_REGS;
  t.element = ZX_TRACE_REGS + 2;
  t.count = 4;
  t.steps[0] = (ZxTraceStep){ZX_TRACE_KEY_NEXT, 0, 0, 0};
  t.steps[1] = (ZxTraceStep){ZX_GUARD_MAP_GET, 0, ZX_TRACE_REGS, 0};
  t.steps[2] = (ZxTraceStep){ZX_GUARD_ADD, ZX_TRACE_REGS + 1, 1, 0};
  t.steps[3] = (ZxTraceStep){ZX_GUARD_ADD, 1, 2, 0};
  t.alias[1] = ZX_TRACE_REGS + 3;
  ZxLoopCode *code = generate(compiler, &t, NULL, ZX_TRACE_STEPS);
  ZxValue first = {ZX_NUMBER, .number = 10}, second = {ZX_NUMBER, .number = 20};
  ZxValue *slots[] = {&first, &second, &second, &first};
  double v[ZX_TRACE_FIRST_LIST] = {0, 1, 1}, previous[6] = {0};
  ZxLoopOutput output = {.slots = slots, .capacity = 4};
  CHECK(enter(code, v, previous, &output) == 4);
  CHECK(first.number == 15 && second.number == 25 && output.overwritten == 11);
  CHECK(previous[0] == 4 && v[1] == 5);
  first.number = output.overwritten;
  first.number += previous[0];
  CHECK(first.number == 15 && second.number == 25);
}

static ZxGuestCompile actual_compile;
static unsigned compile_started, compile_release, compile_invalid;

/* Synchronize around the real compiler to make retirement-before-ready exact.
   No generated result or compiler operation is replaced by this wrapper. */
static void gated_compile(ZxGuestCode *code, const ZxGuestSymbol *symbols,
                          const char *source, size_t length) {
  __atomic_store_n(&compile_started, 1, __ATOMIC_RELEASE);
  uint64_t deadline = zx_loop_ticks() + UINT64_C(10000000000);
  while (!__atomic_load_n(&compile_release, __ATOMIC_ACQUIRE)) {
    pause_until(deadline);
  }
  if (compile_invalid) {
    const char invalid[] = "define i32 @fn_zx_0( { invalid LLVM IR";
    actual_compile(code, symbols, invalid, sizeof invalid - 1);
  } else {
    actual_compile(code, symbols, source, length);
  }
}

/* Invoked only as an explicit subprocess fault-injection test. */
static void error_after_retire(ZxLoopCompiler *compiler) {
  actual_compile = compiler->worker->generate;
  CHECK(actual_compile);
  compiler->worker->generate = gated_compile;
  compile_invalid = 1;
  ZxScalarTrace plan;
  init(&plan);
  plan.count = 1;
  plan.steps[0] = (ZxTraceStep){ZX_GUARD_ADD, 0, 1, 0};
  plan.alias[0] = ZX_TRACE_REGS;
  zx_jit_compile(compiler, compiler->slots, &plan, NULL, ZX_TRACE_STEPS);
  CHECK(compiler->slots[0].pending);
  uint64_t deadline = zx_loop_ticks() + UINT64_C(10000000000);
  while (!__atomic_load_n(&compile_started, __ATOMIC_ACQUIRE)) {
    pause_until(deadline);
  }
  CHECK(!__atomic_load_n(&compiler->slots[0].pending->ready, __ATOMIC_ACQUIRE));
  zx_jit_retire(compiler->runtime, 0);
  CHECK(!compiler->slots[0].pending && compiler->cancelled == 1);
  fputs("retired pending compile; draining\n", stderr);
  __atomic_store_n(&compile_release, 1, __ATOMIC_RELEASE);
  zx_loop_finish(compiler);
  zx_error("expected retired LLVM compiler error was lost");
}

static void async_lifetime(ZxLoopCompiler *compiler) {
  zx_loop_finish(compiler);
  zx_jit_retire(compiler->runtime, 0);
  CHECK(compiler->worker->generate);
  actual_compile = compiler->worker->generate;
  compiler->worker->generate = gated_compile;
  ZxRuntime *original_runtime = compiler->runtime;
  long page = sysconf(_SC_PAGESIZE);
  CHECK(page > 0);
  size_t runtime_size = (sizeof(ZxRuntime) + page - 1) / page * page;
  size_t plan_size = (sizeof(ZxScalarTrace) + page - 1) / page * page;
  ZxRuntime *runtime = mmap(NULL, runtime_size, PROT_READ | PROT_WRITE,
                            MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  ZxScalarTrace *plan =
      mmap(NULL, plan_size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  CHECK(runtime != MAP_FAILED && plan != MAP_FAILED);
  compiler->runtime = runtime;
  /* Run the same independent immutable plan both cancelled and published. */
  for (unsigned test = 0; test < 2; ++test) {
    int cancel = test == 0;
    init(plan);
    plan->count = 3;
    plan->steps[0] = (ZxTraceStep){ZX_GUARD_LT, 0, 4, 0};
    plan->steps[1] = (ZxTraceStep){ZX_TRACE_TRUE, ZX_TRACE_REGS, 0, 0};
    plan->steps[2] = (ZxTraceStep){ZX_GUARD_ADD, 0, 5, 0};
    plan->alias[0] = ZX_TRACE_REGS + 2;
    __atomic_store_n(&compile_started, 0, __ATOMIC_RELAXED);
    __atomic_store_n(&compile_release, 0, __ATOMIC_RELAXED);
    unsigned before = compiler->compiled, cancelled = compiler->cancelled;
    zx_jit_compile(compiler, compiler->slots, plan, NULL, ZX_TRACE_STEPS);
    ZxLoopJob *job = compiler->slots[0].pending;
    CHECK(job && job->ir[0] && job->length[0]);
    __atomic_add_fetch(&job->refs, 1, __ATOMIC_RELAXED);
    uint64_t deadline = zx_loop_ticks() + UINT64_C(10000000000);
    while (!__atomic_load_n(&compile_started, __ATOMIC_ACQUIRE)) {
      pause_until(deadline);
    }
    CHECK(!__atomic_load_n(&job->ready, __ATOMIC_ACQUIRE));
    CHECK(!compiler->slots[0].native.entry);
    /* A borrowed VM or trace pointer now faults in the real worker. */
    CHECK(mprotect(runtime, runtime_size, PROT_NONE) == 0);
    CHECK(mprotect(plan, plan_size, PROT_NONE) == 0);
    if (cancel) {
      zx_jit_retire(runtime, 0);
      CHECK(!compiler->slots[0].pending && !compiler->slots[0].native.entry);
      CHECK(compiler->cancelled == cancelled + 1);
      CHECK(__atomic_load_n(&job->cancelled, __ATOMIC_ACQUIRE));
    }
    __atomic_store_n(&compile_release, 1, __ATOMIC_RELEASE);
    idle(compiler);
    zx_loop_finish(compiler);
    CHECK(!compiler->worker->started);
    CHECK(__atomic_load_n(&job->ready, __ATOMIC_ACQUIRE));
    CHECK(!compiler->slots[0].pending);
    CHECK(compiler->compiled == before + !cancel);
    CHECK(mprotect(runtime, runtime_size, PROT_READ | PROT_WRITE) == 0);
    CHECK(mprotect(plan, plan_size, PROT_READ | PROT_WRITE) == 0);
    if (!cancel) {
      double values[ZX_TRACE_FIRST_LIST] = {0, 0, 0, 0, 3, 1};
      double previous[6] = {0};
      ZxLoopOutput output = {0};
      CHECK(compiler->slots[0].native.entry);
      CHECK(enter(compiler->slots, values, previous, &output) == 3);
      CHECK(values[0] == 3 && previous[0] == 2);
    }
    zx_loop_job_drop(job);
    zx_jit_retire(runtime, 0);
    CHECK(__atomic_load_n(&compiler->worker->refs, __ATOMIC_ACQUIRE) == 1);
    ++async_checks;
  }
  compiler->runtime = original_runtime;
  compiler->worker->generate = actual_compile;
  CHECK(munmap(runtime, runtime_size) == 0);
  CHECK(munmap(plan, plan_size) == 0);
}

int main(int argc, char **argv) {
  ZxRuntime runtime = {0};
  ZxLoopCompiler compiler = {.runtime = &runtime};
  zx_loop_open(&compiler);
  CHECK(compiler.worker);
  zx_loop_compiler = &compiler;
  if (argc == 2 && !strcmp(argv[1], "--error-after-retire")) {
    error_after_retire(&compiler);
  }
  CHECK(argc == 1);
  numbers(&compiler);
  swap(&compiler);
  alias_slots(&compiler);
  append(&compiler);
  filtered(&compiler);
  wide(&compiler);
  retired_steps();
  interleaved_slots(&compiler);
  async_lifetime(&compiler);
  zx_loop_finish(&compiler);
  zx_jit_retire(&runtime, 0);
  CHECK(!compiler.slots[0].native.entry && !compiler.slots[0].native.base);
  CHECK(!compiler.slots[0].wide.entry && !compiler.slots[0].wide.base);
  zx_loop_compiler = NULL;
  free(compiler.output);
  zx_loop_worker_drop(compiler.worker);
  printf("{\"assertions\":%u,\"compiled\":%u,\"native_entries\":%u,"
         "\"async_checks\":%u,\"pass\":true}\n",
         assertions, compiled, native_entries, async_checks);
  return 0;
}
