#include <stdio.h>

typedef unsigned (*Operation)(unsigned, unsigned);

static unsigned add(unsigned a, unsigned b) {
  return a + 5 * b;
}

static unsigned mix(unsigned a, unsigned b) {
  return (a ^ b) * 13;
}

static unsigned sub(unsigned a, unsigned b) {
  return a * 7 - b;
}

static unsigned rotate(unsigned a, unsigned b) {
  return ((a << 9) | (a >> 23)) ^ b;
}

static Operation operations[] = {add, mix, sub, rotate};
static unsigned state[] = {0x13572468, 0x87654321, 0xabcdef01, 0x31415926};

static unsigned apply(unsigned slot, unsigned value) {
  unsigned result = operations[slot](state[slot], value);
  state[slot] = result + 37;
  return result ^ (value * 17);
}

int main(void) {
  unsigned x = getchar();
  unsigned shift = (getchar() & 3) * 8;
  unsigned a = x & 3;
  unsigned b = (x >> 2) & 3;
  unsigned first = apply(a, x);
  operations[b] = operations[(a + 1) & 3];
  unsigned second = apply(b, first);
  return ((second + state[a] + first) >> shift) & 255;
}
