#ifndef ZX_MODULE_PROFILE_H
#define ZX_MODULE_PROFILE_H

/* Included by execution_profile.h in POSIX runners only. A slot is never
 * reused, even across a yield or a longjmp. Zero denotes the host. */
#define ZX_MODULE_LIMIT 65536u

typedef struct {
  uint64_t wall, cpu, objects, bytes;
} ZxModuleCost;

typedef struct {
  ZxModuleCost self, total;
  uint64_t start;
  uint32_t parent, function;
  const char *tier;
  int complete;
} ZxModuleSpan;

struct ZxModuleTrace {
  ZxModuleCost last;
  uint64_t dropped;
  uint32_t used, active;
  ZxModuleSpan spans[ZX_MODULE_LIMIT + 1];
};

static inline ZxModuleTrace *zx_module_trace(ZxRuntime *r) {
  ZxExecutionProfile *p = zx_execution_profile;
  return p && p->runtime == r ? p->trace : NULL;
}

static inline void zx_module_add(ZxModuleCost *sum, ZxModuleCost cost) {
  sum->wall += cost.wall;
  sum->cpu += cost.cpu;
  sum->objects += cost.objects;
  sum->bytes += cost.bytes;
}

/* Charge only the running span. A suspended coroutine owns neither the
 * caller's work nor time spent waiting to be resumed. */
static inline uint32_t zx_module_switch(ZxModuleTrace *trace, uint32_t next) {
  ZxHeapProfile *heap = zx_heap_profile;
  ZxRuntime *r = heap->runtime;
  struct timespec cpu;
  if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &cpu)) {
    zx_error("cannot read module CPU clock");
  }
  ZxModuleCost now = {zx_profile_now(),
                      (uint64_t)cpu.tv_sec * UINT64_C(1000000000) + cpu.tv_nsec,
                      heap->objects + r->heap_count - zx_runs_unused(r) - heap->live,
                      heap->bytes + r->allocation_bytes};
  uint32_t previous = trace->active;
  if (previous) {
    ZxModuleCost last = trace->last;
    zx_module_add(&trace->spans[previous].self,
                  (ZxModuleCost){now.wall - last.wall, now.cpu - last.cpu,
                                 now.objects - last.objects, now.bytes - last.bytes});
  }
  trace->last = now;
  trace->active = next;
  return previous;
}

static inline ZxModuleSpan *zx_module_enter(ZxRuntime *r, uint32_t function,
                                            const char *tier) {
  ZxModuleTrace *trace = zx_module_trace(r);
  if (!trace) {
    return NULL;
  }
  if (trace->used == ZX_MODULE_LIMIT) {
    ++trace->dropped;
    return NULL;
  }
  uint32_t index = ++trace->used;
  ZxModuleSpan *span = trace->spans + index;
  span->parent = zx_module_switch(trace, index);
  span->start = trace->last.wall;
  span->function = function;
  span->tier = tier;
  return span;
}

static inline void zx_module_leave(ZxModuleSpan *span) {
  if (span) {
    ZxModuleTrace *trace = zx_execution_profile->trace;
    zx_module_switch(trace, span->parent);
    zx_module_add(&span->total, span->self);
    span->complete = 1;
    if (span->parent) {
      zx_module_add(&trace->spans[span->parent].total, span->total);
    }
  }
}

static inline void zx_module_unwind(ZxModuleTrace *trace, uint32_t saved) {
  while (trace && trace->active && trace->active != saved) {
    zx_module_leave(trace->spans + trace->active);
  }
}
#endif
