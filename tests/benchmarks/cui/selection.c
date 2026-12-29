/* Compare the previous per-scalar walk with the production selection mapper. */
#include "selection.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

int cui__utf8_next(const char *, int, int);

static int original(const char *text, int size, int units) {
  int pos = 0;
  while (pos < size && units > 0) {
    units -= (unsigned char)text[pos] >= 0xf0 ? 2 : 1;
    pos = cui__utf8_next(text, size, pos);
  }
  return pos;
}

static double sample(int (*map)(const char *, int, int), const char *text, int size) {
  struct timespec a, b;
  clock_gettime(CLOCK_MONOTONIC, &a);
  int sum = 0;
  for (int i = 0; i < 256; i++) {
    sum += map(text, size, size - i);
  }
  clock_gettime(CLOCK_MONOTONIC, &b);
  assert(sum == 256 * size - 255 * 128);
  return (b.tv_sec - a.tv_sec) * 1000.0 + (b.tv_nsec - a.tv_nsec) / 1e6;
}

static int compare(const void *a, const void *b) {
  double x = *(const double *)a, y = *(const double *)b;
  return (x > y) - (x < y);
}

int main(void) {
  char text[65536];
  memset(text, 'a', sizeof text);
  for (int i = 79; i < 65536; i += 80) {
    text[i] = '\n';
  }
  double old[9], now[9];
  for (int i = 0; i < 9; i++) {
    if (i % 2 == 0) {
      old[i] = sample(original, text, sizeof text);
    }
    now[i] = sample(zx_cui_byte_offset, text, sizeof text);
    if (i % 2) {
      old[i] = sample(original, text, sizeof text);
    }
  }
  qsort(old, 9, sizeof(double), compare);
  qsort(now, 9, sizeof(double), compare);
  printf("256 selections, median of 9: %.6f ms -> %.6f ms (%.2fx)\n", old[4], now[4],
         old[4] / now[4]);
}
