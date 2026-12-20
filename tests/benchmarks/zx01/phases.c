/* Synchronous fixtures only. Compare stdout against zx-core before timing. */
#include "platform/posix/image.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

void zx_host_prepare(ZxRuntime *);

static int64_t now(void) {
  struct timespec t;
  if (clock_gettime(CLOCK_MONOTONIC, &t)) {
    exit(2);
  }
  return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}

int main(int argc, char **argv) {
  if (argc != 2) {
    return 2;
  }
  ZxRuntime runtime = {0};
  int64_t start = now();
  zx_posix_load_image(&runtime, open(argv[1], O_RDONLY), argv[1], NULL);
  int64_t loaded = now();
  if (runtime.program.view < 0) {
    zx_host_prepare(&runtime);
    zx_start(&runtime);
    if (fflush(stdout)) {
      return 2;
    }
  }
  int64_t ready = now();
  fprintf(stderr, "%" PRId64 " %" PRId64 " %" PRId64 "\n", start, loaded, ready);
  zx_dispose(&runtime);
  return 0;
}
