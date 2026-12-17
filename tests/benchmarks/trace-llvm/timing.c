/* Test-only optional LLVM plugin delegate. Build with the same frozen headers
   as planned.c, -shared -fPIC -pthread -ldl. ZIRAN_ZX01_LLVM selects this library;
   ZIRAN_ZX01_TIMING_LLVM must name the actual frozen LLVM compiler library.
   No mapping ownership, compiler result or generated return value is replaced.
   Entry spans exclude host guards/lookups, portable work and our bookkeeping.
   Clock/call measurement overhead is present and is never subtracted. */
#include "scalar_trace.h"
#include "trace_llvm.h"
#include <dlfcn.h>
#include <inttypes.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#ifndef ZX_TRACE_LLVM
#error "The entry timing delegate requires the LLVM loop ABI"
#endif

enum { TIMING_SLOTS = 64 };

typedef struct {
  ZxLoopEntry entry; /* Written once, before the result is published. */
  uint64_t entries, iterations, ns;
} TimingSlot;

static TimingSlot slots[TIMING_SLOTS];
static unsigned used;
static pthread_mutex_t slot_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_once_t load_once = PTHREAD_ONCE_INIT;
static ZxGuestCompile actual_compile;
static void *actual_library;
static char load_error[192];

__attribute__((visibility("default"))) void
zx_guest_compile(ZxGuestCode *, const ZxGuestSymbol *, const char *, size_t);

static uint64_t ticks(void) {
  struct timespec now;
  if (clock_gettime(CLOCK_MONOTONIC, &now)) {
    perror("entry timing CLOCK_MONOTONIC");
    abort();
  }
  return (uint64_t)now.tv_sec * UINT64_C(1000000000) + now.tv_nsec;
}

static unsigned invoke(unsigned index, double *values, double *previous,
                       ZxLoopOutput *output) {
  TimingSlot *slot = slots + index;
  uint64_t start = ticks();
  unsigned iterations = slot->entry(values, previous, output);
  uint64_t elapsed = ticks() - start;
  __atomic_add_fetch(&slot->entries, 1, __ATOMIC_RELAXED);
  __atomic_add_fetch(&slot->iterations, iterations, __ATOMIC_RELAXED);
  __atomic_add_fetch(&slot->ns, elapsed, __ATOMIC_RELAXED);
  return iterations;
}

/* A wrapper identity is never recycled, including after a cancelled job or
   retired/unmapped entry. There is no generated trampoline or executable patch. */
#define ENTRY_IDS(X)                                                                   \
  X(0)                                                                                 \
  X(1)                                                                                 \
  X(2)                                                                                 \
  X(3)                                                                                 \
  X(4)                                                                                 \
  X(5)                                                                                 \
  X(6)                                                                                 \
  X(7)                                                                                 \
  X(8)                                                                                 \
  X(9)                                                                                 \
  X(10)                                                                                \
  X(11)                                                                                \
  X(12)                                                                                \
  X(13)                                                                                \
  X(14)                                                                                \
  X(15)                                                                                \
  X(16)                                                                                \
  X(17)                                                                                \
  X(18)                                                                                \
  X(19)                                                                                \
  X(20)                                                                                \
  X(21)                                                                                \
  X(22)                                                                                \
  X(23)                                                                                \
  X(24)                                                                                \
  X(25)                                                                                \
  X(26)                                                                                \
  X(27)                                                                                \
  X(28)                                                                                \
  X(29)                                                                                \
  X(30)                                                                                \
  X(31)                                                                                \
  X(32)                                                                                \
  X(33)                                                                                \
  X(34)                                                                                \
  X(35)                                                                                \
  X(36)                                                                                \
  X(37)                                                                                \
  X(38)                                                                                \
  X(39)                                                                                \
  X(40)                                                                                \
  X(41)                                                                                \
  X(42)                                                                                \
  X(43)                                                                                \
  X(44)                                                                                \
  X(45)                                                                                \
  X(46)                                                                                \
  X(47)                                                                                \
  X(48)                                                                                \
  X(49)                                                                                \
  X(50)                                                                                \
  X(51)                                                                                \
  X(52)                                                                                \
  X(53)                                                                                \
  X(54)                                                                                \
  X(55)                                                                                \
  X(56)                                                                                \
  X(57)                                                                                \
  X(58)                                                                                \
  X(59)                                                                                \
  X(60)                                                                                \
  X(61)                                                                                \
  X(62)                                                                                \
  X(63)
#define WRAPPER(N)                                                                     \
  static unsigned entry_##N(double *v, double *p, ZxLoopOutput *o) {                   \
    return invoke(N, v, p, o);                                                         \
  }
ENTRY_IDS(WRAPPER)
#undef WRAPPER
#define ADDRESS(N) entry_##N,
static const ZxLoopEntry wrappers[TIMING_SLOTS] = {ENTRY_IDS(ADDRESS)};
#undef ADDRESS
#undef ENTRY_IDS

static void load_actual(void) {
  const char *path = getenv("ZIRAN_ZX01_TIMING_LLVM");
  if (!path || path[0] != '/') {
    snprintf(load_error, sizeof load_error,
             "ZIRAN_ZX01_TIMING_LLVM requires an absolute real plugin path");
    return;
  }
  actual_library = dlopen(path, RTLD_NOW | RTLD_LOCAL);
  if (!actual_library) {
    snprintf(load_error, sizeof load_error, "timing delegate load: %.160s", dlerror());
    return;
  }
  actual_compile = (ZxGuestCompile)dlsym(actual_library, "zx_guest_compile");
  if (!actual_compile || actual_compile == zx_guest_compile) {
    actual_compile = NULL;
    snprintf(load_error, sizeof load_error,
             "timing delegate missing or recursive compiler");
  }
}

void zx_guest_compile(ZxGuestCode *code, const ZxGuestSymbol *symbols, const char *ir,
                      size_t length) {
  if (pthread_once(&load_once, load_actual)) {
    snprintf(code->error, sizeof code->error, "timing delegate initialization failed");
    return;
  }
  if (!actual_compile) {
    snprintf(code->error, sizeof code->error, "%s", load_error);
    return;
  }
  actual_compile(code, symbols, ir, length);
  if (*code->error || !code->entry) {
    return;
  }
  pthread_mutex_lock(&slot_lock);
  if (used == TIMING_SLOTS) {
    code->entry = 0;
    snprintf(code->error, sizeof code->error,
             "timing delegate exhausted 64 immutable entries");
  } else {
    unsigned index = used++;
    slots[index].entry = (ZxLoopEntry)code->entry;
    code->entry = (uintptr_t)wrappers[index];
  }
  pthread_mutex_unlock(&slot_lock);
}

__attribute__((destructor)) static void report(void) {
  uint64_t entries = 0, iterations = 0, ns = 0;
  for (unsigned i = 0; i < used; ++i) {
    entries += __atomic_load_n(&slots[i].entries, __ATOMIC_RELAXED);
    iterations += __atomic_load_n(&slots[i].iterations, __ATOMIC_RELAXED);
    ns += __atomic_load_n(&slots[i].ns, __ATOMIC_RELAXED);
  }
  flockfile(stderr);
  fprintf(stderr,
          "ZX01 LLVM ENTRY TIMING {\"schema\":1,\"slots\":%u,\"entries\":%" PRIu64
          ",\"iterations\":%" PRIu64 ",\"entry_ns\":%" PRIu64 ",\"by_slot\":[",
          used, entries, iterations, ns);
  for (unsigned i = 0; i < used; ++i) {
    fprintf(stderr,
            "%s{\"slot\":%u,\"entries\":%" PRIu64 ",\"iterations\":%" PRIu64
            ",\"entry_ns\":%" PRIu64 "}",
            i ? "," : "", i, __atomic_load_n(&slots[i].entries, __ATOMIC_RELAXED),
            __atomic_load_n(&slots[i].iterations, __ATOMIC_RELAXED),
            __atomic_load_n(&slots[i].ns, __ATOMIC_RELAXED));
  }
  fputs("]}\n", stderr);
  funlockfile(stderr);
  if (actual_library) {
    dlclose(actual_library);
  }
}
