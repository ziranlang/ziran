/* Runs the object cache of Windows builds on its own, for tests/windows/objects.py:
 *   build CACHE SCRATCH HEADER HEADER_SOURCE GCC ARGUMENT...
 *   trim CACHE HIGH LOW SECONDS */
#define ziran_main objects_main
#include "compiler/driver/windows_objects.c"
#include <stdarg.h>

_Noreturn void zx_error(const char *format, ...) {
  va_list values;
  va_start(values, format);
  fputs("ziran: ", stderr);
  vfprintf(stderr, format, values);
  fputc('\n', stderr);
  exit(1);
}

static int objects_main(int argc, char **argv) {
  if (argc > 6 && !strcmp(argv[1], "build")) {
    WindowsBuild plan = {.cache = argv[2],
                         .scratch = argv[3],
                         .header = *argv[4] ? argv[4] : NULL,
                         .header_source = *argv[5] ? argv[5] : NULL,
                         .arguments = (const char *const *)argv + 6,
                         .count = (size_t)argc - 6};
    windows_objects_build(&plan);
    return 0;
  }
  if (argc == 6 && !strcmp(argv[1], "trim")) {
    static Build build;
    WindowsBuild plan = {.cache = argv[2]};
    build.plan = &plan;
    pthread_mutex_init(&build.lock, NULL);
    remove_old(&build, strtoull(argv[3], NULL, 10), strtoull(argv[4], NULL, 10),
               strtoll(argv[5], NULL, 10) * 1000000000);
    return 0;
  }
  return 2;
}

#include "platform/windows/entry.h"
