#define _POSIX_C_SOURCE 200809L
#include "reader.h"
#include <stdio.h>
#include <time.h>
#include <string.h>

static double milliseconds(clockid_t clock) {
  struct timespec ts;
  clock_gettime(clock, &ts);
  return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

static void insert(double *times, int i, double elapsed) {
  while (i && times[i - 1] > elapsed) {
    times[i] = times[i - 1];
    i--;
  }
  times[i] = elapsed;
}

static int measure(const unsigned char *input, size_t length, const char *mode) {
  int soft = !strcmp(mode, "masked");
  int binary = !strcmp(mode, "key") || !strcmp(mode, "explicit");
  int edge = soft || binary ? 1024 : 2048;
  double times[9], cpu[9];
  for (int i = -1; i < 9; i++) {
    PdfPage page = {0};
    double start = milliseconds(CLOCK_MONOTONIC);
    double used = milliseconds(CLOCK_PROCESS_CPUTIME_ID);
    int ok = pdf_read_page(input, length, 0, edge, &page);
    used = milliseconds(CLOCK_PROCESS_CPUTIME_ID) - used;
    double elapsed = milliseconds(CLOCK_MONOTONIC) - start;
    if (!ok || page.count != 2 || *page.text || page.annotation_count ||
        page.width != edge || page.height != edge ||
        cairo_image_surface_get_width(page.surface) != edge ||
        cairo_image_surface_get_height(page.surface) != edge) {
      return 1;
    }
    cairo_surface_flush(page.surface);
    unsigned char *data = cairo_image_surface_get_data(page.surface);
    int stride = cairo_image_surface_get_stride(page.surface);
    for (int y = 0; y < edge; y++) {
      const uint32_t *row = (const uint32_t *)(data + stride * y);
      for (int x = 0; x < edge; x++) {
        unsigned alpha = (x + y) % 256;
        unsigned expected =
            soft ? 0xff0000u | (255 - alpha) * 0x0101u : (x % 256) * 0x010101u;
        if (binary) {
          expected = (x + y) % 2 ? 0xffffffu : 0xff0000u;
        }
        if ((row[x] & 0xffffff) != expected) {
          return 2;
        }
      }
    }
    pdf_page_clear(&page);
    if (i >= 0) {
      insert(times, i, elapsed);
      insert(cpu, i, used);
    }
  }
  printf("%s median wall %.3f ms (min %.3f, max %.3f), CPU %.3f ms\n", mode, times[4],
         times[0], times[8], cpu[4]);
  return 0;
}

int main(int argc, char **argv) {

  static unsigned char input[5 * 1024 * 1024];
  size_t length = fread(input, 1, sizeof input, stdin);
  for (int i = 0; i < (argc == 2 ? 3 : 1); i++) {
    int result = measure(input, length, argc > 1 ? argv[1] : "gray");
    if (result) {
      return result;
    }
  }
  return 0;
}
