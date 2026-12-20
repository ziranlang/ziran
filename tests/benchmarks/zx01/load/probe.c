/* Linux process measurements. Each invocation owns one mapping and runtime. */
#include "platform/posix/image.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

void zx_host_prepare(ZxRuntime *);

static int64_t now(void) {
  struct timespec t;
  if (clock_gettime(CLOCK_MONOTONIC, &t)) {
    exit(2);
  }
  return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

static long peak_kib(void) {
  FILE *file = fopen("/proc/self/status", "r");
  char line[256];
  long kib = 0;
  if (!file) {
    exit(2);
  }
  while (fgets(line, sizeof line, file)) {
    if (sscanf(line, "VmHWM: %ld kB", &kib) == 1) {
      break;
    }
  }
  fclose(file);
  if (kib <= 0) {
    exit(2);
  }
  return kib;
}

int main(int argc, char **argv) {
  if (argc != 4) {
    return 2;
  }
  ZxRuntime runtime = {0};
  int resident = !strcmp(argv[2], "resident");
  int run = !strcmp(argv[3], "run");
  if ((!resident && strcmp(argv[2], "eager")) || (!run && strcmp(argv[3], "load"))) {
    return 2;
  }
  size_t size = 0;
  void *mapping = NULL;
  int64_t start = now();
  int fd = open(argv[1], O_RDONLY);
  if (resident) {
    mapping = zx_posix_map_file(fd, argv[1], &size);
    zx_load_resident(&runtime, mapping, size, NULL);
  } else {
    zx_posix_load_image(&runtime, fd, argv[1], NULL);
  }
  int64_t loaded = now();
  if (run) {
    zx_host_prepare(&runtime);
    zx_start(&runtime);
    if (fflush(stdout)) {
      return 2;
    }
  }
  int64_t ready = now();
  fprintf(stderr, "%" PRId64 " %" PRId64 " %ld\n", loaded - start, ready - loaded,
          peak_kib());
  zx_dispose(&runtime);
  if (mapping && munmap(mapping, size)) {
    return 2;
  }
  return 0;
}
