#include "../../../../src/compiler/core/source.h"
#include <stdio.h>
#include <stdlib.h>

_Noreturn void zx_error(const char *message, ...) {
  (void)message;
  abort();
}

__attribute__((noipa)) static int fixture_phase(FILE *output) {
  Arena empty = {0}, arena = {0};
  source_free(&empty);
  source_alloc(&arena, 1);
  source_free(&arena);
  size_t sizes[] = {1, 17, 65504, 1, 70000, 0, 1048592};
  for (size_t i = 0; i < sizeof sizes / sizeof *sizes; i++) {
    unsigned char *p = source_alloc(&arena, sizes[i]);
    if (sizes[i]) {
      p[0] = 1;
      p[sizes[i] - 1] = 2;
    }
  }
  /* arena.c's internal source_alloc reference bypasses --wrap: quantify it. */
  char *text = source_text(&arena, "fixture", 7);
  if (text[7] != 0) {
    return 3;
  }
  source_free(&arena);
  source_alloc(&arena, 17);
  source_free(&arena);
  fputs("ok\n", output);
  return 0;
}

int main(int argc, char **argv) {
  if (argc != 2) {
    return 2;
  }
  FILE *output = fopen(argv[1], "w");
  if (!output) {
    return 3;
  }
  int result = fixture_phase(output);
  return fclose(output) ? 4 : result;
}
