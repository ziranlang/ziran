#include <stdint.h>
#ifdef REFERENCE
#include <stdio.h>
#else
#include <zx.h>
#endif

static unsigned calls;
static uint32_t words[] = {0xffffffffu, 0x8111ffffu, 7u, 0x12345678u};

static void emit(uint32_t x) {
#ifdef REFERENCE
  printf("%u\n", x);
#else
  zxv_print(zx(x));
#endif
}

static void pair(uint64_t x) {
  emit((uint32_t)(x >> 32));
  emit((uint32_t)x);
}

static unsigned next(unsigned x) {
  ++calls;
  return x;
}

static uint64_t combine(unsigned high, unsigned low) {
  return ((uint64_t)high << 32) | low;
}

static uint64_t increment_copy(unsigned x) {
  return (uint64_t)++x << 32;
}

static uint64_t read_pair(unsigned i) {
  return (uint64_t)words[i] | ((uint64_t)words[i + 1] << 32);
}

static uint64_t select_pair(unsigned x, unsigned y) {
  return ((uint64_t)(x ? next(x) : y) << 32) | x;
}

static int64_t sign_extend(int8_t x) {
  return x;
}

static uint64_t unused(unsigned ignored) {
  return 0xdeadbeef01234567ull;
}

static uint64_t recursive(unsigned x) {
  return x ? recursive(x - 1) + 0x100000001ull : 3;
}

static uint64_t bump(unsigned *p) {
  return ++*p;
}

static uint64_t addressable(unsigned x) {
  return bump(&x);
}

static uint64_t indirect(uint64_t (*fn)(unsigned, unsigned), unsigned a, unsigned b) {
  return fn(a, b);
}

int main(void) {
  unsigned position = 0;
  uint64_t first = read_pair(position++);
  uint64_t second = read_pair(position++);
  pair(first);
  pair(second);
  emit(position);
  pair(unused(next(9)));
  pair(addressable(position));
  emit(position);
  pair(increment_copy(position));
  emit(position);
  pair(combine((unsigned)combine(42, next(17)), position));
  pair(recursive(13));
  for (unsigned i = 0; i < 32; ++i) {
    unsigned x = (i * 0x10000001u) ^ 0xfedcba98u;
    unsigned y = x ^ 0x80000001u;
    pair(combine(next(x), y));
    pair(indirect(combine, x, y));
    pair(select_pair(i, y));
    pair((uint64_t)sign_extend((int)i - 17));
    uint64_t local = combine(x, y) + combine(y, x);
    pair(local ^ read_pair(i % 3));
  }
  emit(calls);
  return 0;
}
