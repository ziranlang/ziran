#include <stdio.h>

static unsigned words[] = {0x13579bdf, 0x2468ace0, 0x81234567, 0xdeadbeef,
                           0x31415926, 0xabcdef01, 0x76543210, 0xfedcba98};

unsigned fold(unsigned a, unsigned b, unsigned c, unsigned d, unsigned e, unsigned f,
              unsigned g, unsigned h, unsigned i, unsigned j, unsigned k, unsigned l) {
  return (a + 3 * b + 5 * c + 7 * d + 11 * e + 13 * f) ^
         (17 * g + 19 * h + 23 * i + 29 * j + 31 * k + 37 * l);
}

unsigned update(unsigned *p, unsigned x) {
  unsigned before = *p;
  *p = fold(words[0], words[1], words[2], words[3], words[4], words[5], words[6],
            words[7], x, before, x * x, before ^ x);
  return before + *p;
}

int main(void) {
  unsigned x = getchar();
  unsigned shift = (getchar() & 3) * 8;
  unsigned first = update(words + (x & 7), x);
  unsigned second = update(words + ((x >> 3) & 7), x + 1);
  return ((first ^ second ^ words[x & 7]) >> shift) & 255;
}
