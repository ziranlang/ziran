#ifndef ZIRAN_ZX_TRACE_COMPILER_H
#define ZIRAN_ZX_TRACE_COMPILER_H

#include "runtime.h"

#if defined(ZIRAN_POSIX_RUNNER) && defined(__linux__)
#define ZX_TRACE_LLVM 1
#include "llvm_code.h"
#include <sys/mman.h>
#include <dlfcn.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>
#include <pthread.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <time.h>

/* Bounded LLVM code published at checked entries on the runtime thread.
   A trace cannot suspend, call out, collect or replace another trace. */
enum {
  ZX_JIT_SLOTS = sizeof(((ZxRuntime *)0)->trace_sites) / sizeof(void *),
  ZX_JIT_THRESHOLD = 1024,
  ZX_JIT_BYTES = 4096,
  ZX_JIT_BUDGET = 32
};

/* Jobs own bounded immutable IR, never a VM, heap, frame, trace-cache address
   or output pointer. One low-priority compiler worker runs per native runtime. */
typedef struct {
  unsigned refs, busy, started, diagnostic;
  pthread_t thread;
  char error[192];
  uint64_t elapsed;
  void *library;
  ZxGuestCompile generate;
  char path[4096];
} ZxLoopWorker;

typedef struct {
  unsigned refs, primary_ready, ready, cancelled, epoch, site;
  ZxLoopWorker *worker;
  ZxGuestCode native, wide;
  char *ir[2];
  size_t length[2];
  uint64_t elapsed;
  unsigned wide_slot, lookahead;
  int map_only;
  char error[192];
} ZxLoopJob;

typedef struct {
  ZxGuestCode native, wide;
  ZxLoopJob *pending;
  unsigned heat, lookahead, wide_slot;
  int map_only, attempted;
} ZxLoopCode;

typedef struct {
  ZxRuntime *runtime;
  ZxLoopWorker *worker;
  ZxLoopCode slots[ZX_JIT_SLOTS];
  void *output;
  unsigned attempts, compiled, bytes, cancelled;
  uint64_t compile_ns, entries, iterations;
} ZxLoopCompiler;

extern _Thread_local ZxLoopCompiler *zx_loop_compiler;

static inline uint64_t zx_loop_ticks(void);

/* Optional lifecycle observations never inspect a worker-owned result before
   publication. Integer site/epoch metadata retains no runtime or heap roots. */
static inline void zx_loop_event(const ZxLoopJob *job, const char *event, size_t bytes,
                                 unsigned state) {
  if (job->worker->diagnostic) {
    fprintf(stderr,
            "ZX01 LLVM lifecycle epoch=%u site=%u event=%s ns=%" PRIu64
            " bytes=%zu state=%u\n",
            job->epoch, job->site, event, zx_loop_ticks(), bytes, state);
  }
}

static inline void zx_loop_mapping_drop(ZxGuestCode *code) {
  if (code->base && munmap(code->base, code->mapped)) {
    abort();
  }
  *code = (ZxGuestCode){0};
}

static inline void zx_loop_worker_drop(ZxLoopWorker *worker) {
  if (__atomic_sub_fetch(&worker->refs, 1, __ATOMIC_ACQ_REL) == 0) {
    if (worker->library) {
      dlclose(worker->library);
    }
    free(worker);
  }
}

static inline void zx_loop_job_drop(ZxLoopJob *job) {
  if (__atomic_sub_fetch(&job->refs, 1, __ATOMIC_ACQ_REL) == 0) {
    unsigned state = __atomic_load_n(&job->primary_ready, __ATOMIC_ACQUIRE) |
                     (__atomic_load_n(&job->ready, __ATOMIC_ACQUIRE) << 1) |
                     (__atomic_load_n(&job->cancelled, __ATOMIC_ACQUIRE) << 2);
    zx_loop_event(job, "drop-last-reference", job->native.text + job->wide.text, state);
    zx_loop_mapping_drop(&job->native);
    zx_loop_mapping_drop(&job->wide);
    free(job->ir[0]);
    free(job->ir[1]);
    zx_loop_worker_drop(job->worker);
    free(job);
  }
}

static inline uint64_t zx_loop_ticks(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (uint64_t)now.tv_sec * UINT64_C(1000000000) + now.tv_nsec;
}

static inline void *zx_loop_work(void *arg) {
  ZxLoopJob *job = arg;
  ZxLoopWorker *worker = job->worker;
  setpriority(PRIO_PROCESS, 0, 10);
  uint64_t start = zx_loop_ticks();
  zx_loop_event(job, "worker-start", 0, 0);
  if (!__atomic_load_n(&job->cancelled, __ATOMIC_ACQUIRE)) {
    if (!worker->generate) {
      const char *error = dlerror();
      snprintf(job->error, sizeof job->error, "requested ZX01 LLVM compiler: %s",
               error ? error : "missing compile entry");
    } else {
      const ZxGuestSymbol symbols[] = {{NULL, NULL}};
      /* The runtime may move/clear native as soon as primary_ready is set.
         Keep the combined-size bound private to this worker thereafter. */
      size_t primary_text = 0;
      for (unsigned i = 0;
           i < 2 && job->ir[i] && !__atomic_load_n(&job->cancelled, __ATOMIC_ACQUIRE);
           ++i) {
        ZxGuestCode *result = i ? &job->wide : &job->native;
        worker->generate(result, symbols, job->ir[i], job->length[i]);
        if (*result->error) {
          zx_loop_event(job, "compile-error", result->text, i);
          snprintf(job->error, sizeof job->error, "ZX01 LLVM loop compiler: %.155s",
                   result->error);
          break;
        }
        if (!result->entry || result->text > ZX_JIT_BYTES ||
            (i && primary_text + result->text > ZX_JIT_BYTES)) {
          unsigned reason = !result->entry ? 1 : result->text > ZX_JIT_BYTES ? 2 : 3;
          zx_loop_event(job, "code-rejected", result->text, reason);
          zx_loop_mapping_drop(result);
          break;
        }
        if (!i) {
          primary_text = result->text;
          zx_loop_event(job, "primary-valid", primary_text,
                        __atomic_load_n(&job->cancelled, __ATOMIC_ACQUIRE));
          /* This is the last worker access to native. Final ready still
             publishes wide/error/elapsed and controls job retirement. */
          __atomic_store_n(&job->primary_ready, 1, __ATOMIC_RELEASE);
        }
      }
    }
  }
  if (*job->error) {
    memcpy(worker->error, job->error, sizeof worker->error);
  }
  job->elapsed = zx_loop_ticks() - start;
  __atomic_add_fetch(&worker->elapsed, job->elapsed, __ATOMIC_RELAXED);
  __atomic_store_n(&job->ready, 1, __ATOMIC_RELEASE);
  zx_loop_event(job, "worker-ready", 0,
                __atomic_load_n(&job->cancelled, __ATOMIC_ACQUIRE));
  __atomic_store_n(&worker->busy, 0, __ATOMIC_RELEASE);
  zx_loop_job_drop(job);
  return NULL;
}

/* Explicit native mode validates the actual plugin and entry before execution.
   Only eligible hot loops start expensive compilation on the worker. */
static inline void zx_loop_open(ZxLoopCompiler *compiler) {
  ZxLoopWorker *worker = calloc(1, sizeof *worker);
  if (!worker) {
    zx_error("cannot allocate ZX01 LLVM worker");
  }
  const char *path = getenv("ZIRAN_ZX01_LLVM");
  char *adjacent = worker->path;
  if (!path || !*path) {
    ssize_t length = readlink("/proc/self/exe", adjacent, sizeof worker->path - 1);
    if (length < 0 || (size_t)length >= sizeof worker->path - 1) {
      zx_error("cannot locate the ZX01 LLVM compiler library");
    }
    adjacent[length] = 0;
    char *name = strrchr(adjacent, '/');
    if (!name ||
        (size_t)(name - adjacent) + sizeof "/libzxguest.so" > sizeof worker->path) {
      zx_error("invalid ZX01 LLVM compiler library path");
    }
    strcpy(name, "/libzxguest.so");
    path = adjacent;
  } else if (strlen(path) >= sizeof worker->path) {
    zx_error("invalid ZX01 LLVM compiler library path");
  } else {
    strcpy(worker->path, path);
  }
  struct stat status;
  if (stat(path, &status) || !S_ISREG(status.st_mode) || access(path, R_OK)) {
    zx_error("requested ZX01 LLVM compiler is not a readable file: %s", path);
  }
  worker->library = dlopen(path, RTLD_NOW | RTLD_LOCAL);
  if (!worker->library) {
    zx_error("requested ZX01 LLVM compiler %s: %s", path, dlerror());
  }
  worker->generate = (ZxGuestCompile)dlsym(worker->library, "zx_guest_compile");
  if (!worker->generate) {
    zx_error("requested ZX01 LLVM compiler entry: %s", dlerror());
  }
  worker->refs = 1;
  const char *diagnostic = getenv("ZIRAN_ZX01_TRACE_LOG");
  worker->diagnostic = diagnostic && !strcmp(diagnostic, "1");
  compiler->worker = worker;
}

/* Publish immutable ready code on the runtime thread. Every ordinary trace
   guard still runs before the entry can borrow any VM storage. */
static inline void zx_loop_poll(ZxLoopCompiler *compiler, ZxLoopCode *code) {
  ZxLoopJob *job = code->pending;
  if (!job) {
    return;
  }
  int ready = __atomic_load_n(&job->ready, __ATOMIC_ACQUIRE);
  if (ready && *job->error) {
    zx_error("%s", job->error);
  }
  if (!code->native.entry && __atomic_load_n(&job->primary_ready, __ATOMIC_ACQUIRE)) {
    if (job->lookahead && !compiler->output) {
      compiler->output = malloc(4096 * (sizeof(ZxValue *) + sizeof(double)));
      if (!compiler->output) {
        zx_error("cannot allocate ZX01 loop output");
      }
    }
    /* Only native and immutable metadata are published at this stage.
       The worker still owns wide/error/elapsed until final ready. */
    code->native = job->native;
    job->native = (ZxGuestCode){0};
    code->wide_slot = job->wide_slot;
    code->lookahead = job->lookahead;
    code->map_only = job->map_only;
    ++compiler->compiled;
    compiler->bytes += code->native.text;
    zx_loop_event(job, "primary-published", code->native.text, ready);
  }
  if (!ready) {
    return;
  }
  if (code->native.entry && job->wide.entry) {
    code->wide = job->wide;
    job->wide = (ZxGuestCode){0};
    compiler->bytes += code->wide.text;
    zx_loop_event(job, "wide-published", code->wide.text, 0);
  }
  code->pending = NULL;
  zx_loop_job_drop(job);
}

/* CLI shutdown drains the last worker, including cancelled trace jobs, before
   the launch-to-exit measurement ends. Errors survive retirement. Execution
   never waits for compilation at an ordinary trace entry or retirement. */
static inline void zx_loop_finish(ZxLoopCompiler *compiler) {
  ZxLoopWorker *worker = compiler->worker;
  if (worker->diagnostic) {
    fprintf(stderr, "ZX01 LLVM drain event=begin ns=%" PRIu64 " busy=%u\n",
            zx_loop_ticks(), __atomic_load_n(&worker->busy, __ATOMIC_ACQUIRE));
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
  compiler->compile_ns = __atomic_load_n(&worker->elapsed, __ATOMIC_ACQUIRE);
  for (unsigned i = 0; i < ZX_JIT_SLOTS; ++i) {
    zx_loop_poll(compiler, compiler->slots + i);
  }
  if (worker->diagnostic) {
    fprintf(stderr, "ZX01 LLVM drain event=end ns=%" PRIu64 " busy=0\n",
            zx_loop_ticks());
  }
}

static inline ZxLoopCode *zx_loop_code(ZxLoopCompiler *compiler, ZxRuntime *r,
                                       size_t slot) {
  return compiler && compiler->runtime == r && slot < ZX_JIT_SLOTS
             ? compiler->slots + slot
             : NULL;
}

/* A successful initial trial installs a plan. Count only iterations that
   are not replayed, leaving the previous page alive until installation. */
static inline unsigned zx_loop_trial(ZxLoopCompiler *compiler, ZxRuntime *r,
                                     unsigned *initial, unsigned limit, int commit) {
  if (initial && compiler && compiler->runtime == r &&
      compiler->attempts < ZX_JIT_BUDGET && limit > ZX_JIT_THRESHOLD) {
    return ZX_JIT_THRESHOLD + !commit;
  }
  return limit;
}

static inline void zx_loop_heat(ZxLoopCode *code, unsigned *initial, unsigned retired) {
  if (initial) {
    *initial = retired;
  } else if (code && code->heat < ZX_JIT_THRESHOLD) {
    code->heat += retired;
  }
}

static inline void zx_jit_retire(ZxRuntime *r, size_t slot) {
  ZxLoopCompiler *compiler = zx_loop_compiler;
  if (compiler && compiler->runtime == r) {
    ZxLoopCode *code = compiler->slots + slot;
    if (code->pending) {
      __atomic_store_n(&code->pending->cancelled, 1, __ATOMIC_RELEASE);
      unsigned state =
          __atomic_load_n(&code->pending->primary_ready, __ATOMIC_ACQUIRE) |
          (__atomic_load_n(&code->pending->ready, __ATOMIC_ACQUIRE) << 1);
      zx_loop_event(code->pending, "retire-pending", code->native.text, state);
      ++compiler->cancelled;
      zx_loop_job_drop(code->pending);
    }
    zx_loop_mapping_drop(&code->native);
    zx_loop_mapping_drop(&code->wide);
    *code = (ZxLoopCode){0};
  }
}
#endif
#endif
