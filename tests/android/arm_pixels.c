/* Run with the Android NDK on ARM. Compare every channel/alpha pair,
 * misaligned PNG rows, in-place AVIF rows and the vector/scalar boundary. */
#include "../../src/platform/gpu/premultiply.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

enum { pixels = 256 * 256 };

static unsigned char input[pixels * 4 + 1], output[pixels * 4 + 2],
    expected[pixels * 4];

static void reference(unsigned char *dst, const unsigned char *src, int n) {
  for (int j = 0; j < n; j++, src += 4, dst += 4) {
    for (int c = 0; c < 3; c++) {
      dst[c] = (src[c] * src[3] + 127) / 255;
    }
    dst[3] = src[3];
  }
}

static void measure(const char *label,
                    void (*fn)(unsigned char *, const unsigned char *, int)) {
  clock_t start = clock();
  for (int i = 0; i < 256; i++) {
    fn(output, input + 1, pixels);
    __asm__ volatile("" ::: "memory");
  }
  assert(!memcmp(output, expected, sizeof expected));
  printf("%s %.2f ns/pixel\n", label,
         (double)(clock() - start) * 1e9 / CLOCKS_PER_SEC / 256 / pixels);
}

int main(void) {
  unsigned char *src = input + 1;
  for (int i = 0; i < pixels; ++i) {
    src[4 * i] = i;
    src[4 * i + 1] = ~i;
    src[4 * i + 2] = i * 37;
    src[4 * i + 3] = i >> 8;
  }
  reference(expected, src, pixels);
  for (int n = 0; n <= 33; n++) {
    unsigned char *dst = output + 1;
    output[0] = dst[4 * n] = 42;
    memcpy(dst, src + 4 * 32768, 4 * n);
    gpu_premultiply(dst, dst, n);
    assert(!memcmp(dst, expected + 4 * 32768, 4 * n));
    assert(output[0] == 42 && dst[4 * n] == 42);
  }
  measure("C", reference);
  measure("RGBA", gpu_premultiply);
}
