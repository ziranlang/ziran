#include <stdio.h>
volatile unsigned long long seed = 17;
int main(void) {
  unsigned long long x = seed;
  for (unsigned i = 0; i < 5000000; ++i) {
    x = (x ^ (x >> 29)) * 0x100000001b3ULL;
    x = (x + 0x1234567800000001ULL) ^ (x << 19);
  }
  printf("%u %u\n", (unsigned)x, (unsigned)(x >> 32));
  return 0;
}
