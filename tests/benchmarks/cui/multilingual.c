#include "selection.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

/* Matched conversion paths from 2095535. Each call receives the same text,
   known length and endpoints. No cached state crosses an event. */
static int previous(const char *text, int size, int units) {
  int pos = 0;
  while (pos < size && units > 0) {
    if (size - pos >= 8 && units >= 8) {
      uint64_t word;
      memcpy(&word, text + pos, sizeof word);
      if (!(word & UINT64_C(0x8080808080808080))) {
        pos += 8;
        units -= 8;
        continue;
      }
    }
    units -= (unsigned char)text[pos] >= 0xf0 ? 2 : 1;
    pos++;
    while (pos < size && ((unsigned char)text[pos] & 0xc0) == 0x80) {
      pos++;
    }
  }
  return pos;
}

static int previous_caret(const char *text, int bytes) {
  int units = 0;
  for (int i = 0; i < bytes && text[i]; i++) {
    unsigned char ch = text[i];
    if ((ch & 0xc0) != 0x80) {
      units += ch >= 0xf0 ? 2 : 1;
    }
  }
  return units;
}

enum { Rows = 4096, Batch = 128, Runs = 9 };

static const char row[] = "abé界🥥\n";

enum { Bytes = sizeof row - 1, Units = 7 };

static char field[Rows * Bytes + 1];

static double measure(bool optimized) {
  struct timespec a, b;
  int total = 0, expected = 0;
  clock_gettime(CLOCK_MONOTONIC, &a);
  for (int i = 0; i < Batch; i++) {
    int n = Rows - i;
    int caret = n * Units, anchor = caret - 3;
    int end, start, back;
    if (optimized) {
      zx_cui_selection(field, Rows * Bytes, anchor, caret, &start, &end);
      back = zx_cui_caret_position(field, end);
    } else {
      end = previous(field, Rows * Bytes, caret);
      start = previous(field, Rows * Bytes, anchor);
      back = previous_caret(field, end);
    }
    total += end + start + back;
    expected += 2 * n * Bytes - 5 + caret;
  }
  clock_gettime(CLOCK_MONOTONIC, &b);
  assert(total == expected);
  return (b.tv_sec - a.tv_sec) * 1000.0 + (b.tv_nsec - a.tv_nsec) / 1e6;
}

static int compare(const void *a, const void *b) {
  double x = *(const double *)a, y = *(const double *)b;
  return (x > y) - (x < y);
}

int main(void) {
  for (int i = 0; i < Rows; i++) {
    memcpy(field + i * Bytes, row, Bytes);
  }
  double before[Runs], after[Runs];
  for (int i = 0; i < Runs; i++) {
    if (i % 2 == 0) {
      before[i] = measure(false);
    }
    after[i] = measure(true);
    if (i % 2) {
      before[i] = measure(false);
    }
  }
  qsort(before, Runs, sizeof(double), compare);
  qsort(after, Runs, sizeof(double), compare);
  printf("%d bytes, %d range and caret conversions, median of %d: %.6f ms -> %.6f ms "
         "(%.2fx)\n",
         Rows * Bytes, Batch, Runs, before[Runs / 2], after[Runs / 2],
         before[Runs / 2] / after[Runs / 2]);
}
