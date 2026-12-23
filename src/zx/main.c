#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "launch.h"
#include "../../modules/json/host.h"
#include <stdlib.h>
#include <string.h>
#if defined(ZIRAN_POSIX_RUNNER) || defined(_WIN32)
#define ZIRAN_CONFIGURABLE_RUNNER
#include "runner.h"
#endif
#ifdef ZIRAN_POSIX_RUNNER
#include "execution_profile.h"
#include "trace_compiler.h"
#include <inttypes.h>
#include "cpu_profile.h"
#include <unistd.h>
#ifdef __linux__
#include "aot_profile.h"

static void write_training(const char *path, const ZxExecutionProfile *profile,
                           const char *image) {
  char abi[65];
  zx_profile_abi(abi);
  FILE *out = fopen(path, "w");
  if (!out) {
    zx_error("cannot create ZX01 training profile: %s", path);
  }
  fprintf(out, ZX_AOT_PROFILE_HEADER "\n%s\n%s\n", image, abi);
  for (uint32_t i = 0; i < profile->count; ++i) {
    fprintf(out, "%u\t%" PRIu64 "\n", i, profile->entries[i].compiled);
  }
  if (ferror(out) || fclose(out)) {
    zx_error("cannot finish ZX01 training profile: %s", path);
  }
}
#endif

/* Record identifiers only. Never serialize arguments, source, or results. */
static void profile_name(FILE *out, ZxRuntime *runtime, uint32_t id) {
  char *name = zx_to_utf8(runtime, runtime->program.strings[id]);
  for (unsigned char *p = (unsigned char *)name; *p; ++p) {
    fputc(*p < 32 || *p == 127 ? '_' : *p, out);
  }
  free(name);
}

static void write_module_profile(const char *path, ZxExecutionProfile *profile) {
  ZxModuleTrace *trace = profile->trace;
  ZxRuntime *r = profile->runtime;
  FILE *out = fopen(path, "w");
  if (!out) {
    zx_error("cannot create ZX module profile: %s", path);
  }
  fputs("trace\tpid\ttid\tstart_ns\twall_ns\tcpu_ns\tself_ns\tself_cpu_"
        "ns\tallocations\tbytes\tcopied\tmodule\toperation\ttier\n",
        out);
  uint32_t incomplete = 0;
  long pid = (long)getpid();
  for (uint32_t i = 1; i <= trace->used; ++i) {
    ZxModuleSpan *span = trace->spans + i;
    if (!span->complete) {
      ++incomplete;
      continue;
    }
    fprintf(out,
            "1\t%ld\t%ld\t%" PRIu64 "\t%" PRIu64 "\t%" PRIu64 "\t%" PRIu64 "\t%" PRIu64
            "\t%" PRIu64 "\t%" PRIu64 "\t-\t",
            pid, pid, span->start, span->total.wall, span->total.cpu, span->self.wall,
            span->self.cpu, span->self.objects, span->self.bytes);
    if (span->function < profile->count) {
      ZxFunction *f = r->program.functions + span->function;
      profile_name(out, r, r->program.modules[f->module].id);
      fputc('\t', out);
      profile_name(out, r, f->name);
    } else {
      fputs("loaded\tfn", out);
    }
    fprintf(out, "#%u\t%s\n", span->function, span->tier);
  }
  fprintf(out, "# dropped=%" PRIu64 " incomplete=%u\n", trace->dropped, incomplete);
  if (ferror(out) || fclose(out)) {
    zx_error("cannot finish ZX module profile: %s", path);
  }
  free(trace);
}

static void write_heap_profile(const char *path, ZxHeapProfile *profile) {
  zx_profile_allocations(profile, profile->runtime);
  FILE *out = fopen(path, "w");
  if (!out) {
    zx_error("cannot create ZX heap profile: %s", path);
  }
  int n = fprintf(out,
                  "{\"schema\":1,\"allocated_objects\":%" PRIu64
                  ",\"accounted_bytes\":%" PRIu64 ",\"peak_objects\":%" PRIu64
                  ",\"end_objects\":%zu,\"collections\":%" PRIu64 ",\"gc_ns\":%" PRIu64
                  ",\"longest_gc_ns\":%" PRIu64 "}\n",
                  profile->objects, profile->bytes, profile->peak,
                  profile->runtime->heap_count - zx_runs_unused(profile->runtime),
                  profile->collections, profile->pause, profile->max_pause);
  if (fclose(out) || n < 0) {
    zx_error("cannot finish ZX heap profile: %s", path);
  }
}

static void write_profile(const char *path, ZxExecutionProfile *profile) {
  FILE *out = fopen(path, "w");
  if (!out) {
    zx_error("cannot create ZX execution profile: %s", path);
  }
  fputs("function_id\tinterpreted\tcompiled\n", out);
  for (uint32_t i = 0; i < profile->count; i++) {
    const ZxEntryCounts *counts = &profile->entries[i];
    if (counts->interpreted || counts->compiled) {
      fprintf(out, "%u\t%" PRIu64 "\t%" PRIu64 "\n", i, counts->interpreted,
              counts->compiled);
    }
  }
  fprintf(out, "loaded\t%" PRIu64 "\t%" PRIu64 "\n", profile->loaded.interpreted,
          profile->loaded.compiled);
  if (ferror(out) || fclose(out)) {
    zx_error("cannot finish ZX execution profile: %s", path);
  }
}
#endif
#ifdef _WIN32
#include "../platform/windows/host.h"
#else
#include "platform/posix/image.h"
#endif

void zx_host_prepare(ZxRuntime *);
#ifdef ZIRAN_UI
#include "ui.h"
void zx_view_prepare(ZxRuntime *);
#endif

static void print_json(ZxRuntime *runtime, ZxValue value) {
  if (value.type != ZX_VOID) {
    ZiranJsonHostResult result = ziran_json_host_write(runtime, value);
    if (result.error) {
      zx_error("cannot encode export result as JSON data: %s", result.error);
    }
    char *text = zx_to_utf8(runtime, result.value);
    puts(text);
    free(text);
  }
}

/* A page can still settle promises from its own work. */
static void drain(ZxRuntime *runtime) {
  for (;;) {
    if (zx_async_pending(runtime) && zx_async_pump(runtime)) {
      continue;
    }
#ifdef ZIRAN_POSIX_RUNNER
    double delay = zx_run_html_timers(runtime, 1);
    if (delay == 0) {
      continue;
    }
    if (delay > 0) {
      unsigned wait = zx_async_wait_us(runtime);
      usleep(delay * 1000 < wait ? (unsigned)(1000 * delay) + 1 : wait);
      continue;
    }
#endif
    int pending = zx_async_pending(runtime);
#ifdef ZIRAN_CONFIGURABLE_RUNNER
    int page = zx_run_html_active(runtime);
#else
    int page = 0;
#endif
    if (!page && (!pending || zx_async_stuck(runtime))) {
      zx_async_check_root(runtime);
      break;
    }
    if (!pending) {
      break;
    }
#ifdef _WIN32
    Sleep((zx_async_wait_us(runtime) + 999) / 1000);
#else
    usleep(zx_async_wait_us(runtime));
#endif
  }
}

#ifdef _WIN32
static int ziran_main(int argc, char **argv) {
#else
int main(int argc, char **argv) {
#endif
  ZxRuntime runtime = {0};
  const char *name = NULL, *arguments = NULL;
  int list = argc > 1 && !strcmp(argv[1], "--exports");
  if (argc > 1 && !strcmp(argv[1], "--help")) {
    puts("usage: ziran-run [--exports | --call NAME JSON_ARRAY] "
#ifdef ZIRAN_CONFIGURABLE_RUNNER
         "[--config FILE] "
#endif
#ifdef ZIRAN_POSIX_RUNNER
         "[--embed-parent WINDOW] "
#endif
         "IMAGE.zx [ARGUMENT...]");
    return 0;
  }
  if (list) {
    argc--;
    argv++;
  } else if (argc > 1 && !strcmp(argv[1], "--call")) {
    if (argc < 4) {
      zx_error("usage: ziran-run --call NAME JSON_ARRAY IMAGE.zx");
    }
    name = argv[2];
    arguments = argv[3];
    argc -= 3;
    argv += 3;
  }
#ifdef ZIRAN_POSIX_RUNNER
  const char *heap_path = getenv("ZIRAN_HEAP_PROFILE");
  ZxHeapProfile heap_profile = {.runtime = &runtime};
  const char *module_path = getenv("ZIRAN_MODULE_PROFILE");
  int modules = module_path && *module_path;
  if (modules || (heap_path && *heap_path)) {
    zx_heap_profile = &heap_profile;
  }
  const char *cpu_path = getenv("ZIRAN_CPU_PROFILE");
  if (cpu_path && *cpu_path) {
    cpu_profile_start();
  }
#endif
#ifdef ZIRAN_CONFIGURABLE_RUNNER
  RunProviders providers = zx_run_image_load(&runtime, argc, argv);
#else
  if (argc < 2) {
    zx_error("usage: ziran-run IMAGE.zx");
  }
  zx_posix_load_image(&runtime, open(argv[1], O_RDONLY), argv[1], NULL);
#endif
  ZxProgram *program = &runtime.program;
#ifdef ZIRAN_POSIX_RUNNER
  const char *jit = getenv("ZIRAN_ZX01_JIT");
#ifdef ZX_TRACE_LLVM
  ZxLoopCompiler compiler = {.runtime = &runtime};
  int report_jit = jit && !strcmp(jit, "profile");
#endif
  if (jit && *jit && strcmp(jit, "0")) {
    if (strcmp(jit, "1") && strcmp(jit, "profile")) {
      zx_error("ZIRAN_ZX01_JIT expects 0, 1 or profile");
    }
    if (providers.aot) {
      zx_error("the loop JIT requires direct ZX01 execution");
    }
#ifdef ZX_TRACE_LLVM
    zx_loop_open(&compiler);
    zx_loop_compiler = &compiler;
#else
    zx_error("the ZX01 LLVM loop JIT requires the Linux host compiler");
#endif
  }
  const char *profile_path = getenv("ZIRAN_EXECUTION_PROFILE");
  ZxExecutionProfile profile = {.runtime = &runtime, .count = program->function_count};
  int collect_entries = profile_path && *profile_path;
#ifdef __linux__
  const char *training = getenv("ZIRAN_ZX01_TRAIN");
  if (training) {
    if (!*training || !providers.aot || list) {
      zx_error("ZIRAN_ZX01_TRAIN requires a path and a running ZX01 AOT package");
    }
    if (collect_entries && !strcmp(training, profile_path)) {
      zx_error("use separate paths for ZX01 training and execution profiles");
    }
    collect_entries = 1;
  }
#endif
  if (modules) {
    if ((profile_path && !strcmp(module_path, profile_path)) ||
        (heap_path && !strcmp(module_path, heap_path)) ||
        (cpu_path && !strcmp(module_path, cpu_path))
#ifdef __linux__
        || (training && !strcmp(module_path, training))
#endif
    ) {
      zx_error("use a separate path for the ZX module profile");
    }
    profile.trace = calloc(1, sizeof *profile.trace);
    if (!profile.trace) {
      zx_error("cannot allocate ZX module profile");
    }
  }
  if (collect_entries || modules) {
    profile.entries =
        calloc(profile.count ? profile.count : 1, sizeof *profile.entries);
    if (!profile.entries) {
      zx_error("cannot allocate ZX execution profile");
    }
    zx_execution_profile = &profile;
  }
#endif
  if (list) {
    print_json(&runtime, zx_launch_exports(&runtime));
  } else {
    int view = !name && program->view >= 0;
    int (*show)(ZxRuntime *) = NULL;
    zx_host_prepare(&runtime);
#ifdef ZIRAN_UI
    zx_view_prepare(&runtime);
#ifdef ZIRAN_POSIX_RUNNER
    /* The runner's document keeps the timers and the window runs them. */
    zx_run_timers_take(&zx_ui_timers);
#endif
    show = zx_ui_run;
    /* A UI-dependent provider requires the platform exactly like a view
       function does; without a display the launch fails with a named
       error instead of running without the provider's UI. */
    if (providers.needs_view && !name) {
      view = 1;
    }
#elif defined(ZIRAN_CONFIGURABLE_RUNNER)
    // A callable export can depend on UI services without opening a window.
    if (program->view >= 0 || providers.needs_view) {
      show = zx_run_view_prepare(&runtime);
    }
#else
  if (view) {
    zx_error("this runner has no graphical host");
  }
#endif
#ifdef ZIRAN_CONFIGURABLE_RUNNER
    zx_run_providers_prepare(&runtime, providers);
#endif
#ifdef ZIRAN_PREPARE_SERVICES
    ZIRAN_PREPARE_SERVICES(&runtime, NULL);
#endif
    if (name) {
      ZiranJsonHostResult args =
          ziran_json_host_read(&runtime, zx_utf8(&runtime, arguments));
      if (args.error) {
        zx_error("invalid export argument JSON at %zu: %s", args.offset, args.error);
      }
      zx_launch_call(&runtime, zx_utf8(&runtime, name), args.value);
    } else {
      zx_start(&runtime);
    }
    if (view && show) {
      show(&runtime);
    } else {
      drain(&runtime);
      ZxValue result = zx_launch_result(&runtime);
      if (name) {
        print_json(&runtime, result);
      }
    }
  }
#ifdef ZIRAN_POSIX_RUNNER
  if (cpu_path && *cpu_path) {
    cpu_profile_finish(cpu_path);
  }
  if (zx_heap_profile) {
    zx_heap_profile = NULL;
    if (heap_path && *heap_path) {
      write_heap_profile(heap_path, &heap_profile);
    }
  }
  if (zx_execution_profile) {
    zx_execution_profile = NULL;
    if (profile_path && *profile_path) {
      write_profile(profile_path, &profile);
    }
#ifdef __linux__
    if (training && !runtime.exit_status) {
      write_training(training, &profile, providers.aot_digest);
    }
#endif
    if (modules) {
      write_module_profile(module_path, &profile);
    }
    free(profile.entries);
  }
#endif
  int status = runtime.exit_status;
#ifdef ZX_TRACE_LLVM
  if (zx_loop_compiler) {
    zx_loop_finish(&compiler);
  }
#endif
  zx_dispose(&runtime);
#ifdef ZX_TRACE_LLVM
  if (zx_loop_compiler) {
    zx_loop_compiler = NULL;
    free(compiler.output);
    zx_loop_worker_drop(compiler.worker);
    if (report_jit) {
      fprintf(stderr,
              "ZX01 LLVM JIT attempts=%u compiled=%u bytes=%u compile_ns=%" PRIu64
              " entries=%" PRIu64 " iterations=%" PRIu64 "\n",
              compiler.attempts, compiler.compiled, compiler.bytes, compiler.compile_ns,
              compiler.entries, compiler.iterations);
    }
  }
#endif
#ifdef ZIRAN_CONFIGURABLE_RUNNER
  zx_run_providers_dispose(providers);
#endif
  return status;
}

#ifdef _WIN32
#include "platform/windows/entry.h"
#endif
