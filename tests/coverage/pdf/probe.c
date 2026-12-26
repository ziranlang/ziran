#include "reader.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
  unsigned char input[65536];
  size_t length = fread(input, 1, sizeof input, stdin);
  PdfPage page = {0};
  if (argc != 3 || length == sizeof input) {
    return 2;
  }
  if (!pdf_read_page(input, length, atoi(argv[1]), atoi(argv[2]), &page)) {
    fputs("rejected", stdout);
    return 0;
  }
  cairo_surface_flush(page.surface);
  int width = cairo_image_surface_get_width(page.surface);
  int height = cairo_image_surface_get_height(page.surface);
  int stride = cairo_image_surface_get_stride(page.surface);
  unsigned char *data = cairo_image_surface_get_data(page.surface);
  printf("%d %.0f %.0f %d %d %zu\n%s", page.count, page.width, page.height, width,
         height, strlen(page.text), page.text);
  for (int y = 0; y < height; ++y) {
    const uint32_t *row = (const uint32_t *)(data + y * stride);
    for (int x = 0; x < width; ++x) {
      putchar((row[x] >> 16) & 255);
      putchar((row[x] >> 8) & 255);
      putchar(row[x] & 255);
    }
  }
  pdf_page_clear(&page);
  return ferror(stdout);
}
