#ifndef ZIRAN_ANDROID_TEXT_MASK_H
#define ZIRAN_ANDROID_TEXT_MASK_H

#include <stddef.h>
#include <stdint.h>
#ifdef __ARM_NEON
#include <arm_neon.h>
#endif

typedef struct {
  int left, top, right, bottom, mono;
} TextInk;

/* Pack only the ink rectangle. The Canvas may have a much wider stride. */
static inline void text_alpha(unsigned char *restrict dst, const unsigned char *src,
                              size_t stride, int width, int height) {
  for (int y = 0; y < height; y++) {
    const unsigned char *row = src + (size_t)y * stride;
    int x = 0;
#ifdef __ARM_NEON
    for (; x <= width - 8; x += 8) {
      vst1_u8(dst + x, vld4_u8(row + (size_t)x * 4).val[3]);
    }
#endif
    for (; x < width; x++) {
      dst[x] = row[(size_t)x * 4 + 3];
    }
    dst += width;
  }
}

/* Canvas returns premultiplied RGBA. A visible white pixel has RGB equal
 * to alpha. Ignore RGB altogether in transparent padding. */
static inline TextInk text_ink(const unsigned char *pixels, size_t stride, int width,
                               int height) {
  TextInk ink = {width, height, 0, 0, 1};
#if defined(__ANDROID__) && defined(__ARM_NEON) &&                                     \
    __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
  uint8x16_t colored = vdupq_n_u8(0);
#endif
  for (int y = 0; y < height; y++) {
    const unsigned char *row = pixels + (size_t)y * stride;
    int x = 0, left = width, right = 0;
#if defined(__ARM_NEON) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#ifdef __ANDROID__
    /* Pack sixteen alpha tests into one word. Each visible pixel occupies
     * four bits. Keep color disagreement in NEON until the final row. */
    for (; x <= width - 16; x += 16) {
      uint8x16x4_t rgba = vld4q_u8(row + (size_t)x * 4);
      uint8x16_t a = rgba.val[3], visible;
      uint8x8_t packed;
#ifdef __aarch64__
      __asm__("cmtst %0.16b, %2.16b, %2.16b\n\tshrn %1.8b, %0.8h, #4"
              : "=&w"(visible), "=w"(packed)
              : "w"(a));
#else
      __asm__("vtst.8 %q0, %q2, %q2\n\tvshrn.i16 %P1, %q0, #4"
              : "=&w"(visible), "=w"(packed)
              : "w"(a));
#endif
      uint64_t bits = vget_lane_u64(vreinterpret_u64_u8(packed), 0);
      if (!bits) {
        continue;
      }
      if (!right) {
        left = x + __builtin_ctzll(bits) / 4;
      }
      right = x + 16 - __builtin_clzll(bits) / 4;
      uint8x16_t same = vandq_u8(vceqq_u8(rgba.val[0], a), vceqq_u8(rgba.val[1], a));
      same = vandq_u8(same, vceqq_u8(rgba.val[2], a));
      colored = vorrq_u8(colored, vbicq_u8(a, same));
    }
#endif
    /* One byte per lane, least significant byte first on Android. */
    for (; x <= width - 8; x += 8) {
      uint8x8x4_t rgba = vld4_u8(row + (size_t)x * 4);
      uint8x8_t a = rgba.val[3];
      uint64_t bits = vget_lane_u64(vreinterpret_u64_u8(a), 0);
      if (!bits) {
        continue;
      }
      if (!right) {
        left = x + __builtin_ctzll(bits) / 8;
      }
      right = x + 8 - __builtin_clzll(bits) / 8;
      uint8x8_t same = vand_u8(vceq_u8(rgba.val[0], a), vceq_u8(rgba.val[1], a));
      same = vand_u8(same, vceq_u8(rgba.val[2], a));
      ink.mono &= !vget_lane_u64(vreinterpret_u64_u8(vbic_u8(a, same)), 0);
    }
#endif
    for (; x < width; x++) {
      const unsigned char *p = row + (size_t)x * 4;
      if (p[3]) {
        ink.mono &= p[0] == p[3] && p[1] == p[3] && p[2] == p[3];
        if (!right) {
          left = x;
        }
        right = x + 1;
      }
    }
    if (right) {
      ink.left = left < ink.left ? left : ink.left;
      ink.right = right > ink.right ? right : ink.right;
      ink.top = y < ink.top ? y : ink.top;
      ink.bottom = y + 1;
    }
  }
#if defined(__ANDROID__) && defined(__ARM_NEON) &&                                     \
    __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
  uint8x8_t any = vorr_u8(vget_low_u8(colored), vget_high_u8(colored));
  ink.mono &= !vget_lane_u64(vreinterpret_u64_u8(any), 0);
#endif
  return ink;
}
#endif
