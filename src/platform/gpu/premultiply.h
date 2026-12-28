#ifndef ZIRAN_GPU_PREMULTIPLY_H
#define ZIRAN_GPU_PREMULTIPLY_H
#ifdef __ARM_NEON
#include <arm_neon.h>
#endif

static inline void gpu_premultiply(unsigned char *out, const unsigned char *src,
                                   int w) {
#ifdef __ARM_NEON
  while (w >= 8) {
    uint8x8x4_t pixel = vld4_u8(src);
    for (int i = 0; i < 3; i++) {
      uint16x8_t product = vmull_u8(pixel.val[i], pixel.val[3]);
      /* Exact rounded division by 255 for byte products. Round the high
         byte first, then add it back before the final rounded narrowing. */
#if defined(__ANDROID__) && defined(__aarch64__)
      uint16x8_t high;
      __asm__("urshr %0.8h, %2.8h, #8\n\traddhn %1.8b, %2.8h, %0.8h"
              : "=&w"(high), "=w"(pixel.val[i])
              : "w"(product));
#elif defined(__ANDROID__)
      uint16x8_t high;
      __asm__("vrshr.u16 %q0, %q2, #8\n\tvraddhn.i16 %P1, %q2, %q0"
              : "=&w"(high), "=w"(pixel.val[i])
              : "w"(product));
#else
      pixel.val[i] = vraddhn_u16(product, vrshrq_n_u16(product, 8));
#endif
    }
    vst4_u8(out, pixel);
    src += 32;
    out += 32;
    w -= 8;
  }
#endif
  for (int x = 0; x < w; x++, src += 4, out += 4) {
    unsigned alpha = src[3];
    out[0] = (unsigned char)((src[0] * alpha + 127) / 255);
    out[1] = (unsigned char)((src[1] * alpha + 127) / 255);
    out[2] = (unsigned char)((src[2] * alpha + 127) / 255);
    out[3] = (unsigned char)alpha;
  }
}

#endif
