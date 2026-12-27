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

/* Select one backing store for the entire module. Mixed float and integer
 * accesses must share the exact same bytes, including after memory.grow. */
static u32 pages, page_limit;
#ifdef GUEST_FLOAT_MEMORY
static zx_value memory, view, getf32, getf64, setf32, setf64;
static zx_value getu8, getu16, getu32, geti8, geti16, geti32;
static zx_value setu8, setu16, setu32, seti8, seti16, seti32;

/* ZX_BUILTIN_BIND binds the receiver with no arguments. A C99 entry does
 * not bring in JavaScript's Function.prototype.bind. */
static zx_value bind_view(zx_value method) {
  return zxv_call3(zxv_builtin(283), method, view, zx_array());
}

static void allocate_memory(u32 count) {
  memory = zxv_new_bytes(zx(count * 65536u));
  view = zxv_new_data_view(zx_get(memory, "buffer"));
  /* The fixture does not mutate DataView methods. Bind once per allocation,
   * including after growth, to avoid a prototype lookup on every access. */
  getf32 = bind_view(zx_get(view, "getFloat32"));
  getf64 = bind_view(zx_get(view, "getFloat64"));
  setf32 = bind_view(zx_get(view, "setFloat32"));
  setf64 = bind_view(zx_get(view, "setFloat64"));
  getu8 = bind_view(zx_get(view, "getUint8"));
  getu16 = bind_view(zx_get(view, "getUint16"));
  getu32 = bind_view(zx_get(view, "getUint32"));
  geti8 = bind_view(zx_get(view, "getInt8"));
  geti16 = bind_view(zx_get(view, "getInt16"));
  geti32 = bind_view(zx_get(view, "getInt32"));
  setu8 = bind_view(zx_get(view, "setUint8"));
  setu16 = bind_view(zx_get(view, "setUint16"));
  setu32 = bind_view(zx_get(view, "setUint32"));
  seti8 = bind_view(zx_get(view, "setInt8"));
  seti16 = bind_view(zx_get(view, "setInt16"));
  seti32 = bind_view(zx_get(view, "setInt32"));
  pages = count;
}

static void load_data(u32 offset, const char *bytes, u32 n) {
  for (u32 i = 0; i < n; i++) {
    zx_set(memory, offset + i, (u8)bytes[i]);
  }
}

static u64 load64(u32 at) {
  u32 lo = (u32)zxv_as_number(zxv_call2(getu32, zx(at), zx(1)));
  u32 hi = (u32)zxv_as_number(zxv_call2(getu32, zx(at + 4), zx(1)));
  return (u64)lo | ((u64)hi << 32);
}

static void store64(u32 at, u64 value) {
  zxv_call3(setu32, zx(at), zx((u32)value), zx(1));
  zxv_call3(setu32, zx(at + 4), zx((u32)(value >> 32)), zx(1));
}

#else
static u8 *memory;

/* The translator passes a local plus an optional constant offset. An
 * aligned halfword fits in one ZX C99 slot. Odd addresses need two bytes. */
static u16 split_load16(u32 at) {
  return (u16)(memory[at] | ((u16)memory[at + 1] << 8));
}

static void split_store16(u32 at, u16 value) {
  memory[at] = (u8)value;
  memory[at + 1] = (u8)(value >> 8);
}

#define load16(at) (((at) & 1u) ? split_load16(at) : ((u16 *)memory)[(at) >> 1])
#define store16(at, value)                                                             \
  do {                                                                                 \
    if ((at) & 1u) {                                                                   \
      split_store16(at, value);                                                        \
    } else {                                                                           \
      ((u16 *)memory)[(at) >> 1] = (value);                                            \
    }                                                                                  \
  } while (0)

/* Memory grows by full pages. A valid unaligned word spans two complete
 * slots. The low address bits select a shift of 8, 16 or 24 bits. */
static u32 split_load32(u32 at) {
  u32 index = at >> 2;
  u32 shift = (at & 3u) * 8u;
  return (((u32 *)memory)[index] >> shift) |
         (((u32 *)memory)[index + 1] << (32u - shift));
}

static void split_store32(u32 at, u32 value) {
  u32 index = at >> 2;
  u32 shift = (at & 3u) * 8u;
  u32 mask = (1u << shift) - 1u;
  u32 first = ((u32 *)memory)[index];
  u32 second = ((u32 *)memory)[index + 1];
  ((u32 *)memory)[index] = (first & mask) | (value << shift);
  ((u32 *)memory)[index + 1] = (second & ~mask) | (value >> (32u - shift));
}

#define load32(at) (((at) & 3u) ? split_load32(at) : ((u32 *)memory)[(at) >> 2])
#define store32(at, value)                                                             \
  do {                                                                                 \
    if ((at) & 3u) {                                                                   \
      split_store32(at, value);                                                        \
    } else {                                                                           \
      ((u32 *)memory)[(at) >> 2] = (value);                                            \
    }                                                                                  \
  } while (0)

static u64 load64(u32 at) {
  return (u64)load32(at) | ((u64)load32(at + 4) << 32);
}

static void store64(u32 at, u64 value) {
  store32(at, (u32)value);
  store32(at + 4, (u32)(value >> 32));
}

static void allocate_memory(u32 count) {
  memory = calloc(count, 65536);
  if (!memory) {
    abort();
  }
  pages = count;
}

static void load_data(u32 offset, const char *bytes, u32 n) {
  memcpy(memory + offset, bytes, n);
}

#endif

static u32 grow(u32 count) {
  u32 previous = pages;
  if (!count) {
    return previous;
  }
  if (count > page_limit - pages || pages + count >= 65536) {
    return UINT32_MAX;
  }
#ifdef GUEST_FLOAT_MEMORY
  zx_value old = memory;
  allocate_memory(pages + count);
  zx_method(memory, "set", old);
#else
  u8 *next = realloc(memory, (pages + count) * 65536u);
  if (!next) {
    return UINT32_MAX;
  }
  memory = next;
  memset(memory + pages * 65536u, 0, count * 65536u);
  pages += count;
#endif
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
