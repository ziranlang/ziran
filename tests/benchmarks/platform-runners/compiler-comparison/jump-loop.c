#include <stdio.h>

int main(void) {
  unsigned x = 3;
  for (unsigned i = 0; i < 8000000; i++) {
    x = x * 1664525u + 1013904223u;
    if (x & 128) x ^= i;
    if (x & 32) x += i;
    if (x & 8) x -= i;
  }
  printf("%u\n", x);
  return 0;
}
