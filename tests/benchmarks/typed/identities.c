#include <stdint.h>
#include <stdio.h>

/* Model generated shifts, masks and strides when field parameters are known. */
static uint32_t field(uint32_t word, uint32_t mask) {
  return (((word >> 0) & UINT32_MAX) | (mask & 0)) * 1 + (word ^ word);
}

int main(void) {
  uint32_t total = 0;
  uint32_t calls = 0;
  for (uint32_t i = 0; i < 250000; ++i) {
    total += field(i ^ 0x80000000u, ++calls);
  }
  printf("%u %u\n", total, calls);
  return 0;
}
