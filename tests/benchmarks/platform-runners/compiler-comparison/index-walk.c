/* Follow a cyclic permutation. Every lookup depends on the preceding word. */
#include <stdint.h>
#include <stdio.h>

int main(void) {
  uint32_t next[1024];
  for (unsigned i = 0; i < 1024; i++) {
    next[i] = (i * 109u + 89u) & 1023u;
  }
  uint32_t at = 17, sum = 0;
  for (unsigned i = 0; i < 10000000; i++) {
    at = next[at];
    sum = (sum ^ at) * 33u;
  }
  printf("%u %u\n", at, sum);
  return 0;
}
