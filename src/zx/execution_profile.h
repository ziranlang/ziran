#ifndef ZX_EXECUTION_PROFILE_H
#define ZX_EXECUTION_PROFILE_H

#include "runtime.h"
#include <time.h>

/* At a sweep boundary the object count increased only by newly allocated
   headers since the preceding sweep. Sample before reclaiming any of them.
   The byte counter is the VM's existing allocation budget, including growth
   of backing stores. Neither measure adds work at an allocation site. */
typedef struct {
  ZxRuntime *runtime;
  uint64_t objects, bytes, peak, live, collections, pause, max_pause;
} ZxHeapProfile;

extern _Thread_local ZxHeapProfile *zx_heap_profile;

static inline uint64_t zx_profile_now(void) {
  struct timespec t;
  if (clock_gettime(CLOCK_MONOTONIC, &t)) {
    zx_error("cannot read ZX heap profile clock");
  }
  return (uint64_t)t.tv_sec * UINT64_C(1000000000) + t.tv_nsec;
}

static inline void zx_profile_allocations(ZxHeapProfile *profile, const ZxRuntime *r) {
  size_t count = r->heap_count - zx_runs_unused(r);
  profile->objects += count - profile->live;
  profile->bytes += r->allocation_bytes;
  if (profile->peak < count) {
    profile->peak = count;
  }
}

/* Only the requested root runtime on its owning thread participates. Child
 * applications and provider calls have independent function namespaces. */
typedef struct {
  uint64_t interpreted, compiled;
} ZxEntryCounts;

typedef struct ZxModuleTrace ZxModuleTrace;

typedef struct {
  ZxRuntime *runtime;
  ZxModuleTrace *trace;
  ZxEntryCounts *entries;
  uint32_t count;
  ZxEntryCounts loaded;
} ZxExecutionProfile;

extern _Thread_local ZxExecutionProfile *zx_execution_profile;
#include "module_profile.h"

static inline void zx_count_entry(ZxRuntime *r, uint32_t index, int compiled) {
  ZxExecutionProfile *profile = zx_execution_profile;
  if (profile && profile->runtime == r) {
    ZxEntryCounts *counts =
        index < profile->count ? &profile->entries[index] : &profile->loaded;
    uint64_t *counter = compiled ? &counts->compiled : &counts->interpreted;
    if (*counter != UINT64_MAX) {
      ++*counter;
    }
  }
}
#endif
