/* Exercise the actual arena allocator, not a duplicated layout or model. */
#include "../../../../src/compiler/core/arena.c"
#include <stddef.h>
#include <stdio.h>

_Noreturn void zx_error(const char *message, ...) {
  (void)message;
  abort();
}

__attribute__((noipa)) static int fixture_phase(FILE *output) {
  Arena empty = {0}, arena = {0};
  source_free(&empty);
  size_t sizes[] = {1, 17, 65504, 1, 70000, 0, 1048592};
  for (size_t i = 0; i < sizeof sizes / sizeof *sizes; i++) {
    unsigned char *p = source_alloc(&arena, sizes[i]);
    if (sizes[i]) {
      p[0] = 1;
      p[sizes[i] - 1] = 2;
    }
  }
  source_free(&arena);
  fputs("ok\n", output);
  return 0;
}

int main(int argc, char **argv) {
  if (argc == 2 && !strcmp(argv[1], "--layout")) {
    printf("{\"arena_head\":%zu,\"header\":%zu,\"align\":%zu}\n",
           offsetof(Arena, allocations), sizeof(Allocation), _Alignof(max_align_t));
    return 0;
  }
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
