#include "wire.h"
#include <stdio.h>

/* Size and write large literals, including unaligned records and a wide
 * unit at either end. The checksum reads every byte of each final record. */
static uint16_t units[65536];
static unsigned char data[2 * 65536 + 8];

int main(void) {
  uint32_t sum = 0;
  for (unsigned i = 0; i < 65536; i++) {
    units[i] = i & 127;
  }
  for (unsigned pass = 0; pass < 3; pass++) {
    uint32_t length = 65536 - pass;
    unsigned char *dst = data + pass;
    if (pass) {
      units[pass == 1 ? 0 : length - 1] = 0xd800;
    }
    size_t size = 0;
    for (unsigned j = 0; j < (pass ? 10u : 80u); j++) {
      units[17] = (uint16_t)j;
      size = zx01_encode_text(NULL, 0, units, length);
      if (!size || zx01_encode_text(dst, size, units, length) != size) {
        return 1;
      }
      sum += dst[4 + (pass ? 34 : 17)];
    }
    for (size_t j = 0; j < size; j++) {
      sum = sum * 33u + dst[j];
    }
    units[0] = 0;
  }
  printf("%u\n", sum);
  return 0;
}
