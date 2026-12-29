/* Measure the indexed loader independently of disk I/O and app execution. */
#define _POSIX_C_SOURCE 200809L
#include "zx/image.h"
#include "zx/launch.h"
#include "wire.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static double cpu_ms(void) {
  struct timespec t;
  assert(!clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t));
  return 1000.0 * t.tv_sec + t.tv_nsec / 1e6;
}

int main(int argc, char **argv) {
  FILE *file = argc == 2 ? fopen(argv[1], "rb") : NULL;
  assert(file && !fseek(file, 0, SEEK_END));
  long length = ftell(file);
  assert(length >= 20 && !fseek(file, 0, SEEK_SET));
  unsigned char *data = malloc(length);
  assert(data && fread(data, 1, length, file) == (size_t)length);
  fclose(file);
  uint32_t count = zx_image_word(data + 16);
  printf("{\"texts\":%u,\"samples_ms\":[", count);
  for (int round = 0; round <= 15; round++) {
    ZxRuntime runtime = {0};
    double start = cpu_ms();
    zx_load_indexed_providers(&runtime, data, length);
    double elapsed = cpu_ms() - start;
    assert(runtime.program.string_count >= count);
    size_t at = 20;
    for (uint32_t i = 0; i < count; i++) {
      uint32_t tag = zx_image_word(data + at), width = 1 + (tag & 1);
      at += 4;
      const ZxHeap *h = runtime.program.strings[i].heap;
      assert(h && h->length == tag >> 1);
      for (size_t k = 0; k < h->length; k++, at += width) {
        assert(at + width <= (size_t)length);
        assert(h->text[k] == data[at] + (width == 2 ? data[at + 1] * 256u : 0));
      }
      at = (at + 3) & ~(size_t)3;
    }
    zx_dispose(&runtime);
    if (round) {
      printf("%s%.5f", round == 1 ? "" : ",", elapsed);
    }
  }
  puts("]}");
  free(data);
  return 0;
}
