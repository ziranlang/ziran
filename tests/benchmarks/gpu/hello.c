#include <stdio.h>

static unsigned mix(unsigned value) {
  value ^= value >> 16;
  value *= 0x45d9f3bu;
  return value ^ value >> 16;
}

int main(void) {
  unsigned sum = 0;
  for (unsigned i = 0; i < 1000; i++) {
    sum += mix(i);
  }
  printf("%u\n", sum);
  return 0;
}
