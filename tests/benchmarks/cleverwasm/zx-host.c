/* External-call fixtures use the production package loader and public call API.
 * Build with the normal CLI runner sources, replacing src/zx/main.c with this
 * file. The guest contains no timing loop and cannot inline the host identity. */
#define _POSIX_C_SOURCE 200809L
#include "zx/heap.h"
#include "zx/runner.h"
#include "zx/execution_profile.h"
#include <errno.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

void zx_host_prepare(ZxRuntime *);
static uint64_t identity_calls;

static uint64_t ticks(void) {
  struct timespec ts;
  if (clock_gettime(CLOCK_MONOTONIC, &ts)) {
    zx_error("cannot read benchmark clock");
  }
  return (uint64_t)ts.tv_sec * UINT64_C(1000000000) + ts.tv_nsec;
}

static uint32_t argument(const char *text) {
  char *end;
  errno = 0;
  unsigned long long value = strtoull(text, &end, 10);
  if (errno || !*text || *text == '-' || *end || value > UINT32_MAX) {
    zx_error("expected a uint32 benchmark argument");
  }
  return (uint32_t)value;
}

static ZxValue identity(ZxRuntime *r, ZxValue self, const ZxValue *args, size_t n) {
  (void)r;
  (void)self;
  if (n != 1 || args[0].type != ZX_NUMBER || !isfinite(args[0].number) ||
      args[0].number < 0 || args[0].number > UINT32_MAX ||
      (uint32_t)args[0].number != args[0].number) {
    zx_error("invalid imported identity argument");
  }
  ++identity_calls;
  return args[0];
}

static void entries(const char *path, const ZxExecutionProfile *profile) {
  FILE *out = fopen(path, "w");
  if (!out) {
    zx_error("cannot create benchmark execution profile");
  }
  fputs("function_id\tinterpreted\tcompiled\n", out);
  for (uint32_t i = 0; i < profile->count; ++i) {
    ZxEntryCounts count = profile->entries[i];
    if (count.interpreted || count.compiled) {
      fprintf(out, "%u\t%" PRIu64 "\t%" PRIu64 "\n", i, count.interpreted,
              count.compiled);
    }
  }
  fprintf(out, "loaded\t%" PRIu64 "\t%" PRIu64 "\n", profile->loaded.interpreted,
          profile->loaded.compiled);
  if (ferror(out) || fclose(out)) {
    zx_error("cannot finish benchmark execution profile");
  }
}

int main(int argc, char **argv) {
  if (argc != 5) {
    fprintf(stderr, "usage: zx-host LAUNCH_JSON CALLS IMPORTED ARGUMENT\n");
    return 1;
  }
  uint32_t calls = argument(argv[2]), imported = argument(argv[3]);
  uint32_t input = argument(argv[4]);
  if (!calls || imported > 1) {
    return 1;
  }
  ZxRuntime r = {0};
  char *launch[] = {argv[0], "--config", argv[1]};
  RunProviders providers = zx_run_image_load(&r, 3, launch);
  if (!providers.aot) {
    zx_error("external-call benchmark requires a checked ZX01 AOT package");
  }
  const char *path = getenv("ZIRAN_EXECUTION_PROFILE");
  ZxExecutionProfile profile = {.runtime = &r, .count = r.program.function_count};
  if (path && *path) {
    profile.entries = calloc(profile.count ? profile.count : 1, sizeof *profile.entries);
    if (!profile.entries) {
      zx_error("cannot allocate benchmark execution profile");
    }
    zx_execution_profile = &profile;
  }
  zx_host_prepare(&r);
  zx_run_providers_prepare(&r, providers);
  zx_initialize(&r);
  ZxValue live[4] = {zx_void(), zx_void(), zx_void(), zx_void()};
  ZxRoots roots = {r.roots, live, 4};
  r.roots = &roots;
  char *module = zx_to_utf8(&r, r.program.strings[r.program.modules[r.program.root].id]);
  live[0] = zx_export(&r, module, "bench_call");
  live[1] = zx_export(&r, module, "bench_initialize");
  zx_call(&r, live[1], NULL, 0);
  if (imported) {
    live[2] = zx_export(&r, module, "bench_set_host");
    live[3] = zx_native_closure(&r, identity, NULL, 0);
    zx_call(&r, live[2], &live[3], 1);
  }
  free(module);
  ZxValue arg = zx_number(input);
  for (uint32_t i = 0; i < calls; ++i) {
    uint64_t before = identity_calls;
    uint64_t start = ticks();
    ZxValue result = zx_call(&r, live[0], &arg, 1);
    uint64_t elapsed = ticks() - start;
    if (result.type != ZX_NUMBER || !isfinite(result.number) || result.number < 0 ||
        result.number > UINT32_MAX || (uint32_t)result.number != result.number ||
        identity_calls - before != (imported ? input : 0)) {
      zx_error("invalid export result or external identity call count");
    }
    printf("{\"value\":%" PRIu32 ",\"ns\":%" PRIu64 ",\"host_calls\":%" PRIu64 "}\n",
           (uint32_t)result.number, elapsed, identity_calls - before);
  }
  if (path && *path) {
    fprintf(stderr, "external_identity_calls=%" PRIu64 "\n", identity_calls);
    zx_execution_profile = NULL;
    entries(path, &profile);
    free(profile.entries);
  }
  r.roots = roots.parent;
  int status = r.exit_status;
  zx_dispose(&r);
  zx_run_providers_dispose(providers);
  return status;
}
