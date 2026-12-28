#include <stdio.h>

static void check(unsigned start, unsigned end, unsigned divisor) {
  unsigned sum = 4294967291u, masked = 13u, remainder = 1u;
  double total = 9007199254740992.0;
  unsigned i;
  for (i = start; i < end; ++i) {
    sum += ((i * 65537u - 19u) ^ 37u) | 2u;
  }
  printf("%u %u ", i, sum);
  for (i = start; i < end; ++i) {
    masked = (masked + (i ^ 123u)) & 61423u;
  }
  for (i = start; i < end; ++i) {
    remainder += i % divisor;
  }
  for (i = start; i < end; ++i) {
    total += (double)(i % 16u) * 0.3 - 0.5;
  }
  printf("%u %u %u\n", masked, remainder, (unsigned)(total - 9007199254740992.0));
}

int main(void) {
  check(0, 0, 1);
  check(17, 48, 2);
  check(17, 49, 4);
  check(17, 50, 8);
  check(0, 4095, 32);
  check(0, 4096, 7);
  check(0, 4097, 64);
  check(4294950000u, 4294967295u, 3);
  return 0;
}
