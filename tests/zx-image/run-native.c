/* Run one image whose functions were compiled to machine code: output on
   stdout, and a nonzero status after an uncaught error or a trap. */
#include "zx/image.h"
#include "zx/runtime.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

void zx_native_bind(ZxRuntime *);

int main(int argc, char **argv) {
  FILE *file = argc == 2 ? fopen(argv[1], "rb") : NULL;
  if (!file || fseek(file, 0, SEEK_END)) {
    fprintf(stderr, "usage: run-native IMAGE\n");
    return 2;
  }
  size_t size = (size_t)ftell(file);
  unsigned char *bytes = malloc(size);
  rewind(file);
  if (!bytes || fread(bytes, 1, size, file) != size) {
    return 2;
  }
  fclose(file);
  ZxRuntime runtime = {0};
  zx_load(&runtime, bytes, size);
  zx_native_bind(&runtime);
  zx_start(&runtime);
  while (zx_async_pending(&runtime)) {
    if (!zx_async_pump(&runtime)) {
      double wait = zx_async_delay_ms(&runtime, 20);
      nanosleep(&(struct timespec){0, wait > 0 ? (long)(wait * 1e6) : 0}, NULL);
    }
  }
  zx_dispose(&runtime);
  free(bytes);
  return 0;
}
