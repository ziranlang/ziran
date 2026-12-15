#ifndef ZIRAN_ZX_RUNNER_H
#define ZIRAN_ZX_RUNNER_H

#include "runtime.h"

typedef struct RunLibrary RunLibrary;

typedef struct {
  RunLibrary *libraries;
  size_t count;
  int needs_view;
  void *aot;
} RunProviders;

typedef int (*RunView)(ZxRuntime *);
RunView zx_run_view_prepare(ZxRuntime *);
RunProviders zx_run_image_load(ZxRuntime *, int, char **);
void zx_run_providers_prepare(ZxRuntime *, RunProviders);
void zx_run_providers_dispose(RunProviders);

#endif
