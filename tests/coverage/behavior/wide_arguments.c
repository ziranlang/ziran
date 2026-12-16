#include <stdint.h>
#ifdef REFERENCE
#include <stdio.h>
#else
#include <zx.h>
#endif

static void emit(uint32_t x) {
#ifdef REFERENCE
  printf("%u\n", x);
#else
  zxv_print(zx(x));
#endif
}

static unsigned calls;

static uint64_t next(uint64_t value) {
  ++calls;
  return value + 0x100000001ull;
}

static uint32_t fold(uint64_t left, uint32_t shift, int64_t right, unsigned bias) {
  left += (uint64_t)right;
  right = (int64_t)(left ^ ((uint64_t)bias << 40));
  return (uint32_t)((left >> shift) ^ ((uint64_t)right >> 32) ^ bias);
}

static uint64_t recurse(uint64_t x, unsigned count) {
  if (!count) {
    return x;
  }
  return recurse((x >> 9) ^ (x << 17), count - 1);
}

static uint32_t escaped(uint64_t x) {
  return (uint32_t)(x ^ (x >> 32));
}

static uint32_t (*callback)(uint64_t) = escaped;

static uint32_t local_pointer(uint64_t x) {
  return (uint32_t)(x >> 33);
}

static uint32_t addressable(uint64_t x) {
  uint64_t *p = &x;
  *p += 1;
  return (uint32_t)(x >> 32);
}

uint32_t visible(uint64_t x) {
  return (uint32_t)(x >> 24);
}

int main(void) {
  uint64_t x = 0xffffffffull;
  for (unsigned i = 0; i < 32; ++i) {
    int64_t signed_value = -(int64_t)(0x100000000ull + i);
    emit(fold(next(x), i, signed_value, i + 1));
    emit(fold(x, 31 - i, i & 1 ? -3 : 4, (unsigned)(x >> 32)));
    uint64_t r = recurse(x, 1 + i % 4);
    emit((uint32_t)r);
    emit((uint32_t)(r >> 32));
    emit(escaped(x));
    emit(callback(x));
    uint32_t (*fn)(uint64_t) = i & 1 ? escaped : local_pointer;
    emit(fn(x));
    emit(local_pointer(x));
    emit(addressable(x));
    emit(visible(x));
    x = x * 0x100000001b3ull + i;
  }
  emit(calls);
  return 0;
}
