/* Matched Uxntal workload: all state wraps to unsigned 16 bits. */
#include <stdio.h>

#ifndef BENCH_ROUNDS
#define BENCH_ROUNDS 60000u
#endif

static void hex(unsigned value) {
  const char *digits = "0123456789abcdef";
  for (int shift = 12; shift >= 0; shift -= 4) {
    putchar(digits[(value >> shift) & 15u]);
  }
}

int main(void) {
  unsigned x = 1, sum = 0;
  for (unsigned i = 0; i < BENCH_ROUNDS; i++) {
    x = (x ^ (x << 7)) & 65535u;
    x = (x ^ (x >> 9)) & 65535u;
    x = (x ^ (x << 8)) & 65535u;
    sum = (sum + x + i) & 65535u;
  }
  hex(x);
  hex(sum);
  putchar(10);
  return 0;
}
