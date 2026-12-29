#include <stdint.h>
#include <stdio.h>

static uint16_t words[32768];
static int16_t offsets[32768];

int main(void) {
  for (unsigned i = 0; i < 32768; i++) {
    words[i] = (uint16_t)(i * 40503u);
    offsets[i] = (int16_t)((int)(i * 2) - 32768);
  }
  uint32_t a = 1, b = 7;
  for (unsigned j = 0; j < 512; j++) {
    for (unsigned i = 0; i < 32768; i++) {
      a = (a ^ words[i]) * 16777619u;
      b = (b ^ (uint32_t)offsets[i]) * 33u;
    }
  }
  printf("%u %u\n", a, b);
  return 0;
}
