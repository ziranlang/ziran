/* Runs the object cache of Windows builds on its own, for tests/windows/objects.py:
 *   FOLDER SCRATCH HEADER HEADER_SOURCE GCC ARGUMENT...
 * The object of DIRECTORY/NAME.c stays at FOLDER/NAME.o. */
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
  if (argc < 6) {
    return 2;
  }
  static Build names;
  pthread_mutex_init(&names.lock, NULL);
  const char *folder = joined(&names, argv[1], "/", "");
  const char **objects = calloc((size_t)argc, sizeof *objects);
  for (int i = 5; i < argc; i++) {
    size_t length = strlen(argv[i]);
    if (length > 2 && !strcmp(argv[i] + length - 2, ".c")) {
      char *name = joined(&names, folder, strrchr(argv[i], '/') + 1, "");
      name[strlen(name) - 1] = 'o';
      objects[i - 5] = name;
    }
  }
  const char *header = *argv[3] ? argv[3] : NULL;
  WindowsBuild plan = {.scratch = argv[2],
                       .header = header,
                       .header_source = *argv[4] ? argv[4] : NULL,
                       .kept_header =
                           header ? joined(&names, folder, "services.h", "") : NULL,
                       .objects = objects,
                       .arguments = (const char *const *)argv + 5,
                       .count = (size_t)argc - 5};
  windows_objects_build(&plan);
  free(objects);
  source_free(&names.arena);
  return 0;
}

#include "platform/windows/entry.h"
