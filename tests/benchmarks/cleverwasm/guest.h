/* Adapter for the pinned, trusted WABT fixtures only. Linear references use
 * byte offsets into a ZX allocation. This is not a general Wasm sandbox. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <zx.h>
#include <ziran_linux.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t s8;
typedef int16_t s16;
typedef int32_t s32;
typedef int64_t s64;
typedef float f32;
typedef double f64;

static u8 *memory;
static u32 pages, page_limit;

/* The ZX C99 heap stores little-endian integer words. Keep aligned accesses
 * on the word path and assemble unaligned values without pointer punning. */
static u16 load16(u32 at) {
  return (u16)(memory[at] | ((u16)memory[at + 1] << 8));
}

static void store16(u32 at, u16 value) {
  memory[at] = (u8)value;
  memory[at + 1] = (u8)(value >> 8);
}

static u32 load32(u32 at) {
  if (!(at & 3)) {
    return ((u32 *)memory)[at >> 2];
  }
  return (u32)load16(at) | ((u32)load16(at + 2) << 16);
}

static void store32(u32 at, u32 value) {
  if (!(at & 3)) {
    ((u32 *)memory)[at >> 2] = value;
    return;
  }
  store16(at, (u16)value);
  store16(at + 2, (u16)(value >> 16));
}

static u64 load64(u32 at) {
  return (u64)load32(at) | ((u64)load32(at + 4) << 32);
}

static void store64(u32 at, u64 value) {
  store32(at, (u32)value);
  store32(at + 4, (u32)(value >> 32));
}

static u32 grow(u32 count) {
  u32 previous = pages;
  if (!count) {
    return previous;
  }
  if (count > page_limit - pages || pages + count >= 65536) {
    return UINT32_MAX;
  }
  u8 *next = realloc(memory, (pages + count) * 65536u);
  if (!next) {
    return UINT32_MAX;
  }
  memory = next;
  memset(memory + pages * 65536u, 0, count * 65536u);
  pages += count;
  return previous;
}

#define DIV_U(x, y) ((x) / (y))
#define REM_U(x, y) ((x) % (y))
#define I32_ROTL(x, y) (((x) << ((y) & 31)) | ((x) >> ((-(y)) & 31)))
#define I32_ROTR(x, y) (((x) >> ((y) & 31)) | ((x) << ((-(y)) & 31)))
#define I64_ROTL(x, y) (((x) << ((y) & 63)) | ((x) >> ((-(y)) & 63)))
#define I64_ROTR(x, y) (((x) >> ((y) & 63)) | ((x) << ((-(y)) & 63)))
#define I32_DIV_S(x, y) ((s32)(x) / (s32)(y))
#define I32_REM_S(x, y) ((s32)(x) % (s32)(y))
#define I64_DIV_S(x, y) ((s64)(x) / (s64)(y))
#define I64_REM_S(x, y) ((s64)(x) % (s64)(y))
#define wasm_fabs fabs
#define wasm_fabsf(x) ((f32)fabs(x))
#define wasm_sqrt sqrt
#define wasm_sqrtf(x) ((f32)sqrt(x))
#define wasm_ceil ceil
#define wasm_ceilf(x) ((f32)ceil(x))
#define wasm_floor floor
#define wasm_trunc trunc
#define wasm_truncf(x) ((f32)trunc(x))
#define wasm_nearbyint nearbyint
#define wasm_quiet(x) ((f64)(x))
#define wasm_quietf(x) ((f32)(x))
#define UNREACHABLE abort()

static u32 I32_CLZ(u32 x) {
  u32 n = 32;
  while (x) {
    n--;
    x >>= 1;
  }
  return n;
}

static u32 I32_CTZ(u32 x) {
  u32 n = 0;
  if (!x) {
    return 32;
  }
  while (!(x & 1)) {
    n++;
    x >>= 1;
  }
  return n;
}

static u64 I64_CLZ(u64 x) {
  return x >> 32 ? I32_CLZ((u32)(x >> 32)) : 32 + I32_CLZ((u32)x);
}

static u64 I64_CTZ(u64 x) {
  return (u32)x ? I32_CTZ((u32)x) : 32 + I32_CTZ((u32)(x >> 32));
}

static u64 I64_POPCNT(u64 x) {
  u32 count = 0;
  while (x) {
    x &= x - 1;
    count++;
  }
  return count;
}

static u32 I32_POPCNT(u32 x) {
  return (u32)I64_POPCNT(x);
}

static u32 word(zx_value buffer, int offset) {
  u32 n = 0;
  for (int i = 3; i >= 0; i--) {
    n = (n << 8) | (u32)zxv_as_number(zx_get(buffer, offset + i));
  }
  return n;
}

static double timestamp(zx_value buf) {
  zx_value r = zx_linux_syscall(zx("clock_gettime"), zx_list(1, buf));
  if (zxv_as_number(zx_get(r, "error")) != 0) {
    abort();
  }
  return (double)word(buf, 0) * 1000000000.0 + word(buf, 8);
}
