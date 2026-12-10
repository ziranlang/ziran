#ifndef ZIRAN_POSIX_RUNNER_H
#define ZIRAN_POSIX_RUNNER_H

#include "runtime.h"

typedef struct RunLibrary RunLibrary;

typedef struct {
  RunLibrary *libraries;
  size_t count;
} RunProviders;

RunProviders zx_run_image_load(ZxRuntime *, int, char **);
void zx_run_providers_prepare(ZxRuntime *, RunProviders);
void zx_run_providers_dispose(RunProviders);

#endif
