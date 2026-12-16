/* Exercise the same packed, mutable storage through word and byte pointers. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static uint32_t rotate(uint32_t value, unsigned count) {
  unsigned n = count & 31u;
  return (value << n) | (value >> ((32u - n) & 31u));
}

static void edit(unsigned char *p, unsigned index, unsigned value) {
  p[index] = (unsigned char)value;
}

static uint32_t scan(uint32_t *words, unsigned char *bytes, unsigned count) {
  uint32_t hash = 0x80000000u;
  for (unsigned i = 0; i < count; i++) {
    unsigned index = (i * 17u) & 1023u;
    unsigned word = index >> 2;
    uint32_t before = words[word];
    edit(bytes, index, i + (hash >> 24));
    hash = rotate(hash ^ before ^ words[word], i);
    words[word] = hash + 0xffffffffu;
    hash ^= (uint32_t)bytes[index];
  }
  return hash;
}

uint32_t checksum(unsigned count) {
  uint32_t *words = calloc(256, sizeof(uint32_t));
  if (!words) {
    abort();
  }
  unsigned char *bytes = (unsigned char *)words;
  words[255] = 0x807fff01u;
  uint32_t result = scan(words, bytes, count);
  result ^= words[0] ^ words[255];
  free(words);
  return result;
}

int main(void) {
  uint32_t limits[] = {0, 1, 0x7fffffffu, 0x80000000u, 0xfffffffeu, 0xffffffffu};
  for (unsigned i = 0; i < 6; i++) {
    uint32_t u = limits[i];
    int32_t s = (int32_t)u;
    printf("%u %d %u %d %u\n", u, s, u >> 31, s >> 31, rotate(u + 1u, 31));
  }
  printf("%u\n", checksum(0));
  printf("%u\n", checksum(60000));
  return 0;
}
