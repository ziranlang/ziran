/* C memory in functions that also hold program values, which are compiled
 * apart from purely numeric ones: every width, sign, alignment and rounding. */
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <zx.h>

struct mixed {
  int8_t s8;
  uint8_t u8;
  int16_t s16;
  uint16_t u16;
  int32_t s32;
  uint32_t u32;
  int64_t s64;
  uint64_t u64;
  float f32;
  double f64;
  char *text;
};

static zx_value fill(struct mixed *m, zx_value value) {
  double x = zx_number(value);
  m->s8 = (int8_t)(int)x;
  m->u8 = (uint8_t)(int)x;
  m->s16 = (int16_t)((int)x * 257);
  m->u16 = (uint16_t)((int)x * 257);
  m->s32 = (int)x * 16843009;
  m->u32 = (uint32_t)((int)x * 16843009);
  m->s64 = (int64_t)x * 72340172838076673;
  m->u64 = (uint64_t)m->s64;
  m->f32 = (float)(x / 3);
  m->f64 = x / 3;
  m->text = (char *)m;
  return value;
}

static zx_value check(struct mixed *m, zx_value value) {
  double x = zx_number(value);
  assert(m->s8 == (int)x && m->u8 == ((int)x & 255));
  assert(m->s16 == (int)x * 257 && m->u16 == (((int)x * 257) & 65535));
  assert(m->s32 == (int)x * 16843009 && m->u32 == (uint32_t)m->s32);
  assert(m->s64 == (int64_t)x * 72340172838076673 && m->u64 == (uint64_t)m->s64);
  assert(m->f32 == (float)(x / 3) && m->f64 == x / 3);
  assert((double)m->f32 != m->f64 || x / 3 == (double)(float)(x / 3));
  assert(m->text == (char *)m);
  return value;
}

static zx_value unaligned(char *bytes, zx_value value) {
  double x = zx_number(value), back;
  char *at = bytes + 3;
  memcpy(at, &x, sizeof x);
  memcpy(&back, at, sizeof back);
  assert(back == x);
  *(uint32_t *)(void *)(bytes + 1) = 0x80000001u;
  assert((uint8_t)bytes[1] == 1 && (uint8_t)bytes[4] == 128 && bytes[4] == -128);
  return value;
}

int main(void) {
  static char bytes[32];
  struct mixed m;
  for (int i = -127; i < 128; i++) {
    zx_value value = zx((double)i);
    check(&m, fill(&m, value));
    unaligned(bytes, value);
  }
  return 0;
}
