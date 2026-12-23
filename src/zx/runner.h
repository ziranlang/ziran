#ifndef ZIRAN_ZX_RUNNER_H
#define ZIRAN_ZX_RUNNER_H

#include "runtime.h"

typedef struct RunLibrary RunLibrary;

typedef struct {
  RunLibrary *libraries;
  size_t count;
  char **external_services;
  size_t external_count;
  int needs_view;
  /* The image uses the HTML document, which lives in zx-html.so. */
  int needs_html;
  void *aot;
  struct RunImport *imports;
  size_t import_count, import_capacity;
  char aot_digest[65];
} RunProviders;

typedef int (*RunView)(ZxRuntime *);
RunView zx_run_view_prepare(ZxRuntime *);
RunProviders zx_run_image_load(ZxRuntime *, int, char **);
void zx_run_providers_prepare(ZxRuntime *, RunProviders);
void zx_run_providers_dispose(RunProviders);
/* Timers of the HTML document: -1 when no document is loaded or none is due. */
double zx_run_html_timers(ZxRuntime *, int run);
/* Whether the program has made an HTML document, whose own work can go on. */
int zx_run_html_active(ZxRuntime *);
/* Puts the runner's timers into SLOT; the host's earlier timers stay reachable. */
void zx_run_timers_take(double (**slot)(ZxRuntime *, int));

#endif
