#include "launch.h"
#include "json.h"
#include <stdlib.h>
#include <string.h>
#ifdef ZIRAN_POSIX_RUNNER
#include "runner.h"
#include "ui/html/dom.h"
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
    char *text = zx_to_utf8(runtime, zx_json_stringify(runtime, value));
    puts(text);
    free(text);
  }
}

static void drain(ZxRuntime *runtime) {
  for (;;) {
    if (zx_async_pending(runtime) && zx_async_pump(runtime)) {
      continue;
    }
#ifdef ZIRAN_POSIX_RUNNER
    double delay = html_dom_pump(runtime);
    if (delay == 0) {
      continue;
    }
    if (delay > 0) {
      unsigned wait = zx_async_wait_us(runtime);
      usleep(delay * 1000 < wait ? (unsigned)(1000 * delay) + 1 : wait);
      continue;
    }
#endif
    if (!zx_async_pending(runtime)) {
      break;
    }
#ifdef _WIN32
    Sleep((zx_async_wait_us(runtime) + 999) / 1000);
#else
    usleep(zx_async_wait_us(runtime));
#endif
  }
}

int main(int argc, char **argv) {
  ZxRuntime runtime = {0};
  const char *name = NULL, *arguments = NULL;
  int list = argc > 1 && !strcmp(argv[1], "--exports");
  if (argc > 1 && !strcmp(argv[1], "--help")) {
    puts("usage: ziran-run [--exports | --call NAME JSON_ARRAY] "
#ifdef ZIRAN_POSIX_RUNNER
         "[--config FILE] [--embed-parent WINDOW] "
#endif
         "IMAGE.zx [ARGUMENT...]");
    return 0;
  }
  if (list) {
    argc--;
    argv++;
  } else if (argc > 1 && !strcmp(argv[1], "--call")) {
    if (argc < 5) {
      zx_error("usage: ziran-run --call NAME JSON_ARRAY IMAGE.zx");
    }
    name = argv[2];
    arguments = argv[3];
    argc -= 3;
    argv += 3;
  }
#ifdef ZIRAN_POSIX_RUNNER
  RunProviders providers = zx_run_image_load(&runtime, argc, argv);
#else
  if (argc < 2) {
    zx_error("usage: ziran-run IMAGE.zx");
  }
#ifdef _WIN32
  size_t length;
  const void *image = zx_windows_map_file(argv[1], &length);
  if (!image) {
    zx_error("cannot open %s", argv[1]);
  }
  zx_load(&runtime, image, length);
  UnmapViewOfFile(image);
#else
  zx_posix_load_image(&runtime, open(argv[1], O_RDONLY), argv[1], NULL);
#endif
#endif
  ZxProgram *program = &runtime.program;
  if (list) {
    print_json(&runtime, zx_launch_exports(&runtime));
  } else {
    int view = !name && program->view >= 0;
    int (*show)(ZxRuntime *) = NULL;
    zx_host_prepare(&runtime);
#ifdef _WIN32
    void zx_runner_register(ZxRuntime *, void *);
    zx_runner_register(&runtime, NULL);
#endif
#ifdef ZIRAN_UI
    zx_view_prepare(&runtime);
    show = zx_ui_run;
#elif defined(ZIRAN_POSIX_RUNNER)
    // A callable export can depend on UI services without opening a window.
    if (program->view >= 0 || providers.needs_view) {
      show = zx_run_view_prepare(&runtime);
    }
#else
    if (view) {
      zx_error("this runner has no graphical host");
    }
#endif
#ifdef ZIRAN_POSIX_RUNNER
    zx_run_providers_prepare(&runtime, providers);
#endif
#ifdef ZIRAN_PREPARE_SERVICES
    ZIRAN_PREPARE_SERVICES(&runtime, NULL);
#endif
    if (name) {
      ZxValue args = zx_json_parse(&runtime, zx_utf8(&runtime, arguments), 0);
      zx_launch_call(&runtime, zx_utf8(&runtime, name), args);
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
  int status = runtime.exit_status;
  zx_dispose(&runtime);
#ifdef ZIRAN_POSIX_RUNNER
  zx_run_providers_dispose(providers);
#endif
  return status;
}
