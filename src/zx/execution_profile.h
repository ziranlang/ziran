#ifndef ZX_EXECUTION_PROFILE_H
#define ZX_EXECUTION_PROFILE_H

#include "runtime.h"

/* Only the requested root runtime on its owning thread participates. Child
 * applications and provider calls have independent function namespaces. */
typedef struct {
  uint64_t interpreted, compiled;
} ZxEntryCounts;

typedef struct {
  ZxRuntime *runtime;
  ZxEntryCounts *entries;
  uint32_t count;
  ZxEntryCounts loaded;
} ZxExecutionProfile;

extern _Thread_local ZxExecutionProfile *zx_execution_profile;

static inline void zx_count_entry(ZxRuntime *r, uint32_t index, int compiled) {
  ZxExecutionProfile *profile = zx_execution_profile;
  if (profile && profile->runtime == r) {
    ZxEntryCounts *counts =
        index < profile->count ? &profile->entries[index] : &profile->loaded;
    if (compiled) {
      counts->compiled++;
    } else {
      counts->interpreted++;
    }
  }
}
#endif
