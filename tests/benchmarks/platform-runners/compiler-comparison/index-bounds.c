/* Bounds from both memory and registers, including wrapped indices. */
#include <stdint.h>
#include <stdio.h>

int main(void) {
  uint32_t limits[256];
  for (uint32_t i = 0; i < 256; ++i) {
    limits[i] = (i * 119u + 51u) & 255u;
  }
  uint32_t x = 7, sum = 0;
  for (uint32_t i = 0; i < 5000000; ++i) {
    x = x * 1664525u + 1013904223u;
    uint32_t index = (x >> 24) - 1;
    if (index + 1 < limits[x & 255]) {
      sum += x;
    }
    if (index + 2 < ((x >> 13) & 255)) {
      sum ^= i;
    }
  }
  printf("%u\n", sum);
  return 0;
}
