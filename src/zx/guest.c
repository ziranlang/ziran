/* One immutable snapshot per admission. The worker never receives an Embedded,
   ZxRuntime, guest heap pointer, live instruction array or installation path. */
#include "guest.h"
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>
#if defined(__ANDROID__) && !defined(ZIRAN_GUEST_TEST)
#include <android/log.h>
#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "ZXGuest", __VA_ARGS__)
#else
#define LOG(...)                                                                       \
  do {                                                                                 \
    fprintf(stderr, "ZXGuest " __VA_ARGS__);                                           \
    fputc('\n', stderr);                                                               \
  } while (0)
#endif

#ifdef ZIRAN_GUEST_LLVM
#include "../compiler/native_emit.h"
#include <dlfcn.h>
#include <pthread.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <time.h>

enum {
  MaxBodies = 4,
  MaxInstructions = 384,
  MaxWords = 2048,
  MaxParameters = 64,
  MaxSlots = 1024,
  HotCalls = 8,
  HotEdges = 64,
  /* Ignore sparse UI callbacks even in a long session. */
  MinDispatchHits = 64,
  MaxIR = 512 * 1024
};

#define BUDGET_NS UINT64_C(1500000000)

/* Only one compiler may consume memory at a time, including jobs whose
   guest has already closed. Cancellation never waits for LLVM on the UI. */
static unsigned compiling, pressure;

typedef struct {
  unsigned refs, cancelled, ready, epoch;
  uint32_t id;
  uint64_t elapsed, remaining;
  ZxGuestCode result;
  ZxFunction fn;
  unsigned char parameters[MaxParameters];
  ZxInstruction ops[MaxInstructions];
  uint32_t words[MaxWords];
  FILE *stream;
} Job;

typedef struct {
  unsigned short calls, edges;
  unsigned char selected, queued;
} Heat;
#endif

struct ZxGuest {
  char digest[65];
  uint64_t portable, compiled, edges, elapsed;
  uint32_t count, published, attempts;
  int interacted, stopped;
#ifdef ZIRAN_GUEST_LLVM
  unsigned epoch;
  uint32_t candidates[16], waiting;
  Job *pending;
  uint64_t dispatchStart;

  struct {
    uint32_t id;
    uint64_t entries;
    uintptr_t entry;
    void *base;
    size_t mapped;
  } live[MaxBodies];

  Heat heat[];
#endif
};

ZxGuest *zx_guest_open(ZxRuntime *r, const char *digest) {
  size_t size = sizeof(ZxGuest);
#ifdef ZIRAN_GUEST_LLVM
  /* Bound profile storage independently of image size. Extra functions and
     dynamic loadstring bodies are counted but never queued. */
  uint32_t count = r->program.function_count;
  if (count > 65536) {
    count = 65536;
  }
  size += count * sizeof(Heat);
#endif
  ZxGuest *g = calloc(1, size);
  if (g) {
    memcpy(g->digest, digest, sizeof g->digest);
#ifdef ZIRAN_GUEST_LLVM
    g->count = count;
    g->epoch = __atomic_load_n(&pressure, __ATOMIC_ACQUIRE);
#else
    (void)r;
#endif
  }
  return g;
}

void zx_guest_hit(ZxGuest *g, uint32_t id, int backedge) {
  if (backedge) {
    ++g->edges;
  } else {
    ++g->portable;
  }
#ifdef ZIRAN_GUEST_LLVM
  /* Keep accounting from open, but collect heat only after the first
     successful input. Initialization and a single tap never start a job. */
  if (!g->interacted || g->stopped || g->attempts == MaxBodies || id >= g->count) {
    return;
  }
  Heat *h = &g->heat[id];
  if (h->selected) {
    return;
  }
  unsigned short *counter = backedge ? &h->edges : &h->calls;
  if (*counter < UINT16_MAX) {
    ++*counter;
  }
  if (h->queued || g->waiting == sizeof g->candidates / sizeof *g->candidates) {
    return;
  }
  /* Before paying for LLVM, require both a hot body and enough work
     between two host boundaries. Reuse the entry and backedge counts so
     that admission needs neither a timer nor per-instruction profiling. */
  if ((h->calls < HotCalls && h->edges < HotEdges) ||
      (!g->published && g->portable + g->edges - g->dispatchStart < MinDispatchHits)) {
    return;
  }
  g->candidates[g->waiting++] = id;
  h->queued = 1;
#else
  (void)id;
#endif
}

#ifdef ZIRAN_GUEST_LLVM
static uint64_t ticks(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (uint64_t)t.tv_sec * UINT64_C(1000000000) + t.tv_nsec;
}

static int cancelled(Job *job) {
  return __atomic_load_n(&job->cancelled, __ATOMIC_ACQUIRE) ||
         job->epoch != __atomic_load_n(&pressure, __ATOMIC_ACQUIRE);
}

static void drop(Job *job) {
  if (__atomic_sub_fetch(&job->refs, 1, __ATOMIC_ACQ_REL) == 0) {
    if (job->result.base) {
      munmap(job->result.base, job->result.mapped);
    }
    free(job);
  }
}

/* The unit has one symbol at local ordinal zero. Instruction operands retain
   their original function, global and module IDs in the live runtime. */
static ZxValue emit(ZxRuntime *scratch, ZxValue self, const ZxValue *args, size_t n) {
  (void)self;
  (void)args;
  (void)n;
  Job *job = scratch->host;
  compiler_llvm_body(job->stream, &job->fn, 0);
  return zx_void();
}

static void compile(Job *job, uint64_t start) {
  ZxGuestCode *code = &job->result;
  char *ir = malloc(MaxIR + 1);
  job->stream = ir ? fmemopen(ir, MaxIR + 1, "w") : NULL;
  if (!job->stream) {
    free(ir);
    snprintf(code->error, sizeof code->error, "cannot open IR stream");
    return;
  }
  ZxRuntime scratch = {.host = job};
  ZxValue result, fn = zx_native_closure(&scratch, emit, NULL, 0);
  int ok = zx_protected_call(&scratch, fn, NULL, 0, &result);
  zx_dispose(&scratch);
  long size = fflush(job->stream) || ferror(job->stream) ? -1 : ftell(job->stream);
  if (fclose(job->stream) || !ok || size <= 0 || size > MaxIR) {
    snprintf(code->error, sizeof code->error,
             "LLVM lowering failed or exceeded IR limit");
  } else if (!cancelled(job) && ticks() - start < job->remaining) {
    /* A single worker owns initialization. Keep library text resident while
       any generated function may reference compiler runtime support. */
    static void *library;
    if (!library) {
      library = dlopen("libzxguest.so", RTLD_NOW | RTLD_LOCAL);
    }
    ZxGuestCompile generate =
        library ? (ZxGuestCompile)dlsym(library, "zx_guest_compile") : NULL;
    if (!generate) {
      snprintf(code->error, sizeof code->error, "guest compiler: %s", dlerror());
    } else if (!cancelled(job) && ticks() - start < job->remaining) {
      ir[size] = 0;
      generate(code, zx_guest_symbols, ir, (size_t)size);
    }
  }
  free(ir);
}

static void *worker(void *arg) {
  Job *job = arg;
  setpriority(PRIO_PROCESS, 0, 10);
  uint64_t start = ticks();
  if (!cancelled(job)) {
    compile(job, start);
  }
  job->elapsed = ticks() - start;
  __atomic_store_n(&job->ready, 1, __ATOMIC_RELEASE);
  drop(job);
  __atomic_store_n(&compiling, 0, __ATOMIC_RELEASE);
  return NULL;
}

static int eligible(const ZxFunction *f) {
  if (f->native || !f->code || f->length < 8 || f->length > MaxInstructions ||
      f->arity > MaxParameters || f->registers > MaxSlots || f->locals > MaxSlots ||
      f->result == ZX_RESULT_ASYNC) {
    return 0;
  }
  uint32_t available = MaxWords;
  for (uint32_t i = 0; i < f->length; ++i) {
    if (f->code[i].count > available) {
      return 0;
    }
    available -= f->code[i].count;
  }
  return 1;
}

static void schedule(ZxGuest *g, ZxRuntime *r) {
  if (g->attempts == MaxBodies || g->elapsed >= BUDGET_NS ||
      __atomic_load_n(&compiling, __ATOMIC_ACQUIRE)) {
    return;
  }
  uint32_t best = 0, slot = 0;
  for (uint32_t j = 0; j < g->waiting;) {
    uint32_t i = g->candidates[j];
    Heat *h = g->heat + i;
    const ZxFunction *f = r->program.functions + i;
    if (!eligible(f)) {
      h->selected = 1;
      g->candidates[j] = g->candidates[--g->waiting];
      continue;
    }
    uint32_t score = (h->calls + h->edges) * f->length;
    if (score > best) {
      best = score;
      slot = j;
    }
    ++j;
  }
  if (!best || __atomic_exchange_n(&compiling, 1, __ATOMIC_ACQ_REL)) {
    return;
  }
  uint32_t id = g->candidates[slot];
  g->candidates[slot] = g->candidates[--g->waiting];
  Job *job = calloc(1, sizeof *job);
  if (job) {
    const ZxFunction *f = r->program.functions + id;
    job->refs = 2;
    job->id = id;
    job->epoch = g->epoch;
    job->remaining = BUDGET_NS - g->elapsed;
    job->fn = *f;
    job->fn.native = job->fn.numeric = NULL;
    job->fn.parameters = job->parameters;
    if (f->arity) {
      memcpy(job->parameters, f->parameters, f->arity);
    }
    job->fn.code = job->ops;
    uint32_t *dst = job->words;
    for (uint32_t i = 0; i < f->length; ++i) {
      job->ops[i] = f->code[i];
      job->ops[i].args = dst;
      if (f->code[i].count) {
        memcpy(dst, f->code[i].args, f->code[i].count * sizeof *dst);
        dst += f->code[i].count;
      }
    }
    pthread_t thread;
    if (!pthread_create(&thread, NULL, worker, job)) {
      pthread_detach(thread);
      g->pending = job;
      g->heat[id].selected = 1;
      ++g->attempts;
      return;
    }
    free(job);
  }
  __atomic_store_n(&compiling, 0, __ATOMIC_RELEASE);
  g->stopped = 1;
  LOG("cannot start guest compiler");
}

uintptr_t zx_guest_address(ZxGuest *g, uint32_t id) {
  for (uint32_t i = 0; i < g->published; ++i) {
    if (g->live[i].id == id) {
      ++g->live[i].entries;
      ++g->compiled;
      return g->live[i].entry;
    }
  }
  zx_error("unpublished guest function");
}
#endif

void zx_guest_boundary(ZxGuest *g, ZxRuntime *r, int interacted) {
  if (!g) {
    return;
  }
#ifdef ZIRAN_GUEST_LLVM
  g->dispatchStart = g->portable + g->edges;
#endif
  if (!g->interacted) {
    if (interacted) {
      g->interacted = 1;
      LOG("input sha=%s portable=%" PRIu64 " compiled=%" PRIu64, g->digest, g->portable,
          g->compiled);
    }
    return;
  }
#ifdef ZIRAN_GUEST_LLVM
  unsigned epoch = __atomic_load_n(&pressure, __ATOMIC_ACQUIRE);
  if (g->epoch != epoch) {
    g->epoch = epoch;
    zx_guest_cancel(g, r);
    LOG("guest compilation cancelled by memory pressure");
    return;
  }
  if (g->stopped) {
    return;
  }
  Job *job = g->pending;
  if (job) {
    if (!__atomic_load_n(&job->ready, __ATOMIC_ACQUIRE)) {
      return;
    }
    g->pending = NULL;
    g->elapsed += job->elapsed;
    ZxGuestCode *code = &job->result;
    if (!code->entry || cancelled(job) || g->elapsed > BUDGET_NS) {
      LOG("compile failed id=%u ns=%" PRIu64 " reason=%s", job->id, job->elapsed,
          *code->error ? code->error : "cancelled or out of budget");
      drop(job);
      g->stopped = 1;
      return;
    }
    /* Only the owner mutates the function table, between protected calls.
       Already active and suspended frames retain their original code. */
    uint32_t slot = g->published++;
    g->live[slot].id = job->id;
    g->live[slot].entry = code->entry;
    g->live[slot].base = code->base;
    g->live[slot].mapped = code->mapped;
    code->base = NULL;
    ZxFunction *f = r->program.functions + job->id;
    f->native = zx_guest_enter;
    f->numeric = NULL;
    LOG("publish id=%u module=%u ns=%" PRIu64 " bytes=%zu", job->id, f->module,
        job->elapsed, code->text);
    drop(job);
  }
  if (g->waiting) {
    schedule(g, r);
  }
#else
  (void)r;
#endif
}

void zx_guest_pressure(void) {
#ifdef ZIRAN_GUEST_LLVM
  __atomic_add_fetch(&pressure, 1, __ATOMIC_RELEASE);
#endif
}

void zx_guest_cancel(ZxGuest *g, ZxRuntime *r) {
  if (!g) {
    return;
  }
  g->stopped = 1;
#ifdef ZIRAN_GUEST_LLVM
  if (g->pending) {
    __atomic_store_n(&g->pending->cancelled, 1, __ATOMIC_RELEASE);
    drop(g->pending);
    g->pending = NULL;
  }
  for (uint32_t i = 0; i < g->published; ++i) {
    r->program.functions[g->live[i].id].native = NULL;
  }
#else
  (void)r;
#endif
}

void zx_guest_release(ZxGuest *g) {
  if (!g) {
    return;
  }
#ifdef ZIRAN_GUEST_LLVM
  for (uint32_t i = 0; i < g->published; ++i) {
    LOG("retire id=%u compiled=%" PRIu64, g->live[i].id, g->live[i].entries);
    munmap(g->live[i].base, g->live[i].mapped);
  }
#endif
  LOG("close sha=%s input=%d portable=%" PRIu64 " compiled=%" PRIu64 " edges=%" PRIu64
      " attempts=%u published=%u ns=%" PRIu64,
      g->digest, g->interacted, g->portable, g->compiled, g->edges, g->attempts,
      g->published, g->elapsed);
  free(g);
}
