#define _POSIX_C_SOURCE 200809L
#include "reader.h"
#include <stdio.h>
#include <time.h>

static double milliseconds(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

int main(void) {
  static unsigned char input[5 * 1024 * 1024];
  size_t length = fread(input, 1, sizeof input, stdin);
  double times[9];
  for (int i = -1; i < 9; i++) {
    PdfPage page = {0};
    double start = milliseconds();
    int ok = pdf_read_page(input, length, 0, 2048, &page);
    double elapsed = milliseconds() - start;
    if (!ok || page.count != 2 || *page.text || page.annotation_count ||
        page.width != 2048 || page.height != 2048 ||
        cairo_image_surface_get_width(page.surface) != 2048 ||
        cairo_image_surface_get_height(page.surface) != 2048) {
      return 1;
    }
    cairo_surface_flush(page.surface);
    unsigned char *data = cairo_image_surface_get_data(page.surface);
    int stride = cairo_image_surface_get_stride(page.surface);
    for (int y = 0; y < 2048; y++) {
      const uint32_t *row = (const uint32_t *)(data + stride * y);
      for (int x = 0; x < 2048; x++) {
        if ((row[x] & 0xffffff) != (x % 256) * 0x010101u) {
          return 2;
        }
      }
    }
    pdf_page_clear(&page);
    if (i >= 0) {
      int j = i;
      while (j && times[j - 1] > elapsed) {
        times[j] = times[j - 1];
        j--;
      }
      times[j] = elapsed;
    }
  }
  printf("Median %.3f ms (min %.3f, max %.3f)\n", times[4], times[0], times[8]);
  return 0;
}
