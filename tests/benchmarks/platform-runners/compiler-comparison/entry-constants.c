#include <stdio.h>

static unsigned mix(unsigned a, unsigned b, unsigned c) {
  if (a & 8u) {
    b += 37u;
  } else {
    c ^= 43u;
  }
  return (a * 33u + b) ^ (c * 17u + 13u);
}

int main(void) {
  unsigned x = 32;
  for (unsigned i = 0; i < 5000000; i++) {
    x = mix(x, i, x);
    x = mix(i, x, x + 1);
  }
  printf("%u\n", x);
  return 0;
}
