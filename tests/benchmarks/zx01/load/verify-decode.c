/* Compare the loader's decoded view, bytes consumed and every rejection
   against the codec. Exercise each header at each possible truncation. */
#include "bench-decode.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned long trials;

static void compare(const unsigned char *p, size_t length, size_t capacity) {
  uint32_t words[10];
  size_t consumed, written, used;
  BenchInstruction view;
  view.words = view.local;
  ZxpStatus want = zxp_decode_one(p, length, &consumed, words, capacity, &written);
  ZxpStatus got = bench_decode(p, length, &view, capacity, &used);
  if (want != got || consumed != used ||
      (got == ZXP_OK &&
       (view.op != (words[0] & 255) || view.type != ((words[0] >> 8) & 255) ||
        view.count != written - 1 || memcmp(view.args, words + 1, 4 * view.count)))) {
    fprintf(stderr, "header %02x%02x length %zu capacity %zu: expected %s, got %s\n",
            p[1], p[0], length, capacity, zxp_status_name(want), zxp_status_name(got));
    exit(1);
  }
  ++trials;
}

int main(void) {
  unsigned char p[][12] = {{0},
                           {0, 0, 3, 0, 255, 0, 8, 9, 10, 0, 0, 0},
                           {0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1},
                           {0, 0, 255, 0, 255, 255, 255, 1, 0, 0, 0, 0},
                           {0, 0, 255, 255, 3, 0, 255, 255, 255, 255, 255, 255}};
  for (unsigned h = 0; h <= 65535; ++h) {
    for (size_t k = 0; k < sizeof p / sizeof *p; ++k) {
      p[k][0] = (unsigned char)h;
      p[k][1] = (unsigned char)(h >> 8);
      for (size_t n = 0; n <= sizeof *p; ++n) {
        compare(p[k], n, 10);
      }
      for (size_t cap = 0; cap < 3; ++cap) {
        compare(p[k], sizeof *p, cap);
      }
    }
  }
  printf("%lu decoder cases matched across all 65536 short headers.\n", trials);
  return 0;
}
