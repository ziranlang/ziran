#include <stdint.h>
#include <stdio.h>

static volatile uint32_t state = 37;

static __attribute__((noinline)) void fixture_leaf(void) {
  for (unsigned i = 0; i < 240000000; i++) {
    state = state * 1664525u + 1013904223u;
  }
}

static __attribute__((noinline)) void fixture_middle(void) {
  fixture_leaf();
  state ^= 17;
}

int main(int argc, char **argv) {
  if (argc != 2) {
    return 1;
  }
  fixture_middle();
  FILE *out = fopen(argv[1], "wx");
  if (!out) {
    return 2;
  }
  fprintf(out, "%u\n", state);
  return fclose(out) != 0;
}
