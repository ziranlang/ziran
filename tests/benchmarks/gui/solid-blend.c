/* Build with -O2 -Isrc -ffunction-sections -fdata-sections -Wl,--gc-sections -lm. */
#include "../../../src/platform/gpu/raster.c"
#include <assert.h>
#include <time.h>

static unsigned seed = 11;

static unsigned next_word(void) {
  return seed = 1664525u * seed + 1013904223u;
}

static void reference(const Pass *p, const Quad *q, uint32_t *row, int count,
                      float cover) {
  for (int i = 0; i < count; i++) {
    fragment(p, q, row + i, cover, NULL, NULL);
  }
}

int main(void) {
  Pass pass = {0};
  GpuVertex vertex = {0};
  Quad quad = {.v = &vertex};
  uint32_t a[1026], b[1026];
  for (int trial = 0; trial < 3000; trial++) {
    int n = trial % 1025;
    for (int i = 0; i < n + 2; i++) {
      a[i] = b[i] = next_word();
    }
    for (int c = 0; c < 4; c++) {
      vertex.color[c] = (int)(next_word() % 401) / 255.f - .25f;
    }
    float cover = (trial % 257) / 256.f;
    reference(&pass, &quad, a + 1, n, cover);
    blend_solid(&pass, &quad, b + 1, n, cover);
    assert(!memcmp(a, b, (n + 2) * sizeof *a));
  }
  for (int i = 0; i < 1024; i++) {
    a[i] = b[i] = next_word();
  }
  for (int c = 0; c < 4; c++) {
    vertex.color[c] = (c + 1) / 5.f;
  }
  clock_t start = clock();
  for (int i = 0; i < 5000; i++) {
    reference(&pass, &quad, a, 1024, (i % 256) / 256.f);
  }
  clock_t middle = clock();
  for (int i = 0; i < 5000; i++) {
    blend_solid(&pass, &quad, b, 1024, (i % 256) / 256.f);
  }
  clock_t end = clock();
  assert(!memcmp(a, b, 1024 * sizeof *a));
  printf("3000 spans exact, reference %.2f and solid %.2f ns/pixel\n",
         1e9 * (middle - start) / CLOCKS_PER_SEC / 5120000,
         1e9 * (end - middle) / CLOCKS_PER_SEC / 5120000);
}
