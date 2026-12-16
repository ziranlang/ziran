#include <stdint.h>
#ifdef REFERENCE
#include <stdio.h>
#else
#include <zx.h>
#endif

static void pair(uint64_t x) {
#ifdef REFERENCE
  printf("%u\n%u\n", (uint32_t)(x >> 32), (uint32_t)x);
#else
  zxv_print(zx((uint32_t)(x >> 32)));
  zxv_print(zx((uint32_t)x));
#endif
}

static uint64_t mix(uint64_t x, unsigned n) {
  return (x << 11) ^ (x >> 53) ^ ((uint64_t)n << 32);
}

static uint64_t nested(uint64_t x, unsigned n) {
  return mix(mix(x, n), n + 1) + mix(~x, n - 1);
}

static int64_t signed_word(int64_t x) {
  return x >> 9;
}

static uint64_t recurse(uint64_t x, unsigned n) {
  if (!n) {
    return x;
  }
  return mix(x, n) + recurse(mix(~x, n), n - 1);
}

static uint64_t escaped(uint64_t x) {
  return x + 0x100000001ull;
}

static uint64_t (*callback)(uint64_t) = escaped;

static uint64_t local(uint64_t x) {
  return ~x;
}

static uint64_t vol(volatile uint64_t x) {
  return x + 1;
}

static uint64_t variadic(uint64_t x, ...) {
  return x ^ 0xffffffff00000000ull;
}

uint64_t visible(uint64_t x) {
  return x + 0x8000000000000000ull;
}

int main(void) {
  uint64_t x = 0x80000000ffffffffull;
  for (unsigned i = 0; i < 32; ++i) {
    pair(mix(x, i) ^ mix(~x, i + 1));
    pair(nested(x, i));
    pair((uint64_t)signed_word(-(int64_t)(0xffffffffull + i)));
    pair(recurse(x, i % 5));
    pair(escaped(x));
    pair(callback(x));
    pair(local(x));
    uint64_t (*fn)(uint64_t) = i & 1 ? local : escaped;
    pair(fn(x));
    pair(vol(x));
    pair(variadic(x, i));
    pair(visible(mix(x, i)));
    x = x * 0x100000001b3ull + i;
  }
  return 0;
}
