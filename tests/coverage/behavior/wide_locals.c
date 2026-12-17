/* Run the same arithmetic with the host C compiler and all ZX backends. */
#include <stdint.h>
#ifdef REFERENCE
#include <stdio.h>
#else
#include <zx.h>
#endif

static void emit(uint32_t word) {
#ifdef REFERENCE
  printf("%u\n", word);
#else
  zxv_print(zx(word));
#endif
}

static void pair(uint64_t value) {
  emit((uint32_t)(value >> 32));
  emit((uint32_t)value);
}

static uint64_t rotate(uint64_t value, unsigned bits) {
  return (value << bits) | (value >> (64 - bits));
}

static void adjust(uint64_t *address) {
  *address += 0x100000001ull;
}

static uint64_t sequence(uint64_t seed, unsigned count) {
  uint64_t a = seed, b = ~seed;
  for (unsigned i = 0; i < count; ++i) {
    uint64_t previous = a++;
    a = (i & 1) ? b : rotate(a, i % 63 + 1);
    b = previous * 0x123456789abcdef1ull + a;
    if (i % 3 == 0) {
      uint64_t swap = a;
      a = b;
      b = swap;
    } else {
      uint64_t mask = 0xfedcba9876543210ull;
      a ^= b & mask;
    }
  }
  return a ^ b;
}

int main(void) {
  uint64_t x = 0xffffffffull, y = 0;
  pair(x++);
  pair(++x);
  pair(y = x * x);
  pair(x--);
  uint64_t memory = y;
  adjust(&memory);
  pair(y);
  pair(memory);
  /* A whole word shift must preserve the sign and evaluate the input once. */
  uint64_t bits = 0x800000017fffffffull;
  pair(bits++ << 32);
  pair(bits);
  pair(bits >> 32ull);
  int64_t positive = (int64_t)(~bits);
  pair((uint64_t)(-positive >> 32));
  pair((uint64_t)(positive >> 32));
  for (unsigned i = 0; i < 12; ++i) {
    uint64_t v = sequence(y + i, 13 * i + 1);
    pair(v);
    pair(v / 0x100000007ull);
    pair(v % 0x100000007ull);
    int64_t signed_value = -(int64_t)(v & 0x3fffffffffffffffull);
    pair((uint64_t)(signed_value / 17));
    pair((uint64_t)(signed_value % 17));
  }
  return 0;
}
