/* ZX01 defines INT32_MIN / -1 as INT32_MIN with zero remainder. This is a
 * guest probe, not a native C99 oracle; run.py computes independent answers. */
#include <stdint.h>
#include <stdio.h>

static int32_t divide(int32_t x, int32_t y) {
  return x / y;
}

static int32_t signed_remainder(int32_t x, int32_t y) {
  return x % y;
}

int main(void) {
  int32_t values[] = {-2147483647 - 1, -2147483647, -65537, -3, -1, 0, 1, 3,
                      65537,           2147483647};
  unsigned count = sizeof values / sizeof values[0];
  for (unsigned i = 0; i < count; ++i) {
    for (unsigned j = 0; j < count; ++j) {
      int32_t x = values[i], y = values[j];
      if (y) {
        printf("%d %d %d %d\n", x, y, divide(x, y), signed_remainder(x, y));
      }
    }
  }
  uint32_t state = 0x80000000u;
  for (unsigned i = 0; i < 1000; ++i) {
    state = state * 1664525u + 1013904223u;
    int32_t x = (int32_t)state;
    state = state * 1664525u + 1013904223u;
    int32_t y = (int32_t)(state | 1u);
    printf("%d %d %d %d\n", x, y, divide(x, y), signed_remainder(x, y));
  }
  return 0;
}
