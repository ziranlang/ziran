/* Compare Android text bounds with a pixel-by-pixel scan, including tails,
 * transparent RGB, antialiasing, colored glyphs and padded bitmap strides. */
#include "../../src/platform/android/text_mask.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static TextInk reference(const unsigned char *pixels, size_t stride, int w, int h) {
  TextInk ink = {w, h, 0, 0, 1};
  for (int y = 0; y < h; y++) {
    for (int x = 0; x < w; x++) {
      const unsigned char *p = pixels + y * stride + 4 * x;
      if (!p[3]) {
        continue;
      }
      ink.mono &= p[0] == p[3] && p[1] == p[3] && p[2] == p[3];
      ink.left = x < ink.left ? x : ink.left;
      ink.top = y < ink.top ? y : ink.top;
      ink.right = x >= ink.right ? x + 1 : ink.right;
      ink.bottom = y >= ink.bottom ? y + 1 : ink.bottom;
    }
  }
  return ink;
}

static unsigned char bitmap[64 * 1040];
static volatile int result;

static double measure(TextInk (*scan)(const unsigned char *, size_t, int, int), int w) {
  clock_t start = clock();
  for (int i = 0; i < 1500; i++) {
    bitmap[1040 * 28 + 7] = (unsigned char)i;
    TextInk b = scan(bitmap, 1040, w, 64);
    result += b.left + b.top + b.right + b.bottom + b.mono;
  }
  return (clock() - start) * 1e6 / CLOCKS_PER_SEC / 1500;
}

int main(void) {
  /* Isolate each lane of two vectors and both tails. The first row is
   * unaligned, and the following row has a different alignment. */
  for (int w = 16; w <= 47; w++) {
    for (int x = 0; x < w; x++) {
      for (int channel = 0; channel < 4; channel++) {
        unsigned char rows[2 * 191 + 1] = {0};
        unsigned char *pixel = rows + 1 + 191 + x * 4;
        pixel[0] = pixel[1] = pixel[2] = pixel[3] = 1;
        if (channel < 3) {
          pixel[channel] = 0;
        }
        TextInk ink = text_ink(rows + 1, 191, w, 2);
        assert(ink.left == x && ink.right == x + 1 && ink.top == 1 && ink.bottom == 2);
        assert(ink.mono == (channel == 3));
      }
    }
  }
  puts("4032 isolated ink lanes match");
  for (int w = 1; w <= 257; w++) {
    for (int mode = 0; mode < 5; mode++) {
      for (int y = 0; y < 64; y++) {
        for (int x = 0; x < w; x++) {
          unsigned char *p = bitmap + y * 1040 + 4 * x;
          int inside = y >= 21 && y < 43 && x >= w / 6 && x < w - w / 6;
          unsigned char a = mode == 0              ? 0
                            : mode == 1            ? 255
                            : inside && rand() % 3 ? (unsigned char)rand()
                                                   : 0;
          p[0] = p[1] = p[2] = p[3] = a;
          if (!a || mode == 2) {
            p[1] ^= 1;
          }
        }
      }
      TextInk a = reference(bitmap, 1040, w, 64), b = text_ink(bitmap, 1040, w, 64);
      assert(a.left == b.left && a.top == b.top && a.right == b.right &&
             a.bottom == b.bottom && a.mono == b.mono);
      int width = b.right - b.left, height = b.bottom - b.top;
      if (width > 0 && height > 0) {
        unsigned char *alpha = malloc((size_t)width * height);
        assert(alpha);
        const unsigned char *start = bitmap + b.top * 1040 + b.left * 4;
        text_alpha(alpha, start, 1040, width, height);
        for (int y = 0; y < height; y++) {
          for (int x = 0; x < width; x++) {
            assert(alpha[y * width + x] == start[y * 1040 + 4 * x + 3]);
          }
        }
        free(alpha);
      }
    }
  }
  puts("1285 text masks match");
  const int widths[] = {47, 48, 49, 95, 96, 103, 191, 192};
  for (size_t k = 0; k < sizeof widths / sizeof widths[0]; k++) {
    int w = widths[k];
    for (int i = 0; i < 3; i++) {
      double before = measure(reference, w);
      double after = measure(text_ink, w);
      printf("%d x 64, microseconds per scan, scalar %.2f candidate %.2f\n", w, before,
             after);
    }
  }
  return 0;
}
