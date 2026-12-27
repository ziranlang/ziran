/* The composed glyph pages that gpu_scene_capture keeps for reuse. A label whose
 * text changes on every capture (a click counter) must not keep its old pages
 * alive: they never match again. Pages that do come back (hover and press
 * states) must still be reused. No GL: a page is a GpuImage, and its reference
 * count tells whether the cache still holds it.
 * Build: this file, src/platform/gpu/scene.c and gpu_scene_test.c's other
 * sources except renderer.c (tests/windows/pixels.py SOURCES minus the fixture). */
#include "platform/gpu/internal.h"
#include "platform/gpu/scene.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static GpuImage *label, *counter;

static GpuImage *mask(int shade) {
  unsigned char pixels[12 * 8];
  memset(pixels, shade, sizeof pixels);
  GpuImage *image = gpu_image_create(&(GpuPixels){pixels, 12, 8, 12, 1});
  assert(image);
  return image;
}

static int text(void *user, GpuBuilder *b, const AppText *t) {
  (void)user;
  return gpu_builder_glyph_image(b, label, t->x, t->y, 12, 8, 0x000000, 0, 0, 1, 1) &&
         gpu_builder_glyph_image(b, counter, t->x + 20, t->y, 12, 8, 0x000000, 0, 0, 1, 1);
}

/* One capture with the current counter mask; returns its page, retained. */
static GpuImage *capture_page(void) {
  App *a = calloc(1, sizeof *a);
  assert(a);
  a->w = a->h = 64;
  a->ntext = 1;
  a->text[0] = (AppText){.text = "count", .x = 4, .y = 4};
  a->paint[a->npaint++] = (AppPaint){.kind = PaintText};
  GpuCapture capture = {.text = text};
  char error[128];
  GpuScene *s = gpu_scene_capture(a, &capture, error, sizeof error);
  free(a);
  assert(s && s->texture_count == 1 && s->textures[0].glyph_page);
  GpuImage *page = s->textures[0].image;
  gpu_image_retain(page);
  gpu_scene_destroy(s);
  return page;
}

int main(void) {
  label = mask(255);

  /* A counter: a new mask, so a new page, on every capture. */
  counter = mask(1);
  GpuImage *first = capture_page();
  assert(first->references == 2); /* ours and the cache's */
  gpu_image_release(counter);
  for (int i = 2; i < 40; i++) {
    counter = mask(i);
    gpu_image_release(capture_page());
    gpu_image_release(counter);
  }
  /* 38 captures later the cache let go of the first page. It used to keep 64. */
  assert(first->references == 1);
  gpu_image_release(first);

  /* Two states that alternate, as hover does, keep sharing their pages. */
  GpuImage *on = mask(200), *off = mask(100);
  counter = on;
  GpuImage *page_on = capture_page();
  counter = off;
  GpuImage *page_off = capture_page();
  for (int i = 0; i < 40; i++) {
    counter = i % 2 ? off : on;
    GpuImage *page = capture_page();
    assert(page == (i % 2 ? page_off : page_on));
    gpu_image_release(page);
  }
  /* A page shown on every capture stays, however many captures pass. */
  counter = on;
  for (int i = 0; i < 40; i++) {
    GpuImage *page = capture_page();
    assert(page == page_on);
    gpu_image_release(page);
  }
  gpu_image_release(page_on);
  gpu_image_release(page_off);
  gpu_image_release(on);
  gpu_image_release(off);
  gpu_image_release(label);
  puts("gpu_glyph_pages_test: passed: counter pages released, alternating and steady "
       "pages reused");
  return 0;
}
