#define _POSIX_C_SOURCE 200809L
#include "reader.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double milliseconds(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return now.tv_sec * 1000.0 + now.tv_nsec / 1e6;
}

static int verify(const PdfPage *page, int count, int borders) {
  if (page->count != 2 || page->width != 120 || page->height != 80 ||
      page->annotation_count != (size_t)count || !page->annotations_complete ||
      page->text[0] || cairo_image_surface_get_width(page->surface) != 120 ||
      cairo_image_surface_get_height(page->surface) != 80) {
    return 0;
  }
#ifndef BEFORE_WIDGETS
  if (!page->widgets_complete || page->widget_count != (size_t)count) {
    return 0;
  }
#endif
  for (int i = 0; i < count; i++) {
    const PdfAnnotation *note = &page->annotations[i];
    if (note->border != (borders ? 2 : -1)) {
      return 0;
    }
#ifndef BEFORE_BORDER_DETAILS
    const PdfBorderDetails *b = note->border_details;
    if (borders ? (!b || strcmp(b->style, "D") || b->dashes.count != 2 ||
                   b->dashes.values[0] != 4 || b->dashes.values[1] != 2)
                : b != NULL) {
      return 0;
    }
#endif
    if (strcmp(page->annotations[i].subtype, "Widget") ||
        page->annotations[i].rect[0] != i % 32 * 3 ||
        page->annotations[i].rect[1] != i / 32 * 2) {
      return 0;
    }
#ifndef BEFORE_WIDGETS
    char name[40];
    snprintf(name, sizeof name, "rows.row%d", i);
    const PdfWidget *w = &page->widgets[i];
    if (page->annotations[i].author || w->annotation != i || strcmp(w->name, name) ||
        strcmp(w->kind, "text") || w->flags != 1 || w->values.count != 1 ||
        strcmp(w->values.items[0], name + 8) || !w->default_appearance ||
        strcmp(w->default_appearance, "/F1 10 Tf 0 g") || w->defaults.count ||
        w->max_length != -1 || w->alignment || w->alternate || w->mapping ||
        w->appearance_state || w->exports.count || w->labels.count || w->index_count ||
        w->top_index) {
      return 0;
    }
#endif
  }
  cairo_surface_flush(page->surface);
  const unsigned char *data = cairo_image_surface_get_data(page->surface);
  int stride = cairo_image_surface_get_stride(page->surface);
  for (int y = 0; y < 80; y++) {
    const uint32_t *row = (const uint32_t *)(data + y * stride);
    for (int x = 0; x < 120; x++) {
      if ((row[x] & 0xffffff) != (x < 60 ? 0 : 0xffffff)) {
        return 0;
      }
    }
  }
  return 1;
}

int main(int argc, char **argv) {
  static unsigned char input[1024 * 1024];
  size_t length = fread(input, 1, sizeof input, stdin);
  if (argc != 3 || length == sizeof input) {
    return 2;
  }
  for (int i = -1; i < 9; i++) {
    PdfPage page = {0};
    double start = milliseconds();
    int ok = pdf_read_page(input, length, 0, 120, &page);
    double elapsed = milliseconds() - start;
    if (!ok || !verify(&page, atoi(argv[1]), atoi(argv[2]))) {
      return 1;
    }
    pdf_page_clear(&page);
    if (i >= 0) {
      printf("%.6f\n", elapsed);
    }
  }
  return 0;
}
